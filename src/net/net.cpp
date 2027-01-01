#include "net.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <io.h>
#else
#include <arpa/inet.h>
#include <csignal>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include "mbedtls/base64.h"
#include "mbedtls/chachapoly.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/ecp.h"
#include "mbedtls/entropy.h"
#include "mbedtls/md.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha1.h"
#include "mbedtls/sha256.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "psa/crypto.h"
#ifdef _WIN32
#include "mbedtls/threading.h"
#endif
namespace fpv {
#ifdef _WIN32
// mbedTLS has no mutexes of its own on Windows: without these every TLS call fails.
static void mtxInit(mbedtls_threading_mutex_t* m) { InitializeCriticalSection(&m->cs), m->valid = 1; }
static void mtxFree(mbedtls_threading_mutex_t* m) {
  if (m->valid) DeleteCriticalSection(&m->cs), m->valid = 0;
}
static int mtxLock(mbedtls_threading_mutex_t* m) {
  if (!m->valid) return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
  EnterCriticalSection(&m->cs);
  return 0;
}
static int mtxUnlock(mbedtls_threading_mutex_t* m) {
  if (!m->valid) return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
  LeaveCriticalSection(&m->cs);
  return 0;
}
static void setupMutexes() {  // before anything else of mbedTLS
  static const bool once = (mbedtls_threading_set_alt(mtxInit, mtxFree, mtxLock, mtxUnlock), true);
  (void)once;
}
#else
static void setupMutexes() {}
#endif
struct Rng {
  mbedtls_entropy_context e;
  mbedtls_ctr_drbg_context d;
  std::mutex m;
  Rng() {
    setupMutexes();
    mbedtls_entropy_init(&e);
    mbedtls_ctr_drbg_init(&d);
    if (mbedtls_ctr_drbg_seed(&d, mbedtls_entropy_func, &e, (const uint8_t*)"fpvsim", 6))
      throw std::runtime_error("no system entropy");
  }
  static Rng& get() {
    static Rng r;
    return r;
  }
  static int fn(void*, uint8_t* o, size_t n) {
    auto& r = get();
    std::lock_guard<std::mutex> l(r.m);
    while (n) {
      size_t k = std::min<size_t>(n, 1024);
      if (int e = mbedtls_ctr_drbg_random(&r.d, o, k)) return e;
      o += k;
      n -= k;
    }
    return 0;
  }
};
void netInit() {
#ifdef _WIN32
  WSADATA w;
  WSAStartup(MAKEWORD(2, 2), &w);
#else
  signal(SIGPIPE, SIG_IGN);
#endif
  setupMutexes();
  psa_crypto_init();
}
uint64_t nowUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void sleepUs(int64_t us) {
  if (us > 0) std::this_thread::sleep_for(std::chrono::microseconds(us));
}
std::string Addr::ip() const {
  char h[64] = "";
  getnameinfo((const sockaddr*)&ss, len, h, sizeof h, nullptr, 0, NI_NUMERICHOST);
  std::string s = h;
  return s.rfind("::ffff:", 0) == 0 ? s.substr(7) : s;
}
int Addr::port() const {
  return ntohs(ss.ss_family == AF_INET6 ? ((sockaddr_in6*)&ss)->sin6_port : ((sockaddr_in*)&ss)->sin_port);
}
bool Addr::operator==(const Addr& o) const {
  return len == o.len && port() == o.port() && ss.ss_family == o.ss.ss_family &&
         (ss.ss_family == AF_INET6 ? !memcmp(&((sockaddr_in6*)&ss)->sin6_addr, &((sockaddr_in6*)&o.ss)->sin6_addr, 16)
                                   : ((sockaddr_in*)&ss)->sin_addr.s_addr == ((sockaddr_in*)&o.ss)->sin_addr.s_addr);
}
void splitAddress(std::string& h, int& port) {
  h.erase(std::remove_if(h.begin(), h.end(), [](unsigned char c) { return c <= ' '; }), h.end());
  if (const size_t p = h.find("://"); p != std::string::npos) h.erase(0, p + 3);
  while (!h.empty() && h.back() == '/') h.pop_back();
  const size_t c = h.find(':');
  if (c == std::string::npos || h.find(':', c + 1) != std::string::npos) return;  // none, or an IPv6 address
  const std::string n = h.substr(c + 1);
  if (n.empty() || n.size() > 5 || n.find_first_not_of("0123456789") != std::string::npos) return;
  if (const int v = std::stoi(n); v > 0 && v < 65536) port = v, h.erase(c);
}
bool resolve(const std::string& host, int port, bool udp, Addr& out, int fam) {
  addrinfo h{}, *r = nullptr;
  h.ai_family = fam;
  h.ai_socktype = udp ? SOCK_DGRAM : SOCK_STREAM;
  if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &h, &r) || !r) return false;
  memcpy(&out.ss, r->ai_addr, r->ai_addrlen);
  out.len = (socklen_t)r->ai_addrlen;
  freeaddrinfo(r);
  return true;
}
static void cloexec(Sock s) {
#ifndef _WIN32
  if (s >= 0) fcntl(s, F_SETFD, FD_CLOEXEC);
#else
  (void)s;
#endif
}
static Sock bindAny(const std::string& ip, int port, int type) {
  for (int fam : {AF_INET6, AF_INET}) {  // dual-stack first, IPv4 if the host has no IPv6
    if (!ip.empty() && (ip.find(':') != std::string::npos) != (fam == AF_INET6)) continue;
    Addr a;
    if (!resolve(ip.empty() ? (fam == AF_INET6 ? "::" : "0.0.0.0") : ip, port, type == SOCK_DGRAM, a, fam)) continue;
    Sock s = socket(fam, type, 0);
    if (s == kNoSock) continue;
    cloexec(s);
    int on = 1, off = 0;
    if (type == SOCK_STREAM) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (char*)&on, sizeof on);
    if (fam == AF_INET6) setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (char*)&off, sizeof off);
    if (bind(s, (sockaddr*)&a.ss, a.len) == 0) return s;
    closeSock(s);
  }
  return kNoSock;
}
static void bigBuffers(Sock s) {
  int n = 1 << 20;
  setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char*)&n, sizeof n);
  setsockopt(s, SOL_SOCKET, SO_SNDBUF, (char*)&n, sizeof n);
  int tos = 0xB8;
  setsockopt(s, IPPROTO_IP, IP_TOS, (char*)&tos, sizeof tos);
}
Sock udpBind(const std::string& ip, int port) {
  Sock s = bindAny(ip, port, SOCK_DGRAM);
  if (s != kNoSock) bigBuffers(s);
  return s;
}
int boundPort(Sock s) {
  Addr a;
  a.len = sizeof a.ss;
  getsockname(s, (sockaddr*)&a.ss, &a.len);
  return a.port();
}
Sock udpFor(const Addr& r) {
  Sock s = socket(r.ss.ss_family, SOCK_DGRAM, 0);
  if (s != kNoSock) {
    cloexec(s);
    bigBuffers(s);
  }
  return s;
}
int udpSend(Sock s, const Addr& a, const void* p, size_t n) {
  return (int)sendto(s, (const char*)p, (int)n, 0, (const sockaddr*)&a.ss, a.len);
}
bool waitReadable(Sock s, int ms) {
#ifdef _WIN32
  fd_set f;
  FD_ZERO(&f);
  FD_SET(s, &f);
  timeval t{ms / 1000, (ms % 1000) * 1000};
  return select(0, &f, nullptr, nullptr, &t) > 0;
#else
  pollfd p{s, POLLIN, 0};
  return poll(&p, 1, ms) > 0;
#endif
}
int udpRecv(Sock s, Addr& a, void* p, size_t n, int ms) {
  if (!waitReadable(s, ms)) return -1;
  a.len = sizeof a.ss;
  return (int)recvfrom(s, (char*)p, (int)n, 0, (sockaddr*)&a.ss, &a.len);
}
Sock tcpListen(const std::string& ip, int port) {
  Sock s = bindAny(ip, port, SOCK_STREAM);
  if (s != kNoSock) listen(s, 32);
  return s;
}
static void nodelay(Sock s) {
  int on = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&on, sizeof on);
  cloexec(s);
}
Sock tcpAccept(Sock l, Addr& a, int ms) {
  if (!waitReadable(l, ms)) return kNoSock;
  a.len = sizeof a.ss;
  Sock s = ::accept(l, (sockaddr*)&a.ss, &a.len);
  if (s != kNoSock) nodelay(s);
  return s;
}
static void nonblock(Sock s, bool on) {
#ifdef _WIN32
  u_long v = on;
  ioctlsocket(s, FIONBIO, &v);
#else
  int f = fcntl(s, F_GETFL);
  fcntl(s, F_SETFL, on ? f | O_NONBLOCK : f & ~O_NONBLOCK);
#endif
}
Sock tcpConnect(const Addr& a, int ms) {
  Sock s = socket(a.ss.ss_family, SOCK_STREAM, 0);
  if (s == kNoSock) return s;
  nonblock(s, true);
  connect(s, (sockaddr*)&a.ss, a.len);
  fd_set w, x;
  FD_ZERO(&w);
  FD_SET(s, &w);
  FD_ZERO(&x);
  FD_SET(s, &x);
  timeval t{ms / 1000, (ms % 1000) * 1000};
  int err = 1;
  socklen_t l = sizeof err;
  if (select((int)s + 1, nullptr, &w, &x, &t) > 0) getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &l);
  if (err) {
    closeSock(s);
    return kNoSock;
  }
  nonblock(s, false);
  nodelay(s);
  return s;
}
void setTimeouts(Sock s, int ms) {
#ifdef _WIN32
  DWORD t = ms;
#else
  timeval t{ms / 1000, (ms % 1000) * 1000};
#endif
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&t, sizeof t);
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char*)&t, sizeof t);
}
void closeSock(Sock s) {
  if (s == kNoSock) return;
#ifdef _WIN32
  closesocket(s);
#else
  ::close(s);
#endif
}
void randomBytes(void* p, size_t n) {
  if (Rng::fn(nullptr, (uint8_t*)p, n)) throw std::runtime_error("random generator failed");
}
std::string b64std(const void* p, size_t n) {
  size_t o = 0;
  std::string s(n * 4 / 3 + 8, 0);
  mbedtls_base64_encode((uint8_t*)&s[0], s.size(), &o, (const uint8_t*)p, n);
  s.resize(o);
  return s;
}
std::string b64url(const void* p, size_t n) {
  std::string s = b64std(p, n);
  while (!s.empty() && s.back() == '=') s.pop_back();
  for (char& c : s) c = c == '+' ? '-' : c == '/' ? '_' : c;
  return s;
}
Bytes unb64url(const std::string& in) {
  std::string s = in;
  for (char& c : s) c = c == '-' ? '+' : c == '_' ? '/' : c;
  while (s.size() % 4) s += '=';
  Bytes b(s.size());
  size_t o = 0;
  if (mbedtls_base64_decode(b.data(), b.size(), &o, (const uint8_t*)s.data(), s.size())) return {};
  b.resize(o);
  return b;
}
Bytes sha256(const void* p, size_t n) {
  Bytes o(32);
  mbedtls_sha256((const uint8_t*)p, n, o.data(), 0);
  return o;
}
Bytes sha1(const void* p, size_t n) {
  Bytes o(20);
  mbedtls_sha1((const uint8_t*)p, n, o.data());
  return o;
}
Bytes hmac256(const Bytes& k, const void* p, size_t n) {
  Bytes o(32);
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), k.data(), k.size(), (const uint8_t*)p, n, o.data());
  return o;
}
std::string hex(const Bytes& b) {
  std::string s;
  char t[3];
  for (uint8_t c : b) {
    snprintf(t, 3, "%02x", c);
    s += t;
  }
  return s;
}
bool sameBytes(const Bytes& a, const Bytes& b) {
  if (a.size() != b.size()) return false;
  uint8_t d = 0;
  for (size_t i = 0; i < a.size(); i++) d |= a[i] ^ b[i];
  return d == 0;
}
bool writePrivateFile(const std::string& path, const std::string& s) {
  std::string t = path + ".tmp";
#ifndef _WIN32
  unlink(t.c_str());
  int fd = open(t.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (fd < 0) return false;
  bool ok = write(fd, s.data(), s.size()) == (ssize_t)s.size();
  ok = fsync(fd) == 0 && ok;
  ::close(fd);
  return ok && rename(t.c_str(), path.c_str()) == 0;
#else
  {
    std::ofstream f(t, std::ios::binary | std::ios::trunc);
    f << s;
    f.close();
    if (!f) return false;
  }
  for (int i = 0; i < 10; i++) {  // at every moment either the old or the new file is there
    if (MoveFileExA(t.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    Sleep(20);  // a virus scanner is reading it
  }
  return false;
#endif
}
static void nonce(uint8_t* n, uint64_t seq) {
  memset(n, 0, 4);
  memcpy(n + 4, &seq, 8);
}
Bytes Sealer::seal(uint8_t type, uint32_t session, const Bytes& pl) {
  uint64_t s = ++seq;
  Bytes o(kUdpOverhead + pl.size());
  o[0] = 'F';
  o[1] = type;
  memcpy(&o[2], &session, 4);
  memcpy(&o[6], &s, 8);
  uint8_t n[12];
  nonce(n, s);
  mbedtls_chachapoly_context c;
  mbedtls_chachapoly_init(&c);
  mbedtls_chachapoly_setkey(&c, key.data());
  mbedtls_chachapoly_encrypt_and_tag(&c, pl.size(), n, o.data(), 14, pl.data(), o.data() + 14, o.data() + 14 + pl.size());
  mbedtls_chachapoly_free(&c);
  return o;
}
bool Opener::open(const uint8_t* p, size_t len, Bytes& pl, uint8_t& type) {
  if (len < kUdpOverhead || p[0] != 'F') return false;
  uint64_t s;
  memcpy(&s, p + 6, 8);
  if (s == 0 || (s <= top && (top - s >= 64 || (mask >> (top - s) & 1)))) return false;
  uint8_t n[12];
  nonce(n, s);
  size_t m = len - kUdpOverhead;
  pl.resize(m);
  mbedtls_chachapoly_context c;
  mbedtls_chachapoly_init(&c);
  mbedtls_chachapoly_setkey(&c, key.data());
  int e = mbedtls_chachapoly_auth_decrypt(&c, m, n, p, 14, p + 14 + m, p + 14, pl.data());
  mbedtls_chachapoly_free(&c);
  if (e) return false;
  if (s > top) {
    uint64_t d = s - top;
    mask = d >= 64 ? 1 : (mask << d) | 1;
    top = s;
  } else
    mask |= 1ull << (top - s);
  type = p[1];
  lastSeq = s;
  return true;
}
// ---- TLS ----
struct TlsServer::Impl {
  mbedtls_ssl_config cfg;
  mbedtls_x509_crt crt;
  mbedtls_pk_context key;
  Impl() {
    mbedtls_ssl_config_init(&cfg);
    mbedtls_x509_crt_init(&crt);
    mbedtls_pk_init(&key);
  }
};
struct TlsStream::Impl {
  mbedtls_ssl_context ssl;
  mbedtls_ssl_config own;
  bool client = false;
  Sock fd = kNoSock;
  std::shared_ptr<TlsServer::Impl> keep;
  Impl() {
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&own);
  }
  ~Impl() {
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&own);
    closeSock(fd);
  }
  static int snd(void* c, const uint8_t* p, size_t n) {
    auto k = ::send(((Impl*)c)->fd, (const char*)p, (int)n,
#ifdef MSG_NOSIGNAL
                    MSG_NOSIGNAL
#else
                    0
#endif
    );
    return k < 0 ? -0x4E : (int)k;
  }
  static int rcv(void* c, uint8_t* p, size_t n) {
    if (!waitReadable(((Impl*)c)->fd, 0)) return MBEDTLS_ERR_SSL_WANT_READ;
    auto k = ::recv(((Impl*)c)->fd, (char*)p, (int)n, 0);
    return k <= 0 ? -0x4C : (int)k;
  }
  bool handshake(int ms) {
    uint64_t end = nowUs() + ms * 1000ull;
    int e;
    while ((e = mbedtls_ssl_handshake(&ssl)) != 0) {
      if (e != MBEDTLS_ERR_SSL_WANT_READ && e != MBEDTLS_ERR_SSL_WANT_WRITE) return false;
      uint64_t n = nowUs();
      if (n >= end) return false;
      waitReadable(fd, (int)std::min<uint64_t>(100, (end - n) / 1000 + 1));
    }
    return true;
  }
};
static std::string slurp(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}
TlsServer::TlsServer(const std::string& cf, const std::string& kf)
    : impl(new Impl, [](Impl* i) {
        mbedtls_ssl_config_free(&i->cfg);
        mbedtls_x509_crt_free(&i->crt);
        mbedtls_pk_free(&i->key);
        delete i;
      }) {
  std::string c = slurp(cf), k = slurp(kf);
  if (c.empty() || k.empty()) {
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    uint8_t b[4096];
    if (mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(pk), Rng::fn, nullptr) ||
        mbedtls_pk_write_key_pem(&pk, b, sizeof b))
      throw std::runtime_error("cannot generate TLS key");
    k = (char*)b;
    mbedtls_x509write_cert w;
    mbedtls_x509write_crt_init(&w);
    uint8_t sn[16];
    randomBytes(sn, 16);
    sn[0] &= 0x7f;
    sn[0] |= 1;
    mbedtls_x509write_crt_set_subject_key(&w, &pk);
    mbedtls_x509write_crt_set_issuer_key(&w, &pk);
    mbedtls_x509write_crt_set_subject_name(&w, "CN=fpvsim");
    mbedtls_x509write_crt_set_issuer_name(&w, "CN=fpvsim");
    mbedtls_x509write_crt_set_version(&w, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&w, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_serial_raw(&w, sn, 16);
    mbedtls_x509write_crt_set_validity(&w, "20260101000000", "20460101000000");
    mbedtls_x509write_crt_set_basic_constraints(&w, 0, -1);
    if (mbedtls_x509write_crt_pem(&w, b, sizeof b, Rng::fn, nullptr)) throw std::runtime_error("cannot generate TLS certificate");
    c = (char*)b;
    mbedtls_x509write_crt_free(&w);
    mbedtls_pk_free(&pk);
    if (!writePrivateFile(kf, k) || !writePrivateFile(cf, c)) throw std::runtime_error("cannot write " + kf);
  }
  if (mbedtls_x509_crt_parse(&impl->crt, (const uint8_t*)c.c_str(), c.size() + 1) ||
      mbedtls_pk_parse_key(&impl->key, (const uint8_t*)k.c_str(), k.size() + 1, nullptr, 0, Rng::fn, nullptr))
    throw std::runtime_error("bad TLS certificate or key file");
  fingerprint = hex(sha256(impl->crt.raw.p, impl->crt.raw.len));
  mbedtls_ssl_config_defaults(&impl->cfg, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
  mbedtls_ssl_conf_rng(&impl->cfg, Rng::fn, nullptr);
  mbedtls_ssl_conf_min_tls_version(&impl->cfg, MBEDTLS_SSL_VERSION_TLS1_2);
  if (mbedtls_ssl_conf_own_cert(&impl->cfg, &impl->crt, &impl->key)) throw std::runtime_error("TLS setup failed");
}
std::shared_ptr<TlsStream> TlsServer::accept(Sock s) {
  auto t = std::make_shared<TlsStream>();
  t->impl.reset(new TlsStream::Impl);
  t->impl->fd = s;
  t->impl->keep = impl;
  setTimeouts(s, 5000);
  if (mbedtls_ssl_setup(&t->impl->ssl, &impl->cfg)) return nullptr;
  mbedtls_ssl_set_bio(&t->impl->ssl, t->impl.get(), TlsStream::Impl::snd, TlsStream::Impl::rcv, nullptr);
  return t->impl->handshake(5000) ? t : nullptr;
}
std::shared_ptr<TlsStream> tlsConnect(Sock s) {
  auto t = std::make_shared<TlsStream>();
  t->impl.reset(new TlsStream::Impl);
  auto& i = *t->impl;
  i.fd = s;
  i.client = true;
  setTimeouts(s, 5000);
  mbedtls_ssl_config_defaults(&i.own, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
  mbedtls_ssl_conf_rng(&i.own, Rng::fn, nullptr);
  mbedtls_ssl_conf_min_tls_version(&i.own, MBEDTLS_SSL_VERSION_TLS1_2);
  mbedtls_ssl_conf_authmode(&i.own, MBEDTLS_SSL_VERIFY_OPTIONAL);  // self-signed: the caller must compare peerFingerprint
  if (mbedtls_ssl_setup(&i.ssl, &i.own)) return nullptr;
  mbedtls_ssl_set_hostname(&i.ssl, nullptr);
  mbedtls_ssl_set_bio(&i.ssl, &i, TlsStream::Impl::snd, TlsStream::Impl::rcv, nullptr);
  if (!i.handshake(8000)) return nullptr;
  auto* c = mbedtls_ssl_get_peer_cert(&i.ssl);
  if (!c) return nullptr;
  t->peerFingerprint = hex(sha256(c->raw.p, c->raw.len));
  return t;
}
TlsStream::~TlsStream() { close(); }
void TlsStream::close() {
  if (dead_.exchange(true)) return;
  std::lock_guard<std::recursive_mutex> l(mu);
  if (impl) {
    mbedtls_ssl_close_notify(&impl->ssl);
    shutdown(impl->fd, 2);
  }
}
int TlsStream::readSome(void* p, size_t n, int ms) {
  uint64_t end = nowUs() + ms * 1000ull;
  for (;;) {
    if (dead_) return -1;
    int e;
    {
      std::lock_guard<std::recursive_mutex> l(mu);
      e = mbedtls_ssl_read(&impl->ssl, (uint8_t*)p, n);
    }
    if (e > 0) return e;
    if (e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
    if (e != MBEDTLS_ERR_SSL_WANT_READ && e != MBEDTLS_ERR_SSL_WANT_WRITE) {
      dead_ = true;
      return -1;
    }
    uint64_t t = nowUs();
    if (t >= end) return 0;
    waitReadable(impl->fd, (int)std::min<uint64_t>(50, (end - t) / 1000 + 1));
  }
}
bool TlsStream::readFull(void* p, size_t n, int ms) {
  uint64_t end = nowUs() + ms * 1000ull;
  uint8_t* b = (uint8_t*)p;
  while (n) {
    uint64_t t = nowUs();
    if (t >= end) return false;
    int k = readSome(b, n, (int)((end - t) / 1000 + 1));
    if (k < 0) return false;
    b += k;
    n -= k;
  }
  return true;
}
bool TlsStream::writeAll(const void* p, size_t n) {
  std::lock_guard<std::recursive_mutex> l(mu);
  const uint8_t* b = (const uint8_t*)p;
  while (n) {
    if (dead_) return false;
    int e = mbedtls_ssl_write(&impl->ssl, b, n);
    if (e == MBEDTLS_ERR_SSL_WANT_READ || e == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
    if (e <= 0) {
      dead_ = true;
      return false;
    }
    b += e;
    n -= e;
  }
  return true;
}
bool TlsStream::sendMsg(const std::string& s) {
  uint32_t n = htonl((uint32_t)s.size());
  std::string o((char*)&n, 4);
  return writeAll((o + s).data(), 4 + s.size());
}
bool TlsStream::recvMsg(std::string& s, int ms, size_t mx) {
  uint32_t n;
  if (!readFull(&n, 4, ms)) return false;
  n = ntohl(n);
  if (n > mx) {
    close();
    return false;
  }
  s.resize(n);
  return readFull(&s[0], n, 5000);
}
}  // namespace fpv
