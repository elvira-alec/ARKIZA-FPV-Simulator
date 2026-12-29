// Home-server side of the relay, and the wire format both sides share.
// The home server dials out, so no port is opened at home and players only see the relay's address.
// Player traffic stays end-to-end encrypted: the relay cannot read tokens, sticks or state.
#pragma once
#include "net.h"
namespace fpv {
constexpr size_t kTunHead = 1 + 1 + 4 + 8 + 16;  // 'R', kind, flow, counter, tag
inline Bytes tunSeal(const Bytes& key, uint8_t kind, uint32_t flow, uint64_t ctr, const uint8_t* p, size_t n) {
  Bytes o(kTunHead + n);
  o[0] = 'R';
  o[1] = kind;
  memcpy(&o[2], &flow, 4);
  memcpy(&o[6], &ctr, 8);
  if (n) memcpy(o.data() + kTunHead, p, n);
  Bytes m(o.begin(), o.begin() + 14);
  m.insert(m.end(), p, p + n);
  Bytes t = hmac256(key, m.data(), m.size());
  memcpy(&o[14], t.data(), 16);
  return o;
}
inline bool tunOpen(const Bytes& key, const uint8_t* p, size_t n, uint8_t& kind, uint32_t& flow, uint64_t& ctr) {
  if (n < kTunHead || p[0] != 'R') return false;
  Bytes m(p, p + 14);
  m.insert(m.end(), p + kTunHead, p + n);
  Bytes t = hmac256(key, m.data(), m.size());
  t.resize(16);
  if (!sameBytes(t, Bytes(p + 14, p + 30))) return false;
  kind = p[1];
  memcpy(&flow, p + 2, 4);
  memcpy(&ctr, p + 6, 8);
  return true;
}
bool sockLine(Sock, std::string&, int timeoutMs);
bool sockWrite(Sock, const std::string&);
std::string tunProof(const Bytes& secret, const std::string& nonce, const std::string& what);
class RelayTunnel {
 public:
  using OnTcp = std::function<void(Sock, std::string ip)>;
  using OnUdp = std::function<void(uint32_t flow, const uint8_t*, size_t)>;
  RelayTunnel(std::string host, int port, Bytes secret, OnTcp, OnUdp);
  ~RelayTunnel();
  void sendUdp(uint32_t flow, const uint8_t*, size_t);
  std::atomic<bool> up{false};

 private:
  void control();
  void udp();
  std::string host_;
  int port_;
  Bytes secret_;
  OnTcp onTcp_;
  OnUdp onUdp_;
  std::atomic<bool> stop_{false};
  Sock us_ = kNoSock;
  Addr relay_;
  std::mutex mu_;
  Bytes key_;
  uint64_t ctr_ = 0;
  std::vector<std::shared_ptr<void>> th_;
};
}  // namespace fpv
