// Draws what the HD pack brings: sharper surfaces, a finer sky, and real trees and plants in place of the grown ones, at the same
// places and of the same size. Included by hd.cpp only, after hd_real.h.
#include "pack.h"
#include "trim.h"
namespace fpv::glsl {
// uFar.x > .5: one upright picture instead of a model, seen from the nearest of eight sides.
inline const char* kGroveV = R"(
layout(location=0) in vec4 aP;layout(location=1) in vec4 aN;layout(location=2) in vec2 aUv;layout(location=3) in vec4 aE;
layout(location=6) in vec4 iP;layout(location=7) in vec4 iS;layout(location=8) in vec4 iC;layout(location=9) in vec4 iE;
uniform float depthPass,uUnit;uniform mat4 lm;uniform vec4 uFar;
out vec3 wp;out vec3 vn;out vec2 uv;out vec4 vc;out vec4 ve;out vec3 vk;
void main(){float c=cos(iP.w),s=sin(iP.w);mat2 R=mat2(c,s,-s,c);vec3 p,n;float leaf=aP.w,sway=aE.y,ao=aE.x;uv=aUv;
 if(uFar.x>.5){vec2 q=vec2(gl_VertexID%2,gl_VertexID/2);vec2 e=normalize(eye.xy-iP.xy+1e-4);float a=floor(mod(atan(e.y,e.x)-iP.w,6.28319)/.785398+.5);
  p=vec3(vec2(-e.y,e.x)*(q.x*2.-1.)*uFar.z*iS.x,(q.y*2.-1.)*uFar.w*iS.y*.53+uFar.w*.5*iS.y);n=vec3(e,.35);uv=vec2((mod(a,8.)+mix(.01,.99,q.x))/8.,uFar.y+mix(.99,.01,q.y)/8.);leaf=2.;sway=.1*q.y;ao=mix(.22,.72,q.y);}
 else{p=aP.xyz*uUnit*vec3(iS.x,iS.x,iS.y);p.xy=R*p.xy;p.z-=(1.-leaf)*(1.-smoothstep(0.,.08,p.z))*min(iS.w*.07,.6);n=vec3(R*(aN.xy/iS.x),aN.z/iS.y);}
 float t=eye.w,ph=iS.z*6.28;vec2 w=vec2(sin(t*1.1+ph+iP.x*.05),cos(t*.9+ph+iP.y*.05))*.5+vec2(sin(t*2.7+ph),0.)*.2;
 p.xy+=w*o3.y*sway*sway*min(iS.w*.05,.4);p+=min(leaf,1.)*sway*o3.y*.012*sin(t*vec3(4.1,3.7,5.3)+p.yzx*3.+ph);
 wp=iP.xyz+p;vn=normalize(n);vc=vec4(iC.rgb,leaf);ve=iE;vk=vec3(ao,iC.a,iS.z);
 if(depthPass>.5){gl_Position=lm*vec4(wp,1.);return;}
 vec3 q=wp;if(o3.z>.5)q.z=2.*sun.w-q.z;gl_Position=vp*vec4(q-eye.xyz,1.);}
)";
inline const char* kGroveCut = R"(
uniform sampler2D uC,uS;
bool gone(vec2 uv,float a){vec2 fx=fwidth(uv)*float(textureSize(uC,0).x);float l=max(log2(max(max(fx.x,fx.y),1.)),0.); // far away a crown is a cloud of single dots, not a solid lump
 return a*(1.+l*.06)<mix(.42,.10+.74*igt(gl_FragCoord.xy+l*7.),sat(l*.5-.3));}
)";
inline const char* kGroveDepthF = R"(
in vec2 uv;void main(){if(gone(uv,texture(uC,uv).a))discard;}
)";
inline const char* kGroveF = R"(
in vec3 wp;in vec3 vn;in vec2 uv;in vec4 vc;in vec4 ve;in vec3 vk;out vec4 o;uniform vec3 uMean;
void main(){float h=jig()/6.2832;if(vk.y>=0.?h>vk.y:h<=-vk.y)discard; // two levels of detail share the pixels while one follows the other
 if(o3.z>.5&&wp.z<sun.w-.02)discard;
 vec4 A=texture(uC,uv);if(gone(uv,A.a))discard;
 vec3 Q=eye.xyz;if(o3.z>.5)Q.z=2.*sun.w-Q.z;vec3 V=normalize(Q-wp),N=normalize(vn),n=N,alb=A.rgb;float leaf=step(.5,vc.w),ao=vk.x;
 vec3 px=dFdx(wp),py=dFdy(wp);vec2 ux=dFdx(uv),uy=dFdy(uv);vec3 T=px*uy.y-py*ux.y,B=py*ux.x-px*uy.x;float dt=ux.x*uy.y-uy.x*ux.y;
 if(abs(dt)>1e-14){T=normalize(T*sign(dt)-N*dot(T*sign(dt),N)+1e-6);B=-normalize(B*sign(dt)-N*dot(B*sign(dt),N)+1e-6);vec2 g=(texture(uS,uv).xy*2.-1.)*mix(1.1,.7,leaf);n=normalize(N+T*g.x+B*g.y);}
 vec3 E=lit3(ve.rgb);E=mix(E,vec3(lum(E))*vec3(1.,1.02,.90),.65);
 if(leaf<.5){o=shine(wp,N,vec3(0,0,1),V,T,B,alb*mix(.55,1.,ao),n,.9,.03,1.,E*mix(.35,1.,ao),vec2(0),ve.a,.3*ao);return;}
 float far_=step(1.5,vc.w);vec3 want=alb*clamp(vc.rgb/uMean,vec3(.3),vec3(4.,4.,1.9));alb=mix(alb,want*lum(alb)/max(lum(want),1e-4)*mix(1.,clamp(lum(vc.rgb)/lum(uMean),.5,2.),.6),.85*smoothstep(.72,.95,alb.g/max(alb.r,.002)))*mix(1.,.72,far_);
 float s=crisp(wp,N,6);if(s<0.)s=.8;s*=mix(1.,.72,far_);s*=ve.a;vec3 S=sunCol.rgb*s;float nl=dot(n,sun.xyz),f=sat(nl*.8+.2),thr=sat(.35-nl*.5)*.55+pow(sat(-dot(V,sun.xyz)),4.)*1.1;
 vec3 amb=E*alb*mix(.18,1.25,ao)*mix(.75,1.1,n.z*.5+.5),H=normalize(V+sun.xyz);float nh=sat(dot(n,H)),a=.20,D=nh*nh*(a*a-1.)+1.;
 vec3 c=amb+alb*S*f+sqrt(alb)*alb*vec3(1.35,1.45,.55)*S*thr*mix(.4,1.,ao)+S*sat(nl)*min(a*a/(PI*D*D)*.03,.35);
 c+=skyAt(vec3(n.xy,abs(n.z)),6.)*.007*ao;o=vec4(c,lum(amb)/max(lum(c),1e-4));}
)";
// A pane that nobody can fly through: the sky in the glass, and behind it a dim room with curtains.
inline const char* kPaneV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec3 aN;layout(location=2) in vec3 aT;layout(location=3) in vec4 aUv;layout(location=4) in float aS;layout(location=5) in vec4 aE;
out vec3 wp;flat out vec3 vn;flat out vec3 vt;out vec4 uv;flat out float vs;flat out float ve;void main(){wp=aP;vn=aN;vt=aT;uv=aUv;vs=aS;ve=aE.x;gl_Position=vp*vec4(aP-eye.xyz,1.);}
)";
inline const char* kPaneF = R"(
in vec3 wp;flat in vec3 vn;flat in vec3 vt;in vec4 uv;flat in float vs;flat in float ve;out vec4 o;uniform vec3 rEdge;
void main(){vec3 V=normalize(eye.xyz-wp),N=normalize(vn),T=normalize(vt),B=vec3(0,0,1);vec2 q=uv.xy,S=uv.zw;
 vec3 d=-vec3(dot(V,T),dot(V,B),dot(V,N));d.z=min(d.z,-.02);float h=fract(vs*7.31),k=fract(vs*23.7);
 vec3 lo=vec3(-.6-1.2*h,-.8,-3.2),hi=vec3(S.x+.6+1.2*k,S.y+.45,0.),p=vec3(q,0.),t3=(mix(lo,hi,step(0.,d))-p)/(abs(d)+1e-4)*sign(abs(d));t3=abs(t3);float t=min(t3.x,min(t3.y,t3.z));vec3 r=p+d*t;
 vec3 wall=mix(vec3(.42,.36,.28),vec3(.30,.34,.36),step(.5,h)),c=t==t3.y?(d.y<0.?vec3(.17,.11,.07):vec3(.5)):wall;if(t==t3.z&&k>.35){vec2 w=abs(r.xy-vec2(S.x*(.25+.5*h),S.y*.55));if(max(w.x*1.4,w.y)<.36)c=max(w.x*1.4,w.y)<.31?vec3(.10,.13,.12):vec3(.22,.13,.07);}
 c*=.16*exp(r.z*.55);float tc=.10/-d.z;vec3 pc=p+d*tc;float cu=.16+.22*k,x=min(pc.x,S.x-pc.x)/S.x,fold=.72+.28*sin(pc.x*42.+sin(pc.y*2.)*.6); // curtains just behind the glass
 if(vs>.25&&(x<cu*(1.-.15*pc.y/S.y)||(k>.7&&pc.y>S.y*.62)))c=mix(vec3(.62,.58,.50),mix(vec3(.45,.16,.12),vec3(.20,.28,.36),h),step(.72,vs))*fold*.42;
 c*=rEdge*mix(.35,1.,ve);
 vec3 n=normalize(N+T*(textureLod(uNoise,wp.xy*.31+wp.z*.27,0.).r-.5)*.030+B*(textureLod(uNoise,wp.yx*.23+wp.z*.35,0.).g-.5)*.030),R=reflect(-V,n);
 float fr=.045+.955*pow(1.-clamp(dot(n,V),0.,1.),5.);vec3 env=mix(rEdge*vec3(.10,.10,.085),skyAt(vec3(R.xy,abs(R.z)),1.5),smoothstep(-.03,.10,R.z+.05*(textureLod(uNoise,R.xy*.7,2.).r-.5)));
 c=c*(1.-fr)*vec3(.90,.97,.95)+env*(fr*1.15+.03)*mix(.25,1.,ve);vec2 g=min(q,S-q);c*=mix(.55,1.,smoothstep(.0,.10,min(g.x,g.y)));
 if(o1.x>.5&&dot(N,sun.xyz)>0.)c+=sunCol.rgb*pow(max(dot(R,sun.xyz),0.),900.)*6.*max(crisp(wp,N,4),0.);o=vec4(c,.7);}
)";
}  // namespace fpv::glsl
namespace fpv {
namespace {
struct TrimGL {
  uint32_t uid = 0;
  GLuint vao = 0, vbo = 0, gvao = 0, gvbo = 0;
  int glass = 0, drawn = 0;
  std::vector<TrimChunk> chunks;
  Prog pane;
} K;
void noTrim() {
  if (!K.vao) return;
  glDeleteVertexArrays(1, &K.vao), glDeleteVertexArrays(1, &K.gvao), glDeleteBuffers(1, &K.vbo), glDeleteBuffers(1, &K.gvbo);
  K.vao = K.gvao = K.vbo = K.gvbo = 0, K.uid = 0, K.glass = 0, K.chunks.clear();
}
void trimStep(const World& w, int want) {
  if (!want) return noTrim();
  if (K.uid == w.uid) return;
  noTrim(), K.uid = w.uid;
  const Trim t = buildTrim(w, realLayout(w));
  K.chunks = t.chunks, K.glass = (int)t.glass.size();
  glGenVertexArrays(1, &K.vao), glGenVertexArrays(1, &K.gvao), glGenBuffers(1, &K.vbo), glGenBuffers(1, &K.gvbo);
  glBindVertexArray(K.vao), glBindBuffer(GL_ARRAY_BUFFER, K.vbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(t.v.size() * sizeof(RealVtx)), t.v.data(), GL_STATIC_DRAW);
  realAttribs();
  glBindVertexArray(K.gvao), glBindBuffer(GL_ARRAY_BUFFER, K.gvbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(t.glass.size() * sizeof(GlassVtx)), t.glass.data(), GL_STATIC_DRAW);
  auto at = [](GLuint i, int n, GLenum type, bool n_, size_t o) { glEnableVertexAttribArray(i), glVertexAttribPointer(i, n, type, n_, sizeof(GlassVtx), (void*)o); };
  at(0, 3, GL_FLOAT, false, offsetof(GlassVtx, p)), at(1, 3, GL_BYTE, true, offsetof(GlassVtx, n)), at(2, 3, GL_BYTE, true, offsetof(GlassVtx, t));
  at(3, 4, GL_FLOAT, false, offsetof(GlassVtx, uv)), at(4, 1, GL_FLOAT, false, offsetof(GlassVtx, seed)), at(5, 4, GL_UNSIGNED_BYTE, true, offsetof(GlassVtx, e));
  glBindVertexArray(0);
  S.smOk[0] = S.smOk[1] = false;
}
void trimShapes(const Mat4& cull, bool persp, double reach) {  // with the program that is in use
  if (!K.vao) return;
  glBindVertexArray(K.vao);
  K.drawn = 0;
  for (auto& c : K.chunks)
    if (away(c.lo, c.hi) < reach * reach && inside(cull, c.lo, c.hi, persp)) glDrawArrays(GL_TRIANGLES, c.first, c.n), K.drawn += c.n / 3;
}
void trimGlass() {
  if (!K.glass) return;
  if (!K.pane.id) {
    using namespace glsl;
    const std::string C = kCommon;
    std::string VC = C;
    for (size_t q; (q = VC.find("gl_FragCoord")) != std::string::npos;) VC.replace(q, 12, "vec4(0.)");
    K.pane = link(VC + kPaneV, C + kRealSun + kRealLight + kPaneF);
  }
  K.pane.use(), K.pane.tex("rSky", 14, R.pano.id), K.pane.f("rTurn", R.turn), glUniform3fv(K.pane.at("rEdge"), 1, R.edge);
  glEnable(GL_POLYGON_OFFSET_FILL), glPolygonOffset(-1, -4);
  glBindVertexArray(K.gvao);
  glDrawArrays(GL_TRIANGLES, 0, K.glass);
  glDisable(GL_POLYGON_OFFSET_FILL);
}
struct GroveInst {
  float p[4], s[4], c[4];
  uint8_t e[4];
};
struct GroveGL {
  std::unique_ptr<Pack> job;
  std::string dir;
  int detail = 0, surfaces = 0, pictures = 0;
  uint32_t uid = 0;
  bool grown = false, tested = false, packed = false;  // grown: the trees are ready
  GLuint colour = 0, relief = 0;
  Tex sky;
  struct Mesh {
    GLuint vao = 0, vbo = 0, ibo = 0;
    int n = 0;
    float unit = 1;
  };
  struct Model {
    GroveModel g;
    std::vector<Mesh> lod;
  };
  std::vector<Model> models;
  std::vector<Tex> leaves, slopes;
  GLuint inst = 0, bare = 0;
  Prog look, depth;
  struct Tree {
    GroveInst i;
    int model;
    V3 lo, hi;
    bool distant;  // on the hills around
  };
  std::vector<Tree> trees, small;
  int drawn = 0;  // triangles in the last picture
} G;
std::vector<Spot> gSpots;  // filled by realBuild
int wanted() {  // FPV_ASSETS is for tests: with it the first picture also waits until everything is there
  static const char* env = getenv("FPV_ASSETS");
  return env ? atoi(env) : S.o.assets;
}
std::vector<Spot>* groveSpots() {
  gSpots.clear();
  R.withSpots = wanted() > 0;
  return R.withSpots ? &gSpots : nullptr;
}
bool groveOn() { return G.grown && R.withSpots; }
void noPack() {
  G.job.reset();
  for (GLuint* t : {&G.colour, &G.relief})
    if (*t && *t != R.colour && *t != R.relief) glDeleteTextures(1, t);
  if (G.sky.id != R.pano.id) drop(G.sky);
  G.colour = G.relief = 0, G.sky = {};
  for (auto& m : G.models)
    for (auto& l : m.lod) glDeleteVertexArrays(1, &l.vao), glDeleteBuffers(1, &l.vbo), glDeleteBuffers(1, &l.ibo);
  for (auto* l : {&G.leaves, &G.slopes}) {
    for (auto& t : *l) drop(t);
    l->clear();
  }
  G.models.clear(), G.trees.clear(), G.small.clear();
  G.surfaces = G.pictures = G.detail = 0, G.uid = 0, G.grown = false, G.dir.clear();
}
bool groveHas(char kind) {  // is this kind of tree drawn here?
  if (!G.grown) return false;
  for (auto& m : G.models)
    if (m.g.kind == kind) return true;
  return false;
}
GLenum packedAs(bool light) { return light ? 0x8E8D : 0x8E8C; }
GLuint space(GLenum kind, int size, int h, int layers, int internal, bool packed, bool repeat) {  // empty, with all its smaller levels
  GLuint t = 0;
  glGenTextures(1, &t);
  glActiveTexture(GL_TEXTURE0), glBindTexture(kind, t);
  int w = size, levels = 0;
  for (;; w = std::max(1, w / 2), h = std::max(1, h / 2)) {
    const GLsizei bytes = std::max(1, (w + 3) / 4) * std::max(1, (h + 3) / 4) * 16 * layers;
    if (kind == GL_TEXTURE_2D_ARRAY)
      packed ? glCompressedTexImage3D(kind, levels, GLenum(internal), w, h, layers, 0, bytes, nullptr)
             : glTexImage3D(kind, levels, internal, w, h, layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    else
      packed ? glCompressedTexImage2D(kind, levels, GLenum(internal), w, h, 0, bytes, nullptr)
             : glTexImage2D(kind, levels, internal, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    if (w == 1 && h == 1) break;
    levels++;
  }
  glTexParameteri(kind, GL_TEXTURE_MAX_LEVEL, levels);
  glTexParameteri(kind, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR), glTexParameteri(kind, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  for (GLenum q : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(kind, q, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  GLfloat most = 1;
  const char* gpu = (const char*)glGetString(GL_RENDERER);
  glGetFloatv(0x84FF, &most);
  if (glGetError() == GL_NO_ERROR && most > 1 && !(gpu && strstr(gpu, "llvmpipe"))) glTexParameterf(kind, 0x84FE, std::min(16.f, most));
  return t;
}
void put(GLenum kind, GLuint t, const Pack::Piece& p, int internal, int y0, int y1) {
  glActiveTexture(GL_TEXTURE0), glBindTexture(kind, t), glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (p.packed) {
    const size_t row = size_t(std::max(1, (p.w + 3) / 4)) * 16, n = row * size_t((y1 - y0 + 3) / 4);
    const void* d = p.px.data() + row * size_t(y0 / 4);
    kind == GL_TEXTURE_2D_ARRAY ? glCompressedTexSubImage3D(kind, p.level, 0, y0, p.layer, p.w, y1 - y0, 1, GLenum(internal), (GLsizei)n, d)
                                : glCompressedTexSubImage2D(kind, p.level, 0, y0, p.w, y1 - y0, GLenum(internal), (GLsizei)n, d);
  } else {
    const void* d = p.px.data() + size_t(y0) * p.w * 4;
    kind == GL_TEXTURE_2D_ARRAY ? glTexSubImage3D(kind, p.level, 0, y0, p.layer, p.w, y1 - y0, 1, GL_RGBA, GL_UNSIGNED_BYTE, d)
                                : glTexSubImage2D(kind, p.level, 0, y0, p.w, y1 - y0, GL_RGBA, GL_UNSIGNED_BYTE, d);
  }
}
void plantTrees(const World& w) {
  auto pick = [&](char kind, double h, bool any) {
    int n = 0, at = -1;
    for (auto& m : G.models) n += m.g.kind == kind && (any || m.g.variant == 0);
    int want = n ? std::min(n - 1, int(h * n)) : -1;
    for (size_t i = 0; i < G.models.size(); i++)
      if (G.models[i].g.kind == kind && want-- == 0) at = (int)i;
    return at;
  };
  auto linear = [](float v) { return std::pow(std::max(v, 0.f), 2.2f); };
  G.trees.clear(), G.small.clear();
  size_t at = 0;
  for (auto& t : S.trees) {
    const int m = pick(t.kind, hash01(uint32_t(t.i.s[2] * 1e6f), 9, 9), true);
    const Spot* s = at < gSpots.size() && gSpots[at].tree ? &gSpots[at] : nullptr;
    at++;
    if (m < 0) continue;
    const GroveModel& g = G.models[size_t(m)].g;
    GroveGL::Tree q{};
    q.model = m, q.lo = t.lo, q.hi = t.hi, q.distant = false;
    q.i = {{t.i.p[0], t.i.p[1], t.i.p[2] - .06f, t.i.p[3]}, {t.i.s[0] / g.R, t.i.s[1] / g.H, t.i.s[2], t.i.s[1]},
           {linear(t.i.c[0]), linear(t.i.c[1]), linear(t.i.c[2]), 1}, {150, 150, 155, 255}};
    if (s) std::copy(s->e, s->e + 4, q.i.e);
    q.i.e[3] = 255;
    G.trees.push_back(q);
  }
  for (auto& s : gSpots) {
    if (s.tree == 1) continue;
    const uint32_t seed = s.seed;
    const bool distant = s.tree == 2;
    const int m = pick(s.kind, hash01(seed, 31, 71), true);
    if (m < 0) continue;
    const GroveModel& g = G.models[size_t(m)].g;
    // As high as the pictures of plants were that stood here, stones no higher than a hand.
    const float k = distant ? s.size / g.H : std::isdigit((unsigned char)s.kind) ? std::min(s.size / g.H, 2.2f) : std::min(s.size, .15f / g.H);
    GroveGL::Tree q{};
    const float R_ = g.R * k * 1.5f, H = g.H * k;
    q.model = m, q.lo = s.p - V3{R_, R_, .3}, q.hi = s.p + V3{R_, R_, H * 1.3}, q.distant = distant;
    q.i = {{(float)s.p.x, (float)s.p.y, (float)s.p.z, float(hash01(seed, 32, 71) * 2 * kPi)}, {k, k, (float)hash01(seed, 33, 71), H}, {g.mean[0], g.mean[1], g.mean[2], 1}, {}};
    if (distant) q.i.c[0] = .055f, q.i.c[1] = .075f, q.i.c[2] = .025f;
    std::copy(s.e, s.e + 4, q.i.e);
    if (distant) q.i.e[3] = 255;
    (distant ? G.trees : G.small).push_back(q);
  }
  (void)w;
}
void packStep(const World& w) {  // once per picture, after realBuild
  static const bool env = getenv("FPV_ASSETS") != nullptr;
  const int want = wanted();
  trimStep(w, want);
  const std::string folder = want ? packFolder(w.light + "/..") : "";
  if (folder.empty()) {
    if (!G.detail) return;
    if (R.hd) R.size = 0;  // the normal pictures again
    noPack(), S.smOk[0] = S.smOk[1] = false;
    return realBuild(w);
  }
  if (!G.tested) {
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (int i = 0; i < n; i++) {
      const char* e = (const char*)glGetStringi(GL_EXTENSIONS, GLuint(i));
      G.packed = G.packed || (e && strstr(e, "texture_compression_bptc"));
    }
    G.tested = true;
  }
  if (!R.withSpots) R.uid = 0, realBuild(w);
  if (G.dir != w.light || G.detail != want || (!G.job && G.colour && !R.hd)) {
    if (R.hd) R.size = 0, realBuild(w);
    noPack();
    G.dir = w.light, G.detail = want;
    std::string kinds;
    for (auto& p : w.plants)
      if (kinds.find(p.kind) == std::string::npos) kinds += p.kind;
    G.job = std::make_unique<Pack>(folder, w.light.substr(w.light.find_last_of("/\\") + 1), want, kinds + "po", G.packed);
    if (G.job->failed) return G.job.reset();
    if (!G.look.id) {
      using namespace glsl;
      const std::string C = kCommon;
      std::string VC = C;
      for (size_t q; (q = VC.find("gl_FragCoord")) != std::string::npos;) VC.replace(q, 12, "vec4(0.)");
      G.look = link(VC + kGroveV, C + kRealSun + kRealLight + kGroveCut + kGroveF), G.depth = link(VC + kGroveV, C + kGroveCut + kGroveDepthF);
      glGenBuffers(1, &G.inst), glGenVertexArrays(1, &G.bare);
    }
    G.leaves.resize(G.job->pictures.size()), G.slopes.resize(G.job->pictures.size());
  }
  size_t budget = env ? SIZE_MAX : 5u << 20;  // bytes to hand over with every picture
  static Pack::Piece part;                     // a large one goes over in strips
  static int row = 0;
  static const Pack* whose = nullptr;
  if (whose != G.job.get()) part = {}, row = 0, whose = G.job.get();
  while (G.job && budget > 0) {
    if (G.models.size() < G.job->models.size()) {
      GroveGL::Model m;
      m.g = std::move(G.job->models[G.models.size()]);
      for (auto& q : m.g.lod) {
        GroveGL::Mesh b;
        b.n = (int)q.i.size(), b.unit = q.unit * 32767;
        glGenVertexArrays(1, &b.vao), glGenBuffers(1, &b.vbo), glGenBuffers(1, &b.ibo);
        glBindVertexArray(b.vao), glBindBuffer(GL_ARRAY_BUFFER, b.vbo), glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b.ibo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(q.v.size() * sizeof(GroveVtx)), q.v.data(), GL_STATIC_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(q.i.size() * 4), q.i.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(0, 4, GL_SHORT, true, sizeof(GroveVtx), (void*)0), glVertexAttribPointer(1, 4, GL_BYTE, true, sizeof(GroveVtx), (void*)8);
        glVertexAttribPointer(2, 2, GL_UNSIGNED_SHORT, true, sizeof(GroveVtx), (void*)12), glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, true, sizeof(GroveVtx), (void*)16);
        for (GLuint k = 0; k < 4; k++) glEnableVertexAttribArray(k);
        budget -= std::min(budget, q.v.size() * sizeof(GroveVtx) + q.i.size() * 4);
        m.lod.push_back(b);
      }
      glBindVertexArray(0);
      m.g.lod.clear();
      G.models.push_back(std::move(m));
      continue;
    }
    if (part.kind == Pack::kEnd) {
      if (!G.job->take(part, env)) {
        if (G.job->failed) G.job.reset();
        break;
      }
      row = 0;
      if (part.kind == Pack::kEnd) {
        G.job.reset(), whose = nullptr;
        break;
      }
    }
    using K = Pack::Kind;
    const K k = part.kind;
    const bool light = k == K::kColour || k == K::kLeaves;
    const int as = part.packed ? (int)packedAs(light) : light ? GL_SRGB8_ALPHA8 : GL_RGBA8;
    GLenum kind = GL_TEXTURE_2D;
    GLuint* t = k == K::kColour ? &G.colour : k == K::kRelief ? &G.relief : k == K::kSky ? &G.sky.id : k == K::kLeaves ? &G.leaves[size_t(part.layer)].id : &G.slopes[size_t(part.layer)].id;
    if (k == K::kColour || k == K::kRelief) kind = GL_TEXTURE_2D_ARRAY;
    if (!*t) {
      const int size = k == K::kColour ? G.job->size : k == K::kRelief ? G.job->slopeSize : part.w;
      *t = space(kind, size, kind == GL_TEXTURE_2D ? part.h : size, kind == GL_TEXTURE_2D ? 1 : 13, as, part.packed, k != K::kLeaves && k != K::kSlopes);
      if (!env) break;  // room for so much is work enough for one picture
    }
    const int strip = part.w >= 1024 ? 128 : part.h, to = std::min(part.h, row + strip);
    put(kind, *t, part, as, row, to);
    budget -= std::min(budget, part.px.size() * size_t(to - row) / size_t(part.h) + 1);
    row = to;
    if (row < part.h) continue;
    const bool last = part.w == 1 && part.h == 1;
    part.px.clear(), part.kind = K::kEnd;
    if (!last) continue;
    if (k == K::kSky) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE), drop(R.pano), R.pano = G.sky;
    if ((k == K::kColour || k == K::kRelief) && ++G.surfaces == 26) {  // everything at once, so that the pictures always fit together
      glDeleteTextures(1, &R.colour), glDeleteTextures(1, &R.relief);
      R.colour = G.colour, R.relief = G.relief, R.hd = true;
      memcpy(R.mean, G.job->mean, sizeof R.mean);
    }
    if ((k == K::kLeaves || k == K::kSlopes) && ++G.pictures == 2 * (int)G.leaves.size()) {
      G.grown = true, G.uid = 0;
    }
  }
  if (G.grown && G.uid != w.uid) G.uid = w.uid, plantTrees(w), S.smOk[0] = S.smOk[1] = false;
}
// cascade: -1 for the picture itself, otherwise the shadow map.
void groveDraw(const Mat4& cull, int cascade, bool mirror) {
  if (!G.grown || !realMap(*S.world)) return;
  static std::map<int, std::vector<GroveInst>> list;  // model * 4 + level, 3 is the picture from afar
  for (auto& l : list) l.second.clear();
  const bool shade = cascade >= 0;
  const double far_ = S.o.range, wz = S.fr.sun[3];
  static std::vector<std::pair<float, const GroveGL::Tree*>> near_;
  near_.clear();
  auto see = [&](const std::vector<GroveGL::Tree>& v, double reach) {
    for (auto& t : v) {
      const double d = std::hypot(t.i.p[0] - S.eye.x, t.i.p[1] - S.eye.y);
      if (d > reach || (shade && t.distant)) continue;
      V3 lo = t.lo, hi = t.hi;
      if (mirror) lo.z = 2 * wz - t.hi.z, hi.z = 2 * wz - t.lo.z;
      if (inside(cull, lo, hi, !shade)) near_.push_back({(float)d, &t});
    }
  };
  see(G.trees, 1e9);
  const size_t trees = near_.size();
  if (cascade < 1) see(G.small, shade ? 14 : 85 * far_);
  std::sort(near_.begin(), near_.begin() + (std::ptrdiff_t)trees, [](auto& a, auto& b) { return a.first < b.first; });
  G.drawn = shade ? G.drawn : 0;
  for (size_t i = 0; i < near_.size(); i++) {
    const auto& t = *near_[i].second;
    const double big = t.i.s[3], d = near_[i].first / far_;
    const int has = (int)G.models[size_t(t.model)].lod.size();
    // where one level goes over into the next; a bush gets there sooner than a tree
    const double k = clampv(big / 7, .35, 1.5), edge[3] = {i < trees ? 13 * k : 8, i < trees ? 42 * k : 1e9, i < trees ? 105 * k : 1e9};
    GroveInst q = t.i;
    if (i >= trees) {
      const float s = (float)clampv((85 - d) / 25, 0., 1.);
      q.s[0] *= s, q.s[1] *= s;
    }
    int l = 0;
    while (l < 3 && d > edge[l]) l++;
    if (t.distant) l = std::max(l, 2);
    if (shade) {
      l = std::min(2, std::max(l, cascade == 0 ? 0 : 2));
      q.c[3] = 1, list[t.model * 4 + std::min(l, has - 1)].push_back(q);
      continue;
    }
    if (mirror) l = std::max(l, 1);
    if (l < 3 && l >= has) l = has - 1;
    const double w = l < 3 ? (d - edge[l] * .85) / (edge[l] * .15) : 0;
    if (w > 0 && !(l < 3 && l + 1 >= has && has < 3)) {
      q.c[3] = float(1 - w), list[t.model * 4 + l].push_back(q);
      q.c[3] = float(w - 1), list[t.model * 4 + l + 1].push_back(q);
    } else
      q.c[3] = 1, list[t.model * 4 + l].push_back(q);
  }
  static std::vector<GroveInst> all;
  all.clear();
  for (auto& l : list) all.insert(all.end(), l.second.begin(), l.second.end());
  if (all.empty()) return;
  glBindBuffer(GL_ARRAY_BUFFER, G.inst);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(all.size() * sizeof(GroveInst)), all.data(), GL_STREAM_DRAW);
  Prog& p = shade ? G.depth : G.look;
  p.use(), p.f("depthPass", shade), p.f("uFar", 0, 0, 0, 0);
  if (shade)
    p.m("lm", cull);
  else
    p.tex("rSky", 14, R.pano.id), p.f("rTurn", R.turn);
  size_t at = 0;
  int pic = -1;
  for (auto& [key, v] : list) {
    if (v.empty()) continue;
    const auto& m = G.models[size_t(key / 4)];
    const int l = key % 4, want = l == 3 ? (int)G.leaves.size() - 1 : m.g.pic;
    if (want != pic) p.tex("uC", 15, G.leaves[size_t(want)].id), shade ? (void)0 : p.tex("uS", 1, G.slopes[size_t(want)].id), pic = want;
    if (!shade) glUniform3fv(p.at("uMean"), 1, m.g.mean);
    glBindVertexArray(l == 3 ? G.bare : m.lod[size_t(l)].vao);
    glBindBuffer(GL_ARRAY_BUFFER, G.inst);
    for (GLuint i = 0; i < 4; i++) {
      glEnableVertexAttribArray(6 + i), glVertexAttribDivisor(6 + i, 1);
      glVertexAttribPointer(6 + i, 4, i < 3 ? GL_FLOAT : GL_UNSIGNED_BYTE, i == 3, sizeof(GroveInst), (void*)(at * sizeof(GroveInst) + i * 16));
    }
    if (l == 3) {
      p.f("uFar", 1, float(m.g.row) / 8, m.g.R * 1.3f, m.g.H);
      glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)v.size());
      p.f("uFar", 0, 0, 0, 0);
    } else {
      p.f("uUnit", m.lod[size_t(l)].unit);
      glDrawElementsInstanced(GL_TRIANGLES, m.lod[size_t(l)].n, GL_UNSIGNED_INT, nullptr, (GLsizei)v.size());
      if (!shade) G.drawn += m.lod[size_t(l)].n / 3 * (int)v.size();
    }
    at += v.size();
  }
  static const bool tell = getenv("FPV_ASSETS_COUNT") != nullptr;
  if (tell && !mirror && !shade) fprintf(stderr, "%zu plants, %d triangles; trim %d, glass %d\n", all.size(), G.drawn, K.drawn, K.glass / 3);
}
}  // namespace
}  // namespace fpv
