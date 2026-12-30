// Nothing in a photographic map moves, not even the sun. So the most expensive picture of it is worked out once, when the map is loaded:
// the graphics card paints every wall and the ground with all relief, stains and soft shadows into one large texture, squeezes it to half a
// byte per pixel and keeps that. Afterwards a pixel is one look into it. Included by hd.cpp only.
namespace fpv::glsl {
// Places a piece of wall on its spot of the texture instead of in front of the camera.
inline const char* kFreezeV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec2 aUv;layout(location=2) in vec2 aL;layout(location=3) in vec4 aE;layout(location=4) in vec3 aN;layout(location=5) in vec2 aA;layout(location=6) in vec3 aT;layout(location=7) in vec4 aC;layout(location=8) in vec4 aM;
uniform vec4 spot;out vec3 wp;out vec2 uv;out vec2 lm;out vec4 ed;flat out vec3 vn;flat out vec3 vt;flat out vec3 vc;flat out float vl;
void main(){wp=aP;uv=aUv;lm=aL;ed=aE;vn=aN;vt=aT;vc=aC.rgb;vl=floor(aM.x*255.+.5);gl_Position=vec4((aA-spot.xy)*spot.zw*2.-1.,0.,1.);}
)";
inline const char* kFreezeGroundV = R"(
layout(location=0) in vec3 aP;layout(location=2) in vec3 aN;uniform vec4 spot;out vec3 wp;out vec3 vn;void main(){wp=aP;vn=aN;gl_Position=vec4((aP.xy-spot.xy)*spot.zw*2.-1.,0.,1.);}
)";
inline const char* kHalfF = R"(
in vec2 t;out vec4 o;uniform sampler2D uTex;
void main(){ivec2 p=ivec2(gl_FragCoord.xy)*2,m=textureSize(uTex,0)-1;o=(texelFetch(uTex,min(p,m),0)+texelFetch(uTex,min(p+ivec2(1,0),m),0)+texelFetch(uTex,min(p+ivec2(0,1),m),0)+texelFetch(uTex,min(p+1,m),0))*.25;}
)";
// Four by four pixels become eight bytes (BC1). Cube roots spread the levels the way the eye does.
inline const char* kSqueezeF = R"(
in vec2 t;out uvec2 o;uniform sampler2D uTex;uniform float div;
uint pack(vec3 c){uvec3 q=uvec3(clamp(c,0.,1.)*vec3(31.,63.,31.)+.5);return q.r<<11|q.g<<5|q.b;}
vec3 back(uint v){return vec3(float(v>>11),float((v>>5)&63u),float(v&31u))/vec3(31.,63.,31.);}
void main(){ivec2 b=ivec2(gl_FragCoord.xy)*4;vec3 c[16];vec3 lo=vec3(1.),hi=vec3(0.),mid=vec3(0.);
 for(int i=0;i<16;i++){vec4 x=texelFetch(uTex,b+ivec2(i&3,i>>2),0);c[i]=pow(clamp(x.rgb*div/4.,0.,1.),vec3(1./3.));lo=min(lo,c[i]);hi=max(hi,c[i]);mid+=c[i]/16.;}
 float rg=0.,bg=0.;for(int i=0;i<16;i++){vec3 d=c[i]-mid;rg+=d.r*d.g;bg+=d.b*d.g;}
 vec3 in_=(hi-lo)/16.;hi-=in_;lo+=in_;if(rg<0.){float s=hi.r;hi.r=lo.r;lo.r=s;}if(bg<0.){float s=hi.b;hi.b=lo.b;lo.b=s;}
 uint a=pack(hi),e=pack(lo);if(a==e){o=uvec2(a|e<<16,0u);return;}
 if(a<e){uint s=a;a=e;e=s;}vec3 A=back(a),B=back(e),D=A-B;float l=dot(D,D);uint m=0u;
 const uint ix[4]=uint[4](1u,3u,2u,0u);
 for(int i=0;i<16;i++){int q=int(clamp(dot(c[i]-B,D)/l,0.,1.)*3.+.5);m|=ix[q]<<uint(i*2);}
 o=uvec2(a|e<<16,m);}
)";
// While flying.
inline const char* kFrozenV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec2 aUv;layout(location=2) in vec2 aA;layout(location=7) in vec4 aC;layout(location=8) in vec4 aM;
uniform float TL[13];out vec3 uv;out vec3 at_;out vec3 tint;flat out float own;out float d;
void main(){vec3 v=aP-eye.xyz;d=length(v);float l=floor(aM.x*255.+.5);uv=vec3(aUv/TL[int(l)],l);at_=vec3(aA,floor(aM.y*255.+.5));own=aM.z;tint=aC.rgb;tint*=tint*tint*8.;gl_Position=vp*vec4(v,1.);}
)";
inline const char* kFrozenF = R"(
in vec3 uv;in vec3 at_;in vec3 tint;flat in float own;in float d;out vec4 o;uniform sampler2DArray rA,uIce;uniform vec3 rMean[13];uniform float fine_;
void main(){vec3 c;vec2 dx=dFdx(uv.xy),dy=dFdy(uv.xy);
 if(own>.5)c=textureGrad(rA,uv,dx,dy).rgb/rMean[int(uv.z)];
 else{c=texture(uIce,at_,-.6).rgb;c*=c*c*4.;float k=sat(1.6-d*.13);if(k>0.){vec3 g=textureGrad(rA,uv,dx,dy).rgb/max(textureLod(rA,uv,fine_).rgb,.004);c*=mix(1.,clamp(lum(g),.55,1.7),k);}} // close by the photograph adds what the frozen picture is too coarse for
 o=vec4(c*tint,.5);}
)";
inline const char* kFrozenGroundV = R"(
layout(location=0) in vec3 aP;out vec3 wp;void main(){wp=aP;gl_Position=vp*vec4(aP-eye.xyz,1.);}
)";
inline const char* kFrozenGroundF = R"(
in vec3 wp;out vec4 o;uniform sampler2DArray rA,uIce;uniform sampler2D rCover;uniform vec4 place;uniform vec3 rMean[13];uniform float fine_,TL[13]; // half size, first page, texel, half size of all land
void main(){vec2 p=wp.xy;float d=length(eye.xyz-wp);vec2 q=p/place.x;bool in_=max(abs(q.x),abs(q.y))<.998;vec2 dx=dFdx(p),dy=dFdy(p);vec3 c;
 if(in_){vec2 s=step(0.,q),f=(q+1.-s)*(1.-2.*place.z)+place.z;float e=(1.-2.*place.z)/place.x;c=textureGrad(uIce,vec3(f,place.y+s.x+s.y*2.),dx*e,dy*e).rgb;}
 else{float e=.5/place.w;c=textureGrad(uIce,vec3(p*e+.5,place.y+4.),dx*e,dy*e).rgb;}
 c*=c*c*4.;float k=sat(1.5-d*.055);
 if(k>0.){vec4 w=textureLod(rCover,p/terr.x*.5+.5,0.);int l=w.x>max(w.y,w.z)?11:w.y>w.z?10:12;vec2 u=(p+vec2(sin(p.y*.13)+sin(p.x*.053+p.y*.031),sin(p.x*.11+1.)+sin(p.y*.047-p.x*.037))*1.1)/TL[l];
  vec3 g=textureGrad(rA,vec3(u,l),dx/TL[l],dy/TL[l]).rgb;c*=mix(1.,clamp(lum(g)/max(lum(textureLod(rA,vec3(u,l),fine_).rgb),.004),.5,1.8),k);}
 o=vec4(c,.5);}
)";
inline const char* kFrozenThingF = R"(
in vec3 wp;in vec3 vn;in vec2 uv;in vec4 le;in float leaf;out vec4 o;uniform sampler2D uThing;
void main(){vec4 A=texture(uThing,uv);if(A.a<.42)discard;vec3 E=le.rgb*le.rgb*le.rgb*3.+.011,N=normalize(vn);float b=sat((le.a-.07)/.88);
 o=vec4(A.rgb*mix(1.,.65,leaf)*(E+sunCol.rgb*b*max(dot(N,sun.xyz),0.)),.5);}
)";
}  // namespace fpv::glsl
namespace fpv {
namespace {
constexpr int kStrip = 512, kMips = 4;
struct Ice {
  uint32_t uid = 0;
  int wait = 0, budget = 0, pages = 0, page = 4096;  // pixels per side of a page
  double dens = 0, groundDens = 0, took = 0;
  GLuint tex = 0;
  bool broken = false;
  Prog wall, ground, thing, bake, bakeGround, half, squeeze;
} I;
struct Spot {
  int x = 0, y = 0, page = 0;
};
void iceFree() {
  if (I.tex) glDeleteTextures(1, &I.tex);
  I.tex = 0, I.uid = 0;
}
bool toFreeze() { return S.o.frozen && !I.broken && !R.iced && R.keep.v.size() && realMap(*S.world); }
bool frozen() { return S.o.frozen && R.iced && S.world && realMap(*S.world); }
void glCheck(const char* what) {
  if (GLenum e = glGetError()) fprintf(stderr, "frozen: %s: error %x\n", what, e);
}
void freezeMap() {
  using namespace glsl;
  const World& w = *S.world;
  const double t0 = now();
  if (!I.wall.id) {
    const std::string C = kCommon;
    std::string VC = C;
    for (size_t q; (q = VC.find("gl_FragCoord")) != std::string::npos;) VC.replace(q, 12, "vec4(0.)");
    auto still = [](std::string s) {  // seen from straight ahead, a few metres away
      const std::string a = "vec3 V=eye.xyz-wp;float d=length(V);V/=d;";
      const size_t q = s.find(a);
      if (q == std::string::npos) throw std::runtime_error("frozen: shader changed");
      return s.replace(q, a.size(), "vec3 V=normalize(vn);float d=4.;");
    };
    I.bake = link(VC + kFreezeV, C + kRealSun + kRealLight + still(kRealF));
    I.bakeGround = link(VC + kFreezeGroundV, C + kRealSun + kRealLight + still(kRealGroundF));
    I.half = link(kFull, C + kHalfF), I.squeeze = link(kFull, C + kSqueezeF);
    I.wall = link(VC + kFrozenV, C + kFrozenF), I.ground = link(VC + kFrozenGroundV, C + kFrozenGroundF);
    I.thing = link(VC + kThingV, C + kFrozenThingF);
  }
  iceFree();
  I.uid = w.uid, I.budget = S.o.frozen;
  const RealLayout& L = R.keepL;
  const int kPage = I.page = S.o.frozen <= 24 ? 2048 : 4096;
  // --- how fine: the budget in millions of pixels, shared by walls and ground
  double area = 0, longest = 1;
  for (auto& c : L.charts) area += ((c.w - 3) * c.du + .12) * ((c.h - 3) * c.dw + .12), longest = std::max(longest, std::max((c.w - 3) * c.du, (c.h - 3) * c.dw));
  GLint most = 256;
  glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &most);
  constexpr int pad = 4;
  double dens = std::min({50., std::sqrt(S.o.frozen * 1e6 / area), (kPage - 2 * pad - 2) / longest});
  std::vector<Spot> spot(L.charts.size());
  // Neighbours in the map lie together on the pages, because each neighbourhood gets its own shadow map.
  constexpr double kCell = 36;
  auto cellOf = [&](const Chart& c) {
    const V3 m = c.at(w, c.x + c.w * .5, c.y + c.h * .5);
    return std::make_pair((int)std::floor(m.x / kCell), (int)std::floor(m.y / kCell));
  };
  struct Shelf {
    std::pair<int, int> cell;
    int y, page, h;
    std::vector<uint32_t> charts;
  };
  std::vector<Shelf> shelves;
  std::vector<uint32_t> order(L.charts.size());
  std::vector<std::pair<int, int>> cell(L.charts.size());
  for (uint32_t i = 0; i < order.size(); i++) order[i] = i, cell[i] = cellOf(L.charts[i]);
  int wallPages = 0;
  for (int tries = 0; tries < 6; tries++, dens *= .88) {
    auto W = [&](uint32_t i) { return (int)std::ceil((L.charts[i].w - 3) * L.charts[i].du * dens) + 2 * pad; };
    auto H = [&](uint32_t i) { return (int)std::ceil((L.charts[i].h - 3) * L.charts[i].dw * dens) + 2 * pad; };
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
      if (cell[a] != cell[b]) return cell[a] < cell[b];
      return H(a) != H(b) ? H(a) > H(b) : a < b;
    });
    shelves.clear();
    int x = 0, y = 0, page = 0;
    for (uint32_t i : order) {
      const int cw = W(i), ch = (H(i) + 31) & ~31;  // so that the smaller copies start on a block as well
      if (shelves.empty() || shelves.back().cell != cell[i] || x + cw > kPage) {
        if (!shelves.empty()) y += shelves.back().h;
        if (y + ch > kPage) y = 0, page++;
        shelves.push_back({cell[i], y, page, ch, {}}), x = 0;
      }
      spot[i] = {x + pad, y + pad, page}, x += cw, shelves.back().charts.push_back(i);
    }
    wallPages = page + 1;
    if (wallPages <= std::max(1, (int)std::ceil(S.o.frozen * 1.18e6 / (double(kPage) * kPage)))) break;
  }
  I.dens = dens, I.pages = wallPages + 5, I.groundDens = kPage / w.groundLight;
  // --- the texture
  glGenTextures(1, &I.tex);
  glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, I.tex);
  constexpr GLenum kBc1 = 0x83F0;
  while (glGetError() != GL_NO_ERROR) {}
  for (int m = 0; m < kMips; m++) {
    const int s = kPage >> m;
    glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY, m, kBc1, s, s, I.pages, 0, GLsizei(size_t(s) * s / 2 * I.pages), nullptr);
  }
  if (GLenum e = glGetError()) {
    iceFree(), I.broken = true;
    S.o.frozen = 0;
    fprintf(stderr, "frozen: no room or no compressed textures (%x)\n", e);
    return;
  }
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, kMips - 1);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  GLfloat aniso = 1;
  glGetFloatv(0x84FF, &aniso);
  const char* gpu = (const char*)glGetString(GL_RENDERER);
  if (glGetError() == GL_NO_ERROR && aniso > 1 && !(gpu && (strstr(gpu, "llvmpipe") || strstr(gpu, "softpipe")))) glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, std::min(8.f, aniso));
  // --- the pieces of wall
  struct BakeVtx {
    RealVtx v;
    float a[2];
  };
  std::vector<BakeVtx> bv;
  bv.reserve(L.charts.size() * 6);
  std::vector<int> firstOf(L.charts.size());
  for (size_t i = 0; i < L.charts.size(); i++) {
    const Chart& c = L.charts[i];
    const RealSkin s(w, L, c);
    firstOf[i] = (int)bv.size();
    const double A = (c.w - 3) * c.du, B = (c.h - 3) * c.dw, m = pad / dens;
    BakeVtx q[4];
    for (int k = 0; k < 4; k++) {
      const double a = k == 1 || k == 2 ? A + m : -m, b = k > 1 ? B + m : -m;
      q[k].v = s.at(s.F.n * s.F.d + c.U * (c.u0 + a) + c.W * (c.w0 + b));
      q[k].a[0] = float(spot[i].x + a * dens), q[k].a[1] = float(spot[i].y + b * dens);
    }
    for (int k : {0, 1, 2, 0, 2, 3}) bv.push_back(q[k]);
  }
  GLuint vao, vbo, pbo;
  glGenVertexArrays(1, &vao), glGenBuffers(1, &vbo), glGenBuffers(1, &pbo);
  glBindVertexArray(vao), glBindBuffer(GL_ARRAY_BUFFER, vbo);
  {  // sorted the way the shelves are drawn
    std::vector<BakeVtx> o;
    o.reserve(bv.size());
    for (auto& s : shelves)
      for (uint32_t i : s.charts) o.insert(o.end(), bv.begin() + firstOf[i], bv.begin() + firstOf[i] + 6);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(o.size() * sizeof(BakeVtx)), o.data(), GL_STATIC_DRAW);
  }
  auto at = [&](int i, int n, GLenum type, bool norm_, size_t o) { glEnableVertexAttribArray(i), glVertexAttribPointer(i, n, type, norm_, sizeof(BakeVtx), (void*)o); };
  at(0, 3, GL_FLOAT, false, offsetof(RealVtx, p)), at(1, 2, GL_FLOAT, false, offsetof(RealVtx, uv)), at(2, 2, GL_FLOAT, false, offsetof(RealVtx, lm)), at(3, 4, GL_FLOAT, false, offsetof(RealVtx, edge));
  at(4, 3, GL_BYTE, true, offsetof(RealVtx, n)), at(6, 3, GL_BYTE, true, offsetof(RealVtx, t)), at(7, 4, GL_UNSIGNED_BYTE, true, offsetof(RealVtx, c)), at(8, 4, GL_UNSIGNED_BYTE, true, offsetof(RealVtx, m));
  at(5, 2, GL_FLOAT, false, offsetof(BakeVtx, a));
  // --- where it is painted and squeezed
  Tex paint[kMips], block[kMips];
  for (int m = 0; m < kMips; m++) paint[m] = tex(kPage >> m, kStrip >> m, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false), block[m] = tex(kPage >> m >> 2, std::max(1, kStrip >> m >> 2), GL_RG32UI, GL_RG_INTEGER, GL_UNSIGNED_INT, nullptr, false, false);
  GLuint fbo;
  glGenFramebuffers(1, &fbo);
  // The settings of the most expensive picture, only for now.
  const HdOptions mine = S.o;
  const FrameData frame = S.fr;
  const V3 eye = S.eye;
  S.o.shadows = 4, S.o.shadowSize = 4096, S.o.fine = 3, S.o.displacement = 3;
  S.fr.o1[0] = 4, S.fr.o1[1] = 56, S.fr.o4[0] = 1, S.fr.o4[2] = 1, S.fr.o4[3] = 3, S.fr.smr[2] = 1 / 4096.f, S.fr.smr[3] = 1;
  int passes = clampv(S.o.frozenPasses, 1, 32);
  const bool hurry = !std::getenv("FPV_FROZEN");
  const double tStart = now(), limit = 12;  // seconds; a slow graphics card gets fewer layers instead of a long wait
  double done = 0, all_ = 0;
  auto pace = [&](double part) {
    done += part;
    if (!hurry) return;
    glFinish();
    const double used = now() - tStart, each = used / std::max(1e-9, done), left = (limit - used) / std::max(1e-9, all_ - done);
    if (left < each * .9) passes = std::max(1, passes * 3 / 4);
  };
  auto common = [&](Prog& p, GLuint l, GLuint way) {
    p.use();
    glActiveTexture(GL_TEXTURE0 + 0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.colour), glUniform1i(p.at("rA"), 0);
    glActiveTexture(GL_TEXTURE0 + 1), glBindTexture(GL_TEXTURE_2D_ARRAY, R.relief), glUniform1i(p.at("rN"), 1);
    p.tex("rL", 2, l), p.tex("rW", 3, way), p.tex("rSky", 14, R.pano.id), p.f("rTurn", R.turn);
    glUniform3fv(p.at("rMean"), 13, R.mean[0]), glUniform1fv(p.at("TL"), 13, R.tile);
    p.f("rWear", R.wear), p.f("rDado", R.dado), p.f("rAshlar", S.world->hewn ? 1.f : 0.f);
  };
  auto light = [&](V3 mid) {  // the shadow map of this neighbourhood
    S.eye = mid;
    shadows({0, 0, 0});
    S.fr.eye[0] = (float)mid.x, S.fr.eye[1] = (float)mid.y, S.fr.eye[2] = (float)mid.z;
  };
  auto begin = [&](int h) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, paint[0].id, 0);
    const GLenum one = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &one), glReadBuffer(GL_COLOR_ATTACHMENT0);
    glViewport(0, 0, kPage, h);
    glDisable(GL_DEPTH_TEST), glDisable(GL_CULL_FACE), glDepthMask(false), glColorMask(true, true, true, true);
  };
  auto keep = [&](int y, int page, int h) {  // paint[0], h rows of it, goes to its place in every size
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    for (int m = 1; m < kMips; m++) {
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, paint[m].id, 0);
      glViewport(0, 0, paint[m].w, std::max(1, h >> m));
      I.half.use(), I.half.tex("uTex", 0, paint[m - 1].id), full();
    }
    for (int m = 0; m < kMips; m++) {
      const int bw = block[m].w, bh = std::max(1, (h >> m) / 4);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, block[m].id, 0);
      glViewport(0, 0, bw, bh);
      I.squeeze.use(), I.squeeze.tex("uTex", 0, paint[m].id), I.squeeze.f("div", 1.f / passes), full();
      glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo);
      glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr(bw) * bh * 8, nullptr, GL_STREAM_COPY);
      glReadPixels(0, 0, bw, bh, GL_RG_INTEGER, GL_UNSIGNED_INT, nullptr);
      glBindBuffer(GL_PIXEL_PACK_BUFFER, 0), glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);
      glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, I.tex);
      glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY, m, 0, (y >> m), page, bw * 4, bh * 4, 1, kBc1, bw * bh * 8, nullptr);
      glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    }
  };
  auto run = [&](auto draw) {  // laid over each other until the grain of the soft shadows is gone
    glEnable(GL_BLEND), glBlendFunc(GL_ONE, GL_ONE);
    for (int k = 0; k < passes; k++) {
      S.fr.peye[3] = (float)k;
      sendFrame();
      draw();
    }
  };
  // For tests without a graphics card: the finished texture is kept in a file.
  const char* keepDir = std::getenv("FPV_FROZEN_DIR");
  const std::string keepFile = keepDir ? std::string(keepDir) + "/" + w.id + "-" + std::to_string(S.o.frozen) + "-" + std::to_string(I.pages) + ".ice" : "";
  auto file = [&](bool write) {
    FILE* f = keepFile.empty() ? nullptr : fopen(keepFile.c_str(), write ? "wb" : "rb");
    if (!f) return false;
    bool ok = true;
    glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, I.tex);
    for (int m = 0; m < kMips && ok; m++) {
      const int q = kPage >> m;
      std::vector<uint8_t> b(size_t(q) * q / 2 * I.pages);
      if (write) glGetCompressedTexImage(GL_TEXTURE_2D_ARRAY, m, b.data());
      ok = (write ? fwrite(b.data(), 1, b.size(), f) : fread(b.data(), 1, b.size(), f)) == b.size();
      if (!write && ok) glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY, m, 0, 0, 0, q, q, I.pages, kBc1, GLsizei(b.size()), b.data());
    }
    fclose(f);
    return ok;
  };
  if (!file(false)) {
  for (auto& s : shelves) all_ += s.h;
  all_ += 5 * kPage;
  int firstV = 0;
  static const double only = std::getenv("FPV_FROZEN_NEAR") ? atof(std::getenv("FPV_FROZEN_NEAR")) : 1e9;  // for tests without a graphics card
  auto skip = [&](double x, double y) { return std::hypot(x - eye.x, y - eye.y) > only; };
  std::pair<int, int> lit{1 << 30, 0};
  for (auto& s : shelves) {
    if (skip((s.cell.first + .5) * kCell, (s.cell.second + .5) * kCell)) {
      firstV += (int)s.charts.size() * 6;
      continue;
    }
    if (s.cell != lit) {
      lit = s.cell;
      const double x = (s.cell.first + .5) * kCell, y = (s.cell.second + .5) * kCell;
      light({x, y, w.ground(x, y) + 2});
    }
    bindShared();
    for (int y = 0; y < s.h; y += kStrip) {
      const int h = std::min(kStrip, s.h - y);
      begin(h);
      glClearColor(0, 0, 0, 0), glClear(GL_COLOR_BUFFER_BIT);
      run([&] {
        common(I.bake, R.light.id, R.way.id);
        I.bake.f("spot", 0.f, float(s.y + y), 1.f / kPage, 1.f / h);
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, firstV, (int)s.charts.size() * 6);
      });
      keep(s.y + y, s.page, h);
    }
    firstV += (int)s.charts.size() * 6;
    pace(s.h);
  }
  glCheck("walls");
  // --- the ground: four pages around the middle and one for all the land
  const double half = w.groundLight, rim = 8. / kPage, G = half * (1 + 0);
  for (int page = 0; page < 5; page++) {
    const bool all = page == 4;
    const double span = (all ? 2 * w.terrain.half : G) / (all ? 1 : 1 - 2 * rim), x0 = all ? -w.terrain.half : (page & 1 ? 0 : -G) - span * rim, y0 = all ? -w.terrain.half : (page & 2 ? 0 : -G) - span * rim;
    for (int y = 0; y < kPage; y += kStrip) {
      begin(kStrip);
      glClearColor(0, 0, 0, 0), glClear(GL_COLOR_BUFFER_BIT);
      const double yy = y0 + span * y / kPage, hh = span * kStrip / kPage;
      const int parts = all ? 1 : std::max(1, (int)std::ceil(span / 44));
      for (int p = 0; p < parts; p++) {
        const double cx = x0 + span * (p + .5) / parts;
        if (!all && skip(cx, yy + hh / 2)) continue;
        light({cx, yy + hh / 2, w.ground(cx, yy + hh / 2) + 2});
        bindShared(), begin(kStrip);
        glEnable(GL_SCISSOR_TEST), glScissor(kPage * p / parts, 0, kPage * (p + 1) / parts - kPage * p / parts, kStrip);
        run([&] {
          common(I.bakeGround, R.gLight.id, R.gWay.id);
          I.bakeGround.tex("rCover", 15, R.cover.id), I.bakeGround.f("rGl", (float)w.groundLight), I.bakeGround.f("rLush", w.snowZ < 1e8 ? -(float)w.lush : (float)w.lush), glUniform3fv(I.bakeGround.at("rEdge"), 1, R.edge);
          I.bakeGround.f("spot", (float)x0, (float)yy, float(1 / span), float(1 / hh));
          for (auto& b : S.ground)
            if (b.n && b.hi.x > x0 && b.lo.x < x0 + span && b.hi.y > yy && b.lo.y < yy + hh) glBindVertexArray(b.vao), glDrawArrays(GL_TRIANGLES, 0, b.n);
        });
        glDisable(GL_SCISSOR_TEST);
      }
      keep(y, wallPages + page, kStrip);
      pace(kStrip);
    }
  }
  glCheck("ground");
  file(true);
  }
  S.o = mine, S.fr = frame, S.eye = eye;
  S.smOk[0] = S.smOk[1] = false;
  glDeleteVertexArrays(1, &vao), glDeleteBuffers(1, &vbo), glDeleteBuffers(1, &pbo), glDeleteFramebuffers(1, &fbo);
  for (int m = 0; m < kMips; m++) drop(paint[m]), drop(block[m]);
  // --- the shapes with their place in the texture; pieces that stand out carry their light in their corners
  struct IceVtx {
    float p[3], uv[2];
    uint16_t a[2];
    uint8_t c[4], m[4];
  };
  const std::string dir = w.light + "/";
  const Picture lp = loadPicture(dir + "light.jpg"), wp = loadPicture(dir + "way.jpg");
  std::vector<IceVtx> iv(R.keep.v.size());
  auto root = [](double v) { return uint8_t(std::cbrt(clampv(v / 8, 0., 1.)) * 255 + .5); };
  const double sunC[3] = {3.23, 2.87, 2.05};
  for (size_t i = 0; i < iv.size(); i++) {
    const RealVtx& a = R.keep.v[i];
    IceVtx& o = iv[i];
    std::copy(a.p, a.p + 3, o.p), std::copy(a.uv, a.uv + 2, o.uv);
    const uint32_t ci = std::min<uint32_t>(uint32_t(a.m[2]) | uint32_t(a.m[3]) << 8, uint32_t(L.charts.size() - 1));
    const Chart& c = L.charts[ci];
    const Face& F = w.faces[c.face];
    const bool piece = a.m[1] == 255;
    const double u = (double(a.lm[0]) * L.w - c.x - 1.5) * c.du, v = (double(a.lm[1]) * L.h - c.y - 1.5) * c.dw;
    o.a[0] = uint16_t(clampv((spot[ci].x + u * dens) / kPage, 0., 1.) * 65535 + .5), o.a[1] = uint16_t(clampv((spot[ci].y + v * dens) / kPage, 0., 1.) * 65535 + .5);
    o.m[0] = a.m[0], o.m[1] = uint8_t(spot[ci].page), o.m[2] = piece ? 255 : 0, o.m[3] = 0, o.c[3] = 255;
    const V3 n = norm({a.n[0] / 127., a.n[1] / 127., a.n[2] / 127.});
    if (!piece && dot(n, F.n) > .999) {
      o.c[0] = o.c[1] = o.c[2] = root(1);
      continue;
    }
    double e[3] = {.4, .4, .4}, s = 1;
    if (lp && wp) {
      const size_t k = (size_t(clampv(int(a.lm[1] * lp.h), 0, lp.h - 1)) * lp.w + size_t(clampv(int(a.lm[0] * lp.w), 0, lp.w - 1))) * 3;
      for (int q = 0; q < 3; q++) e[q] = std::pow(lp.px[k + q] / 255., 3) * 3 + .012;
      if (wp.px.size() == lp.px.size()) s = clampv((wp.px[k + 2] / 255. - .07) / .88, 0., 1.);
      if (dot(F.n, w.theme.sun) <= 0) s = dot(n, w.theme.sun) > 0 && w.wear < 0 ? 1 : 0;
    }
    const double nl = std::max(0., dot(n, w.theme.sun)), n0 = std::max(0., dot(F.n, w.theme.sun));
    for (int q = 0; q < 3; q++) {
      const double now_ = e[q] * (.80 + .20 * n.z) + sunC[q] * s * nl;
      o.c[q] = piece ? root(now_ * lin(a.c[q])) : root(now_ / std::max(e[q] + sunC[q] * s * n0, 1e-3));
    }
  }
  glBindVertexArray(R.vao);
  glBindBuffer(GL_ARRAY_BUFFER, R.vbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(iv.size() * sizeof(IceVtx)), iv.data(), GL_STATIC_DRAW);
  for (int i = 0; i < 9; i++) glDisableVertexAttribArray(i);
  auto it = [&](int i, int n, GLenum type, bool norm_, size_t o) { glEnableVertexAttribArray(i), glVertexAttribPointer(i, n, type, norm_, sizeof(IceVtx), (void*)o); };
  it(0, 3, GL_FLOAT, false, 0), it(1, 2, GL_FLOAT, false, offsetof(IceVtx, uv)), it(2, 2, GL_UNSIGNED_SHORT, true, offsetof(IceVtx, a));
  it(7, 4, GL_UNSIGNED_BYTE, true, offsetof(IceVtx, c)), it(8, 4, GL_UNSIGNED_BYTE, true, offsetof(IceVtx, m));
  glBindVertexArray(0);
  R.keep = {}, R.keepL = {};
  // What only the painting needed.
  {  // the mountains far away still use a small copy
    std::vector<uint8_t> px(size_t(S.o.texSize / 4) * (S.o.texSize / 4) * 13 * 3);
    glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.relief);
    glPixelStorei(GL_PACK_ALIGNMENT, 1), glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glGetTexImage(GL_TEXTURE_2D_ARRAY, 2, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glDeleteTextures(1, &R.relief), glGenTextures(1, &R.relief), glBindTexture(GL_TEXTURE_2D_ARRAY, R.relief);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGB8, S.o.texSize / 4, S.o.texSize / 4, 13, 0, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    R.thin = true;
  }
  if (S.sm) glDeleteTextures(1, &S.sm), S.sm = 0, S.smSize = 0;
  sendFrame();
  glFinish();
  I.took = now() - t0;
  glCheck("end");
  fprintf(stderr, "frozen: %s, %d + 5 pages, walls %.0f and ground %.0f pixels per metre, %.0f MB, %.1f s\n", w.id.c_str(), wallPages, dens, I.groundDens, double(I.pages) * kPage * kPage / 2 * 1.33 / 1e6, I.took);
}
void frozenDraw() {
  auto common = [&](Prog& p, double dens) {
    p.use();
    glActiveTexture(GL_TEXTURE0 + 0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.colour), glUniform1i(p.at("rA"), 0);
    glActiveTexture(GL_TEXTURE0 + 1), glBindTexture(GL_TEXTURE_2D_ARRAY, I.tex), glUniform1i(p.at("uIce"), 1);
    glUniform3fv(p.at("rMean"), 13, R.mean[0]), glUniform1fv(p.at("TL"), 13, R.tile);
    p.f("fine_", (float)std::max(0., std::log2(S.o.texSize / 2.5 / dens)));  // the step of the photograph as coarse as the frozen picture
  };
  common(I.wall, I.dens);
  glEnable(GL_CULL_FACE);
  realWalls(S.full, true, reliefReach());
  glDisable(GL_CULL_FACE);
  if (R.tn) {
    I.thing.use(), I.thing.tex("uThing", 15, R.things.id);
    glBindVertexArray(R.tvao), glDrawArrays(GL_TRIANGLES, 0, R.tn);
  }
  common(I.ground, I.groundDens);
  I.ground.tex("rCover", 15, R.cover.id), I.ground.f("place", (float)S.world->groundLight, float(I.pages - 5), 8.f / I.page, (float)S.world->terrain.half);
  drawBufs(S.ground, S.full, true, false);
  realFar(R.far_);
}
}  // namespace
}  // namespace fpv
