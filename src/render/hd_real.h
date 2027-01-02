// The photographic maps in the enhanced renderer: relief, peeling paint and stains on top of the baked light of real.h, with
// the sun and its shadows from there too. Included by hd.cpp only.
#include "relief.h"
#include "things.h"
namespace fpv::glsl {
inline const char* kRealV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec2 aUv;layout(location=2) in vec2 aL;layout(location=3) in vec4 aE;layout(location=4) in vec3 aN;layout(location=6) in vec3 aT;layout(location=7) in vec4 aC;layout(location=8) in vec4 aM;
out vec3 wp;out vec2 uv;out vec2 lm;out vec4 ed;out vec3 vn;out vec3 vt;flat out vec3 vc;flat out float vl;invariant gl_Position;
void main(){wp=aP;uv=aUv;lm=aL;ed=aE;vn=aN;vt=aT;vc=aC.rgb;vl=floor(aM.x*255.+.5);gl_ClipDistance[0]=aP.z-sun.w+.02;gl_Position=vp*vec4(turned(aP)-eye.xyz,1.);}
)";
// Sharp sun shadows for the upper levels.
inline const char* kRealSun = R"(
float jig(){return igt(gl_FragCoord.xy)*6.2832;}
float crisp(vec3 wp,vec3 n,int taps){ // as sharp as the sun really is: a pipe close by keeps its shadow, a roof far above has a soft edge
 float a=jig();mat2 R=mat2(cos(a),sin(a),-sin(a),cos(a));vec3 p=(sm[0]*vec4(wp+n*.03,1.)).xyz*.5+.5;
 if(all(greaterThan(p,vec3(.01)))&&all(lessThan(p,vec3(.99)))){float s=0.,k=0.;
  for(int i=0;i<taps;i++){float z=texture(uSmRaw,vec3(p.xy+R*PD[i]*.11/smr.x,o5.x)).r;if(z<p.z-.00015)s+=z,k+=1.;}
  if(k<.5)return 1.;float r=clamp((p.z-s/k)*400.*.0055,.010,.10)/smr.x;
  s=0.;for(int i=0;i<taps;i++)s+=texture(uSm,vec4(p.xy+R*PD[i+16-taps]*r,o5.x,p.z-.0001));return s/float(taps);}
 p=(sm[1]*vec4(wp+n*.18,1.)).xyz*.5+.5;if(any(lessThan(p,vec3(.01)))||any(greaterThan(p,vec3(.99))))return -1.;
 float s=0.;for(int i=0;i<4;i++)s+=texture(uSm,vec4(p.xy+R*PD[i*3]*smr.z*.8,1.+o5.x,p.z-.0003));return s*.25;}
)";
// The finished picture of the map, see hd_frozen.h.
inline const char* kThaw = R"(
uniform sampler2DArray uIce,uTone;
vec3 thaw(float y,vec2 q){vec3 c=vec3(q.x,max(1.-q.x-q.y,0.),q.y);return c*(y*y*y*4./max(lum(c),.01));}
)";
// Signs that a wet street mirrors, worked out instead of traced: the nearest rectangles of light, blurred by the way to them.
inline const char* kSigns = R"(
uniform vec4 nP[16],nU[16],nC[16],nT[16];uniform int nN; // middle and half height, half width with its direction, brightness and share, place in the picture
#ifndef TRACED
uniform sampler2D nTex;
#endif
float pools(vec2 p,float ht){return texture(uNoise,p*.045+.6).g*.62+texture(uNoise,p*.17+.1).r*.26-ht*.20;} // water after the rain fills the joints first
vec3 signs(vec3 p,vec3 R,float rough){vec3 c=vec3(0);
 for(int i=0;i<nN;i++){vec3 u=nU[i].xyz,to=nP[i].xyz-p;float w=nU[i].w;vec3 n=vec3(u.y,-u.x,0.);float a=dot(R,n),b=dot(to,n);if(b>=-.02||a>-.01)continue;float t=b/a;if(t>70.)continue;
  vec3 h=R*t-to;float s=.03+t*rough*.55,z=.04+t*rough*1.5;vec2 k=smoothstep(vec2(w+s,nP[i].w+z),vec2(max(w-s,0.),max(nP[i].w-z,0.)),abs(vec2(dot(h,u),h.z)));
  vec3 q=vec3(1.);
#ifndef TRACED
  vec2 m=clamp(vec2(dot(h,u)/w,-h.z/nP[i].w)*.5+.5,.03,.97);vec2 r=nT[i].zw-nT[i].xy; // the sign itself, letters and all, softer the farther it is
  q=textureLod(nTex,nT[i].xy+r*m,clamp(log2(max(s*r.x*2048./w*.7,1.)),0.,5.)).rgb;
#endif
  c+=nC[i].rgb*q*(k.x*k.y*nC[i].a*min(1.,w/(w+s*.5))*min(1.,nP[i].w/(nP[i].w+z*.5))*(1.-t/70.));}
 return c;}
float lower(vec3 wp,float z){return mix(1.,mix(smoothstep(.15,.70,z),1.,smoothstep(9.,14.,wp.z)),clip.x);}
float street(vec2 p,float ht){return smoothstep(.44,.50,pools(p,ht));}
vec3 gleam(vec3 wp,vec3 V,vec3 n,float wet){ // wet: 0 damp asphalt, 1 standing water
 vec3 R=reflect(-V,normalize(mix(n,vec3(0.,0.,1.),.55)));R.z=abs(R.z);float f=pow(1.-clamp(V.z,.02,1.),4.);return signs(wp,R,mix(.16,.012,wet))*mix(.12+.60*f,.34+1.00*f,wet);}
)";
// Shared by walls and ground.
inline const char* kRealLight = R"(
uniform sampler2DArray rA,rN;uniform sampler2D rL,rW,rSky;uniform float rTurn,rFar;
uniform float TL[13];uniform float rWear,rDado;
const float DEP[13]=float[13](.012,.022,.022,.007,.016,.003,.045,.010,.004,.012,.05,.016,.05);
const float RG[13]=float[13](.86,.80,.88,.62,.90,.72,.60,.85,.28,.92,.92,.84,.95);
vec3 lit3(vec3 e){e*=e*e*3.;float l=lum(e);return mix(vec3(l)*mix(vec3(1.03,1.,.95),vec3(.86,.96,1.20),clip.x),e,smoothstep(.01,.12-.08*clip.x,l))+mix(vec3(.012,.0115,.0105),vec3(.008,.012,.022),clip.x);} // some light always finds its way in
vec3 skyAt(vec3 d,float l){float u=rTurn-atan(d.y,d.x)/(2.*PI),v=acos(clamp(d.z,-1.,1.))/PI*16./9.;vec3 c=textureLod(rSky,vec2(u,min(v,.93)),l).rgb;return c*c*4.;}
#ifdef TRACED
float gOwn=1.; // sun that the relief leaves to itself
vec4 gloss(vec3 c,vec3 E,vec3 rc,vec3 lit,vec3 n,vec3 g,float rough,float fr){float keep=o5.w<.5?1.:smoothstep(.45,.70,rough);tell(n,g,lit*gOwn,rough,fr*(1.-keep),lum(E));return vec4(c+rc*fr*keep,1.);}
#endif
float sunReal(vec3 wp,vec3 n,float baked){float b=sat((baked-.07)/.88);
#ifdef TRACED
 float cs=cloudShade(wp),q=o1.x<.5?-1.:crisp(wp,n,6);return cs*(q<0.?b:q*smoothstep(0.,o5.x>.5?.05:.14,b)); // walls and things are left to the rays
#endif
 if(o4.w<1.5||o1.x<.5)return b; // nothing here moves, so the baked shadow is free
 float s=crisp(wp,n,8);return s<0.?b:s*smoothstep(0.,.14,b);} // edges a hand wide are better from the shadow map
vec2 dig(vec2 u,float L,vec3 v,float dep,float d,vec2 dx,vec2 dy){ // relief: march the view ray through the heights
 float f=sat((22.-d)/9.)*o1.y;if(f<4.||v.z<.08)return u;float n=floor(mix(f,f*.5,v.z));vec2 st=-v.xy/v.z*dep/n;st*=min(1.,.6/max(length(v.xy/v.z)*.2,.01));float h=1.,dh=1./n,k=1.,pk=1.,ph=1.;vec2 q=u;
 for(float i=0.;i<n;i++){k=textureGrad(rN,vec3(q,L),dx,dy).b;if(k>=h)break;ph=h;pk=k;q+=st;h-=dh;}
 float a=k-h,b=ph-pk;return a<0.?q:q-st*clamp(a/max(a+b,1e-3),0.,1.);}
#ifdef TRACED
float own(vec2 u,float L,vec3 l,float dep,float h,float d,vec2 dx,vec2 dy){ // from the bottom of a joint towards the sun: does the next stone hide it
 float f=sat((20.-d)/8.)*step(57.,o1.y);if(f<=0.||l.z<.04)return 1.;vec2 st=l.xy/l.z*dep*(1.-h);st*=min(1.,.09/max(length(st),1e-5));float s=0.,j=igt(gl_FragCoord.xy);
 for(int i=0;i<10;i++){float k=(float(i)+j+.3)/10.;s=max(s,(textureGrad(rN,vec3(u+st*k,L),dx,dy).b-h-(1.-h)*k-.03)*(1.-k*.6));}return 1.-f*sat(s*7.);}
