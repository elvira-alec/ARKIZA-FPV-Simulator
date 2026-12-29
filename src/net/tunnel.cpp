#include "tunnel.h"
#include <cstdio>
#include <thread>
namespace fpv {
bool sockLine(Sock s, std::string& o, int ms) {
  o.clear();
  uint64_t end = nowUs() + ms * 1000ull;
  while (o.size() < 512) {
    uint64_t t = nowUs();
    if (t >= end || !waitReadable(s, (int)((end - t) / 1000 + 1))) return false;
    char c;
    if (::recv(s, &c, 1, 0) != 1) return false;
    if (c == '\n') return true;
    o += c;
  }
  return false;
}
bool sockWrite(Sock s, const std::string& d) {
  size_t n = 0;
  while (n < d.size()) {
    auto k = ::send(s, d.data() + n, (int)(d.size() - n), 0);
    if (k <= 0) return false;
    n += k;
  }
  return true;
}
std::string tunProof(const Bytes& k, const std::string& nonce, const std::string& what) {
  std::string m = nonce + "|" + what;
  return hex(hmac256(k, m.data(), m.size()));
}
RelayTunnel::RelayTunnel(std::string h, int p, Bytes s, OnTcp t, OnUdp u) : host_(h), port_(p), secret_(s), onTcp_(t), onUdp_(u) {
  auto spawn = [&](auto f) {
    auto* x = new std::thread(f);
    th_.emplace_back(x, [](void* q) {
      auto* z = (std::thread*)q;
      z->join();
      delete z;
    });
  };
  spawn([this] { control(); });
  spawn([this] { udp(); });
}
RelayTunnel::~RelayTunnel() {
  stop_ = true;
  th_.clear();
  closeSock(us_);
}
// Dial, answer the relay's challenge, then say what this connection is for.
static Sock dial(const std::string& host, int port, const Bytes& secret, const std::string& what, Addr& a, std::string& nonce) {
  if (!resolve(host, port, false, a)) return kNoSock;
  Sock s = tcpConnect(a, 5000);
  if (s == kNoSock) return s;
  std::string l;
  if (!sockLine(s, l, 5000) || l.rfind("FPVRELAY1 ", 0)) {
    closeSock(s);
    return kNoSock;
  }
  nonce = l.substr(10);
  if (!sockWrite(s, what + " " + tunProof(secret, nonce, what) + "\n") || !sockLine(s, l, 5000) || l != "OK") {
    closeSock(s);
    return kNoSock;
  }
  return s;
}
void RelayTunnel::control() {
  int wait = 1;
  while (!stop_) {
    Addr a;
    std::string nonce;
    Sock s = dial(host_, port_, secret_, "CONTROL", a, nonce);
    if (s == kNoSock) {
      fprintf(stderr, "relay: cannot connect or wrong secret, retrying in %d s\n", wait);
      for (int i = 0; i < wait * 10 && !stop_; i++) sleepUs(100000);
      wait = std::min(wait * 2, 30);
      continue;
    }
    wait = 1;
    {
      std::lock_guard<std::mutex> l(mu_);
      std::string k = "udp|" + nonce;
      key_ = hmac256(secret_, k.data(), k.size());
      relay_ = a;
      ctr_ = 0;
      if (us_ == kNoSock) us_ = udpFor(a);
    }
    up = true;
    fprintf(stderr, "relay: connected to %s\n", host_.c_str());
    uint64_t lastRx = nowUs(), lastTx = 0;
    while (!stop_) {
      if (nowUs() - lastTx > 5000000) {
        if (!sockWrite(s, "PING\n")) break;
        lastTx = nowUs();
      }
      if (waitReadable(s, 200)) {
        std::string l;
        if (!sockLine(s, l, 2000)) break;
        lastRx = nowUs();
        if (l.rfind("OPEN ", 0) == 0) {
          size_t q = l.find(' ', 5);
          std::string id = l.substr(5, q - 5), ip = q == std::string::npos ? "?" : l.substr(q + 1);
          std::thread([this, id, ip] {
            Addr b;
            std::string n;
            Sock d = dial(host_, port_, secret_, "DATA " + id, b, n);
            if (d != kNoSock) onTcp_(d, ip);
          }).detach();
        }
      }
      if (nowUs() - lastRx > 20000000) break;
    }
    up = false;
    closeSock(s);
    if (!stop_) fprintf(stderr, "relay: connection lost\n");
  }
}
void RelayTunnel::sendUdp(uint32_t flow, const uint8_t* p, size_t n) {
  std::lock_guard<std::mutex> l(mu_);
  if (key_.empty() || us_ == kNoSock) return;
  Bytes b = tunSeal(key_, 2, flow, ++ctr_, p, n);
  udpSend(us_, relay_, b.data(), b.size());
}
void RelayTunnel::udp() {
  uint64_t lastKeep = 0;
  uint8_t buf[2048];
  while (!stop_) {
    if (!up || us_ == kNoSock) {
      sleepUs(50000);
      continue;
    }
    if (nowUs() - lastKeep > 2000000) {
      lastKeep = nowUs();
      std::lock_guard<std::mutex> l(mu_);
      Bytes b = tunSeal(key_, 0, 0, ++ctr_, nullptr, 0);
      udpSend(us_, relay_, b.data(), b.size());
    }  // holds the home NAT mapping open
    Addr a;
    int n = udpRecv(us_, a, buf, sizeof buf, 100);
    if (n <= 0) continue;
    uint8_t k;
    uint32_t f;
    uint64_t c;
    Bytes key;
    {
      std::lock_guard<std::mutex> l(mu_);
      key = key_;
    }
    if (tunOpen(key, buf, n, k, f, c) && k == 1) onUdp_(f, buf + kTunHead, n - kTunHead);
  }
}
}  // namespace fpv
