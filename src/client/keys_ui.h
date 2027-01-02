// The keyboard as a picture: every key wears the colour of what it does. Click a key, then what it should do.
// Included by main.cpp, after App.
struct KeyCap {
  int key;
  float x, y, w;  // in keys
};
static const std::vector<KeyCap>& keyCaps() {  // the block of letters and the arrows
  static const std::vector<KeyCap> all = [] {
    std::vector<KeyCap> v;
    auto line = [&](float y, std::initializer_list<std::pair<int, float>> keys) {
      float x = 0;
      for (auto [k, w] : keys) v.push_back({k, x, y, w}), x += w;
    };
    line(0, {{KEY_GRAVE, 1}, {KEY_ONE, 1}, {KEY_TWO, 1}, {KEY_THREE, 1}, {KEY_FOUR, 1}, {KEY_FIVE, 1}, {KEY_SIX, 1}, {KEY_SEVEN, 1},
             {KEY_EIGHT, 1}, {KEY_NINE, 1}, {KEY_ZERO, 1}, {KEY_MINUS, 1}, {KEY_EQUAL, 1}, {KEY_BACKSPACE, 2}});
    line(1, {{KEY_TAB, 1.5f}, {KEY_Q, 1}, {KEY_W, 1}, {KEY_E, 1}, {KEY_R, 1}, {KEY_T, 1}, {KEY_Y, 1}, {KEY_U, 1}, {KEY_I, 1},
             {KEY_O, 1}, {KEY_P, 1}, {KEY_LEFT_BRACKET, 1}, {KEY_RIGHT_BRACKET, 1}, {KEY_BACKSLASH, 1.5f}});
    line(2, {{KEY_CAPS_LOCK, 1.75f}, {KEY_A, 1}, {KEY_S, 1}, {KEY_D, 1}, {KEY_F, 1}, {KEY_G, 1}, {KEY_H, 1}, {KEY_J, 1}, {KEY_K, 1},
             {KEY_L, 1}, {KEY_SEMICOLON, 1}, {KEY_APOSTROPHE, 1}, {KEY_ENTER, 2.25f}});
    line(3, {{KEY_LEFT_SHIFT, 2.25f}, {KEY_Z, 1}, {KEY_X, 1}, {KEY_C, 1}, {KEY_V, 1}, {KEY_B, 1}, {KEY_N, 1}, {KEY_M, 1},
             {KEY_COMMA, 1}, {KEY_PERIOD, 1}, {KEY_SLASH, 1}, {KEY_RIGHT_SHIFT, 2.75f}});
    line(4, {{KEY_LEFT_CONTROL, 2}, {KEY_LEFT_ALT, 2}, {KEY_SPACE, 7}, {KEY_RIGHT_ALT, 2}, {KEY_RIGHT_CONTROL, 2}});
    const float a = 15.3f;
    for (KeyCap c : {KeyCap{KEY_INSERT, a, 0, 1}, {KEY_HOME, a + 1, 0, 1}, {KEY_PAGE_UP, a + 2, 0, 1}, {KEY_DELETE, a, 1, 1},
                     {KEY_END, a + 1, 1, 1}, {KEY_PAGE_DOWN, a + 2, 1, 1}, {KEY_UP, a + 1, 3, 1}, {KEY_LEFT, a, 4, 1},
                     {KEY_DOWN, a + 1, 4, 1}, {KEY_RIGHT, a + 2, 4, 1}})
      v.push_back(c);
    return v;
  }();
  return all;
}
static const std::vector<KeyCap>& sideCaps(bool mouse) {  // right of it: the mouse, or the block of numbers
  const float a = 18.6f;
  static const std::vector<KeyCap> click{{fpv::kMouseKey + MOUSE_BUTTON_LEFT, a + .6f, 1, 1.2f},
                                         {fpv::kMouseKey + MOUSE_BUTTON_MIDDLE, a + 1.8f, 1, .8f},
                                         {fpv::kMouseKey + MOUSE_BUTTON_RIGHT, a + 2.6f, 1, 1.2f}};
  static const std::vector<KeyCap> num = [&] {
    std::vector<KeyCap> v{{KEY_KP_DIVIDE, a + 1, 0, 1}, {KEY_KP_MULTIPLY, a + 2, 0, 1}, {KEY_KP_SUBTRACT, a + 3, 0, 1},
                          {KEY_KP_ADD, a + 3, 1, 1},    {KEY_KP_ENTER, a + 3, 3, 1},    {KEY_KP_0, a, 4, 2},
                          {KEY_KP_DECIMAL, a + 2, 4, 1}};
    for (int i = 0; i < 9; i++) v.push_back({KEY_KP_1 + i, a + i % 3, 3.f - i / 3, 1});
    return v;
  }();
  return mouse ? click : num;
}
struct KeyJob {  // what a key can do
  int ch;
  bool neg;
  const char *name, *tag;  // in the list, on the key
  fpv::Color3 c;
};
static const std::vector<KeyJob>& keyJobs() {
  const fpv::Color3 tilt{224, 123, 40}, gas{70, 170, 90}, turn{60, 140, 220}, rest{150, 104, 200};
  static const std::vector<KeyJob> all{{fpv::kPitch, false, "Tilt forward", "FWD", tilt},
                                       {fpv::kPitch, true, "Tilt back", "BACK", tilt},
                                       {fpv::kRoll, true, "Tilt left", "LEFT", tilt},
                                       {fpv::kRoll, false, "Tilt right", "RIGHT", tilt},
                                       {fpv::kThrottle, false, "More throttle", "GAS", gas},
                                       {fpv::kThrottle, true, "Less throttle", "LESS", gas},
                                       {fpv::kYaw, true, "Turn left", "TURN<", turn},
                                       {fpv::kYaw, false, "Turn right", "TURN>", turn},
                                       {fpv::kArm, false, "Arm, disarm", "ARM", rest},
                                       {fpv::kMode, false, "Flight mode", "MODE", rest},
                                       {fpv::kReset, false, "Reset", "RESET", rest},
                                       {fpv::kView, false, "View", "VIEW", rest},
                                       {fpv::kMark, false, "Checkpoint", "MARK", rest},
                                       {fpv::kMenu, false, "Menu", "MENU", rest},
                                       {fpv::kTrack, false, "Next track", "TRACK", rest},
                                       {fpv::kStatic, false, "Static", "STATC", rest},
                                       {fpv::kClip, false, "Save clip", "CLIP", rest}};
  static_assert(fpv::kChannels == 13, "every channel needs its line here");
  return all;
}
const KeyJob* App::jobOf(int key) const {
  for (auto& j : keyJobs()) {
    const fpv::Binding& b = binds.ch[j.ch];
    auto here = [&](const fpv::Binding& o) { return (j.neg ? o.keyNeg : o.keyPos) == key; };
    if (here(b) || std::any_of(b.also.begin(), b.also.end(), here)) return &j;
  }
  return nullptr;
}
void App::giveKey(int key, const KeyJob* j) {
  for (auto& b : binds.ch) {
    auto take = [&](fpv::Binding& o) {
      for (int* v : {&o.keyPos, &o.keyNeg})
        if (*v == key) *v = 0;
    };
    take(b);
    for (auto& o : b.also) take(o);
    tidyBind(b);
  }
  if (j) {
    fpv::Binding& b = binds.ch[j->ch];
    auto slot = [&](fpv::Binding& o) -> int& { return j->neg ? o.keyNeg : o.keyPos; };
    fpv::Binding* to = slot(b) ? nullptr : &b;
    for (auto& o : b.also)
      if (!to && !slot(o)) to = &o;
    if (!to && b.also.size() < 3) b.also.push_back({}), to = &b.also.back();
    slot(to ? *to : b) = key;
  }
  saveBinds();
}
void App::keysScreen() {
  const float s = u(), a = s * 3.05f, left = s * 4, top = s * 11.4f;
  const Vector2 m = GetMousePosition();
  const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT), choosing = keyPick != 0;
  title("KEYBOARD");
  int i = 0;
  if (int r = row(i++, s * 7.8f, "Layout", pad.present ? "controller flies, keys do the rest" : flyWith(), true))
    return switchControl(r, !pad.present), void(keyPick = 0);
  auto inside = [&](float x, float y, float w, float h) { return m.x >= x && m.x < x + w && m.y >= y && m.y < y + h; };
  bool camera = true;  // up and down tilt the camera while nothing else wants them
  for (int k : {KEY_UP, KEY_DOWN}) camera &= !jobOf(k);
  bool hit = false;
  auto cap = [&](const KeyCap& c) {
    const KeyJob* j = jobOf(c.key);
    const float x = left + c.x * a, y = top + c.y * a, w = c.w * a - s * .2f, h = a - s * .2f;
    const bool over = inside(x, y, w, h), held = c.key >= fpv::kMouseKey ? false : IsKeyDown(c.key), pick = keyPick == c.key;
    const bool cam = !j && ((camera && (c.key == KEY_UP || c.key == KEY_DOWN)) || c.key == KEY_PAGE_UP || c.key == KEY_PAGE_DOWN);
    fpv::Color3 f = j ? j->c : cam ? fpv::Color3{92, 112, 124} : fpv::Color3{38, 50, 59};
    if (held || over) f = {uint8_t(f.r + (255 - f.r) / (held ? 2 : 5)), uint8_t(f.g + (255 - f.g) / (held ? 2 : 5)), uint8_t(f.b + (255 - f.b) / (held ? 2 : 5))};
    if (pick) fpv::drawRect(x - s * .2f, y - s * .2f, w + s * .4f, h + s * .4f, {255, 255, 255});
    fpv::drawRect(x, y, w, h, f);
    const bool used = j || cam;
    std::string n = c.key >= fpv::kMouseKey ? (c.w < 1 ? "M" : c.key == fpv::kMouseKey ? "L" : "R") : fpv::keyName(c.key);
    float z = s * .8f;
    while (z > s * .45f && fpv::textWidth(n, z) > w - s * .3f) z *= .85f;
    const fpv::Color3 ink = used ? fpv::Color3{255, 255, 255} : fpv::Color3{128, 142, 152};
    fpv::drawText(x + (w - fpv::textWidth(n, z)) / 2, y + (used ? s * .45f : (h - z) / 2), z, n, ink, false);
    if (used) {
      const std::string t = j ? j->tag : c.key == KEY_UP || c.key == KEY_PAGE_UP ? "CAM+" : "CAM-";
      float q = std::max(8.f, s * .5f);
      while (q > s * .4f && fpv::textWidth(t, q) > w - s * .1f) q *= .9f;
      fpv::drawText(x + (w - fpv::textWidth(t, q)) / 2, y + h - q - s * .35f, q, t, {255, 255, 255}, false);
    }
    // The left button chooses things in the menus, so it stays as it is.
    if (over && click && c.key != fpv::kMouseKey + MOUSE_BUTTON_LEFT) keyPick = pick ? 0 : c.key, hit = true;
  };
  if (mouse()) {  // its body, with the way it turns the quad
    const float x = left + 19.2f * a, y = top + a, w = 3.2f * a - s * .2f;
    fpv::drawRect(x, y, w, 4 * a - s * .2f, {30, 40, 48});
    const std::string t = "< TURN >";
    const float z = s * .8f;
    fpv::drawRect(x + s * .6f, y + 1.9f * a, w - s * 1.2f, s * 1.8f, {60, 140, 220});
    fpv::drawText(x + (w - fpv::textWidth(t, z)) / 2, y + 1.9f * a + s * .5f, z, t, {255, 255, 255}, false);
  }
  for (auto& c : keyCaps()) cap(c);
  for (auto& c : sideCaps(mouse())) cap(c);
  // What the chosen key should do. Without one: what the colours mean.
  float x = left, y = top + 5 * a + s * .7f;
  const KeyJob* now = choosing ? jobOf(keyPick) : nullptr;
  fpv::drawText(x, y, s, !choosing ? "Click a key to choose what it does." : fpv::describeKey(keyPick) + " should do:", {205, 214, 220}, false);
  y += s * 1.6f;
  auto chip = [&](const std::string& n, fpv::Color3 c, bool on) {
    const float z = s * .85f, w = fpv::textWidth(n, z) + s * 1.2f, h = s * 1.65f;
    if (x + w > W - left) x = left, y += h + s * .3f;
    const bool over = choosing && inside(x, y, w, h);
    if (over || on) fpv::drawRect(x - s * .15f, y - s * .15f, w + s * .3f, h + s * .3f, {255, 255, 255});
    fpv::drawRect(x, y, w, h, c);
    fpv::drawText(x + s * .6f, y + (h - z) / 2, z, n, {255, 255, 255}, false);
    x += w + s * .5f;
    return over && click && !hit;
  };
  for (auto& j : keyJobs())
    if (chip(j.name, j.c, choosing && now == &j)) return giveKey(keyPick, &j), void(keyPick = 0);
  if (choosing && chip("Nothing", {64, 78, 88}, !now)) return giveKey(keyPick, nullptr), void(keyPick = 0);
  const int act = buttons(i, {{"Back"}, {"Restore this layout"}, {"As a list"}});
  if (act >= 0) keyPick = 0;
  if (act == 2) return go(Screen::Assign);
  if (act == 1) binds = stockBinds(), saveBinds();
  if (act == 0) return back();
  if (choosing && IsKeyPressed(KEY_DELETE)) giveKey(keyPick, nullptr), keyPick = 0;
  nav(i);
  footer("Every layout keeps its own keys. Keys light up when you press them.");
}