#endif
float above(vec3 wp,float z){return mix(1.,mix(smoothstep(.15,.70,z),1.,smoothstep(9.,14.,wp.z)),clip.x);} // down in the streets houses hide the lower sky
vec4 shine(vec3 wp,vec3 N,vec3 g,vec3 V,vec3 T,vec3 B,vec3 alb,vec3 n,float rough,float f0,float cav,vec3 E,vec2 way,float baked,float open){
 float lit=clamp(g.z+dot(g.xy,way)*1.5,.22,2.);vec3 ind=E*lit*cav;
 float nl=max(dot(n,sun.xyz),0.),vis=dot(N,sun.xyz)>.01?sunReal(wp,N,baked):0.;vec3 S=sunCol.rgb*vis;
 vec3 H=normalize(V+sun.xyz);float nh=max(dot(n,H),0.),nv=clamp(dot(n,V),.02,1.),a=max(rough*rough,.02),D=nh*nh*(a*a-1.)+1.;
 vec3 c=alb*S*nl+S*nl*min(a*a/(PI*D*D)*(f0+(1.-f0)*pow(sat(1.-dot(H,V)),5.))/(4.*mix(nv,1.,a)*mix(max(nl,.02),1.,a)+.02),12.);
 vec3 R=reflect(-V,n);float fr=(f0+(1.-f0)*pow(1.-nv,5.))*pow(1.-rough*.92,1.7);
 vec3 rc=mix(E*mix(.16,.8,above(wp,abs(R.z))),skyAt(vec3(R.xy,abs(R.z)),1.+rough*7.),open*above(wp,abs(R.z)));
#ifdef TRACED
 return gloss(ind*alb,ind,rc,c,n,N,rough,fr*cav);
#endif
 vec3 amb=ind*alb+rc*fr*cav;c+=amb;return vec4(c,lum(amb)/max(lum(c),1e-4));}
)";
inline const char* kRealF = R"(
in vec3 wp;in vec2 uv;in vec2 lm;in vec4 ed;in vec3 vn;in vec3 vt;flat in vec3 vc;flat in float vl;out vec4 o;uniform vec3 rMean[13];uniform float rAshlar;
void main(){
 vec3 V=eyeM()-wp;float d=length(V);V/=d;vec3 N=normalize(vn),T=normalize(vt-N*dot(vt,N)),B=cross(N,T);int li=int(vl);float L=vl;
 bool wall=abs(N.z)<.5;vec2 q=wall?vec2(wp.x+wp.y,wp.z):wp.xy;
 vec4 big=texture(uNoise,q*.043),mid=texture(uNoise,q*.19+.37),fine=texture(uNoise,q*.9),wide=texture(uNoise,q*.0131+.61);
 vec2 dx=dFdx(uv),dy=dFdy(uv),u=uv/TL[li];vec3 v3=vec3(dot(V,T),dot(V,B),dot(V,N));
 u=dig(u,L,v3,DEP[li]/TL[li],d,dx/TL[li],dy/TL[li]);
 vec3 A=textureGrad(rA,vec3(u,L),dx/TL[li],dy/TL[li]).rgb,C=textureGrad(rN,vec3(u,L),dx/TL[li],dy/TL[li]).rgb;
 vec3 want=pow(vc,vec3(2.2));vec3 alb=A*min(want/rMean[li],vec3(3.));float rough=RG[li],ht=C.b,f0=.04,wet=0.;vec2 g=(C.xy*2.-1.)*1.25;
 if(li==3||li==2){ // paint that comes off, first in large sheets and then down to the brick
  float st=mod(wp.z-.15,3.3),da=li==3&&wall?rDado*smoothstep(1.345,1.335,st):0.;alb*=mix(vec3(1.),vec3(.38,.56,.50),da);
  alb*=mix(1.,.45,(li==3&&wall)?rDado*smoothstep(.022,.014,abs(st-1.35)):0.);
  float m=big.r*.62+mid.g*.40+fine.b*.10+(ht-.5)*.10+(wall?(li==3?-.015:-.05):-.05)+.07*smoothstep(.5,0.,st)*float(wall)-(1.-rWear)*.8-.035+.42*(wide.g-.5),k=smoothstep(.635,.650,m);
  float rim=smoothstep(.612,.632,m)*smoothstep(.668,.645,m)*smoothstep(40.,12.,d);if(rim>0.){vec3 px=dFdx(wp),py=dFdy(wp);float mx=dFdx(m),my=dFdy(m);vec3 r1=cross(py,N),r2=cross(N,px);float dt=dot(px,r1);vec3 gm=(r1*mx+r2*my)*sign(dt)/max(abs(dt),1e-7);gm/=max(length(gm),1e-4);g+=vec2(dot(gm,T),dot(gm,B))*rim*.9;} // the sheet has a thickness
 
  if(k>0.){float un=wall?(li==3?2.:4.):0.;vec2 u2=uv/TL[int(un)];vec3 A2=textureGrad(rA,vec3(u2,un),dx/TL[int(un)],dy/TL[int(un)]).rgb,C2=textureGrad(rN,vec3(u2,un),dx/TL[int(un)],dy/TL[int(un)]).rgb;
   alb=mix(alb,A2*(wall?(li==3?.85:.8):1.15)*mix(.45,1.,smoothstep(.65,.68,m)),k);g=mix(g,(C2.xy*2.-1.)*1.2,k);rough=mix(rough,.92,k);}
  else alb*=mix(1.18,1.,smoothstep(.60,.632,m)*.0+step(m,.622)); // the lifted rim catches the light
 }
 if(li==6){float ru=smoothstep(.25,.55,1.-A.b/max(A.r,.01))*mix(.12,1.,smoothstep(.40,.66,mid.g*.45+big.b*.4+.40*exp(-min(min(ed.x,ed.y),min(ed.z,ed.w))*5.)));alb=mix(alb,A*.85,ru);rough=mix(.42,.9,ru);}
 if(li<=4||li==9){ // water runs down from every ledge; dirt gathers where nobody walks
  if(wall){float run=texture(uNoise,vec2(q.x*.42,wp.z*.022)).b*.65+texture(uNoise,vec2(q.x*1.7,wp.z*.06+.5)).a*.35;
   alb*=mix(vec3(1.),mix(vec3(.50,.47,.42),vec3(1.06),smoothstep(.30,.60,run+.10*(mid.a-.5))),rWear);}
  else alb*=mix(vec3(1.),mix(vec3(.62,.60,.57),vec3(1.12),smoothstep(.25,.72,big.g*.6+mid.b*.4)),rWear);
 }
 else alb*=mix(.80,1.20,big.g*.5+mid.b*.5);
 if(li==4){ // no wall was laid from one load of bricks, and salt blooms where it stays damp
  float gr=lum(alb);alb=mix(alb,vec3(gr)*vec3(1.16,1.,.86),.26+.34*smoothstep(.35,.7,wide.r*.6+mid.g*.4));alb*=mix(.72,1.18,smoothstep(.25,.75,wide.b*.6+big.a*.4));
  float sa=smoothstep(.62,.86,big.g*.5+mid.b*.3+fine.r*.2)*rWear;alb=mix(alb,vec3(.42,.39,.35)*(.6+.6*ht),sa*.42);}
 if(li==0&&wall&&rAshlar>.5){ // hewn blocks in courses, every one with its own colour, its own tilt and a worn joint
  vec2 b=uv/vec2(.86,.40);float row=floor(b.y);b.x+=fract(row*.5)+.37*fract(sin(row*12.99)*437.5);vec2 id=vec2(floor(b.x),row),f=b-id;
  float ha=fract(sin(dot(id,vec2(127.1,311.7)))*4375.85),hb=fract(ha*57.31),hc=fract(ha*913.7);float px=max(length(dx),length(dy)),fade=smoothstep(.20,.05,px);
  vec2 e2=min(f,1.-f)*vec2(.86,.40)-(fine.rg-.5)*.012;float j=min(e2.x,e2.y),jo=smoothstep(.013,.005,j)*fade,ro=smoothstep(.035,.0,j)*fade;
  alb=mix(alb,rMean[li]*min(want/rMean[li],vec3(3.)),.45);alb=mix(alb,vec3(lum(alb))*vec3(1.05,1.,.92),.55);
  alb*=mix(1.,mix(.72,1.20,ha),max(fade,.25))*mix(vec3(1.),mix(vec3(.94,.99,1.05),vec3(1.10,.99,.86),hb),fade);
  alb=mix(alb,vec3(.15,.135,.115)*(.5+ht),jo*.75);g=g*.7+vec2(ha-.5,hb-.5)*.16*fade;vec2 to=(f-.5)*2.;g+=sign(to)*step(e2.yx,e2.xy)*ro*.55;
  if(hc>.93)alb*=mix(1.,1.28,fade);} // a stone that was replaced
 if(li==10&&wall){ // old masonry: rain, moss on the side without sun, stones from more than one quarry
  float run=texture(uNoise,vec2(q.x*.42,wp.z*.022)).b*.6+texture(uNoise,vec2(q.x*1.7,wp.z*.06+.5)).a*.4,mo=smoothstep(.50,.78,big.b*.45+mid.r*.35+.25*(1.-ht)+.10*step(dot(N,sun.xyz),0.));
  alb*=mix(vec3(.56,.53,.48),vec3(1.10),smoothstep(.28,.62,run+.14*(mid.a-.5)));alb*=mix(vec3(.90,.97,1.08),vec3(1.12,1.,.86),smoothstep(.32,.68,wide.r*.6+mid.g*.4));alb*=mix(.74,1.14,smoothstep(.3,.7,wide.b*.5+big.g*.5));
  alb=mix(alb,vec3(.060,.072,.026)*(.5+1.1*ht),mo*.6);alb=mix(alb,vec3(lum(alb))*vec3(1.05,1.,.92),.35)*.80;}
 if(li!=6){float mx=max(alb.r,max(alb.g,alb.b)),mn=min(alb.r,min(alb.g,alb.b)),s0=(mx-mn)/max(mx,1e-4);if(s0>.38)alb=mx-(mx-alb)*((.38+(s0-.38)*.55)/s0);} // nothing outdoors is as colourful as paint in the tin
 float e=min(min(ed.x,ed.y),min(ed.z,ed.w));
 vec3 px_=dFdx(wp),py_=dFdy(wp);float ex_=dFdx(e),ey_=dFdy(e);vec3 r1_=cross(py_,N),r2_=cross(N,px_),toEdge=-(r1_*ex_+r2_*ey_)*sign(dot(px_,r1_));toEdge-=N*dot(toEdge,N);toEdge/=max(length(toEdge),1e-7); // in the face, towards the nearest edge
 if(e<.20&&li!=6&&li!=7){ // chipped edges, lighter where fresh and never quite sharp
  float bite=.006+(.006+.055*fine.r*fine.r)*rWear+(li==5?0.:.16*smoothstep(.50,.80,mid.r*.55+fine.g*.45))*rWear*rWear,w=smoothstep(bite,bite*.72,e)*smoothstep(70.,25.,d);
  alb=mix(alb,li==5?vec3(.10,.045,.025):mix(alb,vec3(lum(alb))*vec3(1.06,1.,.92),.45)*1.35+.025,w*.8);g+=(vec2(fine.b,fine.r)-.5)*w*1.1;alb*=1.-.45*rWear*rWear*smoothstep(bite*1.35,bite,e)*(1.-w);
  float r=1.-sat(e/.055);g+=vec2(dot(toEdge,T),dot(toEdge,B))*r*r*(1.7-.7*r)*sat(1.4-d*.03);
  alb*=1.+(.30*smoothstep(.030,.006,e)-.16*smoothstep(.030,.045,e)*smoothstep(.16,.05,e))*sat(1.4-d*.03);} // it has a thickness: it catches light, dust stays behind it
#ifdef FOOT
 if(wall){float up=wp.z-ground(wp.xy);alb*=mix(vec3(.50,.48,.44),vec3(1.),smoothstep(-.05,.55+.7*big.r,up+.25*(fine.r-.5)));} // damp and dirt where it stands on the ground
#endif
 if(o4.x>.5&&li==1&&!wall&&N.z>0.){ // puddles, where the roof lets the rain in
  float p=texture(uNoise,wp.xy*.052+.21).r*.7+mid.r*.25-ht*.10;wet=smoothstep(.505,.55,p);
  if(clip.x>.5){float sky_=sat(lum(lit3(texture(rL,lm).rgb))*6.-.3);wet=street(wp.xy,ht)*sky_;alb*=mix(1.,.62,sky_);rough=mix(rough,.5,sky_);}}
#ifdef TRACED
 if(o5.z>0.&&N.z>.2&&li!=5&&li!=6&&li!=7){float sky=sat(lum(lit3(texture(rL,lm).rgb))*2.-.5)*o5.z,po=N.z>.98?smoothstep(.50-.22*o5.z,.56-.22*o5.z,pools(wp.xy,ht))*step(.01,sky):0.;
  alb*=mix(1.,.72,sky);rough=mix(rough,min(rough,.50),sky);wet=max(wet,po);}
#endif
 if((li==9||li==0)&&N.z>.6){float mo=smoothstep(.62,.95,N.z)*smoothstep(.56,.76,big.b*.6+mid.r*.45)*texture(rW,lm).b*rWear;alb=mix(alb,vec3(.060,.078,.022)*(.6+ht),mo*.7);}
 alb*=mix(1.,.55,wet);rough=mix(rough,.07,smoothstep(.4,1.,wet));g*=1.-smoothstep(.5,1.,wet);f0=mix(f0,.03,wet);
 g=clamp(g,vec2(-.95),vec2(.95));vec3 gn=normalize(vec3(g,1.));vec3 n=normalize(T*gn.x+B*gn.y+N*gn.z);
 if(o4.w>1.5&&li!=5&&li!=6&&li<9)alb*=mix(vec3(1.),textureLod(rA,vec3(u.yx*.31+.4,L),4.5).rgb/rMean[li],.45*sat(d/16.-.25)); // hides the repeat
 if(o4.w>2.5&&d<5.){float cl=sat(1.6-d*.4)*(1.-wet);vec2 uf=u*5.3+.17;alb*=mix(vec3(1.),clamp(texture(rA,vec3(uf,L)).rgb/rMean[li],.4,1.9),.38*cl);g+=(texture(rN,vec3(uf,L)).xy*2.-1.)*.55*cl;} // grain where the photograph runs out of pixels
 g=clamp(g,vec2(-.95),vec2(.95));gn=normalize(vec3(g,1.));n=normalize(T*gn.x+B*gn.y+N*gn.z);
#ifdef TRACED
 gOwn=own(u,L,vec3(dot(sun.xyz,T),dot(sun.xyz,B),dot(sun.xyz,N)),DEP[li]/TL[li],ht,d,dx/TL[li],dy/TL[li]);
#endif
 vec3 E=lit3(texture(rL,lm).rgb);vec3 W=texture(rW,lm).rgb;float cav=mix(1.,.62+.38*smoothstep(.0,.55,ht),1.-wet);
 float open=sat(lum(E)*1.3-.25)*step(-.2,N.z);
 o=shine(wp,N,gn,V,T,B,alb,n,rough,f0,cav,E,W.xy*2.-1.,W.b,open);if(nN>0&&li==1&&N.z>.9)o.rgb+=gleam(wp,V,n,wet);}
)";
inline const char* kThingV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec4 aN;layout(location=2) in vec2 aUv;layout(location=3) in vec4 aE;out vec3 wp;out vec3 vn;out vec2 uv;out vec4 le;out float leaf;invariant gl_Position;
void main(){wp=aP;vn=aN.xyz;uv=aUv;le=aE;leaf=max(aN.w,0.);if(aN.w<0.){float s=-aN.w*127.,a=eye.w*9.+s*3.7;le.rgb*=mix(.42,1.,step(.16,fract(sin(floor(a))*437.5)))*(fract(eye.w*.11+s*.37)<.10?.35:1.);}gl_ClipDistance[0]=aP.z-sun.w+.02;gl_Position=vp*vec4(turned(aP)-eye.xyz,1.);}
)";
inline const char* kThingF = R"(
in vec3 wp;in vec3 vn;in vec2 uv;in vec4 le;in float leaf;out vec4 o;uniform sampler2D uThing;
void main(){vec4 A=texture(uThing,uv);if(A.a<.42)discard;vec3 V=normalize(eyeM()-wp),N=normalize(vn),T=normalize(cross(N,vec3(.31,.2,.93))),B=cross(N,T);
 vec3 E=lit3(le.rgb);float ro=.72;float card=step(.995,N.z);ro=mix(ro,1.,card);E=mix(E,vec3(lum(E))*vec3(1.,1.02,.93),.6*max(card,leaf));A.rgb*=mix(vec3(1.),vec3(.66,.64,.62),leaf); // leaves are no mirrors, and green in the shade as well
 o=shine(wp,N,vec3(0,0,1),V,T,B,A.rgb,N,mix(ro,1.,leaf),mix(.035,0.,leaf),1.,E,vec2(0),le.a,sat(lum(E)*1.9-.1)*(1.-leaf));}
)";
inline const char* kRealGroundV = R"(
layout(location=0) in vec3 aP;layout(location=2) in vec3 aN;out vec3 wp;out vec3 vn;void main(){wp=aP;vn=aN;gl_ClipDistance[0]=aP.z-sun.w+.02;gl_Position=vp*vec4(turned(aP)-eye.xyz,1.);}
)";
inline const char* kRealGroundF = R"(
in vec3 wp;in vec3 vn;out vec4 o;uniform sampler2D rCover;uniform vec3 rMean[13];uniform vec3 rEdge;uniform float rLush;uniform float rGl;
void main(){
 vec3 V=eyeM()-wp;float d=length(V);V/=d;vec3 N=normalize(vn),T=normalize(vec3(1,0,0)-N*N.x),B=cross(N,T);vec2 p=wp.xy;
 vec4 k=textureLod(rCover,clamp(p/terr.x*.5+.5,.002,.998),0.);float far_=smoothstep(terr.x*.9,terr.x,max(abs(p.x),abs(p.y)));float bare=k.x+k.y+k.z,snow=smoothstep(.04,.96,1.-bare);k.xyz=bare>.02?k.xyz/bare:vec3(0,0,1);k=mix(k,vec4(0,0,1,0),far_*step(0.,rLush));
 vec4 big=texture(uNoise,p*.021),mid=texture(uNoise,p*.13+.2);
 const float ly[3]=float[3](11.,10.,12.);float w[3];float mx=0.;float hs[3];vec3 As[3];vec2 gs[3];vec3 alb=vec3(0);vec2 g=vec2(0);float ht=0.,rough=0.,sum=0.;
 vec2 pw=p+vec2(sin(p.y*.13)+sin(p.x*.053+p.y*.031),sin(p.x*.11+1.)+sin(p.y*.047-p.x*.037))*1.1; // no straight rows of repeats
 vec3 v3=vec3(dot(V,T),dot(V,B),dot(V,N));vec2 dx=dFdx(pw),dy=dFdy(pw);
 for(int i=0;i<3;i++){w[i]=k[i];hs[i]=-9.;if(w[i]<.02)continue;float t=TL[int(ly[i])];vec2 u=pw/t;u=dig(u,ly[i],v3,DEP[int(ly[i])]/t,d*1.4,dx/t,dy/t);
  As[i]=textureGrad(rA,vec3(u,ly[i]),dx/t,dy/t).rgb;vec3 C=textureGrad(rN,vec3(u,ly[i]),dx/t,dy/t).rgb;
  vec2 u2=pw.yx/t*.23+.4;
#ifdef TRACED
  if(w[i]>.5)gOwn=own(u,ly[i],vec3(dot(sun.xyz,T),dot(sun.xyz,B),dot(sun.xyz,N)),DEP[int(ly[i])]/t,C.b,d,dx/t,dy/t);
#endif
  As[i]*=mix(vec3(1.),textureGrad(rA,vec3(u2,ly[i]),dy/t*.23,dx/t*.23).rgb/rMean[int(ly[i])],.6*sat(d/25.+.15)); // hides the repeat
  gs[i]=C.xy*2.-1.;hs[i]=w[i]*1.6+C.b*.55+(i==2?.10*(mid.r-.5):0.);mx=max(mx,hs[i]);gs[i]*=i==2?1.:1.2;w[i]=C.b;}
 for(int i=0;i<3;i++){float m=max(hs[i]-mx+.16,0.);if(m<=0.)continue;alb+=As[i]*m;g+=gs[i]*m;ht+=w[i]*m;rough+=RG[int(ly[i])]*m;sum+=m;}
 alb/=sum;g/=sum;ht/=sum;rough/=sum;
 vec3 green=mix(mix(vec3(1.05,.93,.70),vec3(.72,.86,.55),smoothstep(.35,.65,big.r)),vec3(.50,.74,.32),abs(rLush)*.55)*mix(.55,.95,mid.g);alb*=mix(mix(vec3(.72),vec3(1.10),smoothstep(.3,.7,big.g*.5+mid.b*.5)),green,k.b);
 snow=smoothstep(.3,.7,snow+.35*(mid.g-.5)+.3*(big.b-.5)-ht*.15*(1.-snow));alb=mix(alb,vec3(.70,.74,.80)*mix(.9,1.05,mid.r),snow);g*=1.-.75*snow;rough=mix(rough,.6,snow);
 float wet=smoothstep(.45,.62,k.a+.25*(mid.r-.5)-ht*.12*(1.-k.a))*sat(1.-k.b*2.);float damp=smoothstep(.05,.5,k.a);
#ifdef TRACED
 if(o5.z>0.){float hard=sat(1.-k.b*1.6)*(1.-snow)*sat(N.z*20.-18.6);wet=max(wet,hard*mix(.55,1.,k.x)*smoothstep(.50-.22*o5.z,.56-.22*o5.z,pools(p,ht)));damp=max(damp,hard*o5.z);rough=mix(rough,min(rough,.48),hard*o5.z);}
#endif
 if(clip.x>.5){float hard=sat(1.-k.b*1.6);wet=max(wet,hard*street(p,ht));damp=max(damp,hard*.8);rough=mix(rough,.5,hard);}
 alb*=mix(1.,.55,damp);rough=mix(rough,.05,wet);g*=1.-wet;
 vec3 gn=normalize(vec3(clamp(g,-.9,.9),1.));vec3 n=normalize(T*gn.x+B*gn.y+N*gn.z);
 vec2 l=p/rGl*.5+.5;float out_=smoothstep(rGl-8.,rGl-1.,max(abs(p.x),abs(p.y)));vec3 E=texture(rL,clamp(l,.004,.996)).rgb;E=lit3(E);vec3 W=texture(rW,clamp(l,.004,.996)).rgb;
 E=mix(E,rEdge,out_);W=mix(W,vec3(.5,.5,1.),out_);
 o=shine(wp,N,gn,V,T,B,alb,n,rough,mix(.035,.022,wet),mix(1.,.55+.45*smoothstep(0.,.5,ht),1.-wet),E,W.xy*2.-1.,W.b,1.);if(nN>0)o.rgb+=gleam(wp,V,n,wet)*sat(1.-k.b*2.);}
)";
// Meadow of thin blades. It takes colour and light from the ground it stands on, so that it has no border far away.
inline const char* kRealGrassV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec3 aUv;layout(location=2) in vec3 aN;layout(location=6) in vec4 iP;
#ifdef WASH
uniform vec4 wash; // under the drone: place, strength
#endif
uniform vec4 tile;uniform sampler2D rCover,rL,rW;uniform vec3 rMean[13];uniform float rLush,rGl;out vec3 wp;out vec3 vn;out vec3 uv;flat out vec3 vc;flat out vec4 ve;
vec3 lit3(vec3 e){e*=e*e*3.;float l=lum(e);return mix(vec3(l)*mix(vec3(1.03,1.,.95),vec3(.86,.96,1.20),clip.x),e,smoothstep(.01,.12-.08*clip.x,l))+mix(vec3(.012,.0115,.0105),vec3(.008,.012,.022),clip.x);}
void main(){vec2 o=tile.xy+iP.xy;vec4 s=textureLod(rCover,o/terr.x*.5+.5,0.);float d=distance(o,eye.xy),big_=textureLod(uNoise,o*.021,0.).r,mid_=textureLod(uNoise,o*.13+.2,0.).g,tall=textureLod(uNoise,o*.043+.6,0.).b;
 float k=sat((tile.z-d)/(tile.z*.35))*step(.45+.3*fract(iP.z*7.3),min(s.b,textureLod(uSplat,o/terr.x*.5+.5,0.).g)*(1.-s.r));float z=ground(o);
 if(k<=.01||z<sun.w+.15||max(abs(o.x),abs(o.y))>rGl-3.){gl_Position=vec4(2.,2.,2.,1.);return;}
 float c=cos(iP.w),sn=sin(iP.w);vec3 p=aP*(.75+.5*iP.z)*vec3(.92,.92,mix(.30,1.,tall*tall*.9+.35*fract(iP.z*5.1))*k*.92);p.xy=mat2(c,sn,-sn,c)*p.xy;
 float t=eye.w;vec2 gu,w=vec2(sin(t*1.7+o.x*.35+o.y*.2),cos(t*1.3+o.y*.4))*.5+.35*((gu=textureLod(uNoise,o*.02+t*.04,0.).rg)*2.-1.);
 p.xy+=w*o3.y*.14*aUv.y*aUv.y*(.4+tall);
#ifdef WASH
 float cl=textureLod(uNoise,o*.23+.31,0.).b,cs=textureLod(uNoise,o*.71,0.).r;p.z*=mix(.45,1.60,smoothstep(.25,.80,cl*.7+cs*.3)); // tufts and hollows
 vec2 wq=o-wash.xy;float wl=length(wq),wk=wash.w*exp(-wl*wl*.45)*exp(-max(wash.z-z,0.)*.55)*aUv.y;p.xy+=wq/max(wl,.05)*wk*(.20+.05*sin(t*31.+o.x*9.)+.04*sin(t*23.+o.y*7.));p.z*=1.-.55*wk;
#endif
 wp=vec3(o,z-.02)+p;vn=normalize(vec3(mat2(c,sn,-sn,c)*aN.xy,.9));uv=vec3(aUv.xy,1.);
 vec2 l=clamp(o/rGl*.5+.5,.004,.996);ve=vec4(lit3(textureLod(rL,l,0.).rgb),textureLod(rW,l,0.).b);
 vec3 green=mix(mix(vec3(1.05,.93,.70),vec3(.72,.86,.55),smoothstep(.35,.65,big_)),vec3(.50,.74,.32),abs(rLush)*.8)*mix(.55,.95,mid_);
 vc=rMean[12]*green*vec3(.90,1.04,.88)*mix(.85,1.25,fract(iP.z*13.7))*(1.+(gu.x-.5)*.25*o3.y);gl_Position=vp*vec4(wp-eye.xyz,1.);}
)";
inline const char* kRealGrassF = R"(
in vec3 wp;in vec3 vn;in vec3 uv;flat in vec3 vc;flat in vec4 ve;out vec4 o;uniform float rLush;
void main(){vec4 A=texture(uA,vec3(uv.xy,20.));vec2 fx=fwidth(uv.xy)*float(textureSize(uA,0).x);A.a*=1.+max(log2(max(max(fx.x,fx.y),1.)),0.)*.22;
 if(A.a<(o4.w>1.5?.16+.62*jig()/6.2832:.40))discard;
 vec3 V=eyeM()-wp;float d=length(V);V/=d;float up=uv.y,b=sat((ve.a-.07)/.88);
 if(o1.x>.5){float s=o4.w>1.5?crisp(wp,vec3(0,0,1),4):cascade(0,wp,vec3(0,0,1),jig(),3);if(s>=0.)b=s*smoothstep(0.,.14,b);}
#ifdef TRACED
 b*=cloudShade(wp);
#endif
 vec3 alb=vc*mix(.55,1.9,A.r)*mix(.88,.58,sat(d/40.));alb=mix(alb,vec3(lum(alb))*vec3(1.6,1.32,.80),A.g*mix(.85,.40,abs(rLush)));float deep=mix(mix(.28,1.12,smoothstep(0.,.75,up)),1.,sat(d/60.));
 vec3 n=normalize(vec3(vn.xy*(dot(vn,V)<0.?-.55:.55),1.));float nl=sat(dot(n,sun.xyz)*.8+.12),th=pow(sat(-dot(V,sun.xyz)),3.)*up*mix(.50,.10,sat(d/45.)); // far away a clump is one with the ground
 vec3 amb=ve.rgb*alb*deep,S=sunCol.rgb*b*mix(deep,1.,.3);vec3 c=amb+alb*S*nl+sqrt(alb)*alb*vec3(1.5,1.6,.7)*S*th*1.4;
#ifdef TRACED // deep shade between the blades, light that shines through them and a gleam on their tips
 deep=mix(mix(.10,1.30,smoothstep(.02,.70,up)),1.,.75*sat(d/70.));S=sunCol.rgb*b*mix(deep,1.,.12);amb=ve.rgb*alb*mix(deep,deep*deep,.35);
 float gl=pow(sat(dot(normalize(vec3(vn.xy*.35,1.)),normalize(V+sun.xyz))),24.)*up*up*sat(1.4-d/40.);
 vec3 lit=alb*S*nl+sqrt(alb)*alb*vec3(1.55,1.7,.55)*S*th*2.3+S*gl*.035;
 tell(vec3(0,0,1),vec3(0,0,1),lit,1.,0.,0.);o=vec4(amb,1.);return;
#endif
 o=vec4(c,lum(amb)/max(lum(c),1e-4));}
)";
// Fields, woods and mountains around the map.
inline const char* kRealFarV = R"(
layout(location=0) in vec3 aP;layout(location=2) in vec3 aN;layout(location=4) in vec4 aC;out vec3 wp;out vec3 vn;out vec4 vc;void main(){wp=aP;vn=aN;vc=aC;gl_ClipDistance[0]=aP.z-sun.w+.02;gl_Position=vp*vec4(turned(aP)-eye.xyz,1.);}
)";
inline const char* kRealFarF = R"(
in vec3 wp;in vec3 vn;in vec4 vc;out vec4 o;uniform vec3 rMean[13];uniform vec3 rEdge;uniform float rLush;
void main(){vec3 V=eyeM()-wp;float d=length(V);V/=d;vec3 N=normalize(vn);vec2 p=wp.xy;
 vec4 big=texture(uNoise,p*.021),mid=texture(uNoise,p*.13+.2),far4=texture(uNoise,p*.0043+.3);
 vec3 own=texture(rA,vec3(p/TL[12],12.)).rgb*mix(mix(vec3(1.05,.93,.70),vec3(.72,.86,.55),smoothstep(.35,.65,big.r)),vec3(.50,.74,.32),abs(rLush)*.55)*mix(.55,.95,mid.g);
 vec3 wild=vc.rgb*vc.rgb*mix(.62,1.38,mix(big.g*.55+mid.b*.45,far4.r*.5+big.b*.5,smoothstep(150.,700.,d)));
 N=normalize(N+vec3((far4.xy-.5)*.5*smoothstep(150.,500.,d),0.));
 if(o4.w>.5&&vc.a>.3){ // rock with ledges and gullies, snow lies where it can
  vec2 q=N.z>.8?p:abs(N.x)>abs(N.y)?wp.yz:wp.xz;vec3 r1=texture(rN,vec3(q/170.,10.)).rgb,r2=texture(rN,vec3(q.yx/47.+.3,10.)).rgb;float ht=r1.b*.55+r2.b*.45,st=smoothstep(.93,.72,N.z),white=smoothstep(.35,.75,lum(vc.rgb));
  wild*=mix(1.,mix(.45,1.55,ht),mix(.35,1.,st));wild=mix(wild,vec3(.15,.143,.135)*mix(.5,1.5,ht),white*st*smoothstep(.62,.40,ht+.25*(far4.b-.5)+.6*(N.z-.72)));
  vec2 gr=(r1.xy+r2.xy-1.)*mix(.35,1.1,st);vec3 T=normalize(cross(vec3(0,0,1),N)+1e-4);N=normalize(N+T*gr.x+cross(N,T)*gr.y);}
 vec3 alb=mix(own,wild,smoothstep(.0,1.,vc.a+(big.b-.5)*.5*step(.01,vc.a)*step(vc.a,.99)));
#ifdef TRACED
 o=vec4(alb*(sunCol.rgb*cloudShade(wp)*max(dot(N,sun.xyz),0.)+rEdge*(.6+.4*N.z)),.5);return;
#endif
 o=vec4(alb*(sunCol.rgb*max(dot(N,sun.xyz),0.)+rEdge*(.6+.4*N.z)),.5);}
)";
inline const char* kRealSkyF = R"(
in vec2 t;out vec4 o;
void main(){vec4 q=ivp*vec4(t*2.-1.,1.,1.);vec3 d=normalize(q.xyz/q.w);if(o3.z>.5)d.z=-d.z;vec3 c=skyAt(d,0.);c=mix(fogCol.rgb,c,smoothstep(-.05,-.004,d.z));
 c+=sunCol.rgb*smoothstep(.99990,.99996,dot(d,sun.xyz))*30.*(1.-clip.x);o=vec4(c,0.);}
)";
// The camera opens up in the dark like every FPV camera: one pixel that follows the brightness of the picture.
inline const char* kRealEyeF = R"(
in vec2 t;out vec4 o;uniform sampler2D uCol;
void main(){float s=0.,w=0.;for(int i=0;i<64;i++){vec2 u=fract(vec2(float(i)+.5,float(i)*24.+.5)/vec2(64.,39.)+eye.w*vec2(.37,.61));float k=1.2-dot(u-.5,u-.5)*2.;s+=log(clamp(lum(textureLod(uCol,u,0.).rgb),.002,4.))*k;w+=k;}
 o=vec4(clamp(pow(.225/exp(s/w),.86)*mix(1.,.62,clip.x),.95,22.));}
)";
// A pane that nobody can fly through: the sky in the glass, and behind it a dim room with curtains.
inline const char* kPaneV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec3 aN;layout(location=2) in vec3 aT;layout(location=3) in vec4 aUv;layout(location=4) in float aS;layout(location=5) in vec4 aE;
out vec3 wp;flat out vec3 vn;flat out vec3 vt;out vec4 uv;flat out float vs;flat out float ve;void main(){wp=aP;vn=aN;vt=aT;uv=aUv;vs=aS;ve=aE.x;gl_ClipDistance[0]=aP.z-sun.w+.02;gl_Position=vp*vec4(turned(aP)-eye.xyz,1.);}
)";
inline const char* kPaneF = R"(
in vec3 wp;flat in vec3 vn;flat in vec3 vt;in vec4 uv;flat in float vs;flat in float ve;out vec4 o;uniform vec3 rEdge;
void main(){vec3 V=normalize(eyeM()-wp),N=normalize(vn),T=normalize(vt),B=vec3(0,0,1);vec2 q=uv.xy,S=uv.zw;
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
struct IceSpot {  // where a piece of wall lies in the finished picture
  float x = 0, y = 0;
  int page = 0;
  bool pane = false;
};
struct RealMapGL {  // of one map
  uint32_t uid = 0, shape = 0;
  int size = 0;
  std::string dir;
  GLuint tvao = 0, tvbo = 0;
  int tn = 0, solid = 0;
  GLuint vao = 0, vbo = 0, colour = 0, relief = 0;
  int rel = 0;  // detail of the broken edges
  bool iced = false, thin = false;  // frozen, see hd_frozen.h; the relief pictures are only small copies
  Relief keep;
  GLuint gvao = 0, gvbo = 0;
  int gn = 0;  // panes
  RealLayout keepL;
  // The finished picture of the map: layers, stains and shadows in one. Extreme performance draws it, the rays of extreme+ look into it.
  GLuint ice = 0, tone = 0;
  double iceDens = 0, iceGround = 0;
  int icePage = 0, icePages = 0;
  std::shared_ptr<std::vector<IceSpot>> spots;
  std::vector<ReliefCell> cells;
  Tex light, way, gLight, gWay, cover, pano;
  Tex newThings;      // the picture of its objects, when it needs another one than the map before
  bool tall = false;  // with signs below
  float mean[13][3] = {}, edge[3] = {};
  float skyTop[3] = {}, skyLow[3] = {}, fog[3] = {};
  float turn = 0, wear = 1, dado = 1, tile[13] = {};
  std::vector<Buf> land;
  void freeShapes() {
    for (GLuint* v : {&vao, &tvao, &gvao}) glDeleteVertexArrays(1, v), *v = 0;
    for (GLuint* b : {&vbo, &tvbo, &gvbo}) glDeleteBuffers(1, b), *b = 0;
    for (Tex* t : {&light, &way, &gLight, &gWay, &cover, &pano}) drop(*t);
    for (auto& b : land) b.free();
    land.clear(), cells.clear(), tn = solid = gn = 0;
  }
  void free() {
    freeShapes(), drop(newThings);
    for (GLuint* t : {&colour, &relief, &ice, &tone}) glDeleteTextures(1, t), *t = 0;
    size = 0, uid = 0, iced = thin = false, dir.clear(), keep = {}, keepL = {}, spots.reset();
  }
};
struct RealGL : RealMapGL {
  Prog wall, ground, sky, eye, thing, far_, grass, pane;
  Prog traced[5];  // wall, thing, ground, land and grass again, for hd_trace.h
  Tex things;
  bool thingsTall = false;
  Tex open;  // how far the camera has opened up
  bool fresh = true;
  bool noIce = false;  // no room for it on this graphics card
} R;
const char* const kLayer[13] = {"concrete", "floor", "plaster", "office", "brick",   "rust", "sheet",
                                "wood",     "tiles", "roof",    "rubble", "asphalt", "grass"};
bool realMap(const World& w) { return !w.light.empty(); }
int iceBudget(const HdOptions& o = S.o) {  // millions of pixels
  if (o.frozen) return o.frozen;
  if ((!o.rayMirrors && !o.rayLight) || R.noIce) return 0;
  static const char* e = std::getenv("FPV_FROZEN");
  return e ? atoi(e) : 200;
}
int iceKind(const HdOptions& o = S.o) { return o.frozen ? 2 + o.frozen : 1000 + iceBudget(o); }
void paneAttribs(int stride) {
  auto at = [&](GLuint i, int n, GLenum type, bool n_, size_t o) { glEnableVertexAttribArray(i), glVertexAttribPointer(i, n, type, n_, stride, (void*)o); };
  at(0, 3, GL_FLOAT, false, offsetof(GlassVtx, p)), at(1, 3, GL_BYTE, true, offsetof(GlassVtx, n)), at(2, 3, GL_BYTE, true, offsetof(GlassVtx, t));
  at(3, 4, GL_FLOAT, false, offsetof(GlassVtx, uv)), at(4, 1, GL_FLOAT, false, offsetof(GlassVtx, seed)), at(5, 4, GL_UNSIGNED_BYTE, true, offsetof(GlassVtx, e));
}
// Programs for these maps, each as a piece of work of its own.
template <class F>
void realPrograms(F each) {
  using namespace glsl;
  if (R.wall.id) return;
  static const std::string C = kCommon;
  static const std::string VC = [] {
    std::string v = C;
    for (size_t q; (q = v.find("gl_FragCoord")) != std::string::npos;) v.replace(q, 12, "vec4(0.)");
    return v;
  }();
  each([] { if (!R.ground.id) R.ground = link(VC + kRealGroundV, C + kRealSun + kSigns + kRealLight + kRealGroundF); });
  each([] { if (!R.thing.id) R.thing = link(VC + kThingV, C + kRealSun + kSigns + kRealLight + kThingF); });
  each([] { if (!R.grass.id) R.grass = link(VC + kRealGrassV, C + kRealSun + kRealGrassF); });
  each([] { if (!R.eye.id) R.eye = link(kFull, C + kRealEyeF), R.open = tex(1, 1, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false); });
  each([] { if (!R.far_.id) R.far_ = link(VC + kRealFarV, C + kRealSun + kSigns + kRealLight + kRealFarF); });
  each([] { if (!R.sky.id) R.sky = link(kFull, C + kRealSun + kRealLight + kRealSkyF); });
  each([] { if (!R.pane.id) R.pane = link(VC + kPaneV, C + kRealSun + kRealLight + kPaneF); });
  each([] { if (!R.wall.id) R.wall = link(VC + kRealV, C + kRealSun + kSigns + kRealLight + kRealF); });
}
using Real = std::shared_ptr<RealMapGL>;
// A large block of corners goes over in parts of four megabytes.
template <class T>
void bigBuffer(const Upload& up, const Real& to, GLuint RealMapGL::* vao, GLuint RealMapGL::* vbo, std::vector<T> v, void (*attribs)()) {
  auto d = std::make_shared<std::vector<T>>(std::move(v));
  const size_t all = d->size() * sizeof(T), part = size_t(4) << 20;
  up([=] {
    glGenVertexArrays(1, &((*to).*vao)), glGenBuffers(1, &((*to).*vbo));
    glBindVertexArray((*to).*vao), glBindBuffer(GL_ARRAY_BUFFER, (*to).*vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(all), nullptr, GL_STATIC_DRAW);
    attribs();
    glBindVertexArray(0);
  });
  for (size_t at = 0; at < all; at += part)
    up([=] {
      glBindBuffer(GL_ARRAY_BUFFER, (*to).*vbo);
      glBufferSubData(GL_ARRAY_BUFFER, GLintptr(at), GLsizeiptr(std::min(part, all - at)), (const char*)d->data() + at);
      glBindBuffer(GL_ARRAY_BUFFER, 0);
    });
}
struct Small {  // what the graphics card gets: two thirds of the size
  float p[3], uv[2];
  uint16_t lm[2], edge[4];
  int8_t n[4], t[4];
  uint8_t c[4], m[4];
};
void smallAttribs() {
  auto at = [&](int i, int n, GLenum type, bool norm_, size_t o) {
    glEnableVertexAttribArray(i), glVertexAttribPointer(i, n, type, norm_, sizeof(Small), (void*)o);
  };
  at(0, 3, GL_FLOAT, false, offsetof(Small, p)), at(1, 2, GL_FLOAT, false, offsetof(Small, uv)),
      at(2, 2, GL_UNSIGNED_SHORT, true, offsetof(Small, lm));
  at(3, 4, GL_UNSIGNED_SHORT, true, offsetof(Small, edge)), at(4, 3, GL_BYTE, true, offsetof(Small, n)),
      at(6, 3, GL_BYTE, true, offsetof(Small, t));
  at(7, 4, GL_UNSIGNED_BYTE, true, offsetof(Small, c)), at(8, 4, GL_UNSIGNED_BYTE, true, offsetof(Small, m));
  glDisableVertexAttribArray(5), glVertexAttrib4f(5, 0, 0, 0, 0);  // tells the shadow pass that nothing here has holes
}
void thingAttribs() {
  auto at = [&](int i, int n, GLenum type, bool norm_, size_t o) {
    glEnableVertexAttribArray(i), glVertexAttribPointer(i, n, type, norm_, sizeof(ThingVtx), (void*)o);
  };
  at(0, 3, GL_FLOAT, false, 0), at(1, 4, GL_BYTE, true, offsetof(ThingVtx, n)), at(2, 2, GL_UNSIGNED_SHORT, true, offsetof(ThingVtx, uv));
  at(3, 4, GL_UNSIGNED_BYTE, true, offsetof(ThingVtx, e));
}
int relief(const HdOptions& o) { return iceBudget(o) ? iceKind(o) : o.fine > 2 ? 2 : o.fine ? 0 : 1; }
uint32_t shapeOf(const World& w) {
  uint32_t shape = 2166136261u;  // the same map loaded once more keeps its frozen picture
  for (auto& f : w.faces)
    for (uint32_t v : {uint32_t(int(f.d * 512)), uint32_t(int(f.n.x * 99)) ^ uint32_t(int(f.n.y * 99)) << 12, uint32_t(f.c.r | f.c.g << 8 | f.c.b << 16 | f.mat << 24)}) shape = (shape ^ v) * 16777619u;
  return shape;
}
// Everything of a map for the graphics card. photos: the photographs of the surfaces are there already.
void realMake(const World& w, const HdOptions& o, bool photos, const Real& to, const Upload& up) {
  auto step = [&](double x) {
    if (!up.p) loadStep(x);
    return !up.stopped();
  };
  RealMapGL& n = *to;
  const int size = o.texSize <= 512 ? 512 : 1024;
  n.uid = w.uid, n.shape = shapeOf(w), n.rel = relief(o), n.size = size, n.dir = w.light + "/";
  const std::string& dir = n.dir;
  if (!photos)
    for (bool relief : {false, true}) {
      std::vector<Picture> pics(13);
      std::vector<std::thread> th;
      std::atomic<int> next{0};
      const bool quiet = calm();
      for (int k = 0; k < clampv((int)std::thread::hardware_concurrency() - quiet, 1, 6); k++)
        th.emplace_back([&, &relief = relief] {
          if (quiet) calmDown();
          for (int i; (i = next++) < 13;) {
            Picture p = loadPicture(n.dir + kLayer[i] + (relief ? "_n.jpg" : ".jpg"));
            if (!p) continue;
            if (p.w > size) p = loadPicture(n.dir + kLayer[i] + (relief ? "_n.jpg" : ".jpg"), p.w / size);
            if (p.w < size) {  // smaller pictures are enlarged softly
              Picture b;
              b.w = b.h = size, b.px.resize(size_t(size) * size * 3);
              for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++) {
                  const double X = (x + .5) * p.w / size - .5 + p.w, Y = (y + .5) * p.h / size - .5 + p.h;
                  const int a = (int)X, c = (int)Y;
                  const double u = X - a, v = Y - c;
                  for (int q = 0; q < 3; q++) {
                    auto at = [&](int i2, int j2) { return p.px[(size_t(j2 % p.h) * p.w + i2 % p.w) * 3 + q]; };
                    b.px[(size_t(y) * size + x) * 3 + q] = uint8_t((at(a, c) * (1 - u) + at(a + 1, c) * u) * (1 - v) +
                                                                   (at(a, c + 1) * (1 - u) + at(a + 1, c + 1) * u) * v + .5);
                  }
                }
              p = std::move(b);
            }
            pics[i] = std::move(p);
          }
        });
      for (auto& x : th) x.join();
      if (!step(relief ? .54 : .42)) return;
      GLuint RealMapGL::* t = relief ? &RealMapGL::relief : &RealMapGL::colour;
      up([to, t, size, relief] {
        glGenTextures(1, &((*to).*t));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, (*to).*t);
        for (int m = 0; size >> m; m++)
          glTexImage3D(GL_TEXTURE_2D_ARRAY, m, relief ? GL_RGB8 : GL_SRGB8, size >> m, size >> m, 13, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        GLfloat most = 1;
        const char* gpu = (const char*)glGetString(GL_RENDERER);
        const bool software = gpu && (strstr(gpu, "llvmpipe") || strstr(gpu, "softpipe"));
        glGetFloatv(0x84FF, &most);
        if (glGetError() == GL_NO_ERROR && most > 1 && !software)
          glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, std::min(size > 512 ? 8.f : 4.f, most));
      });
      for (int i = 0; i < 13; i++) {
        if (!pics[i]) throw std::runtime_error(std::string("cannot read ") + dir + kLayer[i]);
        if (!relief)
          for (int q = 0; q < 3; q++) {
            double s = 0;
            int c = 0;
            for (size_t k = size_t(q); k < pics[i].px.size(); k += 3 * 97) s += lin(pics[i].px[k]), c++;
            n.mean[i][q] = float(std::max(s / c, .004));
          }
        up([to, t, size, i, px = std::move(pics[i].px)] {
          glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, (*to).*t);
          glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
          glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, size, size, 1, GL_RGB, GL_UNSIGNED_BYTE, px.data());
        });
      }
      up([to, t] { glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D_ARRAY, (*to).*t), glGenerateMipmap(GL_TEXTURE_2D_ARRAY); });
    }
  if (!step(.65)) return;
  const RealLayout L = realLayout(w);
  Relief m = buildRelief(w, L, o.fine ? 0 : 1, o.fine > 2 || o.frozen);
  if (up.stopped()) return;
  n.cells = std::move(m.cells);
  std::vector<Small> sv(m.v.size());
  for (size_t i = 0; i < sv.size(); i++) {
    const RealVtx& a = m.v[i];
    Small& o = sv[i];
    std::copy(a.p, a.p + 3, o.p), std::copy(a.uv, a.uv + 2, o.uv), std::copy(a.n, a.n + 4, o.n), std::copy(a.t, a.t + 4, o.t), std::copy(a.c, a.c + 4, o.c), std::copy(a.m, a.m + 4, o.m);
    for (int k = 0; k < 2; k++) o.lm[k] = uint16_t(clampv(a.lm[k], 0.f, 1.f) * 65535 + .5f);
    for (int k = 0; k < 4; k++) o.edge[k] = uint16_t(clampv(a.edge[k], 0.f, 1.f) * 65535 + .5f);  // one metre and more are the same
  }
  bigBuffer(up, to, &RealMapGL::vao, &RealMapGL::vbo, std::move(sv), smallAttribs);
  if (!o.frozen && !m.glass.empty()) {
    n.gn = (int)m.glass.size();
    bigBuffer(up, to, &RealMapGL::gvao, &RealMapGL::gvbo, m.glass, +[] { paneAttribs(sizeof(GlassVtx)); });
  }
  if (iceBudget(o)) n.keep.v = std::move(m.v), n.keep.glass = std::move(m.glass), n.keepL = L;
  const Picture light = loadPicture(dir + "light.jpg"), way = loadPicture(dir + "way.jpg"), gLight = loadPicture(dir + "ground.jpg"),
                gWay = loadPicture(dir + "groundway.jpg");
  if (!gLight || !gWay) throw std::runtime_error("cannot read " + dir + "ground.jpg");
  ThingMesh tm = thingMesh(w, L, {light, way, gLight, gWay}, o.texSize <= 512);
  n.tn = (int)tm.v.size(), n.solid = tm.solid;
  if (!step(.85)) return;
  bigBuffer(up, to, &RealMapGL::tvao, &RealMapGL::tvbo, std::move(tm.v), thingAttribs);
  n.tall = !w.glows.empty();
  if (n.tn && (!R.things.id || R.thingsTall != n.tall))
    up([to, c = thingPicture(dir)] {
      if (R.things.id && R.thingsTall == to->tall) return;
      to->newThings = tex(c.w, c.h, GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, c.px.data(), true, false);
      glGenerateMipmap(GL_TEXTURE_2D);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR),
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 5);
    });
  auto picture = [&](Tex RealMapGL::* t, Picture p, bool repeatX) {
    up([to, t, repeatX, p = std::move(p)] {
      (*to).*t = tex(p.w, p.h, GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, p.px.data(), true, false);
      glGenerateMipmap(GL_TEXTURE_2D);
      if (!repeatX) return;
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    });
  };
  std::ifstream kf(dir + "light.txt");
  uint32_t key = 0;
  kf >> key;
  if (key == L.key)
    picture(&RealMapGL::light, light, false), picture(&RealMapGL::way, way, false);
  else {  // the shapes changed since the light was worked out: even light is better than wrong light
    fprintf(stderr, "%slight.jpg does not fit this map any more, run tools/bake.sh\n", dir.c_str());
    const Picture e{1, 1, {80, 80, 82}}, f{1, 1, {128, 128, 255}};
    picture(&RealMapGL::light, e, false), picture(&RealMapGL::way, f, false);
  }
  {
    std::vector<Vtx> v;
    for (auto& a : landMesh(w, S.o.texSize <= 512)) {
      auto c = [&](int q) { return uint8_t(clampv(std::sqrt((double)a.c[q]), 0., 1.) * 255 + .5); };
      v.push_back(vertex(a.p, a.n, {1, 0, 0}, 0, 0, 0, {c(0), c(1), c(2)}, 0, uint8_t(a.wild * 255 + .5)));
    }
    up([to, v = std::move(v)] { to->land = {upload(v)}; });
  }
  picture(&RealMapGL::gLight, gLight, false), picture(&RealMapGL::gWay, gWay, false);
  up([to, c = groundCover(w, 1024)] { to->cover = tex(1024, 1024, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, c.data(), true, false); });
  const Picture sky = loadPicture(dir + "sky.jpg"), &gl = gLight;
  if (!sky) throw std::runtime_error("cannot read " + dir + "sky.jpg");
  picture(&RealMapGL::pano, sky, true);
  auto mean = [](const Picture& p, double y0, double y1, double scale, float* o) {
    double c[3] = {}, k = 0;
    for (int y = int(y0 * p.h); y < int(y1 * p.h); y++)
      for (int x = 0; x < p.w; x += 3, k++)
        for (int q = 0; q < 3; q++) {
          const double v = p.px[(size_t(y) * p.w + x) * 3 + q] / 255.;
          c[q] += std::min((scale < 4 ? v : 1) * v * v * scale, 1.5);
        }
    for (int q = 0; q < 3; q++) o[q] = float(c[q] / k);
  };
  mean(sky, 0, .4, 4, n.skyTop), mean(sky, .60, .82, 4, n.skyLow), mean(sky, .84, .88, 4, n.fog), mean(gl, 0, .03, 3, n.edge);
  const V3 sun = w.theme.sun;
  std::copy(w.tile, w.tile + 13, n.tile), n.wear = (float)w.wear, n.dado = w.dado;
  n.turn = float(w.theme.skySun / 360 + std::atan2(sun.y, sun.x) / (2 * kPi));
}
// It takes the place of the map before.
void realTake(RealMapGL& n) {
  const bool photos = !n.colour;
  if (photos) std::swap(n.colour, R.colour), std::swap(n.relief, R.relief), std::copy(R.mean[0], R.mean[0] + 39, n.mean[0]);
  R.RealMapGL::free();
  static_cast<RealMapGL&>(R) = std::move(n);
  n = {};
  if (R.newThings.id) drop(R.things), R.things = R.newThings, R.newThings = {}, R.thingsTall = R.tall;
  R.fresh = true;
}
void realBuild(const World& w) {
  realPrograms([](auto f) { f(); });
  const int size = S.o.texSize <= 512 ? 512 : 1024, rel = relief(S.o);
  const std::string dir = w.light + "/";
  if (R.uid && R.uid != w.uid && R.iced && R.dir == dir && R.rel == iceKind() && R.shape == shapeOf(w)) R.uid = w.uid;
  if (R.uid == w.uid && R.rel == rel && R.size == size && R.dir == dir) return;
  const bool photos = R.colour && !R.thin && R.size == size && R.dir == dir;
  if (photos)
    R.freeShapes();
  else
    R.RealMapGL::free();
  if (R.ice) glDeleteTextures(1, &R.ice), glDeleteTextures(1, &R.tone), R.ice = R.tone = 0;
  const auto n = std::make_shared<RealMapGL>();
  realMake(w, S.o, photos, n, {});
  realTake(*n);
}
void realFree() {  // the game look needs none of it, and it is most of the video memory
  if (!R.colour) return;
  R.RealMapGL::free();
  drop(R.things);
}
void realFrame(FrameData& fr) {
  for (int i = 0; i < 3; i++) fr.skyTop[i] = R.skyTop[i], fr.skyLow[i] = R.skyLow[i], fr.fogCol[i] = R.fog[i];
  const auto& T = S.world->theme;
  fr.sunCol[0] = (float)T.sunLight.x, fr.sunCol[1] = (float)T.sunLight.y, fr.sunCol[2] = (float)T.sunLight.z;
}
void realEye(double dt) {
  target(S.fAny, R.open.id, 1, 1);
  R.eye.use(), R.eye.tex("uCol", 0, S.col.id);
  glEnable(GL_BLEND), glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
  glBlendColor(0, 0, 0, R.fresh ? 1.f : (float)std::min(1., dt * 3.5));
  full();
  glDisable(GL_BLEND), glBlendColor(0, 0, 0, 0);
  R.fresh = false;
}
bool mirrored() { return S.fr.o3[2] > .5f; }  // the picture in the water is being painted
bool insideM(const Mat4& cull, V3 lo, V3 hi, bool persp) {
  if (mirrored()) std::swap(lo.z, hi.z), lo.z = 2 * S.fr.sun[3] - lo.z, hi.z = 2 * S.fr.sun[3] - hi.z;
  return inside(cull, lo, hi, persp);
}
struct AboveWater {  // while the picture in the water is painted, nothing below the water belongs into it
  AboveWater() { if (mirrored()) glEnable(GL_CLIP_DISTANCE0); }
  ~AboveWater() { glDisable(GL_CLIP_DISTANCE0); }
};
// Walls near by with everything that has broken off, farther away as plain surfaces. reach 0: the plain ones only.
double reliefReach() {
  if (mirrored()) return S.o.frozen ? 0 : 45;
  if (S.o.frozen) return 42;
  return S.o.fine >= 3 ? 160 : S.o.fine ? 110 : S.o.texSize > 512 ? 75 : 45; }
