// Nothing in a photographic map moves, not even the sun. So the most expensive picture of it is worked out once, when the map is loaded:
// the graphics card paints every wall and the ground with all relief, stains and soft shadows into one large texture, squeezes it to half a
// byte per pixel and keeps that. Afterwards a pixel is one look into it. Included by hd.cpp only.
namespace fpv::glsl {
// Places a piece of wall on its spot of the texture instead of in front of the camera.
inline const char* kFreezeV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec2 aUv;layout(location=2) in vec2 aL;layout(location=3) in vec4 aE;layout(location=4) in vec3 aN;layout(location=5) in vec3 aA;layout(location=6) in vec3 aT;layout(location=7) in vec4 aC;layout(location=8) in vec4 aM;
uniform vec4 spot;invariant gl_Position;out vec3 wp;out vec2 uv;out vec2 lm;out vec4 ed;out vec3 vn;out vec3 vt;flat out vec3 vc;flat out float vl;
void main(){wp=aP;uv=aUv;lm=aL;ed=aE;vn=aN;vt=aT;vc=aC.rgb;vl=floor(aM.x*255.+.5);gl_Position=vec4((aA.xy-spot.xy)*spot.zw*2.-1.,aA.z,1.);}
)";
inline const char* kFreezePaneV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec3 aN;layout(location=2) in vec3 aT;layout(location=3) in vec4 aUv;layout(location=4) in float aS;layout(location=5) in vec4 aE;layout(location=6) in vec3 aA;
uniform vec4 spot;invariant gl_Position;out vec3 wp;flat out vec3 vn;flat out vec3 vt;out vec4 uv;flat out float vs;flat out float ve;void main(){wp=aP;vn=aN;vt=aT;uv=aUv;vs=aS;ve=aE.x;gl_Position=vec4((aA.xy-spot.xy)*spot.zw*2.-1.,aA.z,1.);}
)";
inline const char* kFreezeGroundV = R"(
layout(location=0) in vec3 aP;layout(location=2) in vec3 aN;uniform vec4 spot;out vec3 wp;out vec3 vn;void main(){wp=aP;vn=aN;gl_Position=vec4((aP.xy-spot.xy)*spot.zw*2.-1.,0.,1.);}
)";
inline const char* kHalfF = R"(
in vec2 t;out vec4 o;uniform sampler2D uTex;
void main(){ivec2 p=ivec2(gl_FragCoord.xy)*2,m=textureSize(uTex,0)-1;o=(texelFetch(uTex,min(p,m),0)+texelFetch(uTex,min(p+ivec2(1,0),m),0)+texelFetch(uTex,min(p+ivec2(0,1),m),0)+texelFetch(uTex,min(p+1,m),0))*.25;}
)";
// How bright: four by four pixels become eight bytes (RGTC, which every OpenGL 3.3 has) with fine steps in the dark, spread by the cube
// root the way the eye does. Which colour: two shares of the sum, for four by four pixels at once. BC1 would show red and green spots.
inline const char* kSqueezeF = R"(
in vec2 t;out uvec2 o;uniform sampler2D uTex;uniform float div;
void main(){ivec2 b=ivec2(gl_FragCoord.xy)*4;float c[16];float lo=1.,hi=0.;
 for(int i=0;i<16;i++){c[i]=pow(clamp(lum(texelFetch(uTex,b+ivec2(i&3,i>>2),0).rgb)*div/4.,0.,1.),1./3.);lo=min(lo,c[i]);hi=max(hi,c[i]);}
 uint A=uint(hi*255.+.5),B=uint(lo*255.+.5);o=uvec2(A|B<<8,0u);if(A==B)return;
 float l=float(B)/255.,r=float(A-B)/255.;
 for(int i=0;i<16;i++){int q=int(clamp((c[i]-l)/r,0.,1.)*7.+.5);uint v=q==7?0u:q==0?1u:uint(8-q);int at=16+3*i;
  if(at<32){o.x|=v<<uint(at);if(at>29)o.y|=v>>uint(32-at);}else o.y|=v<<uint(at-32);}
}
)";
inline const char* kToneF = R"(
in vec2 t;out vec4 o;uniform sampler2D uTex;uniform float from;
void main(){vec3 c=texelFetch(uTex,ivec2(gl_FragCoord.xy-vec2(0.,from)),0).rgb;float s=c.r+c.g+c.b;o=s>1e-6?vec4(c.r/s,c.b/s,0.,1.):vec4(1./3.,1./3.,0.,1.);}
)";
// While flying.
inline const char* kFrozenSky = R"(
uniform sampler2D rSky;uniform float rTurn;
vec3 skyAt(vec3 d,float l){float u=rTurn-atan(d.y,d.x)/(2.*PI),v=acos(clamp(d.z,-1.,1.))/PI*16./9.;vec3 c=textureLod(rSky,vec2(u,min(v,.93)),l).rgb;return c*c*4.;}
)";
inline const char* kFrozenV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec2 aUv;layout(location=2) in vec2 aA;layout(location=7) in vec4 aC;layout(location=8) in vec4 aM;
uniform float TL[13];out vec3 uv;out vec3 at_;out vec3 tint;flat out float own;flat out float pane;out vec3 v;out vec3 wp;out vec2 lm;
void main(){v=aP-eyeM();pane=aM.w;float l=floor(aM.x*255.+.5);uv=vec3(aUv/TL[int(l)],l);at_=vec3(aA,floor(aM.y*255.+.5));own=aM.z;wp=aP;lm=(aC.rg*256.+aC.ba)*(255./65535.);tint=aC.rgb;tint*=tint*tint*8.;if(pane>.3&&pane<.7)tint=vec3(1.);gl_ClipDistance[0]=aP.z-sun.w+.02;gl_Position=vp*vec4(turned(aP)-eye.xyz,1.);}
)";
inline const char* kFrozenF = R"(
in vec3 uv;in vec3 at_;in vec3 tint;flat in float own;flat in float pane;in vec3 v;in vec3 wp;in vec2 lm;uniform sampler2D rL;out vec4 o;uniform sampler2DArray rA;uniform vec3 rMean[13];uniform float fine_;
void main(){float d=length(v);vec3 c;vec2 dx=dFdx(uv.xy),dy=dFdy(uv.xy);
 if(own>.5)c=textureGrad(rA,uv,dx,dy).rgb/rMean[int(uv.z)];
 else{c=thaw(texture(uIce,at_,-.6).r,texture(uTone,at_).rg);float k=pane>.7?0.:sat(1.6-d*.13);
  if(pane>.3&&pane<.7){float wet=smoothstep(.565,.61,texture(uNoise,wp.xy*.052+.21).r*.7+texture(uNoise,wp.xy*.19+.37).r*.25),sky_=0.; // floors where the roof lets the rain in
   if(clip.x>.5){vec3 E=texture(rL,lm).rgb;E*=E*E*3.;sky_=sat(lum(E)*6.-.3);wet=street(wp.xy,.5)*sky_;c+=gleam(wp,-v/d,vec3(0.,0.,1.),wet);}
   if(wet>0.){k*=1.-wet;vec3 E=texture(rL,lm).rgb;E*=E*E*3.;vec3 R=v/d;R.z=abs(R.z);c+=mix(E*mix(.16,.8,lower(wp,R.z)),skyAt(R,1.5),sat(lum(E)*1.3-.25)*lower(wp,R.z))*(.03+.97*pow(1.-clamp(R.z,.02,1.),5.))*.89*wet;}}
  if(pane>.7){vec3 N=normalize(cross(dFdx(v),dFdy(v))),R=reflect(v/d,N);float fr=.045+.955*pow(1.-min(abs(dot(N,v))/d,1.),5.);c=c*(1.-fr)+skyAt(vec3(R.xy,abs(R.z)),1.5)*smoothstep(-.03,.10,R.z)*fr*1.15;} // the sky in a pane moves with the pilot, so it cannot be painted
if(k>0.){vec3 g=textureGrad(rA,uv,dx,dy).rgb/max(textureLod(rA,uv,fine_).rgb,.004);c*=mix(1.,clamp(lum(g),.55,1.7),k);}} // close by the photograph adds what the frozen picture is too coarse for
 o=vec4(c*tint,.5);}
)";
inline const char* kFrozenGroundV = R"(
layout(location=0) in vec3 aP;out vec3 wp;void main(){wp=aP;gl_ClipDistance[0]=aP.z-sun.w+.02;gl_Position=vp*vec4(turned(aP)-eye.xyz,1.);}
)";
inline const char* kFrozenGroundF = R"(
in vec3 wp;out vec4 o;uniform sampler2DArray rA;uniform sampler2D rCover;uniform vec4 place;uniform vec3 rMean[13];uniform float fine_,TL[13]; // half size, first page, texel, half size of all land
void main(){vec2 p=wp.xy;float d=length(eyeM()-wp);vec2 q=p/place.x;bool in_=max(abs(q.x),abs(q.y))<.998;vec2 dx=dFdx(p),dy=dFdy(p);vec3 c;
 if(in_){vec2 s=step(0.,q),f=(q+1.-s)*(1.-2.*place.z)+place.z;float e=(1.-2.*place.z)/place.x;vec3 a=vec3(f,place.y+s.x+s.y*2.);c=thaw(textureGrad(uIce,a,dx*e,dy*e).r,textureGrad(uTone,a,dx*e,dy*e).rg);}
 else{float e=.5/place.w;vec3 a=vec3(p*e+.5,place.y+4.);c=thaw(textureGrad(uIce,a,dx*e,dy*e).r,textureGrad(uTone,a,dx*e,dy*e).rg);}
 float k=sat(1.5-d*.055);vec4 w=in_?textureLod(rCover,p/terr.x*.5+.5,0.):vec4(0.);
 if(w.a>.3||clip.x>.5){float wet=smoothstep(.45,.62,w.a+.25*(texture(uNoise,p*.13+.2).r-.5)-.06*(1.-w.a))*sat(1.-w.z*2.);if(clip.x>.5)wet=max(wet,sat(1.-w.z*1.6)*street(p,.5));vec3 V=(eyeM()-wp)/d,R=reflect(-V,vec3(0.,0.,1.)); // the sky in a puddle moves with the pilot
  if(clip.x>.5)c+=gleam(wp,V,vec3(0.,0.,1.),wet)*sat(1.-w.z*2.);
  if(wet>0.)c+=skyAt(R,1.35)*lower(wp,R.z)*(.022+.978*pow(1.-clamp(V.z,.02,1.),5.))*.92*wet;k*=1.-wet;}
 if(k>0.){int l=w.x>max(w.y,w.z)?11:w.y>w.z?10:12;vec2 u=(p+vec2(sin(p.y*.13)+sin(p.x*.053+p.y*.031),sin(p.x*.11+1.)+sin(p.y*.047-p.x*.037))*1.1)/TL[l];
  vec3 g=textureGrad(rA,vec3(u,l),dx/TL[l],dy/TL[l]).rgb;c*=mix(1.,clamp(lum(g)/max(lum(textureLod(rA,vec3(u,l),fine_).rgb),.004),.5,1.8),k);}
 o=vec4(c,.5);}
)";
inline const char* kFrozenThingF = R"(
in vec3 wp;in vec3 vn;in vec2 uv;in vec4 le;in float leaf;out vec4 o;uniform sampler2D uThing;
void main(){vec4 A=texture(uThing,uv);if(A.a<.42)discard;vec3 E=le.rgb*le.rgb*le.rgb*3.+.011*(1.-clip.x*.5),N=normalize(vn);float b=sat((le.a-.07)/.88);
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
  bool broken = false;
  Prog wall, ground, thing, bake, bakeGround, half, squeeze, tint, flat, paneFlat, pane;
} I;
struct Spot {
  int x = 0, y = 0, page = 0;
};
void iceFree() {
  if (R.ice) glDeleteTextures(1, &R.ice), glDeleteTextures(1, &R.tone);
  R.ice = R.tone = 0, I.uid = 0;
}
bool toFreeze() { return iceBudget() && !I.broken && !R.iced && R.keep.v.size() && S.photo == 1; }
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
      const std::string a = "vec3 V=eyeM()-wp;float d=length(V);V/=d;";
      const size_t q = s.find(a);
      if (q == std::string::npos) throw std::runtime_error("frozen: shader changed");
      return s.replace(q, a.size(), "vec3 V=normalize(vn);float d=4.;");
    };
    I.bake = link(VC + kFreezeV, C + kRealSun + kSigns + kRealLight + "#define FOOT\n" + still(kRealF));
    I.bakeGround = link(VC + kFreezeGroundV, C + kRealSun + kSigns + kRealLight + still(kRealGroundF));
    I.half = link(kFull, C + kHalfF), I.squeeze = link(kFull, C + kSqueezeF), I.tint = link(kFull, C + kToneF);
    I.flat = link(VC + kFreezeV, C + "void main(){}"), I.paneFlat = link(VC + kFreezePaneV, C + "void main(){}");
    std::string pf = kPaneF;  // without what a pane mirrors
    for (auto& [a, b] : std::vector<std::pair<std::string, std::string>>{{"V=normalize(eyeM()-wp)", "V=normalize(vn)"}, {"float fr=.045+.955*pow(1.-clamp(dot(n,V),0.,1.),5.);", "float fr=0.;"}, {"(fr*1.15+.03)", "0."}, {"o1.x>.5&&", "false&&"}}) {
      const size_t q = pf.find(a);
      if (q == std::string::npos) throw std::runtime_error("frozen: shader changed");
      pf.replace(q, a.size(), b);
    }
    I.pane = link(VC + kFreezePaneV, C + kRealSun + kRealLight + pf);
    I.wall = link(VC + kFrozenV, C + kThaw + kFrozenSky + kSigns + kFrozenF), I.ground = link(VC + kFrozenGroundV, C + kThaw + kFrozenSky + kSigns + kFrozenGroundF);
    I.thing = link(VC + kThingV, C + kFrozenThingF);
  }
  iceFree();
  I.uid = w.uid, I.budget = iceBudget();
  const RealLayout& L = R.keepL;
  const int kPage = I.page = I.budget <= 24 ? 2048 : 4096;
  // --- how fine: the budget in millions of pixels, shared by walls and ground
  double area = 0, longest = 1;
  for (auto& c : L.charts) area += ((c.w - 3) * c.du + .12) * ((c.h - 3) * c.dw + .12), longest = std::max(longest, std::max((c.w - 3) * c.du, (c.h - 3) * c.dw));
  GLint most = 256;
  glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &most);
  constexpr int pad = 6;
  double dens = std::min({50., std::sqrt(I.budget * 1e6 / area), (kPage - 2 * pad - 2) / longest});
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
    int first = 0, n = 0, pane = 0, panes = 0;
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
      const int cw = (W(i) + 3) & ~3, ch = (H(i) + 31) & ~31;  // so that the smaller copies start on a block as well
      if (shelves.empty() || shelves.back().cell != cell[i] || x + cw > kPage) {
        if (!shelves.empty()) y += shelves.back().h;
        if (y + ch > kPage) y = 0, page++;
        shelves.push_back({cell[i], y, page, ch, {}}), x = 0;
      }
      spot[i] = {x + pad, y + pad, page}, x += cw, shelves.back().charts.push_back(i);
    }
    wallPages = page + 1;
    if (wallPages <= std::max(1, (int)std::ceil(I.budget * 1.18e6 / (double(kPage) * kPage)))) break;
  }
  I.dens = dens, I.pages = wallPages + 5, I.groundDens = kPage / w.groundLight;
  R.iceDens = dens, R.iceGround = I.groundDens, R.icePage = kPage, R.icePages = I.pages;
  R.spots = std::make_shared<std::vector<IceSpot>>(spot.size());
  for (size_t i = 0; i < spot.size(); i++) (*R.spots)[i] = {float(spot[i].x), float(spot[i].y), spot[i].page, false};
  // --- the texture
  glGenTextures(1, &R.ice);
  glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.ice);
  constexpr GLenum kBc1 = GL_COMPRESSED_RED_RGTC1;
  while (glGetError() != GL_NO_ERROR) {}
  for (int m = 0; m < kMips; m++) {
    const int s = kPage >> m;
    glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY, m, kBc1, s, s, I.pages, 0, GLsizei(size_t(s) * s / 2 * I.pages), nullptr);
  }
  glGenTextures(1, &R.tone), glBindTexture(GL_TEXTURE_2D_ARRAY, R.tone);
  for (int m = 2; m < kMips; m++) glTexImage3D(GL_TEXTURE_2D_ARRAY, m - 2, GL_RG8, kPage >> m, kPage >> m, I.pages, 0, GL_RG, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, kMips - 3);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D_ARRAY, R.ice);
  if (GLenum e = glGetError()) {
    iceFree(), I.broken = R.noIce = true;
    S.o.frozen = 0;
    fprintf(stderr, "frozen: no room (%x)\n", e);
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
    float a[3];
  };
  struct BakePane {
    GlassVtx g;
    float a[3];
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
      q[k].a[0] = float(spot[i].x + a * dens), q[k].a[1] = float(spot[i].y + b * dens), q[k].a[2] = 0;
    }
    for (int k : {0, 1, 2, 0, 2, 3}) bv.push_back(q[k]);
  }
  // Everything that stands out of a wall is painted onto it as well. Far away nobody misses the shape.
  std::vector<std::vector<BakeVtx>> onto(L.charts.size());
  std::vector<std::vector<BakePane>> panes(L.charts.size());
  std::vector<char> isPane(L.charts.size(), 0);
  auto place = [&](size_t i, const float* p, float* a) {
    const Chart& c = L.charts[i];
    const Face& F = w.faces[c.face];
    const V3 q{p[0], p[1], p[2]};
    const double u = dot(q, c.U) - c.u0, v = dot(q, c.W) - c.w0, h = dot(q, F.n) - F.d, m = pad / dens;
    a[0] = float(spot[i].x + u * dens), a[1] = float(spot[i].y + v * dens), a[2] = float(-clampv(h * 2, 0., .99));
    return u > -m && v > -m && u < (c.w - 3) * c.du + m && v < (c.h - 3) * c.dw + m && h > .001 && h < .4;
  };
  for (auto& cell_ : R.cells)
    for (int k = cell_.first; k + 2 < cell_.first + cell_.n; k += 3) {
      const RealVtx* t = &R.keep.v[size_t(k)];
      if (t->m[1] != 255) continue;
      const size_t i = size_t(t->m[2]) | size_t(t->m[3]) << 8;
      if (i >= L.charts.size()) continue;
      const V3 n = w.faces[L.charts[i].face].n;
      if (t->n[0] * n.x + t->n[1] * n.y + t->n[2] * n.z < 30) continue;
      BakeVtx b[3];
      bool in = true;
      for (int q = 0; q < 3; q++) b[q].v = t[q], in = place(i, t[q].p, b[q].a) && in;
      if (in) onto[i].insert(onto[i].end(), b, b + 3);
    }
  for (auto& g : R.keep.glass) {
    BakePane b;
    b.g = g;
    if (place(size_t(g.chart), g.p, b.a)) panes[size_t(g.chart)].push_back(b), isPane[size_t(g.chart)] = 1;
  }
  for (auto& p : panes)
    if (p.size() % 3) p.clear();
  GLuint vao, vbo, pbo, pvao, pvbo, deep;
  glGenVertexArrays(1, &pvao), glGenBuffers(1, &pvbo), glGenRenderbuffers(1, &deep);
  glBindRenderbuffer(GL_RENDERBUFFER, deep), glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, kPage, kStrip), glBindRenderbuffer(GL_RENDERBUFFER, 0);
  glGenVertexArrays(1, &vao), glGenBuffers(1, &vbo), glGenBuffers(1, &pbo);
  glBindVertexArray(vao), glBindBuffer(GL_ARRAY_BUFFER, vbo);
  {  // sorted the way the shelves are drawn
    std::vector<BakeVtx> o;
    o.reserve(bv.size());
    std::vector<BakePane> g;
    for (auto& s : shelves) {
      s.first = (int)o.size(), s.pane = (int)g.size();
      for (uint32_t i : s.charts) o.insert(o.end(), bv.begin() + firstOf[i], bv.begin() + firstOf[i] + 6), o.insert(o.end(), onto[i].begin(), onto[i].end()), g.insert(g.end(), panes[i].begin(), panes[i].end());
      s.n = (int)o.size() - s.first, s.panes = (int)g.size() - s.pane;
    }
    glBindVertexArray(pvao), glBindBuffer(GL_ARRAY_BUFFER, pvbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(g.size() * sizeof(BakePane)), g.data(), GL_STATIC_DRAW);
    paneAttribs(sizeof(BakePane));
    glEnableVertexAttribArray(6), glVertexAttribPointer(6, 3, GL_FLOAT, false, sizeof(BakePane), (void*)offsetof(BakePane, a));
    glBindVertexArray(vao), glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(o.size() * sizeof(BakeVtx)), o.data(), GL_STATIC_DRAW);
  }
  auto at = [&](int i, int n, GLenum type, bool norm_, size_t o) { glEnableVertexAttribArray(i), glVertexAttribPointer(i, n, type, norm_, sizeof(BakeVtx), (void*)o); };
  at(0, 3, GL_FLOAT, false, offsetof(RealVtx, p)), at(1, 2, GL_FLOAT, false, offsetof(RealVtx, uv)), at(2, 2, GL_FLOAT, false, offsetof(RealVtx, lm)), at(3, 4, GL_FLOAT, false, offsetof(RealVtx, edge));
  at(4, 3, GL_BYTE, true, offsetof(RealVtx, n)), at(6, 3, GL_BYTE, true, offsetof(RealVtx, t)), at(7, 4, GL_UNSIGNED_BYTE, true, offsetof(RealVtx, c)), at(8, 4, GL_UNSIGNED_BYTE, true, offsetof(RealVtx, m));
  at(5, 3, GL_FLOAT, false, offsetof(BakeVtx, a));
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
    done += part, loadStep(done / all_);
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
    glUniform1i(p.at("nTex"), 30), glUniform1i(p.at("nN"), 0);  // what the water mirrors moves with the pilot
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
    glBindFramebuffer(GL_FRAMEBUFFER, fbo), glDisable(GL_DEPTH_TEST), glDepthMask(false);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);
    for (int m = 1; m < kMips; m++) {
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, paint[m].id, 0);
      glViewport(0, 0, paint[m].w, std::max(1, h >> m));
      I.half.use(), I.half.tex("uTex", 0, paint[m - 1].id), full();
    }
    for (int m = 2; m < kMips; m++) {
      glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, R.tone, m - 2, page);
      glViewport(0, y >> m, kPage >> m, h >> m);
      I.tint.use(), I.tint.tex("uTex", 0, paint[m].id), I.tint.f("from", float(y >> m)), full();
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
      glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.ice);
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
  const std::string keepFile = keepDir ? std::string(keepDir) + "/" + w.id + "-" + std::to_string(I.budget) + "-" + std::to_string(I.pages) + ".ice" : "";
  auto file = [&](bool write) {
    FILE* f = keepFile.empty() ? nullptr : fopen(keepFile.c_str(), write ? "wb" : "rb");
    if (!f) return false;
    bool ok = true;
    glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.ice);
    for (int m = 0; m < kMips && ok; m++) {
      const int q = kPage >> m;
      std::vector<uint8_t> b(size_t(q) * q / 2 * I.pages);
      if (write) glGetCompressedTexImage(GL_TEXTURE_2D_ARRAY, m, b.data());
      ok = (write ? fwrite(b.data(), 1, b.size(), f) : fread(b.data(), 1, b.size(), f)) == b.size();
      if (!write && ok) glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY, m, 0, 0, 0, q, q, I.pages, kBc1, GLsizei(b.size()), b.data());
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, R.tone), glPixelStorei(GL_PACK_ALIGNMENT, 1), glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int m = 2; m < kMips && ok; m++) {
      const int q = kPage >> m;
      std::vector<uint8_t> b(size_t(q) * q * 2 * I.pages);
      if (write) glGetTexImage(GL_TEXTURE_2D_ARRAY, m - 2, GL_RG, GL_UNSIGNED_BYTE, b.data());
      ok = (write ? fwrite(b.data(), 1, b.size(), f) : fread(b.data(), 1, b.size(), f)) == b.size();
      if (!write && ok) glTexSubImage3D(GL_TEXTURE_2D_ARRAY, m - 2, 0, 0, 0, q, q, I.pages, GL_RG, GL_UNSIGNED_BYTE, b.data());
    }
    fclose(f);
    return ok;
  };
  if (!file(false)) {
  for (auto& s : shelves) all_ += s.h;
  all_ += 5 * kPage;
  static const double only = std::getenv("FPV_FROZEN_NEAR") ? atof(std::getenv("FPV_FROZEN_NEAR")) : 1e9;  // for tests without a graphics card
  auto skip = [&](double x, double y) { return std::hypot(x - eye.x, y - eye.y) > only; };
  std::pair<int, int> lit{1 << 30, 0};
  for (auto& s : shelves) {
    if (skip((s.cell.first + .5) * kCell, (s.cell.second + .5) * kCell)) continue;
    if (s.cell != lit) {
      lit = s.cell;
      const double x = (s.cell.first + .5) * kCell, y = (s.cell.second + .5) * kCell;
      light({x, y, w.ground(x, y) + 2});
    }
    bindShared();
    for (int y = 0; y < s.h; y += kStrip) {
      const int h = std::min(kStrip, s.h - y);
      begin(h);
      const float sp[4] = {0.f, float(s.y + y), 1.f / kPage, 1.f / h};
      auto draw = [&](Prog& p, GLuint va, int first, int n) {
        if (n) p.f("spot", sp[0], sp[1], sp[2], sp[3]), glBindVertexArray(va), glDrawArrays(GL_TRIANGLES, first, n);
      };
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, deep);
      glDepthMask(true), glEnable(GL_DEPTH_TEST), glDepthFunc(GL_LEQUAL);
      glClearColor(0, 0, 0, 0), glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      I.flat.use(), draw(I.flat, vao, s.first, s.n);  // first what lies on top
      I.paneFlat.use(), draw(I.paneFlat, pvao, s.pane, s.panes);
      glClear(GL_COLOR_BUFFER_BIT), glDepthMask(false), glDepthFunc(GL_EQUAL);
      run([&] {
        common(I.bake, R.light.id, R.way.id);
        draw(I.bake, vao, s.first, s.n);
        I.pane.use(), I.pane.tex("rSky", 14, R.pano.id), I.pane.f("rTurn", R.turn), glUniform3fv(I.pane.at("rEdge"), 1, R.edge);
        draw(I.pane, pvao, s.pane, s.panes);
      });
      keep(s.y + y, s.page, h);
    }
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
  glDepthFunc(GL_LEQUAL);
  glDeleteVertexArrays(1, &pvao), glDeleteBuffers(1, &pvbo), glDeleteRenderbuffers(1, &deep);
  glDeleteVertexArrays(1, &vao), glDeleteBuffers(1, &vbo), glDeleteBuffers(1, &pbo), glDeleteFramebuffers(1, &fbo);
  for (int m = 0; m < kMips; m++) drop(paint[m]), drop(block[m]);
  for (size_t i = 0; i < isPane.size(); i++) (*R.spots)[i].pane = isPane[i];
  auto told = [&] {
    I.took = now() - t0;
    fprintf(stderr, "frozen: %s, %d + 5 pages, walls %.0f and ground %.0f pixels per metre, %.0f MB, %.1f s\n", w.id.c_str(), wallPages, dens, I.groundDens, double(I.pages) * kPage * kPage * (.5 * 1.33 + .125 * 1.25) / 1e6, I.took);
  };
  if (!S.o.frozen) {  // only the mirrors look into it
    R.keep = {}, R.keepL = {};
    if (S.sm) glDeleteTextures(1, &S.sm), S.sm = 0, S.smSize = 0;
    sendFrame();
    return told();
  }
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
  const double sunC[3] = {w.theme.sunLight.x, w.theme.sunLight.y, w.theme.sunLight.z};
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
    o.m[0] = a.m[0], o.m[1] = uint8_t(spot[ci].page), o.m[2] = piece ? 255 : 0, o.m[3] = !piece && isPane[ci] ? 255 : 0, o.c[3] = 255;
    const V3 n = norm({a.n[0] / 127., a.n[1] / 127., a.n[2] / 127.});
    if (!piece && dot(n, F.n) > .999) {
      o.c[0] = o.c[1] = o.c[2] = root(1);
      if (a.m[0] == 1 && F.n.z > .5 && (w.photoTrees || w.theme.night) && !isPane[ci]) {  // may be wet: the place in the light picture instead of a tint
        o.m[3] = 128;
        for (int q = 0; q < 2; q++) {
          const int at_ = int(clampv(double(a.lm[q]), 0., 1.) * 65535 + .5);
          o.c[q] = uint8_t(at_ >> 8), o.c[q + 2] = uint8_t(at_);
        }
      }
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
  glCheck("end");
  told();
}
void frozenDraw() {
  const AboveWater above;
  signsFrame();
  auto common = [&](Prog& p, double dens) {
    p.use();
    glActiveTexture(GL_TEXTURE0 + 0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.colour), glUniform1i(p.at("rA"), 0);
    glActiveTexture(GL_TEXTURE0 + 1), glBindTexture(GL_TEXTURE_2D_ARRAY, R.ice), glUniform1i(p.at("uIce"), 1);
    glActiveTexture(GL_TEXTURE0 + 2), glBindTexture(GL_TEXTURE_2D_ARRAY, R.tone), glUniform1i(p.at("uTone"), 2);
    p.tex("rSky", 14, R.pano.id), p.f("rTurn", R.turn);
    glUniform3fv(p.at("rMean"), 13, R.mean[0]), glUniform1fv(p.at("TL"), 13, R.tile);
    signsTell(p);
    p.f("fine_", (float)std::max(0., std::log2(S.o.texSize / 2.5 / dens)));  // the step of the photograph as coarse as the frozen picture
  };
  common(I.wall, I.dens), I.wall.tex("rL", 3, R.light.id);
  glEnable(GL_CULL_FACE);
  realWalls(S.full, true, reliefReach());
  glDisable(GL_CULL_FACE);
  if (R.tn) {
    I.thing.use(), I.thing.tex("uThing", 15, R.things.id);
    glBindVertexArray(R.tvao), glDrawArrays(GL_TRIANGLES, 0, R.tn);
  }
  common(I.ground, I.groundDens);
  I.ground.tex("rCover", 15, R.cover.id), I.ground.f("place", (float)S.world->groundLight, float(I.pages - 5), 8.f / I.page, (float)S.world->terrain.half);
  drawBufs(S.ground, S.full, true, mirrored());
  realFar(R.far_);
}
}  // namespace
}  // namespace fpv
