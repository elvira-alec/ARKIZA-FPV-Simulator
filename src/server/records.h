// The best laps ever flown on this server, for the short lists of today, this week and all time.
#pragma once
#include <ctime>
#include <fstream>
#include "config.h"
#include "world.h"
namespace fpv {
struct Record {
  std::string name;
  uint32_t ms = 0;
  int64_t day = 0;  // counted in the time zone of the server
};
class Records {
 public:
  static constexpr size_t kShown = 3;
  static int64_t dayOf(time_t t) {
    tm l{};
#ifdef _WIN32
    localtime_s(&l, &t);
    return _mkgmtime(&l) / 86400;
#else
    localtime_r(&t, &l);
    return timegm(&l) / 86400;
#endif
  }
  static int64_t weekOf(int64_t day) { return (day + 3) / 7; }  // begins on Monday, day 0 was a Thursday
  // A track that was rebuilt starts with empty lists.
  static std::string key(const std::string& map, const Track& t) {
    uint32_t h = 2166136261u;
    for (auto& g : t.gates)
      for (double v : {g.c.x, g.c.y, g.c.z, g.yaw, g.w, g.h}) h = (h ^ uint32_t(int32_t(std::lround(v * 100)))) * 16777619u;
    return map + "/" + t.id + "/" + std::to_string(h);
  }
  explicit Records(const std::string& path) {
    std::ifstream f(path);
    if (!f) return;
    try {
      const json j = json::parse(f);
      for (auto& [k, v] : j.items())
        for (auto& r : v) all_[k].push_back({r.at(0), r.at(1), r.at(2)});
    } catch (std::exception&) {  // keep the file for a look at it, but fly on
      all_.clear();
      f.close();
      std::rename(path.c_str(), (path + ".damaged").c_str());
    }
  }
  // True when the lap changed one of the lists.
  bool add(const std::string& key, const std::string& name, uint32_t ms, int64_t day) {
    if (!ms) return false;
    const json was = lists(key, day);
    auto& v = all_[key];
    auto it = std::find_if(v.begin(), v.end(), [&](const Record& r) { return r.name == name && r.day == day; });
    if (it == v.end())
      v.push_back({name, ms, day});
    else if (ms < it->ms)
      it->ms = ms;
    else
      return false;
    // Older than this week only the best lap of each pilot counts, and only of the fastest ones.
    std::sort(v.begin(), v.end(), [](const Record& a, const Record& b) { return a.ms != b.ms ? a.ms < b.ms : a.day < b.day; });
    std::vector<Record> keep;
    size_t pilots = 0;
    for (auto& r : v) {
      const bool first = std::none_of(keep.begin(), keep.end(), [&](const Record& k) { return k.name == r.name; });
      if ((first && ++pilots <= 20) || (weekOf(r.day) == weekOf(day) && keep.size() < 500)) keep.push_back(r);
    }
    v.swap(keep);
    return lists(key, day) != was;
  }
  // {"day": [[name, ms], ...], "week": ..., "all": ...}, fastest first, every pilot once in each.
  json lists(const std::string& key, int64_t today) const {
    auto top = [&](auto counts) {
      json a = json::array();
      auto it = all_.find(key);
      if (it == all_.end()) return a;
      std::vector<Record> v = it->second;
      std::stable_sort(v.begin(), v.end(), [](const Record& x, const Record& y) { return x.ms < y.ms; });
      for (auto& r : v) {
        if (a.size() == kShown) break;
        if (!counts(r) || std::any_of(a.begin(), a.end(), [&](const json& k) { return k[0] == r.name; })) continue;
        a.push_back({r.name, r.ms});
      }
      return a;
    };
    return {{"day", top([&](const Record& r) { return r.day == today; })},
            {"week", top([&](const Record& r) { return weekOf(r.day) == weekOf(today); })},
            {"all", top([](const Record&) { return true; })}};
  }
  std::string text() const {
    json j = json::object();
    for (auto& [k, v] : all_)
      for (auto& r : v) j[k].push_back({r.name, r.ms, r.day});
    return j.dump() + "\n";
  }

 private:
  std::map<std::string, std::vector<Record>> all_;
};
}  // namespace fpv