void realWalls(const Mat4& cull, bool persp, double reach) {
  glBindVertexArray(R.vao);
  static std::vector<std::pair<double, const ReliefCell*>> seen;  // the nearest first: what they hide is never painted
  seen.clear();
  for (auto& c : R.cells)
    if (insideM(cull, c.lo, c.hi, persp)) seen.push_back({away(c.lo, c.hi), &c});
  std::sort(seen.begin(), seen.end());
  for (auto& [d, c] : seen) {
    const bool near_ = d < reach * reach;
    glDrawArrays(GL_TRIANGLES, near_ ? c->first : c->plain, near_ ? c->n : c->plainN);
  }
}
void realPaneDraw() {
  if (!R.gn) return;
  R.pane.use(), R.pane.tex("rSky", 14, R.pano.id), R.pane.f("rTurn", R.turn), glUniform3fv(R.pane.at("rEdge"), 1, R.edge);
  glEnable(GL_POLYGON_OFFSET_FILL), glPolygonOffset(-1, -4);
  glBindVertexArray(R.gvao);
  glDrawArrays(GL_TRIANGLES, 0, R.gn);
  glDisable(GL_POLYGON_OFFSET_FILL);
}
void realFar(Prog& p);
// The signs that matter most from here, as large as they look. One behind a wall has no place in a puddle: a few rays tell, and every
// sign comes and goes softly.
struct SignView {
  float p[16][4], u[16][4], c[16][4], t[16][4];
  int n = 0;
  uint32_t uid = 0;
  std::vector<float> seen, want;
  std::vector<SignCell> cells;
  size_t next = 0;
} gSigns;
void signsFrame() {
  auto& g = gSigns;
  const World& w = *S.world;
  g.n = 0;
  if (w.glows.empty() || !R.things.id || (S.traced && S.o.rayMirrors) || (!S.o.reflections && !S.o.frozen)) return;
  if (g.uid != w.uid) {
    g.uid = w.uid, g.next = 0;
    g.seen.assign(w.glows.size(), 0), g.want.assign(w.glows.size(), 0), g.cells = signCells(w.light);
  }
  static std::vector<std::pair<float, int>> best;
  best.clear();
  const V3 fwd{S.fr.vp.m[2], S.fr.vp.m[6], 0};
  for (size_t i = 0; i < w.glows.size(); i++) {
    const NeonSign& a = w.glows[i];
    if (a.power < .5f || std::fabs(a.v.z) < .9 * len(a.v)) continue;
    const V3 to = a.pos - S.eye;
    const double d = len(to), r = len(a.u) + len(a.v);
    if (d > 70 || dot(cross(a.u, a.v), to) > 0 || dot(fwd, to) < -r * len(fwd)) continue;
    best.push_back({float(std::sqrt(len(a.u) * len(a.v)) / (d + 3)), (int)i});
  }
  const size_t many = std::min<size_t>(best.size(), 40);
  std::partial_sort(best.begin(), best.begin() + long(many), best.end(), [](auto& a, auto& b) { return a.first > b.first; });
  best.resize(many);
  const int rays = std::min(std::max(4, int(S.dt * 240)), 40);  // the slower the pictures come, the more for each
  for (int k = 0; k < rays && many; k++) {
    const int i = best[g.next++ % many].second;
    const V3 mid = w.glows[i].pos + norm(cross(w.glows[i].u, w.glows[i].v)) * .05;
    bool open = false;
    for (double low : {0., .7}) {  // from the eye, and from the street in front of it
      const V3 from = S.eye + V3{fwd.x, fwd.y, 0} * (low * 4) - V3{0, 0, std::max(0., S.eye.z - w.ground(S.eye.x, S.eye.y) - .4) * low}, to = mid - from;
      double t;
      V3 n;
      Color3 c;
      open = open || !w.raycast(from, norm(to), len(to) - .1, t, n, c);
    }
    g.want[i] = open;
  }
  const float cut = many > 16 ? best[16].first : 0, top = many ? best[0].first : 1;
  for (auto& [score, i] : best) {
    if (g.cells.empty()) return;
    g.seen[i] += (g.want[i] - g.seen[i]) * std::min(1.f, float(S.dt) * 6);
    if (g.n == 16 || g.seen[i] < .01f) continue;
    const NeonSign& a = w.glows[i];
    const double l = len(a.u);
    const float k = g.seen[i] * clampv((score - cut) / std::max(top * .08f, 1e-5f), 0.f, 1.f);
    for (int q = 0; q < 3; q++) g.p[g.n][q] = (float)a.pos[q], g.u[g.n][q] = float(a.u[q] / l), g.c[g.n][q] = float(a.light[q]);
    const SignCell& e = g.cells[a.cell];  // the signs hang below the objects, two thirds down
    g.t[g.n][0] = (float)e.u0, g.t[g.n][1] = float((2 + e.v0) / 3), g.t[g.n][2] = (float)e.u1, g.t[g.n][3] = float((2 + e.v1) / 3);
    g.p[g.n][3] = (float)len(a.v), g.u[g.n][3] = (float)l, g.c[g.n][3] = k, g.n++;
  }
}
void signsTell(Prog& p) {
  glUniform1i(p.at("nN"), gSigns.n);
  if (gSigns.n) glUniform4fv(p.at("nP"), gSigns.n, gSigns.p[0]), glUniform4fv(p.at("nU"), gSigns.n, gSigns.u[0]), glUniform4fv(p.at("nC"), gSigns.n, gSigns.c[0]), glUniform4fv(p.at("nT"), gSigns.n, gSigns.t[0]);
  if (p.at("nTex") >= 0) p.tex("nTex", 30, R.things.id);
}
void realDraw() {
  const AboveWater above;
  signsFrame();
  auto common = [&](Prog& p, GLuint l, GLuint way) {
    p.use();
    glActiveTexture(GL_TEXTURE0 + 0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.colour), glUniform1i(p.at("rA"), 0);
    glActiveTexture(GL_TEXTURE0 + 1), glBindTexture(GL_TEXTURE_2D_ARRAY, R.relief), glUniform1i(p.at("rN"), 1);
    p.tex("rL", 2, l), p.tex("rW", 3, way), p.tex("rSky", 14, R.pano.id), p.f("rTurn", R.turn);
    glUniform3fv(p.at("rMean"), 13, R.mean[0]), glUniform1fv(p.at("TL"), 13, R.tile);
    p.f("rWear", R.wear), p.f("rDado", R.dado), p.f("rAshlar", S.world->hewn ? 1.f : 0.f);
    signsTell(p);
  };
  Prog &wall = S.traced ? R.traced[0] : R.wall, &thing = S.traced ? R.traced[1] : R.thing, &ground = S.traced ? R.traced[2] : R.ground,
       &land = S.traced ? R.traced[3] : R.far_;
  common(wall, R.light.id, R.way.id);
  glEnable(GL_CULL_FACE);
  realWalls(S.full, true, reliefReach());
  glDisable(GL_CULL_FACE);
  realPaneDraw();
  if (R.tn) {
    common(thing, R.light.id, R.way.id);
    thing.tex("uThing", 15, R.things.id);
    glBindVertexArray(R.tvao);
    glDrawArrays(GL_TRIANGLES, 0, R.tn);
  }
  common(ground, R.gLight.id, R.gWay.id);
  ground.tex("rCover", 15, R.cover.id), ground.f("rGl", (float)S.world->groundLight), ground.f("rLush", S.world->snowZ < 1e8 ? -(float)S.world->lush : (float)S.world->lush), glUniform3fv(ground.at("rEdge"), 1, R.edge);
  drawBufs(S.ground, S.full, true, mirrored());
  realFar(S.traced ? R.traced[3] : R.far_);
}
void realFar(Prog& p) {
  p.use();
  glActiveTexture(GL_TEXTURE0 + 0), glBindTexture(GL_TEXTURE_2D_ARRAY, R.colour), glUniform1i(p.at("rA"), 0);
  glActiveTexture(GL_TEXTURE0 + 1), glBindTexture(GL_TEXTURE_2D_ARRAY, R.relief), glUniform1i(p.at("rN"), 1);
  p.tex("rL", 2, R.gLight.id), p.tex("rW", 3, R.gWay.id), p.tex("rSky", 14, R.pano.id), p.f("rTurn", R.turn);
  glUniform3fv(p.at("rMean"), 13, R.mean[0]), glUniform1fv(p.at("TL"), 13, R.tile);
  p.f("rWear", R.wear), p.f("rDado", R.dado), p.f("rAshlar", S.world->hewn ? 1.f : 0.f);
  glUniform3fv(p.at("rEdge"), 1, R.edge);
  p.f("rLush", (float)S.world->lush);
  drawBufs(R.land, S.full, true, mirrored());
}
void realSky() {
  R.sky.use(), R.sky.tex("rSky", 14, R.pano.id), R.sky.f("rTurn", R.turn);
  full();
}
Prog& realGrass() {
  Prog& p = S.traced ? R.traced[4] : R.grass;
  p.use(), p.tex("rL", 2, R.gLight.id), p.tex("rW", 3, R.gWay.id), p.tex("rCover", 15, R.cover.id);
  glUniform3fv(p.at("rMean"), 13, R.mean[0]);
  p.f("rGl", (float)S.world->groundLight), p.f("rLush", (float)S.world->lush);
  return p;
}
void realDepth(const Mat4& cull, bool persp, double reach) {
  realWalls(cull, persp, reach);
  if (R.solid) glBindVertexArray(R.tvao), glDrawArrays(GL_TRIANGLES, 0, R.solid);
}
}  // namespace
}  // namespace fpv
