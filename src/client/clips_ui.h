// Clips on the screen: the list, and a clip that is drawn again. Part of main.cpp.
#pragma once
static const char* const kEye[] = {"FPV", "from behind", "beside the way"};
static constexpr float kClipSpeed[] = {0.1f, 0.25f, 0.5f, 1, 2, 4};
static fs::path clipFolder() { return fs::path(configPath()).parent_path() / "clips"; }
void App::film(const fpv::QuadState& s, const fpv::V3& pos, const fpv::Quat& q, bool armed, double lapMs,
               const std::vector<fpv::RemoteQuad>& rem) {
  static fpv::ClipView v;  // keeps its memory
  v.s = s, v.s.pos = pos, v.s.q = q;
  v.armed = armed, v.mode = rc.mode, v.lapMs = lapMs;
  v.stick[0] = rc.roll, v.stick[1] = rc.pitch, v.stick[2] = rc.throttle, v.stick[3] = rc.yaw;
  const auto& l = net ? net->lap() : trial.lap;
  v.gates = trial.racing() ? (int)trial.gates.size() : 0, v.gate = l.next, v.laps = l.laps;
  v.others.clear();
  for (auto& r : rem)
    if (r.build) {
      double w = 0;
      for (double k : r.rotorW) w += std::fabs(k) / 4;
      v.others.push_back({tape.pilot(r.id, r.name, *r.build, r.colour), r.pos, r.q, w, r.flags, r.blades});
    }
  tape.add(v, filmCut);
  filmCut = false;
}
void App::clipDone(bool wait) {
  if (!clipJob.valid() || (!wait && clipJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) return;
  const std::string e = clipJob.get();
  if (!e.empty()) scr == Screen::Fly ? note(upper(e)) : say(e);
  if (scr == Screen::Clips) listClips();
}
// The file is written on the side: a slow disk must not hold up the flight.
bool App::saveClip() {
  clipDone(true);
  if (tape.seconds() < 1) return scr == Screen::Fly ? note("NOTHING TO CLIP YET") : say("Fly first. A clip keeps the end of a flight."), false;
  const std::time_t now = std::time(nullptr);
  char t[40];
  std::strftime(t, sizeof t, "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
  auto c = std::make_shared<fpv::Clip>(tape.last(st.clipSec, (int64_t)now));
  const fs::path dir = clipFolder();
  std::string name = t;
  std::error_code ec;
  for (int k = 2; fs::exists(dir / (name + ".clip"), ec); k++) name = std::string(t) + "_" + std::to_string(k);
  const std::string file = (dir / (name + ".clip")).u8string();
  clipJob = std::async(std::launch::async, [c, dir, file]() -> std::string {
    try {
      std::error_code no;
      fs::create_directories(dir, no);
      c->save(file);
    } catch (std::exception& e) { return e.what(); }
    return "";
  });
  const std::string what = std::to_string((int)std::lround(c->seconds())) + " s";
  scr == Screen::Fly ? note("CLIP SAVED, " + upper(what)) : say("Saved: the last " + what + ".", true);
  return true;
}
void App::listClips() {
  clipList.clear();
  std::error_code ec;
  std::vector<std::string> files;
  for (auto& f : fs::directory_iterator(clipFolder(), ec))
    if (f.path().extension() == ".clip") files.push_back(f.path().u8string());
  std::sort(files.rbegin(), files.rend());  // the names begin with the time: newest first
  for (auto& f : files) try {
      const fpv::Clip c = fpv::Clip::load(f, true);
      std::string q = "a drone";
      if (const json j = json::parse(c.quad, nullptr, false); j.is_object()) {
        const std::string id = j.value("quad", "");
        if (db.quads.count(id)) q = db.quads.at(id).name;
      }
      char day[40] = "";
      const std::time_t t = (std::time_t)c.when;
      if (const std::tm* k = std::localtime(&t)) std::strftime(day, sizeof day, "%d %b %Y, %H:%M", k);
      clipList.push_back({f, mapName(c.map), q, std::to_string((int)std::lround(c.length)) + " s", day});
    } catch (std::exception&) {
      clipList.push_back({f, "damaged file", "", "", ""});
    }
  clipKill = -1;
}
void App::clipsScreen() {
  const float s = u(), d = s * 2.1f;
  float y = s * 7.4f;
  if (landFresh) landFresh = false, clipSel = 0, listClips();
  title("CLIPS");
  int i = 0, r;
  static const std::vector<int> kLong{10, 15, 30, 45, 60, 90, 120};
  if ((r = row(i++, y, "Save the last", std::to_string(st.clipSec) + " s", true, true, true))) {
    if (r == 2) {
      if (saveClip()) clipDone(true), listClips(), clipSel = 0;
      return;
    }
    st.clipSec = next(kLong, st.clipSec, r), st.save();
  }
  y += d * 1.5f;
  const int n = (int)clipList.size(), room = std::max(3, int((H - s * 10.5f - y) / d));
  if (sel >= 1 && sel <= n) {
    if (clipSel != sel - 1) clipKill = -1;
    clipSel = sel - 1;
  }
  clipSel = std::max(0, std::min(clipSel, n - 1));
  clipTop = std::max(0, std::min({clipTop, clipSel, n - room}));
  clipTop = std::max(clipTop, clipSel - room + 1);
  if (const int turn = (int)GetMouseWheelMove(); turn && n) sel = std::max(1, std::min(clipSel + 1 - turn, n));
  int watch = -1;
  for (int k = clipTop; k < std::min(n, clipTop + room); k++, y += d) {
    const auto& c = clipList[k];
    if (k == clipSel && sel != k + 1) fpv::drawRect(s * 3.4f, y - s * 0.6f, s * 0.3f, s * 2.2f, {224, 123, 40});
    if (row(i + k, y, c.map, "", false) == 2) watch = k;
    const fpv::Color3 col = sel == i + k ? fpv::Color3{255, 190, 120} : fpv::Color3{160, 205, 225};
    fpv::drawText(s * 22, y, s, c.quad.substr(0, 22), col, false);
    fpv::drawText(s * 47, y, s, c.length, col, false);
    fpv::drawText(s * 54, y, s, c.day, col, false);
  }
  if (!n) fpv::drawText(s * 4, y, s, "None yet.", {130, 145, 155}, false);
  if (n > room) fpv::drawText(s * 4, y + s * .2f, s * .8f, TextFormat("%d to %d of %d", clipTop + 1, std::min(n, clipTop + room), n), {130, 145, 155}, false);
  i += n;
  if (n && sel >= 1 && sel <= n && IsKeyPressed(KEY_DELETE)) sel = i + 2;
  const int act = buttons(i, {{"Back"}, {"Save as video", n > 0 && fpv::filmWorks()}, {clipKill == clipSel ? "Really delete it?" : "Delete this clip", n > 0, true}});
  nav(i);
  footer(sel == 0 ? "Enter: save. In flight: " + fpv::describe(binds.ch[fpv::kClip], false, pad.present, xbox()) + "." 
         : sel <= n ? "Enter: watch." : "A clip is a small file, not a video. It is drawn again when you watch it.");
  if (act == 0) return back();
  if (act == 1 && n) {
    watchClip(clipList[clipSel].file);
    if (scr == Screen::Replay) filmOpen();
    return;
  }
  if (act == 2 && n) {
    if (clipKill != clipSel) return void(clipKill = clipSel);
    std::error_code ec;
    fs::remove(fs::u8path(clipList[clipSel].file), ec);
    listClips();
    sel = clipList.empty() ? 0 : std::min(clipSel, (int)clipList.size() - 1) + 1;
    return ec ? say("It could not be deleted.") : void();
  }
  if (watch >= 0) watchClip(clipList[watch].file);
}
void App::watchClip(const std::string& file) {
  try {
    auto quad = [&](const std::string& text, int colour) {
      const json j = json::parse(text);
      fpv::QuadConfig c = db.quads.at(j.at("quad"));
      fpv::buildFromJson(j, c);
      for (size_t i = 0; i < c.paint.size(); i++) c.paint[i] = fpv::clampv((int)c.paint[i], 0, fpv::kPaints - 1);
      if (colour >= 0) c.paint[1] = c.paint[3] = fpv::kPilotPaint[colour % fpv::kLobbySize];
      if (auto e = fpv::validate(db, c); !e.empty()) throw std::runtime_error(e[0]);
      return fpv::buildQuad(db, c);
    };
    fpv::Clip c = fpv::Clip::load(file);
    if (!mapNames().count(c.map)) return say("This version does not have the map of this clip.");
    if (flying && c.map != mapId()) return say("This clip is from " + mapName(c.map) + ". Leave the flight to watch it.");
    clipQuad = quad(c.quad, -1);
    clipOthers.clear();
    for (auto& p : c.pilots) clipOthers.push_back(quad(p.build, std::max(0, p.colour)));
    clip = std::move(c);
  } catch (std::exception&) { return say("This clip is damaged, or from a newer version."); }
  go(Screen::Replay);
  if (!flying) {
    clipMapBack = st.map, st.map = clip.map;
    loadMap();
    if (!fpv::hdPainted(world)) beginLoad();
    fpv::hdSoft(false);
    leave(coming), leave(ahead), turned = 0;
  }
  clipCams.place(clip, map(), clipQuad.radius);
  clipT = clipIdle = 0, clipRuns = true, clipSpeed = 3, clipDrag = false, clipPadV = true, clipArmed = wasArmed;
  clip.at(0, shot_);
  lastVel = shot_.s.vel, wasArmed = shot_.armed;
  clipVideo = {}, fx.clear(), chaseYaw.on = false;
}
void App::endClip() {
  if (!clipMapBack.empty()) st.map = clipMapBack, clipMapBack.clear();
  fx.clear(), chaseYaw.on = false, holding = false, wasArmed = clipArmed;
  quiet();
  clip = {};
  back();
  landFresh = false;  // the list is still right, and so is the line
}
void App::replay(double dt) {
  const double all = clip.seconds();
  const float s = u(), x0 = s * 6, x1 = W - s * 6, by = H - s * 5.2f;
  if (menuKey(KEY_ESCAPE)) {
    endClip();
    rlClearColor(22, 29, 35, 255), rlClearScreenBuffers();
    return;
  }
  const bool ready = !wait.id;
  // ---- the keys ----
  const Vector2 m = GetMousePosition(), md = GetMouseDelta();
  const bool padV = pad.present && xbox() && pad.buttons.size() > 3 && pad.buttons[3], newV = padV && !clipPadV;
  clipPadV = padV;
  const double was = clipT;
  bool used = md.x || md.y, jump = false;
  if (IsKeyPressed(KEY_SPACE) || menuKey(KEY_ENTER)) {
    used = true;
    if (clipT >= all) clipT = 0, clipRuns = jump = true;
    else clipRuns = !clipRuns;
  }
  if (IsKeyPressed(KEY_V) || newV) clipEye = (clipEye + 1) % 3, chaseYaw.on = false, used = true;
  if (const int k = menuKey(KEY_RIGHT) - menuKey(KEY_LEFT)) clipT += k * (clipRuns ? 2 : .1), jump = used = true;
  if (const int k = menuKey(KEY_UP) - menuKey(KEY_DOWN)) clipSpeed = held(clipSpeed, k, 6), used = true;
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    if (m.y > by - s && m.y < by + s * 1.4f) clipDrag = true;
    else if (m.y < by - s) clipRuns = clipT >= all ? (clipT = 0, jump = true) : !clipRuns;
    used = true;
  }
  if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) clipDrag = false;
  if (clipDrag) clipT = (m.x - x0) / (x1 - x0) * all, jump = used = true;
  clipIdle = used ? 0 : clipIdle + dt;
  const float speed = kClipSpeed[clipSpeed];
  double sdt = clipRuns && ready && !clipDrag ? std::min(dt, .1) * speed : 0;
  if (!jump) clipT += sdt;
  clipT = fpv::clampv(clipT, 0.0, all);
  if (clipT >= all && !clipDrag) clipRuns = false;
  jump |= clip.cutBetween(was, clipT);
  if (jump) sdt = 0;
  if (clipT == was) sdt = 0;
  if (IsKeyPressed(KEY_E) && ready) return filmOpen();
  clipPicture(sdt, speed, jump);
  // ---- the bar at the bottom, gone while nobody touches anything ----
  fpv::beginOverlay(W, H);
  const float show = !clipRuns ? 1.f : (float)fpv::clampv(3.2 - clipIdle, 0.0, 1.0);
  if (show > 0 && ready) {
    fpv::drawRect(0, H - s * 8.6f, (float)W, s * 8.6f, {10, 16, 22}, .62f * show);
    if (show > .5f) {
      const float k = all > 0 ? float(clipT / all) : 0;
      fpv::drawRect(x0, by, x1 - x0, s * .4f, {92, 106, 116});
      fpv::drawRect(x0, by, (x1 - x0) * k, s * .4f, {255, 122, 26});
      fpv::drawRect(x0 + (x1 - x0) * k - s * .25f, by - s * .4f, s * .5f, s * 1.2f, {250, 252, 253});
      const auto time = [](double t) { return std::string(TextFormat("%d:%04.1f", (int)t / 60, std::fmod(t, 60.0))); };
      fpv::drawText(x0, by - s * 2.1f, s, time(clipT) + " of " + time(all), {240, 244, 246}, false);
      const std::string how = std::string(clipRuns ? "" : "PAUSED   ") + TextFormat("%g x", speed) + "   " + kEye[clipEye];
      fpv::drawText(x1 - fpv::textWidth(how, s), by - s * 2.1f, s, how, {255, 196, 128}, false);
      fpv::drawText(x0, by + s * 1.8f, s * .9f,
                    xbox() ? "A: pause   Y: camera   Arrows: jump, speed   E: video   B: back"
                           : "Space: pause   V: camera   Arrows: jump, speed   E: video   Esc: back",
                    {190, 206, 216}, false);
    }
  }
  fpv::endOverlay();
}
// The moment clipT of the clip, on the window or on the canvas of a video.
void App::clipPicture(double sdt, float speed, bool jump) {
  wallT += onCanvas ? 1. / film_.f.fps : (double)GetFrameTime();
  // ---- the picture ----
  clip.at(clipT, shot_);
  const auto& q = shot_.s;
  const auto& p = clipQuad;
  const fpv::World& w = map();
  if (jump) lastVel = q.vel, chaseYaw.on = false, fx.clear();
  std::vector<fpv::RemoteQuad> rem;
  for (auto& o : shot_.others) {
    fpv::RemoteQuad r{};
    r.id = 1000 + o.pilot, r.name = clip.pilots[o.pilot].name, r.colour = clip.pilots[o.pilot].colour, r.p = &clipOthers[o.pilot];
    r.pos = o.pos, r.q = o.q, r.flags = o.flags, r.blades = o.blades, r.crashed = o.flags & 1;
    for (double& k : r.rotorW) k = o.rotor;
    rem.push_back(r);
  }
  static float turn[4];
  for (int i = 0; i < 4; i++) turn[i] = std::fmod(turn[i] + q.motorW[i] * sdt, 2 * fpv::kPi);
  sounds(q, p, shot_.armed, trial.lap, sdt <= 0, true);
  if (sdt > 0) {  // slow motion sounds lower
    auto& y = fpv::gSynth;
    const float k = speed / (net ? 1.f : st.simSpeed / 100.f);
    for (int i = 0; i < 4; i++) y.w[i] = y.w[i] * k;
    y.wRef = y.wRef * k;
  }
  fpv::Camera cam = fpv::fpvCamera(q.pos, q.q, p, clip.tilt, st.fov);
  const bool behind = clipEye == 1 || (clipEye == 0 && q.fate == fpv::kExploded), outside = behind || clipEye == 2;
  if (behind) {
    const double a = chaseYaw.step(q.q, q.vel, std::min(sdt, .1)), L = chaseAway(p);
    cam.pos = q.pos + fpv::V3{-std::cos(a) * L, -std::sin(a) * L, L * 0.45};
    cam.pos.z = std::max(cam.pos.z, std::max(w.ground(cam.pos.x, cam.pos.y), w.waterZ) + 0.12);
    cam.q = fpv::Quat::axis({0, 0, 1}, a) * fpv::Quat::axis({0, 1, 0}, 0.33);
    cam.fovY = 60;
  } else if (outside) {
    cam.pos = clipCams.at(clipT);
    const fpv::V3 l = q.pos - cam.pos;
    const double away = std::max(fpv::len(l), .2);
    cam.q = fpv::Quat::axis({0, 0, 1}, std::atan2(l.y, l.x)) * fpv::Quat::axis({0, 1, 0}, -std::atan2(l.z, std::hypot(l.x, l.y)));
    cam.fovY = fpv::clampv(2 * std::atan(p.radius * 7 / away) * 180 / fpv::kPi, 18.0, 70.0);  // it zooms
  }
  const bool osd = onCanvas ? st.filmOsd : scr != Screen::Film;
  fpv::OsdData o{};
  fpv::osdDamage(o, q);
  clipVideo.step(w, q.pos, q.q, outside && q.fate != 2 ? 1 : st.noise, o.hullLoss, o.fate, 100, sdt);
  int rw = W, rh = H;
  const bool air = clipVideo.on(), viaTex = air || pixels != 100;
  if (viaTex) intoPicture(rw, rh);
  else if (onCanvas) rlEnableFramebuffer(canvas.id);
  shadowsOf(q, q.pos, q.q, p, rem);
  fpv::beginScene(cam, rw, rh, w);
  fpv::drawWorld(nullptr);
  if (!fpv::hdTraced()) fpv::drawGroundShadow(q.pos, p.radius * 0.8);
  {
    fpv::DrawQuad d;
    d.pos = q.pos, d.q = q.q, d.p = &p;
    for (int i = 0; i < 4; i++) d.rotorAngle[i] = turn[i], d.rotorW[i] = q.motorW[i] * speed;
    d.damage(q);
    if (outside) fpv::drawQuadModel(d);
    drawOthers(rem, sdt);
    fx.watch(-1, p, q.pos, q.q, lastVel, d.bladesLost, d.armGone, q.fate, true);
    fx.draw(w, sdt, cam);
    double rev = 0;
    for (int i = 0; i < 4; i++) rev += std::fabs(q.motorW[i]) / 4;
    fpv::drawAmbient(w, cam, q.pos, p.radius, rev * p.propD / 2 / 100, sdt);
    lastVel = q.vel;
  }
  fpv::endScene();
  osdLook(o);
  if (outside) o.hullLoss = std::min(o.hullLoss, 0.29f);
  double r, pi, yw;
  fpv::toEuler(q.q, r, pi, yw);
  o.roll = (float)r, o.pitch = (float)pi, o.alt = float(q.pos.z - w.spawn.z), o.speed = (float)fpv::len(q.vel);
  o.volts = (float)q.vbat, o.cells = p.cells, o.amps = (float)q.amps, o.mah = float(q.usedAh * 1000), o.throttle = shot_.stick[2];
  o.edge = std::max(std::fabs(q.pos.x), std::fabs(q.pos.y)) > w.size * 0.92;
  o.armed = shot_.armed, o.waiting = !shot_.armed, o.crashed = q.crashed, o.mode = shot_.mode;
  o.noiseT = (float)std::fmod(wallT, 1000.0), o.fovY = (float)cam.fovY;
  for (int i = 0; i < 4; i++) o.stick[i] = shot_.stick[i];
  o.lap = shot_.laps, o.gate = shot_.gate, o.gates = shot_.gates, o.lapMs = (float)shot_.lapMs;
  o.cpAge = 1e6f, o.rtt = -1, o.lq = 100, o.flightMs = float(clipT * 1000);
  if (air) {
    fpv::beginOverlay(rw, rh);
    if (!outside && osd) drawOsdIn(o, rw, rh);
    fpv::endOverlay();
  }
  if (viaTex) onCanvas ? rlEnableFramebuffer(canvas.id) : rlDisableFramebuffer();
  fpv::beginOverlay(W, H);
  if (air)
    fpv::drawVideo(rt.texture.id, W, H, clipVideo.snow, clipVideo.look, wallT);
  else if (viaTex)
    stretchPicture();
  if (!air && !outside && osd) drawOsdIn(o, W, H);
  if (osd) drawTags(cam, rem);
  shapeBars();
  fpv::endOverlay();
}
