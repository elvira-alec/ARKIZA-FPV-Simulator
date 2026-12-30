// Everything that can be seen of missions, medals, contracts and colourways: the screens and what is shown in flight. The rules
// are in missions.h and story.h. Part of App, included below it in main.cpp.
#pragma once
static const fpv::Color3 kBright{255, 255, 255}, kPlain{205, 214, 220}, kFaint{120, 130, 138}, kBlue{160, 205, 225},
    kOrange{255, 190, 120}, kGreen{120, 235, 140};
static fpv::Color3 medalColour(int m) {
  static const fpv::Color3 c[5] = {{70, 82, 92}, {205, 130, 64}, {200, 210, 220}, {255, 200, 60}, {110, 235, 255}};
  return c[fpv::clampv(m, 0, 4)];
}
static void medalDot(float x, float y, float s, int m) {  // a round coin out of three boxes, a ring when there is none yet
  const auto c = medalColour(m);
  fpv::drawRect(x + s * .25f, y, s * .5f, s, c), fpv::drawRect(x, y + s * .25f, s, s * .5f, c);
  fpv::drawRect(x + s * .12f, y + s * .12f, s * .76f, s * .76f, c);
  if (!m) fpv::drawRect(x + s * .25f, y + s * .25f, s * .5f, s * .5f, {30, 40, 48});
}
static void starRow(float x, float y, float s, int n) {
  if (n <= 0) return;
  fpv::drawText(x, y, s, std::string(5, '*'), {66, 78, 88}, false);
  fpv::drawText(x, y, s, std::string(n, '*'), {255, 200, 90}, false);
}
static std::string upper(std::string t) {
  for (char& c : t) c = (char)toupper((unsigned char)c);
  return t;
}
static std::vector<std::string> wrapped(std::string t, size_t per) {
  std::vector<std::string> v;
  while (t.size() > per) {
    size_t k = t.rfind(' ', per);
    if (k == std::string::npos || !k) k = per;
    v.push_back(t.substr(0, k)), t = t.substr(std::min(t.size(), k + 1));
  }
  if (!t.empty()) v.push_back(t);
  return v;
}
// ---- numbers ----
void App::loadGoals() {
  auto read = [&](const char* name) {
    std::ifstream f(data + "/" + name);
    const json j = f ? json::parse(f, nullptr, false) : json();
    if (!j.is_object()) fprintf(stderr, "%s is missing or damaged\n", name);
    return j;
  };
  courses.load(read("medals.json"));
  for (auto& [k, c] : courses.all)
    for (auto it = c.times.begin(); it != c.times.end();) it = db.quads.count(it->first) ? std::next(it) : c.times.erase(it);
  tale.load(read("contracts.json"));
  st.prog.contracts = (int)tale.contracts.size();
  for (auto& [m, v] : tale.hidden) st.prog.hidden[m] = (int)v.size();
  tell(st.prog.sync(courses, bests()));
}
void App::learnCourses() {  // names, and courses that are not in the list of medals yet
  if (!courseName.empty()) return;
  for (auto& [m, title] : mapNames()) {
    std::ifstream f(data + "/maps/" + m + ".json");
    const json j = f ? json::parse(f, nullptr, false) : json();
    if (!j.is_object() || !j.contains("tracks")) continue;
    for (auto& t : j["tracks"]) {
      const std::string key = m + "/" + t.value("id", "");
      courseName[key] = t.value("name", key), courses.know(key);
    }
    for (auto& b : fpv::backwards())
      if (m == b.map) courseName[m + "/" + b.track + "-r"] = courseName[m + "/" + b.track] + " reversed";
  }
}
std::string App::stockDrone(const std::string& quad) const {  // medals are won with the drone a quad was built from
  auto b = st.builds.find(quad);
  return b != st.builds.end() && db.quads.count(b->second.preset) ? b->second.preset : quad;
}
fpv::Progress::Records App::bests() const {
  fpv::Progress::Records r;
  for (auto& [k, l] : st.laps) {
    const size_t e = k.rfind('/');
    if (l.ms <= 0 || e == std::string::npos) continue;
    float& b = r[k.substr(0, e + 1) + stockDrone(k.substr(e + 1))];
    b = b > 0 ? std::min(b, l.ms) : l.ms;
  }
  return r;
}
void App::tell(const std::vector<fpv::News>& v) {
  for (auto& n : v)
    if (n.what == fpv::News::Step)
      note(upper(n.sub));
    else
      news.push_back(n);
}
void App::nextNews() {
  if (bannerT > 0 || news.empty()) return;
  const auto n = news.front();
  news.pop_front();
  banner(n.top, n.sub, true);
  if (frameNo > 60) fpv::gSynth.play(n.what == fpv::News::Medal ? fpv::Sfx::Lap : fpv::Sfx::Record);
}
void App::aimMedal() {  // the next medal to win on this course
  goalMs = 0;
  if (st.course || onTrack >= (int)tracks.size()) return;
  const std::string key = mapId() + "/" + tracks[onTrack].id, d = stockDrone(st.quad);
  auto had = st.prog.medals.find(key + "/" + d);
  const int m = had == st.prog.medals.end() ? 0 : had->second;
  if (m < fpv::kAce) goalMedal = m + 1, goalMs = courses.time(key, d, m + 1);
}
void App::lapNews() {  // called for every checkpoint that was passed
  const auto& a = trial.pass;
  if (a.lap && onTrack < (int)tracks.size() && !st.course) {
    fpv::LapEvent e;
    e.map = mapId(), e.track = tracks[onTrack].id, e.drone = stockDrone(st.quad), e.ms = a.ms, e.fair = a.fair,
    e.clean = !touched;
    const auto v = st.prog.lap(courses, bests(), e);
    tell(v);
    const bool medal = std::any_of(v.begin(), v.end(), [](auto& n) { return n.what == fpv::News::Medal; });
    aimMedal();
    if (!medal && e.fair && st.medalLine && goalMs > 0 && toastT <= 0)
      note(TextFormat("%.2f S TO %s", (e.ms - goalMs) / 1000, upper(fpv::medalName(goalMedal)).c_str()));
    if (e.fair) st.save();
  }
  if (a.gate == 0) touched = wrecked = false;
}
// Once per frame: laps that end without a finish, and whether anything was touched.
void App::watchLap(const fpv::QuadState& s, const fpv::QuadParams& p, const fpv::World& w, double dt) {
  fpv::V3 n;
  double d;
  const bool race = trial.racing();
  if (race && !touched)
    touched = s.onGround || !fpv::canFly(s, p) || fpv::len(s.vel - lastVel) > std::max(1.5, 120 * dt) ||
              w.contact(s.pos, p.radius * 0.8, n, d);
  const bool broken = s.crashed || !fpv::canFly(s, p);
  if (broken && !wrecked)
    st.prog.broke(true);
  else if (wasRace && !race)
    st.prog.broke(false);
  wrecked = broken, wasRace = race;
}
void App::flyCourse(const std::string& map, const std::string& track, const std::string& drone) {
  if (!canSteer()) return say(kNoPad);
  if (net && (map != mapId() || (!drone.empty() && stockDrone(st.quad) != drone)))
    return say("This one needs another map or drone. Leave the server first.");
  st.course = 0;
  if (!net) {
    st.map = map;
    if (!drone.empty() && stockDrone(st.quad) != drone) st.quad = drone;
    contractWant.clear();
    if (track.size() > 2 && track.compare(track.size() - 2, 2, "-r") == 0) reverseWant = track.substr(0, track.size() - 2);
    startLocal();
    if (scr != Screen::Fly) return;
  } else
    setCourse(), scr = Screen::Fly;
  for (int k = 0; k < (int)tracks.size(); k++)
    if (tracks[k].id == track) {
      chooseHome(k), homePicked = true, goal_ = home_;
      useTrack(k);
      if (net)
        askReset = true;
      else
        respawn();
    }
}
// ---- contracts ----
void App::startContract(const fpv::Contract& c, int stage) {
  if (net) return say("Contracts are flown alone. Leave the server first.");
  if (!canSteer() && !demo) return say(kNoPad);
  if (!std::count(c.maps.begin(), c.maps.end(), st.map)) st.map = c.maps[0];
  contractWant = c.id, contractStage = stage;
  startLocal();
}
void App::beginStory() {  // the map is loaded
  story.stop();
  panelT = 0;
  if (const auto* c = tale.find(contractWant); c && !net) {
    story.start(*c, world, contractStage);
    showStage();
    if (!contractStage) panelTop = upper(c->name), panelText = c->why + " " + panelText, panelT = 14;
  }
  contractWant.clear();
}
void App::showStage() {
  panelTop = "STAGE " + std::to_string(story.at() + 1) + " OF " + std::to_string(story.contract().stages.size());
  panelText = story.stage().text, panelT = 10, hintAt = 60;
}
void App::storyHome() {  // a reset leads to where the stage began
  story.restart();
  loaded = -1;
  fpv::V3 p;
  double yaw;
  if (!story.spot(world, p, yaw)) return;
  craft.s.pos = p + fpv::V3{0, 0, 0.03 + prm.com.z};
  craft.s.q = fpv::Quat::axis({0, 0, 1}, yaw);
}
const fpv::QuadParams& App::flownQuad() {  // with what hangs below it
  const int now = story.carrying() && story.stage().load > 0 ? story.at() : -1;
  if (now < 0) return prm;
  if (now != loaded) heavy = prm, heavy.mass *= 1 + story.stage().load, loaded = now;
  return heavy;
}
void App::stepStory(const fpv::QuadState& s, const fpv::V3& pos, const fpv::Camera& cam, double dt) {
  if (!story.on() || net || dt <= 0) return;
  if (st.rules.god || st.simSpeed != 100) return;  // the line at the top says so
  if (story.needsLine() && !tracksOfStory.empty()) {
    std::vector<fpv::V3> line;
    bool all = true;
    for (int i = 0; i < tracksOfStory[0] && all; i++) {
      auto l = route.planned(i);
      all = l && !l->empty();
      if (all) line.insert(line.end(), l->begin(), l->end());
    }
    if (all) story.setLine(line);
  }
  fpv::StoryIn in;
  in.pos = pos, in.vel = s.vel, in.eye = cam.pos, in.look = cam.q.rot({1, 0, 0}), in.dt = std::min(dt, 0.1);
  in.jolt = std::max(0.0, fpv::len(s.vel - lastVel) - 40 * dt), in.down = s.onGround;
  const int was = story.at();
  const std::string id = story.contract().id;
  story.step(in, world);
  if (story.on() && story.age() > hintAt && !story.stage().hint.empty())
    hintAt += 60, panelTop = "HINT", panelText = story.stage().hint, panelT = 9;
  if (story.cues.empty()) return;
  auto cues = std::move(story.cues);
  story.cues.clear();
  for (auto& c : cues) {
    using C = fpv::Cue;
    switch (c.what) {
      case C::Beep:
        fpv::gSynth.play(fpv::Sfx::Gate, 0.25f + 0.75f * c.strength);
        break;
      case C::Good:
        fpv::gSynth.play(fpv::Sfx::GateFast);
        break;
      case C::Bad:
        fpv::gSynth.play(fpv::Sfx::GateSlow);
        note(c.text);
        break;
      case C::Load:
      case C::Unload:
        fpv::gSynth.play(c.what == C::Load ? fpv::Sfx::Arm : fpv::Sfx::Disarm);
        break;
      default: {
        const int stages = (int)story.contract().stages.size();
        const bool fresh = !st.prog.closed.count(id) && was == (st.prog.stage.count(id) ? st.prog.stage[id] : 0);
        if (fresh) tell(st.prog.stageDone(id, story.contract().name, stages)), st.save();
        if (c.what == C::Done) {
          fpv::gSynth.play(fpv::Sfx::Record);
          panelTop = "THE END", panelText = c.text, panelT = 12;
          setCourse();
        } else
          fpv::gSynth.play(fpv::Sfx::Lap), showStage();
      }
    }
  }
}
void App::seekGold(const fpv::V3& pos) {  // the golden propellers
  auto h = tale.hidden.find(st.map);
  if (net || st.rules.god || st.simSpeed != 100 || h == tale.hidden.end()) return;
  const auto& got = st.prog.found[st.map];
  for (int i = 0; i < (int)h->second.size(); i++)
    if (!got.count(i) && fpv::len(fpv::onGround(world, h->second[i]) - pos) < 0.9) {
      tell(st.prog.find(st.map, i)), st.save();
      return;
    }
}
// ---- things in the world ----
void App::drawGoals(const fpv::V3& pos, const fpv::Quat& q, const fpv::QuadParams& p, const fpv::Camera& cam, int h) {
  if (net) return;
  using fpv::V3;
  using Q = fpv::Quat;
  if (st.prog.trail) {
    if (!mine.empty() && fpv::len(mine.back().p - pos) > 12) mine.clear();
    if (mine.size() < 2 || wallT - mine[mine.size() - 2].t > 0.05)
      mine.push_back({pos, (float)wallT});
    else
      mine.back() = {pos, (float)wallT};
    while (!mine.empty() && wallT - mine.front().t > 4) mine.pop_front();
    fpv::drawTrail(mine, (float)wallT, 4, 0.035, fpv::kPaint[st.prog.trail].c);
  }
  std::vector<fpv::Bit> b;
  std::vector<fpv::Glow> g;
  std::vector<V3> dots;
  const double turn = wallT * 1.2;
  if (auto t = tale.hidden.find(st.map); t != tale.hidden.end()) {
    const auto& got = st.prog.found[st.map];
    for (int i = 0; i < (int)t->second.size(); i++) {
      const V3 c = fpv::onGround(world, t->second[i]);
      if (got.count(i) || fpv::len(c - cam.pos) > 60) continue;
      const Q spin = Q::axis({0, 0, 1}, turn) * Q::axis({1, 0, 0}, 0.9);
      for (int k = 0; k < 3; k++) {
        const Q a = spin * Q::axis({0, 0, 1}, k * 2 * fpv::kPi / 3);
        b.push_back({c + a.rot({0.11, 0, 0}), a * Q::axis({1, 0, 0}, 0.45), {0.17, 0.05, 0.01}, {255, 190, 50}});
      }
      b.push_back({c, spin, {0.05, 0.05, 0.05}, {190, 130, 30}});
      g.push_back({c, 0.5, {255, 200, 80}, 0.35f});
    }
  }
  auto crate = [&](const V3& c, const Q& a, double s) {
    b.push_back({c, a, {s, s, s * .8}, {196, 142, 84}});
    b.push_back({c, a, {s * 1.03, s * .22, s * .83}, {90, 200, 235}});
    b.push_back({c, a, {s * .22, s * 1.03, s * .83}, {90, 200, 235}});
  };
  for (auto& m : story.marks()) {
    const double away = fpv::len(m.p - cam.pos), breath = 1 + 0.08 * std::sin(wallT * 3);
    using M = fpv::Mark;
    const Q spin = Q::axis({0, 0, 1}, turn);
    switch (m.look) {
      case M::Orb:
        g.push_back({m.p, 1.1 * breath, m.c, 0.8f}), g.push_back({m.p, 0.35, {255, 255, 255}, 0.9f});
        b.push_back({m.p, spin, {.2, .3, .12}, {60, 64, 70}}),
            b.push_back({m.p + V3{0, 0, .16}, spin, {.01, .01, .2}, {200, 205, 210}});
        break;
      case M::Crate:
        crate(m.p, spin, 0.34);
        g.push_back({m.p, 0.9 * breath, m.c, 0.55f});
        break;
      case M::Stone:
        b.push_back({m.p, spin * Q::axis({1, 0, 0}, fpv::kPi / 4) * Q::axis({0, 1, 0}, 0.615), {.36, .36, .36}, m.c});
        g.push_back({m.p, 1.3 * breath, m.c, 0.12f + 0.75f * m.strength});
        if (m.strength > 0.5f) g.push_back({m.p, 0.4, {255, 255, 255}, 0.8f});
        break;
      case M::Lens:
        g.push_back({m.p, 0.8 * breath, m.c, m.strength}), g.push_back({m.p, 0.2, {255, 255, 255}, m.strength});
        break;
      case M::Light:
        g.push_back({m.p, 2.4 * breath, m.c, 0.8f}), g.push_back({m.p, 0.9, {255, 255, 255}, 1});
        break;
      case M::Pad: {
        const double r = 0.8;
        V3 n;
        fpv::Color3 col;
        double d = 0;
        const bool hit = world.raycast(m.p, {0, 0, -1}, 6, d, n, col);
        const double z = std::max(hit ? m.p.z - d : -1e9, world.ground(m.p.x, m.p.y) + 0.12) + 0.03;
        for (int k = 0; k < 4; k++) {
          const Q a = Q::axis({0, 0, 1}, k * fpv::kPi / 2);
          b.push_back({V3{m.p.x, m.p.y, z} + a.rot({r, 0, 0}), a, {.08, 2 * r + .08, .03}, m.c});
        }
        g.push_back({{m.p.x, m.p.y, z + 0.2}, 1.5 * breath, m.c, 0.45f * m.strength});
        break;
      }
      default: {
        fpv::Gate gate;
        gate.c = m.p, gate.w = gate.h = 2 * story.stage().r;
        const double key = m.p.x + 977 * m.p.z;  // turned towards the pilot until he is close
        const V3 to = m.p - cam.pos;
        auto& t = ringTurn[key];
        if (away > 5 || t == std::pair<double, double>()) {
          const double up = std::atan2(to.z, std::hypot(to.x, to.y));
          t = {std::atan2(to.y, to.x), std::fabs(up) > 0.9 ? std::copysign(fpv::kPi / 2, up) : 0.0};
        }
        gate.yaw = t.first, gate.pitch = t.second;
        fpv::drawCheckpoint(gate, m.strength);
      }
    }
    if (m.seen && away > 8) dots.push_back(m.p);
  }
  if (story.carrying()) crate(pos - V3{0, 0, p.radius * 0.5 + 0.2} - lastVel * 0.006, q, 0.2);
  fpv::drawBits(b);
  fpv::drawGlows(g);
  fpv::drawBeacons(dots, 2 * std::tan(cam.fovY * fpv::kPi / 360) / h);
}
// ---- text in flight ----
void App::drawGoalText(const fpv::Camera& cam, double lapMs, double dt) {
  const float s = u();
  if (goalMs > 0 && st.medalLine && trial.racing() && trial.fair && !(st.osdHide & fpv::kHideLaps) && lapMs >= 0) {
    const bool live = trial.hasLive && trial.ref().ms > 0;
    const double ms = (live ? trial.ref().ms + trial.live : lapMs) - goalMs;
    const std::string name = upper(fpv::medalName(goalMedal));
    const std::string t = live     ? name + TextFormat(" %+.1f", ms / 1000)
                          : ms < 0 ? name + TextFormat(" %.0f S LEFT", -ms / 1000)
                                   : "";
    const float z = s * 0.85f, x = (W - fpv::textWidth(t, z)) / 2, y = H * 0.115f;
    if (!t.empty())
      medalDot(x - z * 1.5f, y, z, goalMedal), fpv::drawText(x, y, z, t, ms <= 0 ? kGreen : fpv::Color3{255, 200, 120});
  }
  panelT -= dt;
  float y = H * 0.10f;
  if (story.on()) drawTask(cam, y);
  if (panelT > 0) {
    const float z = s, line = z * 1.5f;
    const auto v = wrapped(panelText, (size_t)std::min(62.f, (W - s * 12) / (z * 1.09f)));
    float wide = fpv::textWidth(panelTop, z * .8f);
    for (auto& l : v) wide = std::max(wide, fpv::textWidth(l, z));
    const float h = line * v.size() + z * 2.4f, x = (W - wide) / 2, top = y + z * 1.2f, a = (float)std::min(1.0, panelT * 2);
    fpv::drawRect(x - z, top, wide + 2 * z, h, {10, 16, 22}, 0.72f * a), fpv::drawRect(x - z, top, z * .3f, h, {255, 122, 26}, a);
    if (a >= 1) {
      fpv::drawText(x, top + z * .5f, z * .8f, panelTop, kOrange, false);
      for (size_t i = 0; i < v.size(); i++) fpv::drawText(x, top + z * 1.9f + line * i, z, v[i], kBright, false);
    }
  }
}
void App::drawTask(const fpv::Camera& cam, float& y) {  // what to do, at the top, and where
  const float s = u();
  auto middle = [&](const std::string& t, float z, fpv::Color3 c) {
    fpv::drawText((W - fpv::textWidth(t, z)) / 2, y, z, t, c), y += z * 1.6f;
  };
  if (st.rules.god || st.simSpeed != 100) {
    middle("CONTRACT PAUSED: IT NEEDS NORMAL SPEED AND NO GOD MODE", s, {255, 224, 120});
    return;
  }
  const auto& now = story.stage();
  static const char* const kDo[] = {
      "FIND THE SIGNAL", "TOUCH THE LIGHTS", "PHOTO", "DELIVERY", "GO", "STAY WITH THE LIGHT", "LAND"};
  std::string head = now.type == fpv::Stage::Order && now.any ? "COLLECT" : kDo[now.type];
  if (const std::string t = story.state(); !t.empty()) head += "   " + t;
  middle(head, s, {240, 244, 246});
  if (now.type == fpv::Stage::Find) {
    const float z = s * 0.9f, x0 = W / 2 - z * 3.1f;
    for (int i = 0; i < 5; i++) {
      const float h = z * (0.7f + 0.45f * i);
      fpv::drawRect(x0 + i * z * 1.3f, y + z * 2.6f - h, z, h, i < story.bars() ? kGreen : fpv::Color3{60, 72, 80},
                    i < story.bars() ? 1 : .6f);
    }
    y += z * 3.4f;
  }
  if (now.below > 0) {
    const double up = cam.pos.z - world.ground(cam.pos.x, cam.pos.y);
    middle(st.imperial ? TextFormat("STAY BELOW %.0f FT", now.below * 3.28) : TextFormat("STAY BELOW %.0f M", now.below), s * .8f,
           up > now.below * 0.8 ? fpv::Color3{255, 130, 110} : fpv::Color3{200, 210, 216});
  }
  // Names and distances of what is looked for. When nothing of it is in the picture an arrow says which way to turn.
  const auto marks = story.marks();
  double turn = 1e9;
  bool any = false;
  for (auto& m : marks) {
    if (!m.seen) continue;
    float x, my;
    const double away = fpv::len(m.p - cam.pos);
    if (fpv::toScreen(cam, m.p, W, H, x, my) && x > 0 && x < W && my > 0 && my < H) {
      any = true;
      if (away < 3) continue;
      const float z = s * 0.8f;
      const std::string far_ = st.imperial ? TextFormat("%.0f ft", away * 3.28084) : TextFormat("%.0f m", away);
      if (!m.name.empty()) fpv::drawText(x - fpv::textWidth(m.name, z) / 2, my + z * 1.2f, z, m.name, m.c);
      fpv::drawText(x - fpv::textWidth(far_, z) / 2, my + z * (m.name.empty() ? 1.2f : 2.5f), z, far_, m.c);
      if (m.look == fpv::Mark::Stone) fpv::drawRect(x - z * .4f, my - z * 1.6f, z * .8f, z * .8f, m.c);
    } else {
      const fpv::V3 d = m.p - cam.pos, f = cam.q.rot({1, 0, 0});
      const double a = std::remainder(std::atan2(d.y, d.x) - std::atan2(f.y, f.x), 2 * fpv::kPi);
      if (std::fabs(a) < std::fabs(turn)) turn = a;
    }
  }
  if (!any && turn < 1e8) {
    const std::string t = std::fabs(turn) < 0.35 ? "" : turn > 0 ? "<<" : ">>";
    fpv::drawText(turn > 0 ? s * 2 : W - s * 2 - fpv::textWidth(t, s * 1.6f), H * 0.5f, s * 1.6f, t, {255, 224, 120});
  }
}
// ---- screens ----
std::string App::missionText(const fpv::Mission& m) {
  auto name = [&](const std::string& t) {
    auto n = courseName.find(m.map + "/" + t);
    return n == courseName.end() ? t : n->second;
  };
  const std::string t = name(m.track), ms = lapText(m.ms), n = std::to_string(m.need);
  using K = fpv::Mission;
  switch (m.kind) {
    case K::Beat:
      return t + " in " + ms;
    case K::Clean:
      return m.need > 1 ? t + ", " + n + " clean laps in a row" : t + ", one clean lap";
    case K::Row:
      return t + ", " + n + " laps in a row under " + ms;
    case K::Better:
      return t + ", beat your " + lapText(m.ms + 10);
    case K::Tour:
      return "One lap on every course of " + mapName(m.map);
    case K::Chain: {
      std::string l;
      for (size_t i = 0; i < m.list.size(); i++) l += (i ? i + 1 == m.list.size() ? " and " : ", " : "") + name(m.list[i]);
      return l;
    }
    default:
      return t + ", one lap";
  }
}
int App::card(int i, float y, float h) {  // a large line: 2 chosen, 1 its right end chosen
  const float s = u(), x = s * 4, w = std::min(W - 8 * s, s * 72);
  const Vector2 m = GetMousePosition(), d = GetMouseDelta();
  const bool hov = m.x >= x && m.x < x + w && m.y >= y && m.y < y + h;
  if (hov && frameNo > 5 && (d.x || d.y)) sel = i;
  const bool cur = sel == i;
  fpv::drawRect(x - s * .6f, y, w, h, cur ? fpv::Color3{44, 58, 68} : fpv::Color3{30, 40, 48});
  if (!cur) return 0;
  if (menuKey(KEY_ENTER)) return 2;
  if (menuKey(KEY_RIGHT)) return 1;
  if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return m.x > x + w - s * 11 ? 1 : 2;
  return 0;
}
void App::missionsScreen() {
  const float s = u(), d = s * 2.1f;
  auto& p = st.prog;
  learnCourses();
  if (p.board.size() < 3) p.fill(courses, bests(), stockDrone(st.quad));
  title("MISSIONS");
  const std::string lv = "LEVEL " + std::to_string(p.level());
  fpv::drawText(s * 30, s * 2.6f, s * 1.3f, lv, kBright, false);
  fpv::drawText(s * 31 + fpv::textWidth(lv, s * 1.3f), s * 2.9f, s, p.rank(), kOrange, false);
  const int lo = fpv::Progress::xpFor(p.level()), hi = fpv::Progress::xpFor(p.level() + 1);
  fpv::drawRect(s * 30, s * 4.8f, s * 34, s * .5f, {50, 62, 72});
  fpv::drawRect(s * 30, s * 4.8f, s * 34 * fpv::clampv(float(p.xp - lo) / (hi - lo), 0.f, 1.f), s * .5f, {255, 122, 26});
  fpv::drawText(s * 65, s * 4.6f, s * .8f, std::to_string(hi - p.xp) + " XP to go", kFaint, false);
  float y = s * 8;
  static const char* const kTier[3] = {"EASY", "MEDIUM", "HARD"};
  static const fpv::Color3 kTierC[3] = {{120, 210, 130}, {255, 200, 90}, {255, 120, 90}};
  int i = 0;
  for (; i < (int)p.board.size(); i++, y += s * 5.4f) {
    const fpv::Mission m = p.board[i];
    const int r = card(i, y, s * 4.7f), tier = fpv::clampv(m.tier, 0, 2);
    fpv::drawRect(s * 3.4f, y, s * .4f, s * 4.7f, kTierC[tier]);
    fpv::drawText(s * 5, y + s * .8f, s * .8f, kTier[tier], kTierC[tier], false);
    std::string t = missionText(m);
    if (t.size() > 54) t = t.substr(0, 52) + "..";
    fpv::drawText(s * 13, y + s * .7f, s, t, sel == i ? kBright : kPlain, false);
    std::string sub = m.kind == fpv::Mission::Tour ? "" : mapName(m.map) + "   ";
    if (m.kind == fpv::Mission::Chain) sub += "without a crash in between   ";
    if (!m.drone.empty()) sub += (db.quads.count(m.drone) ? db.quads.at(m.drone).name : m.drone) + "   ";
    if (m.need > 1) sub += std::to_string(m.have) + " of " + std::to_string(m.need);
    fpv::drawText(s * 13, y + s * 2.6f, s * .85f, sub, kBlue, false);
    fpv::drawText(s * 5, y + s * 2.6f, s * .85f, "+" + std::to_string(m.xp()), kOrange, false);
    if (sel == i && p.swaps) fpv::drawText(s * 65, y + s * 2.6f, s * .85f, "another >", kOrange, false);
    if (r == 1 && p.swap(i, courses, bests(), stockDrone(st.quad))) return st.save();
    if (r == 2) {
      std::string to = m.track;  // of several courses the first one that is still open
      for (auto& l : m.list)
        if (to.empty() && !std::count(m.done.begin(), m.done.end(), l)) to = l;
      return flyCourse(m.map, to, m.drone);
    }
  }
  y += s * .8f;
  const int first = i;
  const int done = (int)p.closed.size();
  if (row(i++, y, "Contracts", std::to_string(done) + " of " + std::to_string(p.contracts) + " done. Small stories in stages.",
          false) == 2)
    return go(Screen::Contracts);
  if (row(i++, y += d, "Courses and medals", std::to_string(p.count(1)) + (p.count(1) == 1 ? " medal" : " medals"), false) == 2)
    return go(Screen::Medals);
  int own = 0;
  for (auto& w : fpv::ways()) own += p.owns(w);
  if (row(i++, y += d, "Colourways and titles", std::to_string(own) + " of " + std::to_string(fpv::ways().size()) + " open",
          false) == 2)
    return go(Screen::Rewards);
  if (row(i++, y += d, "Back", "", false) == 2) return back();
  nav(i);
  footer(sel >= first ? "Nothing here runs out. God mode and slow motion do not count."
         : p.swaps    ? "Enter: fly it.   Right: swap it for another one (" + std::to_string(p.swaps) + " left)."
                      : "Enter: fly it.   Every finished mission lets you swap one.");
}
void App::medalsScreen() {
  const float s = u(), d = s * 2.1f;
  float y = s * 7.4f;
  int i = 0, r;
  learnCourses();
  title("COURSES AND MEDALS");
  if (net)
    fpv::drawText(s * 28, y, s, mapName(mapId()), kBlue, false), y += d;
  else if ((r = row(i++, y, "Map", mapName(st.map), true)))
    st.map = cycle(mapNames(), st.map, r), st.save();
  if (!net) {
    y += d;
    if ((r = row(i++, y, "Quad", cfg().name, true))) nextQuad(r), st.save();
    y += d;
  }
  const std::string drone = stockDrone(st.quad), map = mapId();
  const auto rec = bests();
  y += s * .6f;
  const int first = i;
  std::string fly;
  bool turns = false;
  std::string about;
  for (std::string t : courses.on(map)) {
    std::string key = map + "/" + t;
    const std::string base = t, name = courseName.count(key) ? courseName[key] : t;
    // With a silver medal, whatever the drone, some courses can be flown the other way round.
    const bool can = !net && std::any_of(fpv::backwards().begin(), fpv::backwards().end(),
                                         [&](auto& b) { return key == b.map + std::string("/") + b.track; }),
               open = can && std::any_of(st.prog.medals.begin(), st.prog.medals.end(), [&](auto& m) {
                        return m.second >= fpv::kSilver && m.first.compare(0, key.size() + 1, key + "/") == 0;
                      });
    if (sel == i) turns = can, about = courses.find(key) ? courses.find(key)->why : "";
    if (sel == i && open && (menuKey(KEY_LEFT) || menuKey(KEY_RIGHT)))
      back_.count(key) ? (void)back_.erase(key) : (void)back_.insert(key);
    if (open && back_.count(key)) t += "-r", key += "-r";
    const std::string own = key + "/" + drone;
    if (row(i++, y, name, "", false) == 2) fly = t;
    if (open) {
      const std::string way = back_.count(map + "/" + base) ? "reversed" : "forward";
      fpv::drawText(s * 61, y, s, sel == i - 1 ? "< " + way + " >" : way, sel == i - 1 ? kOrange : kFaint, false);
    }
    const auto* c = courses.find(key);
    starRow(s * 26, y, s, c ? c->stars : 0);
    const auto b = rec.find(own);
    fpv::drawText(s * 34, y, s, b == rec.end() ? "-" : lapText(b->second), b == rec.end() ? kFaint : kPlain, false);
    const int m = st.prog.medals.count(own) ? st.prog.medals.at(own) : 0;
    medalDot(s * 43, y, s, m);
    const float next = courses.time(key, drone, m + 1);
    if (m < fpv::kAce && next > 0)
      fpv::drawText(s * 46, y, s, std::string(fpv::medalName(m + 1)) + " " + lapText(next), medalColour(m + 1), false);
    else if (m == fpv::kAce)
      fpv::drawText(s * 46, y, s, "all done", medalColour(m), false);
    y += d;
  }
  const int last = i;
  const bool out = row(i++, y + s * .4f, "Back", "", false) == 2;
  y += d * 1.6f;
  if (auto h = st.prog.hidden.find(map); h != st.prog.hidden.end() && !net) {
    auto f = st.prog.found.find(map);
    fpv::drawText(s * 4, y, s, "Golden propellers", kFaint, false);
    fpv::drawText(s * 26, y, s,
                  std::to_string(f == st.prog.found.end() ? 0 : f->second.size()) + " of " + std::to_string(h->second) + " found",
                  {255, 200, 90}, false);
  }
  nav(i);
  if (!about.empty()) {
    about[0] = (char)toupper((unsigned char)about[0]);
    fpv::drawText(s * 4, y + d, s, about + ".", kBlue, false);
  }
  footer(sel >= first && sel < last
             ? turns ? "Enter: fly this course.   A silver medal opens the other direction." : "Enter: fly this course."
             : "Stars: how hard it is. Medals count for each drone.");
  if (out) return back();
  if (!fly.empty()) flyCourse(map, fly, "");
}
void App::contractsScreen() {
  const float s = u(), d = s * 2.2f;
  float y = s * 7.4f;
  auto& p = st.prog;
  title("CONTRACTS");
  rowW = 45, rowValue = 20;
  int i = 0;
  const fpv::Contract* cur = nullptr;
  const fpv::Contract* fly = nullptr;
  for (auto& c : tale.contracts) {
    const int n = (int)c.stages.size(), have = p.closed.count(c.id)  ? n - 1
                                               : p.stage.count(c.id) ? std::min(p.stage[c.id], n - 1)
                                                                     : 0;
    if (!pick.count(c.id)) pick[c.id] = p.closed.count(c.id) ? 0 : have;
    int& k = pick[c.id];
    if (sel == i && have) k = (k + menuKey(KEY_RIGHT) - menuKey(KEY_LEFT) + have + 1) % (have + 1);
    k = std::min(k, have);
    const std::string v = p.closed.count(c.id) && !k ? "done"
                          : k                        ? "stage " + std::to_string(k + 1) + " of " + std::to_string(n)
                                                     : "new";
    if (row(i, y, c.name, sel == i && have ? "< " + v + " >" : v, false) == 2) fly = &c;
    if (p.closed.count(c.id)) medalDot(s * 42, y, s, fpv::kGold);
    if (sel == i) cur = &c;
    i++, y += d;
  }
  const bool out = row(i++, y + s * .4f, "Back", "", false) == 2;
  rowW = 72, rowValue = 24;
  nav(i);
  if (cur) {
    const std::string map = std::count(cur->maps.begin(), cur->maps.end(), st.map) ? st.map : cur->maps[0];
    preview(map, s * 51, s * 7, s * 25, s * 14);
    fpv::drawText(s * 51, s * 22, s, mapName(map), kBlue, false);
    y = s * 26.5f;
    fpv::drawRect(s * 4, y - s, s * 72, s * .12f, {60, 74, 84});
    fpv::drawText(s * 4, y, s * 1.2f, cur->name, kOrange, false);
    y += s * 2.4f;
    const size_t per = (size_t)((W - 8 * s) / (s * 1.09f));
    auto say_ = [&](const std::string& t, fpv::Color3 c) {
      for (auto& l : wrapped(t, per)) fpv::drawText(s * 4, y, s, l, c, false), y += s * 1.5f;
      y += s * .5f;
    };
    const int k = pick[cur->id];
    say_(cur->why, kPlain);
    say_((k ? "Next: " : "It begins: ") + cur->stages[k].text, kBright);
    if (p.closed.count(cur->id)) say_(cur->end, kGreen);
    for (auto& w : fpv::ways())
      if (w.need == fpv::Way::Contract && cur->id == w.what && !p.owns(w))
        say_(std::string("Opens the colours ") + w.name + " and a title.", kOrange);
  }
  footer(net ? "Contracts are flown alone. They wait until you have left the server."
             : "Enter: fly it.   Left and right: which stage to begin with.");
  if (out) return back();
  if (fly) startContract(*fly, pick[fly->id]);
}
static std::string howTo(fpv::Way::Need need, int n, int medal, const char* what, const fpv::Tale& tale) {
  using W = fpv::Way;
  const std::string k = std::to_string(n);
  switch (need) {
    case W::Missions:
      return n == 1 ? "finish a mission" : "finish " + k + " missions";
    case W::Medals:
      return k + " " + (medal > 1 ? fpv::medalName(medal) : "") + (medal > 1 ? " " : "") + (n > 1 ? "medals" : "medal");
    case W::Level:
      return "level " + k;
    case W::Contract: {
      const auto* c = tale.find(what);
      return "contract " + (c ? c->name.substr(0, 16) : std::string(what));
    }
    case W::AllContracts:
      return "all contracts";
    default:
      return n == 1 ? "propellers of a map" : "every propeller";
  }
}
void App::wear(const fpv::Way& w) { st.paintFor[st.quad] = {w.paint.begin(), w.paint.end()}, st.save(); }
const fpv::Way* App::worn() {  // the colourway of the chosen quad
  const auto c = cfg().paint;
  for (auto& w : fpv::ways())
    if (std::equal(w.paint.begin(), w.paint.end(), c.begin()) && st.prog.owns(w)) return &w;
  return nullptr;
}
void App::rewardsScreen() {
  const float s = u(), d = s * 1.68f;
  float y = s * 7;
  auto& p = st.prog;
  title("COLOURWAYS AND TITLES");
  rowW = 49, rowValue = 21;
  int i = 0, r;
  const fpv::Way* cur = nullptr;
  const fpv::Way* now = worn();
  for (auto& w : fpv::ways()) {
    const bool own = p.owns(w);
    if (sel == i) cur = &w;
    if (row(i++, y, w.name,
            own                            ? now == &w ? "on this quad" : "open"
            : w.need == fpv::Way::Contract ? "its contract"
                                           : howTo(w.need, w.n, w.medal, w.what, tale),
            false, own) == 2)
      now == &w ? (void)(st.paintFor.erase(st.quad), st.save()) : wear(w);
    for (int k = 0; k < 3; k++)
      fpv::drawRect(s * (45.3f + 1.6f * k), y - s * .1f, s * 1.5f, s * 1.1f,
                    fpv::kPaint[w.paint[k == 0   ? 0
                                        : k == 1 ? 1
                                                 : 3]]
                        .c,
                    own ? 1 : .35f);
    y += d;
  }
  y += s * .4f;
  std::vector<const fpv::Title*> have;
  for (auto& t : fpv::titles())
    if (p.owns(t)) have.push_back(&t);
  int at = 0;
  for (int k = 0; k < (int)have.size(); k++)
    if (p.rank() == have[k]->name) at = k;
  if ((r = row(i++, y, "Title", p.rank(), have.size() > 1)) && !have.empty())
    p.title = have[(at + r + have.size()) % have.size()]->name, st.save();
  y += d;
  std::vector<std::pair<int, std::string>> trail{{0, "none"}};
  for (auto& w : fpv::ways())
    if (p.owns(w) && std::none_of(trail.begin(), trail.end(), [&](auto& e) { return e.first == w.trail; }))
      trail.push_back({w.trail, w.name});
  at = 0;
  for (int k = 0; k < (int)trail.size(); k++)
    if (trail[k].first == p.trail) at = k;
  if ((r = row(i++, y, "Trail", trail[at].second, trail.size() > 1)))
    p.trail = trail[(at + r + trail.size()) % trail.size()].first, st.save();
  y += d;
  const bool out = row(i++, y, "Back", "", false) == 2;
  static fpv::QuadParams q;
  static std::string key;
  auto c = cfg();
  if (cur) std::copy(cur->paint.begin(), cur->paint.end(), c.paint.begin());
  if (const std::string k = fpv::buildToJson(c).dump(); k != key && fpv::validate(db, c).empty())
    key = k, q = fpv::buildQuad(db, c);
  if (q.radius > 0) showQuad(q, true);
  nav(i);
  rowW = 72, rowValue = 24;
  footer(cur && p.owns(*cur) ? "Enter: put it on this quad, or take it off again."
         : cur               ? "To open it: " + howTo(cur->need, cur->n, cur->medal, cur->what, tale) + "."
                             : "Titles come with levels, medals and contracts, trails with colours.");
  if (out) back();
}
