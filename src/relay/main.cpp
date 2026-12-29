// fpv_relay: runs on a small cloud server and forwards players to a home server that dials in.
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <thread>
#include "tunnel.h"
using namespace fpv;
struct Pending {
  Sock s;
  std::string ip;
  uint64_t t;
};
static std::mutex mu;
static std::map<std::string, Pending> pending;
static std::map<std::string, RateLimit> perIp;
static Sock control = kNoSock;
static Bytes udpKey;
static bool homeKnown = false;
static Addr home;
static std::atomic<int> live{0};
static void stamp(const char* what, const std::string& ip) { fprintf(stderr, "%s ip=%s\n", what, ip.c_str()); }
static bool allow(const std::string& ip) {
  std::lock_guard<std::mutex> l(mu);
  if (perIp.size() > 20000) perIp.clear();
  return perIp.try_emplace(ip, 0.5, 10).first->second.take(nowUs());
}
static void pump(Sock a, Sock b) {
  live++;
  auto one = [](Sock from, Sock to) {
    char buf[16384];
    for (;;) {
      auto n = ::recv(from, buf, sizeof buf, 0);
      if (n <= 0) break;
      size_t o = 0;
      while (o < (size_t)n) {
        auto k = ::send(to, buf + o, (int)(n - o), 0);
        if (k <= 0) goto out;
        o += k;
      }
    }
  out:
    shutdown(from, 2);
    shutdown(to, 2);
  };
  setTimeouts(a, 120000);
  setTimeouts(b, 120000);
  std::thread t(one, a, b);
  one(b, a);
  t.join();
  closeSock(a);
  closeSock(b);
  live--;
}
static void tunnelConn(Sock s, std::string ip, const Bytes& secret) {
  uint8_t r[16];
  randomBytes(r, 16);
  std::string nonce = hex(Bytes(r, r + 16)), l;
  if (!sockWrite(s, "FPVRELAY1 " + nonce + "\n") || !sockLine(s, l, 5000)) {
    closeSock(s);
    return;
  }
  size_t p = l.rfind(' ');
  std::string what = l.substr(0, p), proof = p == std::string::npos ? "" : l.substr(p + 1), want = tunProof(secret, nonce, what);
  if (!sameBytes(Bytes(proof.begin(), proof.end()), Bytes(want.begin(), want.end()))) {
    stamp("tunnel_auth_failed", ip);
    sleepUs(500000);
    closeSock(s);
    return;
  }
  if (what == "CONTROL") {
    sockWrite(s, "OK\n");
    {
      std::lock_guard<std::mutex> g(mu);
      if (control != kNoSock) shutdown(control, 2);
      control = s;
      std::string k = "udp|" + nonce;
      udpKey = hmac256(secret, k.data(), k.size());
      homeKnown = false;
    }
    stamp("home_connected", ip);
    for (;;) {
      if (!sockLine(s, l, 20000)) break;
      if (l == "PING" && !sockWrite(s, "PONG\n")) break;
    }
    std::lock_guard<std::mutex> g(mu);
    if (control == s) {
      control = kNoSock;
      homeKnown = false;
      udpKey.clear();
    }
    closeSock(s);
    stamp("home_disconnected", ip);
    return;
  }
  if (what.rfind("DATA ", 0) == 0) {
    Pending q;
    {
      std::lock_guard<std::mutex> g(mu);
      auto it = pending.find(what.substr(5));
      if (it == pending.end()) {
        closeSock(s);
        return;
      }
      q = it->second;
      pending.erase(it);
    }
    sockWrite(s, "OK\n");
    pump(q.s, s);
    return;
  }
  closeSock(s);
}
int main(int argc, char** argv) {
  int pub = 7777, tun = 7778;
  std::string sf = "relay.secret";
  for (int i = 1; i < argc; i += 2) {
    std::string a = i + 1 < argc ? argv[i] : "--help";  // an option without a value
    if (a == "--public-port")
      pub = atoi(argv[i + 1]);
    else if (a == "--tunnel-port")
      tun = atoi(argv[i + 1]);
    else if (a == "--secret-file")
      sf = argv[i + 1];
    else {
      fprintf(stderr, "usage: fpv_relay [--public-port 7777] [--tunnel-port 7778] [--secret-file relay.secret]\n");
      return 2;
    }
  }
  netInit();
  std::ifstream f(sf);
  std::string sec;
  f >> sec;
  if (sec.empty()) {
    uint8_t b[32];
    randomBytes(b, 32);
    sec = b64url(b, 32);
    if (!writePrivateFile(sf, sec + "\n")) {
      fprintf(stderr, "cannot write %s\n", sf.c_str());
      return 1;
    }
    fprintf(stderr, "Generated a new relay secret in %s (mode 0600). Copy it to the home server.\n", sf.c_str());
  }
  Bytes secret = unb64url(sec);
  if (secret.size() < 32) {
    fprintf(stderr, "relay secret is too short\n");
    return 1;
  }
  Sock tl = tcpListen("", pub), nl = tcpListen("", tun), pu = udpBind("", pub), nu = udpBind("", tun);
  if (tl == kNoSock || nl == kNoSock || pu == kNoSock || nu == kNoSock) {
    fprintf(stderr, "cannot bind ports %d and %d\n", pub, tun);
    return 1;
  }
  fprintf(stderr, "relay: players on tcp+udp %d, home server on tcp+udp %d\n", pub, tun);
  std::thread([&] {
    for (;;) {
      Addr a;
      Sock s = tcpAccept(nl, a, 1000);
      if (s == kNoSock) continue;
      if (!allow("t" + a.ip())) {
        closeSock(s);
        continue;
      }
      std::thread(tunnelConn, s, a.ip(), secret).detach();
    }
  }).detach();
  std::thread([&] {
    uint64_t n = 0;
    for (;;) {
      Addr a;
      Sock s = tcpAccept(tl, a, 1000);
      uint64_t now = nowUs();
      {
        std::lock_guard<std::mutex> g(mu);
        for (auto it = pending.begin(); it != pending.end();)
          if (now - it->second.t > 8000000) {
            closeSock(it->second.s);
            it = pending.erase(it);
          } else
            ++it;
      }
      if (s == kNoSock) continue;
      std::string ip = a.ip();
      if (!allow(ip) || live > 200) {
        stamp("player_rate_limited", ip);
        closeSock(s);
        continue;
      }
      std::lock_guard<std::mutex> g(mu);
      if (control == kNoSock) {
        closeSock(s);
        continue;
      }
      std::string id = std::to_string(++n);
      pending[id] = {s, ip, now};
      stamp("player_connect", ip);
      sockWrite(control, "OPEN " + id + " " + ip + "\n");
    }
  }).detach();
  // Datagrams: each player address becomes a numbered flow towards home.
  struct Flow {
    Addr a;
    uint64_t seen;
    RateLimit rl{600, 1200};
  };
  auto flows = std::make_shared<std::map<uint32_t, Flow>>();
  auto byAddr = std::make_shared<std::map<std::string, uint32_t>>();
  static std::mutex fm;
  std::thread([&, flows] {
    uint8_t b[2048];
    for (;;) {
      Addr a;
      int n = udpRecv(nu, a, b, sizeof b, 1000);
      if (n <= 0) continue;
      uint8_t k;
      uint32_t fl;
      uint64_t c;
      {
        std::lock_guard<std::mutex> g(mu);
        if (udpKey.empty() || !tunOpen(udpKey, b, n, k, fl, c)) continue;
        home = a;
        homeKnown = true;
      }
      if (k != 2) continue;
      std::lock_guard<std::mutex> g(fm);
      auto it = flows->find(fl);
      if (it != flows->end()) udpSend(pu, it->second.a, b + kTunHead, n - kTunHead);
    }
  }).detach();
  uint32_t next = 1;
  uint64_t ctr = 0;
  uint8_t b[2048];
  for (;;) {
    Addr a;
    int n = udpRecv(pu, a, b, 1500, 1000);
    if (n < (int)kUdpOverhead || b[0] != 'F') continue;
    std::string key = a.ip() + "|" + std::to_string(a.port());
    uint32_t id;
    uint64_t now = nowUs();
    {
      std::lock_guard<std::mutex> g(fm);
      auto it = byAddr->find(key);
      if (it == byAddr->end()) {
        if (flows->size() >= 500)
          for (auto x = flows->begin(); x != flows->end();)
            if (now - x->second.seen > 30000000) {
              byAddr->erase(x->second.a.ip() + "|" + std::to_string(x->second.a.port()));
              x = flows->erase(x);
            } else
              ++x;
        if (flows->size() >= 500) continue;
        id = next++;
        (*byAddr)[key] = id;
        (*flows)[id] = {a, now};
      } else
        id = it->second;
      auto& fl = (*flows)[id];
      fl.seen = now;
      if (!fl.rl.take(now)) continue;
    }
    std::lock_guard<std::mutex> g(mu);
    if (!homeKnown || udpKey.empty()) continue;
    Bytes o = tunSeal(udpKey, 1, id, ++ctr, b, n);
    udpSend(nu, home, o.data(), o.size());
  }
}
