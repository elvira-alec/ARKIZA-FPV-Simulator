#include "missions.h"
#include <algorithm>
#include <cmath>
namespace fpv {
static const char* const kMedal[5] = {"no medal", "bronze", "silver", "gold", "ace"};
const char* medalName(int m) { return kMedal[clampv(m, 0, 4)]; }
static std::string backwards(const std::string& key) {  // "race/round-r" -> "race/round"
  return key.size() > 2 && key.compare(key.size() - 2, 2, "-r") == 0 ? key.substr(0, key.size() - 2) : "";
}
void Courses::load(const json& j) {
  if (!j.is_object() || !j.contains("tracks") || !j["tracks"].is_object()) return;
  for (auto& [key, e] : j["tracks"].items()) {
    if (!e.is_object() || std::count(key.begin(), key.end(), '/') != 1) continue;
    CourseInfo c;
    auto whole = [&](const char* k, int d) {
      return e.contains(k) && e[k].is_number() ? (int)std::lround(e[k].get<double>()) : d;
    };
    c.rank = whole("rank", 999), c.stars = clampv(whole("stars", 0), 0, 5);
    if (e.contains("why") && e["why"].is_string()) c.why = e["why"].get<std::string>().substr(0, 60);
    if (e.contains("times") && e["times"].is_object())
      for (auto& [drone, t] : e["times"].items()) {
        if (!t.is_array() || t.size() != 4) continue;
        std::array<float, 4> v{};
        bool ok = true;
        for (int i = 0; i < 4 && ok; i++) {
          ok = t[i].is_number();
          if (ok) v[i] = std::round(t[i].get<float>() * 1000);
          ok = ok && v[i] > 1000 && v[i] < 3.6e6f && (!i || v[i] < v[i - 1]);
        }
        if (ok) c.times[drone] = v;
      }
    all[key] = c;
  }
}
const CourseInfo* Courses::find(const std::string& key) const {
  auto it = all.find(key);
  if (it != all.end() && !it->second.times.empty()) return &it->second;
  if (auto b = all.find(backwards(key)); b != all.end()) return &b->second;
  return it == all.end() ? nullptr : &it->second;
}
float Courses::time(const std::string& key, const std::string& drone, int m) const {
  const CourseInfo* c = find(key);
  if (!c || m < kBronze || m > kAce) return 0;
  auto t = c->times.find(drone);
  if (t == c->times.end()) return 0;
  const auto own = all.find(key);
  const bool borrowed = own == all.end() || &own->second != c;  // from the course the other way round, which is easier
  return std::round(t->second[m - 1] * (borrowed ? 1.05f : 1));
}
int Courses::medal(const std::string& key, const std::string& drone, float ms) const {
  int m = 0;
  for (int k = kBronze; k <= kAce; k++)
    if (float t = time(key, drone, k); ms > 0 && t > 0 && ms <= t) m = k;
  return m;
}
// Between two medals the pilot is as good as the time between them. Slower than bronze falls to 0 within 35 %.
static float timeAt(const std::array<float, 5>& t, float s) {
  s = clampv(s, 0.f, 4.f);
  const int i = std::min(3, (int)s);
  return t[i] + (t[i + 1] - t[i]) * (s - i);
}
static bool ladder(const Courses& c, const std::string& key, const std::string& drone, std::array<float, 5>& t) {
  for (int k = 1; k <= 4; k++) t[k] = c.time(key, drone, k);
  t[0] = t[1] * 1.35f;
  return t[1] > 0;
}
float Courses::score(const std::string& key, const std::string& drone, float ms) const {
  std::array<float, 5> t;
  if (ms <= 0 || !ladder(*this, key, drone, t)) return 0;
  if (ms >= t[0]) return 0;
  for (int i = 0; i < 4; i++)
    if (ms >= t[i + 1]) return i + (t[i] - ms) / (t[i] - t[i + 1]);
  return 4;
}
std::vector<std::string> Courses::on(const std::string& map) const {
  std::vector<std::pair<int, std::string>> v;
  for (auto& [k, c] : all)
    if (k.compare(0, map.size() + 1, map + "/") == 0 && backwards(k).empty()) v.push_back({c.rank, k.substr(map.size() + 1)});
  std::sort(v.begin(), v.end());
  std::vector<std::string> o;
  for (auto& e : v) o.push_back(e.second);
  return o;
}
const std::vector<Way>& ways() {
  using W = Way;
  // Paints from kFreePaints on exist only here, see kPaint in scene.cpp.
  static const std::vector<Way> w{
      {"dawn", "First Light", {30, 38, 23, 36, 1, 38}, 38, W::Missions, 1, 0, ""},
      {"mint", "Peppermint", {1, 26, 2, 35, 26, 1}, 26, W::Missions, 5, 0, ""},
      {"harbour", "Harbour Morning", {27, 30, 2, 21, 25, 5}, 27, W::Medals, 5, kBronze, ""},
      {"copper", "Copper Line", {3, 24, 24, 17, 25, 24}, 24, W::Medals, 5, kSilver, ""},
      {"podium", "Podium", {25, 23, 34, 36, 3, 34}, 34, W::Medals, 8, kGold, ""},
      {"ace", "Unlimited", {29, 23, 23, 18, 3, 23}, 29, W::Medals, 5, kAce, ""},
      {"olive", "Field Grey", {37, 28, 25, 17, 37, 5}, 37, W::Level, 5, 0, ""},
      {"royal", "Royal Mail", {33, 1, 2, 21, 33, 6}, 33, W::Level, 10, 0, ""},
      {"night", "Night Shift", {25, 31, 24, 19, 31, 5}, 31, W::Contract, 0, 0, "night"},
      {"crown", "Lost Crown", {29, 34, 34, 36, 29, 34}, 34, W::Contract, 0, 0, "crown"},
      {"courier", "Rooftop Courier", {32, 3, 25, 17, 6, 32}, 32, W::Contract, 0, 0, "courier"},
      {"rescue", "Mountain Rescue", {4, 1, 2, 16, 4, 1}, 4, W::Contract, 0, 0, "rescue"},
      {"light", "Silent Light", {30, 27, 23, 35, 1, 23}, 30, W::Contract, 0, 0, "light"},
      {"final", "Final Inspection", {31, 25, 2, 19, 3, 31}, 31, W::Contract, 0, 0, "final"},
      {"map", "Treasure Map", {28, 29, 24, 36, 29, 24}, 28, W::Treasure, 1, 0, ""},
      {"gold", "Solid Gold", {34, 34, 34, 34, 34, 34}, 34, W::Treasure, 99, 0, ""},
  };
  return w;
}
const std::vector<Title>& titles() {
  using W = Way;
  static const std::vector<Title> t{{"New Pilot", W::Level, 1, 0, ""},
                                    {"Wingman", W::Level, 3, 0, ""},
                                    {"Gate Finder", W::Level, 6, 0, ""},
                                    {"Night Watchman", W::Contract, 0, 0, "night"},
                                    {"Crown Bearer", W::Contract, 0, 0, "crown"},
                                    {"Courier", W::Contract, 0, 0, "courier"},
                                    {"Mountain Rescuer", W::Contract, 0, 0, "rescue"},
                                    {"Lamplighter", W::Contract, 0, 0, "light"},
                                    {"Inspector", W::Contract, 0, 0, "final"},
                                    {"Low Flyer", W::Level, 10, 0, ""},
                                    {"Treasure Hunter", W::Treasure, 1, 0, ""},
                                    {"Ace", W::Medals, 1, kAce, ""},
                                    {"Old Hand", W::Level, 15, 0, ""},
                                    {"Fixer", W::AllContracts, 0, 0, ""},
                                    {"Legend", W::Medals, 20, kAce, ""}};
  return t;
}
int Progress::xpFor(int l) { return 50 * (l - 1) * (l + 4); }  // 300, 700, 1200, 1800 ... each level 100 more than the last
int Progress::levelOf(int xp) {
  int l = 1;
  while (l < 99 && xp >= xpFor(l + 1)) l++;
  return l;
}
int Progress::count(int m) const {
  return (int)std::count_if(medals.begin(), medals.end(), [&](auto& e) { return e.second >= m; });
}
bool Progress::owns(Way::Need need, int n, int medal, const char* what) const {
  switch (need) {
    case Way::Missions:
      return finished >= n;
    case Way::Medals:
      return count(medal) >= n;
    case Way::Level:
      return level() >= n;
    case Way::Contract:
      return closed.count(what) > 0;
    case Way::AllContracts:
      return contracts > 0 && (int)closed.size() >= contracts;
    case Way::Treasure: {
      int full = 0, of = 0;
      for (auto& [map, k] : hidden) {
        auto f = found.find(map);
        of++, full += k > 0 && f != found.end() && (int)f->second.size() >= k;
      }
      return full && full >= std::min(n, of);
    }
  }
  return false;
}
bool Progress::paintOpen(int k) const {
  if (k < kFreePaints) return true;
  for (auto& w : ways())
    if (std::count(w.paint.begin(), w.paint.end(), k) && owns(w)) return true;
  return false;
}
std::string Progress::rank() const {
  std::string last;
  for (auto& t : titles())
    if (owns(t)) {
      if (title == t.name) return title;
      last = t.name;
    }
  return last;
}
// Runs a change and tells what it opened, whatever the change was.
std::vector<News> Progress::gain(int more, const std::function<void(std::vector<News>&)>& change) {
  std::vector<News> out;
  const int was = level();
  std::set<std::string> had;
  for (auto& w : ways())
    if (owns(w)) had.insert(w.id);
  for (auto& t : titles())
    if (owns(t)) had.insert(t.name);
  xp += more;
  change(out);
  if (level() > was) out.push_back({News::Level, "LEVEL " + std::to_string(level()), rank()});
  for (auto& w : ways())
    if (owns(w) && !had.count(w.id)) out.push_back({News::Unlock, "NEW COLOURS", w.name});
  for (auto& t : titles())
    if (owns(t) && !had.count(t.name) && t.need != Way::Level) out.push_back({News::Unlock, "NEW TITLE", t.name});
  return out;
}
static const int kMedalXp[5] = {0, 40, 60, 100, 200};  // for this step alone
std::vector<News> Progress::sync(const Courses& c, const Records& r) {
  return gain(0, [&](std::vector<News>& out) {
    int n = 0, best = 0;
    for (auto& [k, ms] : r) {
      const size_t e = k.rfind('/');
      if (e == std::string::npos) continue;
      const int m = c.medal(k.substr(0, e), k.substr(e + 1), ms);
      auto at = medals.find(k);
      const int had = at == medals.end() ? 0 : at->second;
      if (m <= had) continue;
      medals[k] = m, n++, best = std::max(best, m);
      for (int i = had + 1; i <= m; i++) xp += kMedalXp[i];
    }
    if (n)
      out.push_back(
          {News::Medal, std::to_string(n) + (n > 1 ? " MEDALS" : " MEDAL"), "for the laps you have already flown", best});
  });
}
static bool advance(Mission& m, const LapEvent& e, std::string& step) {
  const bool here = e.map == m.map && (e.track == m.track || std::count(m.list.begin(), m.list.end(), e.track));
  if (!here || (!m.drone.empty() && m.drone != e.drone)) return false;
  switch (m.kind) {
    case Mission::Beat:
    case Mission::Better:
      return e.ms <= m.ms;
    case Mission::Clean:
      m.have = e.clean ? m.have + 1 : 0;
      if (!e.clean) step = "Touched something. That lap was not clean.";
      break;
    case Mission::Row:
      m.have = e.ms <= m.ms ? m.have + 1 : 0;
      if (!m.have) step = "Too slow, the row starts again.";
      break;
    case Mission::Tour:
    case Mission::Chain:
      if (std::count(m.done.begin(), m.done.end(), e.track)) return false;
      m.done.push_back(e.track), m.have = (int)m.done.size();
      break;
    default:
      return true;
  }
  if (m.have && m.have < m.need) step = std::to_string(m.have) + " of " + std::to_string(m.need);
  return m.have >= m.need;
}
std::vector<News> Progress::lap(const Courses& c, const Records& r, const LapEvent& e) {
  if (!e.fair || e.ms <= 0) return broke(false), std::vector<News>{};
  const std::string key = e.map + "/" + e.track, own = key + "/" + e.drone;
  return gain(0, [&](std::vector<News>& out) {
    const int m = c.medal(key, e.drone, e.ms), had = medals.count(own) ? medals[own] : 0;
    if (m > had) {
      medals[own] = m;
      for (int i = had + 1; i <= m; i++) xp += kMedalXp[i];
      std::string t = medalName(m);
      for (char& q : t) q = (char)toupper(q);
      const float next = c.time(key, e.drone, m + 1);
      char b[64] = "nothing left to win here";
      if (next > 0) snprintf(b, sizeof b, "%.2f s to %s", (e.ms - next) / 1000, medalName(m + 1));
      out.push_back({News::Medal, t + " MEDAL", b, m});
    }
    for (size_t i = 0; i < board.size();) {
      std::string step;
      if (!advance(board[i], e, step)) {
        if (!step.empty()) out.push_back({News::Step, "MISSION", step});
        i++;
        continue;
      }
      const int gets = board[i].xp();
      xp += gets, finished++, swaps = std::min(swaps + 1, 9);
      out.push_back({News::Mission, "MISSION DONE", "+" + std::to_string(gets) + " XP"});
      board.erase(board.begin() + i);
    }
    fill(c, r, e.drone);
  });
}
void Progress::broke(bool crash) {
  for (auto& m : board)
    if (m.kind == Mission::Row || (m.kind == Mission::Clean && m.need > 1))
      m.have = 0;
    else if (m.kind == Mission::Chain && crash)
      m.have = 0, m.done.clear();
}
float Progress::skill(const Courses& c, const Records& r) {
  std::vector<float> v;
  for (auto& [k, ms] : r)
    if (const size_t e = k.rfind('/'); e != std::string::npos && c.time(k.substr(0, e), k.substr(e + 1), 1) > 0)
      v.push_back(c.score(k.substr(0, e), k.substr(e + 1), ms));
  if (v.empty()) return 0;
  std::sort(v.rbegin(), v.rend());
  const size_t n = std::max<size_t>(1, std::min<size_t>(8, (v.size() + 1) / 2));  // the better half, a bad day costs nothing
  float s = 0;
  for (size_t i = 0; i < n; i++) s += v[i] / n;
  return v.size() < 3 ? s * 0.7f : s;  // one good lap may be luck
}
Mission Progress::make(int tier, const Courses& c, const Records& r, const std::string& drone) {
  uint32_t n = 0;
  serial++;
  auto dice = [&](int k) { return k < 2 ? 0 : std::min(k - 1, int(hash01(serial, ++n, 77) * k)); };
  const float lvl = skill(c, r);
  std::vector<std::string> keys, drones;
  for (auto& [k, i] : c.all) {
    if (backwards(k).empty()) keys.push_back(k);
    for (auto& [d, t] : i.times)
      if (!std::count(drones.begin(), drones.end(), d)) drones.push_back(d);
  }
  Mission m;
  m.tier = tier;
  if (keys.empty()) return m;
  static const int kinds[3][4] = {{Mission::Fly, Mission::Clean, Mission::Beat, Mission::Beat},
                                  {Mission::Beat, Mission::Row, Mission::Better, Mission::Clean},
                                  {Mission::Beat, Mission::Row, Mission::Chain, Mission::Tour}};
  for (int tries = 0; tries < 200; tries++) {
    m = {};
    m.tier = tier, m.kind = kinds[tier][dice(4)];
    const std::string key = keys[dice((int)keys.size())];
    const size_t cut = key.find('/');
    m.map = key.substr(0, cut), m.track = key.substr(cut + 1);
    const int stars = c.all.at(key).stars;
    const bool many = m.kind == Mission::Tour || m.kind == Mission::Chain;
    if (!many && stars > std::max(2.f, lvl + tier + 1.5f) && tries < 150) continue;  // too hard for now
    if (!many && stars && tier == 2 && lvl > 1.5f && stars < 2 && tries < 100) continue;
    bool twin = false;
    for (auto& o : board) twin |= o.kind == m.kind || (o.map == m.map && tries < 120);
    if (twin && tries < 180) continue;
    m.drone = tier && drones.size() > 1 && dice(10) < 3 ? drones[dice((int)drones.size())] : drone;
    std::array<float, 5> t;
    const bool timed = ladder(c, key, m.drone, t);
    const auto rec = r.find(key + "/" + m.drone);
    const float best = rec == r.end() ? 0 : rec->second;
    auto wish = [&](float above, float ease) {  // the pilot's level and a bit more, but no worse than what he has flown here
      float ms = timeAt(t, lvl + above);
      if (best > 0) ms = std::min(ms, best * ease);
      return std::ceil(ms / 100) * 100;
    };
    switch (m.kind) {
      case Mission::Fly:  // another drone than the usual one, when there is one
        if (drones.size() > 1) m.drone = drones[dice((int)drones.size())];
        if (m.drone == drone && tries < 60) continue;
        return m;
      case Mission::Clean:
        m.drone.clear(), m.need = tier ? 2 : 1;
        return m;
      case Mission::Beat:
        if (!timed) continue;
        m.ms = tier == 0 ? wish(-0.3f, 1.02f) : tier == 1 ? wish(0.35f, 0.985f) : wish(0.9f, 0.96f);
        if (m.ms < t[4] * 0.985f) continue;  // nobody has to beat an ace by far
        return m;
      case Mission::Row:
        if (!timed) continue;
        m.need = tier == 1 ? 2 : 3, m.ms = tier == 1 ? wish(-0.2f, 1.04f) : wish(0.3f, 1.02f);
        return m;
      case Mission::Better:
        if (best <= 0 || (timed && best < t[4])) continue;
        m.ms = best - 10;
        return m;
      case Mission::Tour:
      case Mission::Chain: {
        m.list = c.on(m.map), m.track.clear(), m.drone.clear();
        if (m.kind == Mission::Chain) {
          while (m.list.size() > 3) m.list.erase(m.list.begin() + dice((int)m.list.size()));
          if (m.list.size() < 3) continue;
        } else if (m.list.size() < 2)
          continue;
        m.need = (int)m.list.size();
        return m;
      }
    }
  }
  m = {};  // always something to do
  const std::string key = keys[dice((int)keys.size())];
  m.tier = tier, m.kind = Mission::Clean, m.need = 1 + tier;
  m.map = key.substr(0, key.find('/')), m.track = key.substr(key.find('/') + 1);
  return m;
}
void Progress::fill(const Courses& c, const Records& r, const std::string& drone) {
  if (c.all.empty()) return;
  std::set<std::string> drones;
  for (auto& [k, i] : c.all)
    for (auto& [d, t] : i.times) drones.insert(d);
  for (size_t i = 0; i < board.size();) {  // a course or a drone may be gone after an update
    auto& m = board[i];
    bool ok = m.list.empty() ? c.all.count(m.map + "/" + m.track) > 0 : true;
    for (auto& t : m.list) ok = ok && c.all.count(m.map + "/" + t);
    ok = ok && (m.drone.empty() || drones.empty() || drones.count(m.drone));
    ok ? (void)i++ : (void)board.erase(board.begin() + i);
  }
  for (int t = 0; t < 3; t++)
    if (std::none_of(board.begin(), board.end(), [&](auto& m) { return m.tier == t; })) board.push_back(make(t, c, r, drone));
  std::sort(board.begin(), board.end(), [](auto& a, auto& b) { return a.tier < b.tier; });
}
bool Progress::swap(int i, const Courses& c, const Records& r, const std::string& drone) {
  if (swaps < 1 || i < 0 || i >= (int)board.size() || c.all.empty()) return false;
  swaps--;
  fpv::Mission m = make(board[i].tier, c, r, drone);
  board[i] = m;
  return true;
}
std::vector<News> Progress::stageDone(const std::string& id, const std::string& name, int stages) {
  const int k = ++stage[id];
  const bool all = k >= stages, first = !closed.count(id);
  return gain(first ? all ? 400 : 60 : 0, [&](std::vector<News>& out) {
    if (!all) return;
    closed.insert(id), stage.erase(id);
    out.push_back({News::Contract, "CONTRACT DONE", name + (first ? "   +400 XP" : "")});
  });
}
std::vector<News> Progress::find(const std::string& map, int k) {
  if (found[map].count(k)) return {};
  return gain(50, [&](std::vector<News>& out) {
    found[map].insert(k);
    const int n = (int)found[map].size(), of = hidden.count(map) ? hidden[map] : n;
    out.push_back({News::Find, "GOLDEN PROPELLER", std::to_string(n) + " of " + std::to_string(of) + " on this map"});
  });
}
json Progress::save() const {
  json j = rest_.is_object() ? rest_ : json::object();
  j["xp"] = xp, j["finished"] = finished, j["swaps"] = swaps, j["serial"] = serial, j["title"] = title, j["trail"] = trail;
  j["medals"] = medals, j["contract_stage"] = stage, j["contracts_done"] = closed, j["found"] = found;
  j["board"] = json::array();
  for (auto& m : board)
    j["board"].push_back({{"kind", m.kind},
                          {"tier", m.tier},
                          {"need", m.need},
                          {"have", m.have},
                          {"map", m.map},
                          {"track", m.track},
                          {"drone", m.drone},
                          {"ms", m.ms},
                          {"list", m.list},
                          {"done", m.done}});
  return j;
}
void Progress::load(const json& j) {
  if (!j.is_object()) return;
  rest_ = j;
  auto part = [&](const char* k, const std::function<void(const json&)>& f) {  // one damaged value costs only itself
    if (!j.contains(k)) return;
    try {
      f(j[k]);
    } catch (json::exception&) {}
  };
  auto whole = [](const json& v, int lo, int hi) {
    if (!v.is_number()) throw json::type_error::create(302, "a number is missing", nullptr);
    return (int)clampv(v.get<double>(), (double)lo, (double)hi);
  };
  auto each = [&](const char* k, const std::function<void(const std::string&, const json&)>& f) {
    part(k, [&](const json& v) {
      if (v.is_object())
        for (auto& [n, e] : v.items()) try {
            f(n, e);
          } catch (json::exception&) {}
    });
  };
  part("xp", [&](const json& v) { xp = whole(v, 0, 10000000); });
  part("finished", [&](const json& v) { finished = whole(v, 0, 1000000); });
  part("swaps", [&](const json& v) { swaps = whole(v, 0, 9); });
  part("serial", [&](const json& v) { serial = (uint32_t)whole(v, 0, 2000000000); });
  part("title", [&](const json& v) { title = v.get<std::string>(); });
  part("trail", [&](const json& v) { trail = whole(v, 0, kPaints - 1); });
  each("medals", [&](const std::string& k, const json& v) {
    if (const int m = whole(v, 0, kAce); m && std::count(k.begin(), k.end(), '/') >= 2) medals[k] = m;
  });
  each("contract_stage", [&](const std::string& k, const json& v) { stage[k] = whole(v, 0, 50); });
  part("contracts_done", [&](const json& v) {
    for (auto& e : v)
      if (e.is_string()) closed.insert(e.get<std::string>());
  });
  each("found", [&](const std::string& k, const json& v) {
    if (v.is_array())
      for (auto& e : v)
        if (e.is_number_integer()) found[k].insert(clampv(e.get<int>(), 0, 99));
  });
  part("board", [&](const json& v) {
    if (!v.is_array()) return;
    for (auto& e : v) try {
        fpv::Mission m;
        m.kind = whole(e.at("kind"), -1, Mission::kKinds), m.tier = whole(e.at("tier"), 0, 2);
        m.need = whole(e.at("need"), 1, 50), m.have = whole(e.at("have"), 0, m.need - 1);
        m.map = e.at("map").get<std::string>(), m.track = e.at("track").get<std::string>();
        m.drone = e.at("drone").get<std::string>(), m.ms = e.at("ms").get<float>();
        m.list = e.at("list").get<std::vector<std::string>>(), m.done = e.at("done").get<std::vector<std::string>>();
        const bool timed = m.kind == Mission::Beat || m.kind == Mission::Row || m.kind == Mission::Better;
        const bool many = m.kind == Mission::Tour || m.kind == Mission::Chain;
        bool ok = m.kind >= 0 && m.kind < Mission::kKinds && (!timed || m.ms > 1000) && many == !m.list.empty() &&
                  m.done.size() <= m.list.size();
        for (auto& o : board) ok = ok && o.tier != m.tier;
        if (ok) board.push_back(m);
      } catch (json::exception&) {}
  });
}
}  // namespace fpv
