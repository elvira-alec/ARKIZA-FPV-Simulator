#pragma once
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netinet/in.h>
#include <sys/socket.h>
#endif
namespace fpv {
using Bytes = std::vector<uint8_t>;
#ifdef _WIN32
using Sock = SOCKET;
constexpr Sock kNoSock = INVALID_SOCKET;
#else
using Sock = int;
constexpr Sock kNoSock = -1;
#endif
void netInit();
uint64_t nowUs();  // monotonic
void sleepUs(int64_t us);
struct Addr {
  sockaddr_storage ss{};
  socklen_t len = 0;
  std::string ip() const;
  int port() const;
  bool operator==(const Addr& o) const;
};
void splitAddress(std::string& host, int& port);  // tidies what a person typed, "host:7777" sets the port as well
bool resolve(const std::string& host, int port, bool udp, Addr& out, int family = AF_UNSPEC);
Sock udpBind(const std::string& bindIp, int port);
int boundPort(Sock);
Sock udpFor(const Addr& remote);
int udpSend(Sock, const Addr&, const void*, size_t);
int udpRecv(Sock, Addr&, void*, size_t, int timeoutMs);  // -1 on timeout or error
Sock tcpListen(const std::string& bindIp, int port);
Sock tcpAccept(Sock, Addr&, int timeoutMs);
Sock tcpConnect(const Addr&, int timeoutMs);
bool waitReadable(Sock, int ms);
void setTimeouts(Sock, int ms);
void closeSock(Sock);

// crypto helpers
void randomBytes(void*, size_t);
std::string b64url(const void*, size_t);
Bytes unb64url(const std::string&);
std::string b64std(const void*, size_t);
Bytes sha256(const void*, size_t);
Bytes sha1(const void*, size_t);
Bytes hmac256(const Bytes& key, const void*, size_t);
std::string hex(const Bytes&);
bool sameBytes(const Bytes&, const Bytes&);                                  // constant time
bool writePrivateFile(const std::string& path, const std::string& content);  // mode 0600, atomic

// Authenticated datagrams. seq doubles as the nonce, so it must never repeat for a key.
struct Sealer {
  Bytes key;
  uint64_t seq = 0;
  Bytes seal(uint8_t type, uint32_t session, const Bytes& plain);
};
struct Opener {
  Bytes key;
  uint64_t top = 0, mask = 0;
  uint64_t lastSeq = 0;
  bool open(const uint8_t*, size_t, Bytes& plain, uint8_t& type);
};  // rejects replays
constexpr size_t kUdpOverhead = 1 + 1 + 4 + 8 + 16;
inline uint32_t packetSession(const uint8_t* p) { return p[2] | p[3] << 8 | p[4] << 16 | (uint32_t)p[5] << 24; }

struct RateLimit {
  double rate, burst, tokens;
  uint64_t last = 0;
  RateLimit(double r = 10, double b = 20) : rate(r), burst(b), tokens(b) {}
  bool take(uint64_t now) {
    if (last) tokens = std::min(burst, tokens + (now - last) * 1e-6 * rate);
    last = now;
    if (tokens < 1) return false;
    tokens -= 1;
    return true;
  }
};

// TLS 1.2+/1.3 stream. All members are safe to call from several threads.
class TlsStream {
 public:
  ~TlsStream();
  void close();
  bool alive() const { return !dead_; }
  bool readFull(void*, size_t, int timeoutMs);
  int readSome(void*, size_t, int timeoutMs);  // 0 timeout, <0 closed
  bool writeAll(const void*, size_t);
  bool sendMsg(const std::string&);
  bool recvMsg(std::string&, int timeoutMs, size_t maxLen = 65536);
  std::string peerFingerprint;  // client side: SHA-256 of the server certificate
  struct Impl;
  std::unique_ptr<Impl> impl;
  std::recursive_mutex mu;
  std::atomic<bool> dead_{false};
};
class TlsServer {
 public:
  TlsServer(const std::string& certFile, const std::string& keyFile);  // generates a self-signed pair on first use
  std::shared_ptr<TlsStream> accept(Sock);  // handshake, takes ownership of the socket; null on failure
  std::string fingerprint;
  struct Impl;
  std::shared_ptr<Impl> impl;
};
std::shared_ptr<TlsStream> tlsConnect(Sock);  // certificate is checked by fingerprint pinning, see client/session.cpp

struct Writer {
  Bytes b;
  template <class T>
  void put(T v) {
    size_t n = b.size();
    b.resize(n + sizeof v);
    memcpy(&b[n], &v, sizeof v);
  }
  void raw(const void* p, size_t n) { b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
};
struct Reader {
  const uint8_t* p;
  size_t n;
  bool ok = true;
  Reader(const Bytes& b) : p(b.data()), n(b.size()) {}
  template <class T>
  T get() {
    T v{};
    if (n < sizeof v) {
      ok = false;
      return v;
    }
    memcpy(&v, p, sizeof v);
    p += sizeof v;
    n -= sizeof v;
    return v;
  }
};
}  // namespace fpv
