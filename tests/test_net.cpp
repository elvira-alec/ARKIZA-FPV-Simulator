// Datagram encryption, replay protection, packet encoding, hostile input, token storage.
#include <cstdio>
#include <random>
#include "config.h"
#include "courses.h"
#include "protocol.h"
#include "records.h"
using namespace fpv;
static int n = 0, bad = 0;
#define CHECK(x)                                                        \
  do {                                                                  \
    n++;                                                                \
    if (!(x)) bad++, printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); \
  } while (0)
int main() {
  netInit();
  Sealer a;
  Opener b;
  a.key.resize(32);
  randomBytes(a.key.data(), 32);
  b.key = a.key;
  Bytes msg{1, 2, 3, 4, 5}, out;
  uint8_t type;
  std::vector<Bytes> pk;
  for (int i = 0; i < 100; i++) pk.push_back(a.seal(kInput, 0xA1B2C3D4, msg));
  CHECK(packetSession(pk[0].data()) == 0xA1B2C3D4u && pk[0].size() == msg.size() + kUdpOverhead);
  CHECK(b.open(pk[0].data(), pk[0].size(), out, type) && out == msg && type == kInput);
  CHECK(!b.open(pk[0].data(), pk[0].size(), out, type));  // replay
  CHECK(b.open(pk[5].data(), pk[5].size(), out, type));
  CHECK(b.open(pk[3].data(), pk[3].size(), out, type));  // reordered packet
  CHECK(!b.open(pk[3].data(), pk[3].size(), out, type));
  CHECK(b.open(pk[99].data(), pk[99].size(), out, type));
  CHECK(!b.open(pk[10].data(), pk[10].size(), out, type));  // older than the window
  for (size_t i = 0; i < pk[98].size(); i++) {              // any changed byte is detected
    Bytes t = pk[98];
    t[i] ^= 1;
    CHECK(!b.open(t.data(), t.size(), out, type));
  }
  CHECK(b.open(pk[98].data(), pk[98].size(), out, type));  // forged packets did not advance the window
  for (size_t k = 0; k < pk[97].size(); k++) CHECK(!b.open(pk[97].data(), k, out, type));

  InputPacket ip, iq;
  ip.clientUs = 77;
  ip.newestBlock = 1234;
  RcInput rc;
  rc.roll = -0.5f;
  rc.throttle = 0.25f;
  rc.arm = 1;
  rc.mode = 2;
  for (int i = 0; i < 12; i++) ip.samples.push_back(packRc(rc, i == 1));
  CHECK(decode(encode(ip), iq) && iq.samples.size() == 12 && iq.newestBlock == 1234);
  {  // best laps of today, this week and all time
    const std::string file = "records_test.json";
    std::remove(file.c_str());
    Records r(file);
    const int64_t mon = Records::weekOf(20000) * 7 - 3;
    CHECK(Records::weekOf(mon) == Records::weekOf(mon + 6) && Records::weekOf(mon) == Records::weekOf(mon - 1) + 1);
    CHECK(r.lists("x", mon)["all"].empty() && !r.add("x", "Ann", 0, mon));
    CHECK(r.add("x", "Ann", 30000, mon) && !r.add("x", "Ann", 31000, mon) && r.add("x", "Ann", 29000, mon));
    CHECK(r.add("x", "Bob", 28000, mon - 1) && r.add("x", "Cy", 35000, mon + 1) && r.add("x", "Dee", 33000, mon + 1));
    json l = r.lists("x", mon + 1);
    CHECK(l["day"] == json::parse(R"([["Dee",33000],["Cy",35000]])"));
    CHECK(l["week"] == json::parse(R"([["Ann",29000],["Dee",33000],["Cy",35000]])"));
    CHECK(l["all"] == json::parse(R"([["Bob",28000],["Ann",29000],["Dee",33000]])"));
    CHECK(!r.add("x", "Eve", 60000, mon - 1) || r.lists("x", mon - 1)["day"].size() == 2);
    CHECK(r.add("x", "Ann", 32000, mon + 1) && r.lists("x", mon + 1)["day"][0][0] == "Ann");  // slower, but the best of the day
    CHECK(r.lists("y", mon)["all"].empty());
    {
      std::ofstream f(file);
      f << r.text();
    }
    CHECK(Records(file).lists("x", mon + 1) == r.lists("x", mon + 1));
    for (int i = 0; i < 3000; i++) r.add("x", "p" + std::to_string(i % 700), 40000 + i, mon + 8 + i / 700);
    CHECK(r.text().size() < 40000 && r.lists("x", mon + 9)["all"][0][0] == "Bob");
    {
      std::ofstream f(file);
      f << "{\"x\": [[1";
    }
    CHECK(Records(file).lists("x", mon)["all"].empty());
    CHECK(std::ifstream(file + ".damaged").good());
    std::remove((file + ".damaged").c_str());
    Track t;
    t.id = "a", t.gates.resize(3);
    const std::string k = Records::key("race", t);
    t.gates[1].c.x += 1;
    CHECK(k != Records::key("race", t) && k != Records::key("town", t));
  }
  {
    auto is = [](std::string h, const std::string& want, int port) {
      int p = 7777;
      splitAddress(h, p);
      return h == want && p == port;
    };
    CHECK(is(" 203.0.113.7 ", "203.0.113.7", 7777) && is("fly.example.com:9000", "fly.example.com", 9000));
    CHECK(is("https://fly.example.com/", "fly.example.com", 7777) && is("fe80::1", "fe80::1", 7777) &&
          is("a:99999", "a:99999", 7777));
  }
  CHECK(resetTrack(iq.samples[0]) == -1 && resetTrack(packRc(rc, true, 0)) == 0 && resetTrack(packRc(rc, true, 4)) == 4);
  RcInput r2 = unpackRc(iq.samples[0]);
  CHECK(std::fabs(r2.roll + 0.5f) < 1e-4 && std::fabs(r2.throttle - 0.25f) < 1e-4 && r2.arm && r2.mode == 2);

  StatePacket s, t;
  s.tick = 99;
  s.own.s.pos = {1.25, -3.5, 7};
  s.own.attErr[1] = -2.5f;
  s.own.armed = true;
  s.own.track = 3, s.own.lap.next = 7, s.own.best = 45678, s.own.laps = 12;
  for (int i = 0; i < 31; i++) s.others.push_back({});
  s.others[30].id = 200, s.others[30].best = 34567, s.others[30].laps = 9;
  Bytes e = encode(s);
  CHECK(decode(e, t) && t.others.size() == 31 && t.others[30].id == 200 && t.own.s.pos.y == -3.5 && t.own.armed);
  CHECK(std::fabs(t.own.attErr[1] + 2.5f) < 0.01);
  CHECK(t.own.track == 3 && t.own.lap.next == 7 && t.own.best == 45678 && t.own.laps == 12);
  CHECK(t.others[30].best == 34567 && t.others[30].laps == 9);
  {  // laps are counted on every track at once, and the track flown last is the present one
    World w;
    auto gate = [](double x, double y) {
      Gate g;
      g.c = {x, y, 2};
      return g;
    };
    // Tracks 0 and 1 share the opening at (20, 0).
    w.tracks = {{"a", "A", {gate(0, 0), gate(10, 0), gate(20, 0)}}, {"b", "B", {gate(0, 50), gate(20, 0)}}};
    Courses c;
    CHECK(c.track() == 0 && !c.now().laps && !c.on(5).best);
    c.enter(w);
    int64_t tick = 0;
    auto fly = [&](double x, double y) { c.move(w.tracks, {x - .5, y, 2}, {x + .5, y, 2}, tick += 1000); };
    fly(10, 0);
    CHECK(c.track() == 0 && c.now().lap.start < 0);
    fly(0, 50);
    CHECK(c.track() == 1 && c.now().lap.next == 1);
    fly(0, 0);
    CHECK(c.track() == 0 && c.now().lap.next == 1 && c.on(1).lap.next == 1);
    fly(10, 0), fly(20, 0);
    CHECK(c.track() == 0 && c.now().lap.next == 0 && c.on(1).lap.next == 0);  // shared: stays
    CHECK(c.move(w.tracks, {-.5, 0, 2}, {.5, 0, 2}, tick += 1000) == 0);
    CHECK(c.now().laps == 1 && c.now().best == 3000 && !c.on(1).laps);
    fly(0, 50);
    CHECK(c.track() == 1 && c.now().laps == 1 && c.now().best == 5000);
    fly(20, 0);
    CHECK(c.track() == 1);
    c.restart();
    CHECK(c.track() == 1 && c.now().lap.start < 0 && c.now().laps == 1 && c.on(0).best == 3000);
    fly(0, 0), fly(10, 0), tick += 5000, fly(20, 0), fly(0, 0);
    CHECK(c.track() == 0 && c.now().laps == 2 && c.now().best == 3000);  // a slower lap changes nothing
    w.tracks.pop_back();
    c.enter(w);
    CHECK(c.track() == 0 && !c.now().laps && !c.now().best && !c.on(1).laps);
  }
  printf("state packet: %zu bytes alone, %zu with 31 others (Ethernet limit 1472)\n", encode(StatePacket{}).size() + kUdpOverhead,
         e.size() + kUdpOverhead);
  CHECK(e.size() + kUdpOverhead <= 1472);
  std::mt19937 g(1);
  for (size_t k = 0; k < e.size(); k++) {
    Bytes cut(e.begin(), e.begin() + k);
    CHECK(!decode(cut, t));
  }
  for (int i = 0; i < 20000; i++) {  // must not crash or read out of bounds
    Bytes z(g() % 400);
    for (auto& c : z) c = (uint8_t)g();
    decode(z, iq);
    decode(z, t);
  }

  RateLimit rl(10, 5);
  int ok = 0;
  for (int i = 0; i < 50; i++) ok += rl.take(1000000);
  CHECK(ok == 5);
  CHECK(rl.take(1200000));

  std::string path = "test_tokens.json", name;
  std::remove(path.c_str());
  bool admin = true;
  TokenStore ts(path);
  std::string tok = ts.issue("anna", false), tok2 = ts.issue("ben", true);
  TokenStore again(path);
  CHECK(tok.size() >= 43 && tok != tok2);
  CHECK(again.check(tok, name, admin) && name == "anna" && !admin);
  CHECK(again.check(tok2, name, admin) && name == "ben" && admin);
  CHECK(!again.check("", name, admin) && !again.check(tok + "x", name, admin));
  again.revoke("anna");
  CHECK(!TokenStore(path).check(tok, name, admin));
  std::remove(path.c_str());
  bool threw = false;
  try {
    ratesFromJson(json{{"rc_rate", {99, 1, 1}}});
  } catch (std::exception&) { threw = true; }
  CHECK(threw);
  printf("%d checks, %d failures\n", n, bad);
  return bad != 0;
}
