// A clip as an MP4: the page with the choices, and the making of it. Part of main.cpp.
#pragma once
static constexpr int kFilmSize[4][2] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
static fs::path filmFolder() {
#ifdef _WIN32
  const wchar_t* h = _wgetenv(L"USERPROFILE");
  const fs::path home = h ? fs::path(h) : fs::path(configPath()).parent_path();
#else
  const char* h = getenv("HOME");
  const fs::path home = h ? fs::path(h) : fs::path(configPath()).parent_path();
#endif
  std::error_code ec;
  return (fs::is_directory(home / "Videos", ec) ? home / "Videos" : home) / "ARKIZA Flight Sim";
}
static std::string asTime(double s) {
  const int k = std::max(1, (int)std::ceil(s));
  return k < 60 ? std::to_string(k) + " s" : k < 3600 ? TextFormat("%d min %02d s", k / 60, k % 60) : TextFormat("%d h %02d min", k / 3600, k / 60 % 60);
}
// The settings file always keeps the graphics of the game, never those of a video.
void App::filmKeep() {
  const fpv::Look now = st;
  (fpv::Look&)st = filmBefore;
  st.save();
  (fpv::Look&)st = now;
}
void App::filmOpen() {
  if (!fpv::filmWorks()) return say("This version cannot write videos.");
  filmBefore = filmLook = st;
  filmSwap = filmSaved = false, filmIdle = filmEach = 0, filmFile.clear();
  clipRuns = false, msg.clear();
  go(Screen::Film);
  sel = 10;  // "Make the video"
}
void App::filmClose() {
  filmStop();
  const bool changed = st.gfx != filmBefore.gfx || st.game != filmBefore.game;
  (fpv::Look&)st = filmBefore;
  back();
  if (changed) beginLoad(), applyVideo();
}
void App::filmStop() {
  film_.out.reset();
  if (!film_.path.empty()) {
    std::error_code ec;
    fs::remove(fs::u8path(film_.path), ec);
  }
  film_ = {};
  if (canvas.id) UnloadRenderTexture(canvas), canvas = {};
  fpv::sceneClockAt(-1);
  quiet();
  fpv::gSynth.away = false;
}
void App::filmBegin(bool test) {
  filmStop();
  auto& f = film_;
  f.test = test;
  f.f.w = kFilmSize[st.filmSize][0], f.f.h = kFilmSize[st.filmSize][1], f.f.fps = st.filmFps, f.f.quality = st.filmQuality, f.f.sound = st.filmSound;
  const double speed = kClipSpeed[clipSpeed], long_ = clip.seconds() / speed;
  f.all = std::max(1, (int)std::floor(long_ * f.f.fps));
  try {
    fs::path dir = test ? fs::temp_directory_path() : filmFolder();
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (test) {
      f.path = (dir / "arkiza-video-test.part").u8string();
    } else {
      char t[40] = "";
      const std::time_t when = (std::time_t)clip.when;
      if (const std::tm* k = std::localtime(&when)) std::strftime(t, sizeof t, "%Y-%m-%d %H-%M-%S", k);
      const std::string base = mapName(clip.map) + " " + t;
      f.name = base + ".mp4";
      for (int k = 2; fs::exists(dir / fs::u8path(f.name), ec); k++) f.name = base + " (" + std::to_string(k) + ").mp4";
      f.path = (dir / fs::u8path(f.name + ".part")).u8string();
    }
    canvas = LoadRenderTexture(f.f.w, f.f.h);
    if (!canvas.id) throw std::runtime_error("The graphics card has no room for this size.");
    SetTextureFilter(canvas.texture, TEXTURE_FILTER_BILINEAR);
    f.out = std::make_unique<fpv::FilmWriter>(f.path, f.f);
  } catch (std::exception& e) {
    const std::string why = e.what();
    filmStop(), filmIdle = -1e9;
    return say("No video: " + why);
  }
  fpv::gSynth.away = true;
  clipVideo = {}, fx.clear(), chaseYaw.on = false;
}
void App::filmFrame() {
  auto& f = film_;
  const float speed = kClipSpeed[clipSpeed];
  // The test looks at three places, eight pictures each time.
  const double t = f.test ? std::min(clip.seconds(), clip.seconds() * (1 + 2 * (f.k / 8 % 3)) / 6 + double(f.k % 8) / f.f.fps * speed)
                          : double(f.k) / f.f.fps * speed;
  const bool jump = f.k == 0 || (f.test && f.k % 8 == 0) || clip.cutBetween(f.was, t);
  clipT = std::fmod(t, std::max(clip.seconds(), .01));
  const int w = W, h = H;
  W = f.f.w, H = f.f.h, onCanvas = true;
  fpv::sceneClockAt(100 + double(f.k) / f.f.fps);
  const double wall = wallT;
  clipPicture(jump ? 0 : speed / f.f.fps, speed, jump);
  rlDrawRenderBatchActive();
  wallT = wall + 1. / f.f.fps;
  onCanvas = false, W = w, H = h;
  fpv::sceneClockAt(-1);
  rlDisableFramebuffer();
  f.was = t;
  void* px = rlReadTexturePixels(canvas.texture.id, f.f.w, f.f.h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
  if (!px) throw std::runtime_error("the picture could not be read back");
  f.out->picture(px);
  f.k++;
  if (f.f.sound) {
    const int64_t to = int64_t(f.k) * fpv::FilmFormat::kRate / f.f.fps;
    filmPcm.resize(size_t(to - f.samples));
    fpv::gSynth.render(filmPcm.data(), (int)filmPcm.size(), fpv::FilmFormat::kRate);
    f.out->sound(filmPcm.data(), (int)filmPcm.size());
    f.samples = to;
  }
}
// Works for about that many seconds. True when it is done.
bool App::filmWork(double budget) {
  auto& f = film_;
  const double t0 = GetTime();
  const auto took = [&] { return GetTime() - t0; };
  while (f.k < f.all && took() < budget) filmFrame();
  f.busy += took();
  if (f.test ? f.busy < 1.6 && f.k < f.all : f.k < f.all) return false;
  const double t1 = GetTime();
  f.out->finish();
  f.busy += GetTime() - t1;
  return true;
}
void App::filmPage(double dt) {
  const float s = u();
  const double at = clipT;
  const bool making = film_.out && !film_.test;
  if (!making && menuKey(KEY_ESCAPE)) {
    filmClose();
    rlClearColor(22, 29, 35, 255), rlClearScreenBuffers();
    return;
  }
  auto fail = [&](const std::string& why) {
    filmStop(), filmIdle = -1e9;
    say("No video: " + why);
  };
  // ---- the work ----
  bool done = false;
  if (film_.out) try {
      done = filmWork(film_.test ? .05 : .12);
    } catch (std::exception& e) { fail(e.what()); }
  if (done) {
    if (film_.test) {
      filmEach = film_.busy / film_.k;
      filmStop();
    } else {
      const std::string from = film_.path;
      const fs::path to = fs::u8path(from).parent_path() / fs::u8path(film_.name);
      film_.out.reset();
      std::error_code ec;
      fs::rename(fs::u8path(from), to, ec);
      if (ec)
        fail("the file could not be renamed");
      else
        filmFile = to.u8string(), film_.path.clear(), filmStop(), msg.clear();
    }
    clipT = clip.seconds() * .4;
  } else if (film_.test)
    clipT = at;
  // ---- behind the page: the clip as it will look, or the picture that was just made ----
  if (making && canvas.id) {
    rlViewport(0, 0, W, H);
    rlClearColor(12, 17, 21, 255), rlClearScreenBuffers();
    fpv::beginOverlay(W, H);
    const float k = std::min(W / (float)canvas.texture.width, H / (float)canvas.texture.height), w = canvas.texture.width * k, h = canvas.texture.height * k;
    DrawTexturePro(canvas.texture, {0, 0, (float)canvas.texture.width, -(float)canvas.texture.height}, {(W - w) / 2, (H - h) / 2, w, h}, {0, 0}, 0, WHITE);
    rlDrawRenderBatchActive();
    fpv::endOverlay();
  } else {
    if (filmSwap && filmIdle > .35) {
      filmSwap = false;
      (fpv::Look&)st = filmLook;
      beginLoad(), applyVideo();
    }
    clip.at(clipT, shot_);
    lastVel = shot_.s.vel;
    clipPicture(0, 1, true);
    quiet();
  }
  filmIdle += std::min(dt, .1);
  const bool ready = !wait.id && !filmSwap;
  if (!film_.out && !filmEach && ready && filmIdle > .6 && filmFile.empty()) filmBegin(true);
  // ---- the page ----
  fpv::beginOverlay(W, H);
  if (making && film_.out) {
    fpv::drawRect(0, H - s * 9, (float)W, s * 9, {10, 16, 22}, .8f);
    const float x0 = s * 6, x1 = W - s * 6, by = H - s * 5.2f, k = film_.k / (float)film_.all;
    const double left = film_.busy / std::max(1, film_.k) * (film_.all - film_.k);
    fpv::drawText(x0, by - s * 2.1f, s, TextFormat("Making the video: %d%%", int(k * 100)), {240, 244, 246}, false);
    const std::string r = film_.k > film_.f.fps / 2 ? asTime(left) + " left" : "";
    fpv::drawText(x1 - fpv::textWidth(r, s), by - s * 2.1f, s, r, {255, 196, 128}, false);
    fpv::drawRect(x0, by, x1 - x0, s * .5f, {92, 106, 116});
    fpv::drawRect(x0, by, (x1 - x0) * k, s * .5f, {255, 122, 26});
    fpv::drawText(x0, by + s * 1.8f, s * .9f, xbox() ? "B: stop" : "Esc: stop", {190, 206, 216}, false);
    fpv::endOverlay();
    if (menuKey(KEY_ESCAPE)) filmStop(), clipT = clip.seconds() * .4, filmIdle = 0, say("Stopped. Nothing was kept.");
    return;
  }
  fpv::drawRect(0, 0, (float)W, (float)H, {14, 20, 26}, .72f);
  title("SAVE AS VIDEO");
  const float d = s * 2.1f;
  float y = s * 7.4f;
  int i = 0;
  bool change = false;
  auto pick = [&](const char* name, const std::string& v, auto&& f) {
    if (const int r = row(i++, y, name, v, true)) f(r), change = true;
    y += d;
  };
  pick("Size", TextFormat("%d x %d", kFilmSize[st.filmSize][0], kFilmSize[st.filmSize][1]), [&](int r) { st.filmSize = held(st.filmSize, r, 4); });
  pick("Pictures per second", std::to_string(st.filmFps), [&](int) { st.filmFps = 90 - st.filmFps; });
  pick("Quality", std::vector<const char*>{"small file", "good", "best"}[st.filmQuality], [&](int r) { st.filmQuality = held(st.filmQuality, r, 3); });
  pick("Graphics", kGfx[filmLook.gfx], [&](int r) { filmLook.next(r < 0 ? -1 : 1), filmSwap = true; });
  pick("Look of the map", filmLook.game ? "game" : "realistic", [&](int) { filmLook.game = !filmLook.game, filmSwap = true; });
  pick("Camera", kEye[clipEye], [&](int r) { clipEye = around(clipEye, r, 3), chaseYaw.on = false; });
  pick("Speed", TextFormat("%g x", kClipSpeed[clipSpeed]), [&](int r) { clipSpeed = held(clipSpeed, r, 6); });
  pick("Numbers in the picture", st.filmOsd ? "on" : "off", [&](int) { st.filmOsd = !st.filmOsd; });
  pick("Sound", st.filmSound ? "on" : "off", [&](int) { st.filmSound = !st.filmSound; });
  if (change) {
    if (film_.out) filmStop(), clipT = clip.seconds() * .4;
    filmIdle = filmEach = 0, filmFile.clear(), msg.clear();
    filmKeep();
  }
  y += d * .6f;
  const double length = clip.seconds() / kClipSpeed[clipSpeed];
  std::string about = "The video is " + asTime(length) + " long.", more;
  if (!filmFile.empty())
    about = "Saved: " + fs::u8path(filmFile).filename().u8string();
  else if (filmEach > 0)
    more = "This computer needs about " + asTime(filmEach * length * st.filmFps) + " to make it.";
  else if (filmIdle > -1)
    more = "Measuring how long this computer needs...";
  fpv::drawText(s * 4, y, s, about, filmFile.empty() ? fpv::Color3{255, 214, 150} : fpv::Color3{120, 230, 150}, false);
  fpv::drawText(s * 4, y + s * 1.7f, s, more, {255, 214, 150}, false);
  const int act = filmFile.empty() ? buttons(i, {{"Back"}, {"Make the video", ready}}) : buttons(i, {{"Back"}, {"Open the folder"}});
  nav(i);
  footer("The drone stays as it was flown. Videos go to " + fs::path(filmFolder()).parent_path().filename().u8string() + "/" + filmFolder().filename().u8string() + ".");
  fpv::endOverlay();
  if (act == 0) return filmClose();
  if (act == 1 && !filmFile.empty()) return OpenURL(fs::u8path(filmFile).parent_path().u8string().c_str());
  if (act == 1) filmBegin(false);
}
