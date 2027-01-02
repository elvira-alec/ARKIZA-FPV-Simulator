// GLSL 3.30 for the enhanced renderer. Everything on screen is computed: there are no image files.
#pragma once
namespace fpv::glsl {
inline const char* kCommon = R"(#version 330 core
layout(std140) uniform Frame{mat4 vp,ivp,pvp;mat4 sm[2];vec4 eye,peye,sun,sunCol,skyTop,skyLow,fogCol,waterCol,res,clip,terr,o1,o2,o3,smr,o4,o5;};
uniform sampler2DArrayShadow uSm;uniform sampler2DArray uSmRaw;uniform sampler2DArray uA,uB;
uniform sampler2D uNoise,uHeight,uSplat;uniform sampler3D uG0,uG1,uG2;
const float PI=3.14159265;
const vec2 PD[16]=vec2[16](vec2(-.942,-.399),vec2(.946,-.769),vec2(-.094,-.929),vec2(.345,.294),vec2(-.916,.458),vec2(-.815,-.879),
 vec2(-.382,.277),vec2(.974,.756),vec2(.443,-.975),vec2(.537,-.474),vec2(-.265,-.418),vec2(.792,.191),vec2(-.242,.997),vec2(-.814,.914),vec2(.199,.786),vec2(.143,-.141));
float ign(vec2 p){return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));}
float igt(vec2 p){return ign(p+peye.w*5.588);} // another pattern every picture, where they are laid over each other
float sat(float x){return clamp(x,0.,1.);}
float lum(vec3 c){return dot(c,vec3(.2126,.7152,.0722));}
// Realistic look: paint-box colours become what a camera measures outdoors. Leaves and meadows are darker and more olive than one thinks.
vec3 real(vec3 a){if(o4.x<.5)return a;float l=lum(a),g=sat((a.g-max(a.r,a.b*1.1))/max(a.g,.01)*2.4);
 return mix(mix(vec3(l),a,.74)*.88,mix(vec3(.86,1.,.40)*l*.60,a*.55,.22),g);}
vec3 meadow(vec3 c,vec2 p){if(o4.x<.5)return c; // dry, lush and trodden patches
 float a=textureLod(uNoise,p*.0071,0.).r,b=textureLod(uNoise,p*.031,0.).g,k=sat((a*.65+b*.35-.40)*2.6);
 return c*mix(vec3(.62,.76,.74),vec3(1.62,1.20,1.10),k);}
float ground(vec2 p){ // the same two triangles per cell as the collision
 vec2 g=(p+terr.x)/terr.y;ivec2 i=clamp(ivec2(floor(g)),ivec2(0),ivec2(terr.z-2.));vec2 f=clamp(g-vec2(i),0.,1.);
 float a=texelFetch(uHeight,i,0).r,b=texelFetch(uHeight,i+ivec2(1,0),0).r,c=texelFetch(uHeight,i+ivec2(0,1),0).r,d=texelFetch(uHeight,i+ivec2(1),0).r;
 return f.x>=f.y?a+(b-a)*f.x+(d-b)*f.y:a+(d-c)*f.x+(c-a)*f.y;}
float cloudCover(vec2 p){vec2 w=eye.w*vec2(.0011,.0006);
 float n=texture(uNoise,p*.00042+w).r*.62+texture(uNoise,p*.0013+w*1.7).g*.27+texture(uNoise,p*.0047-w).b*.11;return smoothstep(.57+.085*o4.x,.92,n);}
float cloudShade(vec3 wp){if(o3.w<.5)return 1.;vec2 p=wp.xy+sun.xy/max(sun.z,.2)*(420.-wp.z);return 1.-.62*cloudCover(p);}
#ifdef TRACED // which pass finishes the light: o5 = shadows of plants and ground alone, mist, rain, mirrors
vec2 oct(vec3 n){n/=abs(n.x)+abs(n.y)+abs(n.z);return n.z>=0.?n.xy:(1.-abs(n.yx))*vec2(n.x>=0.?1.:-1.,n.y>=0.?1.:-1.);}
void tell(vec3 n,vec3 g,vec3 lit,float rough,float share,float E){oN=vec4(oct(n),oct(g));oS=lit;oM=vec4(rough,sqrt(sat(share)),pow(sat(E*.25),1./3.),0.);}
#endif
float cascade(int c,vec3 wp,vec3 n,float rot,int taps){
 vec3 p=(sm[c]*vec4(wp+n*(c==0?.035:.22)*smr[c]/(c==0?28.:160.),1.)).xyz*.5+.5;
 if(any(lessThan(p,vec3(.015)))||any(greaterThan(p,vec3(.985))))return -1.;
 float ca=cos(rot),sa=sin(rot),r=(c==0?.030:.16)/smr[c];mat2 R=mat2(ca,sa,-sa,ca);
 if(smr.w>.5){float s=0.,k=0.;for(int i=0;i<8;i++){float z=texture(uSmRaw,vec3(p.xy+R*PD[i]*.55/smr[c],float(c)+o5.x)).r;if(z<p.z-.0004)s+=z,k+=1.;}
  if(k<.5)return 1.;float gap=(p.z-s/k)*400.;r=clamp(gap*.028,.012,.7)/smr[c];}
 r=max(r,smr.z*.9);
 float s=0.;for(int i=0;i<taps;i++){if(i==6&&(s<.001||s>5.999))return s/6.; // all in light or all in shadow, as almost everywhere: no need to ask on
  s+=texture(uSm,vec4(p.xy+R*PD[i]*r,float(c)+o5.x,p.z-.00025));}
 return s/float(taps);}
float shade_=1.; // worked out before the flight, for levels without a shadow map
float sunVis(vec3 wp,vec3 n){float cs=cloudShade(wp);if(o1.x<.5)return cs*shade_;
 float rot=igt(gl_FragCoord.xy)*6.2832;int taps=o1.x<1.5?4:o1.x<2.5?8:16;
 float s=cascade(0,wp,n,rot,taps);if(s<0.)s=cascade(1,wp,n,rot,taps);return (s<0.?1.:s)*cs;}
vec3 skyBase(vec3 d){float z=max(d.z,0.);vec3 c=mix(skyLow.rgb,skyTop.rgb,pow(z,.55));c=mix(fogCol.rgb,c,smoothstep(-.02,.16,d.z));
 float s=max(dot(d,sun.xyz),0.),s2=s*s,h=1.-z;h*=h;h*=h;s2*=s2; // the air glows towards the sun, most of all above the horizon
 return c+sunCol.rgb*(vec3(.075,.050,.026)*s2*h+.030*s2*s2+.10*pow(s,90.));}
vec3 ambient(vec3 wp,vec3 n){ // light that did not come straight from the sun
 vec3 up=mix(skyLow.rgb,skyTop.rgb,.55),dn=fogCol.rgb*vec3(.34,.30,.24);
 vec3 flat_=mix(dn,up,.5+.5*n.z)*.92;
 if(o2.y<=0.)return flat_;
 vec3 q=wp+n*.55;vec2 e=abs(q.xy)/terr.w;float k=log2(max(q.z-ground(q.xy),0.)+.7)/.7;
 float in_=sat((1.-max(e.x,e.y))*12.)*sat(8.5-k);if(in_<=0.)return flat_;
 vec3 t=vec3(q.xy/terr.w*.5+.5,(clamp(k,0.,7.)+.5)/8.);
 vec4 r=texture(uG0,t),g=texture(uG1,t),b=texture(uG2,t);
 vec3 E=max(vec3(dot(r.xyz,n)*.3257+r.w*.2821,dot(g.xyz,n)*.3257+g.w*.2821,dot(b.xyz,n)*.3257+b.w*.2821),0.);
 return mix(flat_,E,in_*o2.y);}
float soak_=1.; // how much light comes through a blade or leaf
vec4 light(vec3 wp,vec3 N,vec3 G,vec3 V,vec3 alb,float rough,float f0,float thin,float cav){
 float nl=dot(N,sun.xyz),vis=dot(G,sun.xyz)>-.1||thin>0.?sunVis(wp,G*(dot(G,sun.xyz)<0.?-1.:1.)):0.;
 vec3 sunL=sunCol.rgb*vis;float dif=max(nl,0.);
 if(thin>0.&&o2.x>.5)dif=mix(dif,sat((nl+.55)/1.55),.7*thin);
 vec3 c=alb*sunL*dif;
 if(thin>0.&&o2.x>.5){ // light that soaks through leaves and comes out on this side
  float t=pow(sat(dot(V,-normalize(sun.xyz+N*.35))),3.)*1.1+sat(-nl)*.45;
  c+=pow(alb,vec3(.75))*vec3(1.02,1.05,.55)*sunL*t*thin*soak_;}
 vec3 H=normalize(V+sun.xyz);float nh=max(dot(N,H),0.),nv=clamp(dot(N,V),.02,1.),a=max(rough*rough,.02),d=nh*nh*(a*a-1.)+1.;
 float fr=f0+(1.-f0)*pow(sat(1.-dot(H,V)),5.);
 c+=sunL*max(nl,0.)*min(a*a/(PI*d*d)*fr/(4.*mix(nv,1.,a)*mix(max(nl,.02),1.,a)+.02),12.);
 vec3 E=ambient(wp,N);E=mix(E,lum(E)*vec3(1.02,1.,.97),.60*o4.x);vec3 amb=E*alb*cav;
 vec3 R=reflect(-V,N);R.z=abs(R.z);
 amb+=skyBase(R)*(f0+(1.-f0)*pow(sat(1.-nv),5.)*(1.-rough))*(1.-rough*.85)*cav*.7*(1.-.8*o4.x*step(.9,thin));
#ifdef TRACED
 float gl=(f0+(1.-f0)*pow(sat(1.-nv),5.)*(1.-rough))*(1.-rough*.85)*cav*.7,keep=thin>.8?1.:o5.w<.5?1.:smoothstep(.45,.70,rough);
 amb=E*alb*cav+skyBase(R)*gl*(1.-.8*o4.x*step(.9,thin))*keep;tell(N,dot(G,V)<0.?-G:G,c,rough,gl*(1.-keep),thin>.8?0.:lum(E));return vec4(amb,1.);
#endif
 vec3 t=c+amb;return vec4(t,lum(amb)/max(lum(t),1e-4));}
vec3 eyeM(){return o3.z>.5?vec3(eye.xy,2.*sun.w-eye.z):eye.xyz;} // the picture in the water is seen from below it
vec3 turned(vec3 p){if(o3.z>.5)p.z=2.*sun.w-p.z;return p;}
)";
// ---- material painter: tileable height, tint, roughness and mask for every layer ----
inline const char* kMaterials = R"(#version 330 core
const float PI=3.14159265;
in vec2 t;layout(location=0) out vec4 oA;layout(location=1) out vec4 oB;uniform int L;uniform float px;
float sat_(float x){return clamp(x,0.,1.);}
float h1(vec2 p){vec3 q=fract(vec3(p.xyx)*.1031);q+=dot(q,q.yzx+33.33);return fract((q.x+q.y)*q.z);}
vec2 h2(vec2 p){vec3 q=fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));q+=dot(q,q.yzx+33.33);return fract((q.xx+q.yz)*q.zy);}
float ns(vec2 p,vec2 w){vec2 i=floor(p),f=p-i;f=f*f*f*(f*(f*6.-15.)+10.);
 #define C(a,b) h1(mod(i+vec2(a,b),w)+w*1.37)
 return mix(mix(C(0,0),C(1,0),f.x),mix(C(0,1),C(1,1),f.x),f.y);}
float fbm(vec2 u,vec2 w,int n){float s=0.,a=.5,k=0.;for(int i=0;i<n;i++){s+=a*ns(u*w,w);k+=a;w*=2.;a*=.5;}return s/k;}
vec4 vor(vec2 u,float w,float j){ // nearest, second, cell id
 vec2 p=u*w,i=floor(p),f=p-i;float a=9.,b=9.;vec2 id=vec2(0);
 for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){vec2 g=vec2(x,y),c=mod(i+g,w);vec2 r=g+mix(vec2(.5),h2(c+w),j)-f;float d=dot(r,r);if(d<a){b=a;a=d;id=c;}else if(d<b)b=d;}
 return vec4(sqrt(a),sqrt(b),id);}
float cell(vec2 q,vec2 sz,float gap,float rnd){vec2 d=abs(q)-sz+gap+rnd;return length(max(d,0.))+min(max(d.x,d.y),0.)-rnd;}
void blocks(vec2 u,float nr,float nc,float jit,float gap,float rnd,out float d,out vec2 id,out vec2 q){
 float r=floor(u.y*nr),x=u.x*nc+(mod(r,2.))*.5;float c=floor(x);
 float a=c+jit*(h1(vec2(mod(c,nc),r)+3.)-.5),b=c+1.+jit*(h1(vec2(mod(c+1.,nc),r)+3.)-.5);
 if(x<a){b=a;c-=1.;a=c+jit*(h1(vec2(mod(c,nc),r)+3.)-.5);}else if(x>=b){a=b;c+=1.;b=c+1.+jit*(h1(vec2(mod(c+1.,nc),r)+3.)-.5);}
 float asp=nr/nc;q=vec2((x-(a+b)*.5)*asp,fract(u.y*nr)-.5);d=cell(q,vec2((b-a)*.5*asp,.5),gap,rnd);id=vec2(mod(c,nc),r);}
void M(vec2 u,out vec3 c,out float h,out float r,out float a){
 c=vec3(.5);h=.5;r=.9;a=1.;vec2 W=vec2(1);
 if(L==0){ // grass seen from above
  vec2 w=u+.02*vec2(fbm(u,vec2(6),3),fbm(u.yx,vec2(7),3));float s=0.;
  s=max(ns(w*vec2(96,22),vec2(96,22)),ns(w.yx*vec2(88,20)+.3,vec2(88,20)));s=max(s,ns((w+.5)*vec2(150,40),vec2(150,40))*.95);
  float b=fbm(u,vec2(5),4);h=s*.8+.2*b;c=mix(vec3(.38,.38,.33),vec3(.57,.57,.50),smoothstep(.35,.95,s));c*=.8+.45*b;r=.85;}
 else if(L==1){ // earth with small stones
  float b=fbm(u,vec2(6),6);vec4 v=vor(u+.01*b,17.,.9);float st=step(.80,h1(v.zw+5.));float p=st*smoothstep(.42,.30,v.x);
  vec4 v2=vor(u,46.,.9);float p2=step(.72,h1(v2.zw+9.))*smoothstep(.40,.28,v2.x);
  h=.35*b+.25*fbm(u,vec2(40),3)+p*.35*(1.-v.x)+p2*.12;c=vec3(.40+.22*b);c=mix(c,vec3(.52+.2*h1(v.zw)),p);c=mix(c,vec3(.44+.24*h1(v2.zw)),p2*.8);r=.95-.2*p;}
 else if(L==2||L==12){ // rock; 12 is bark
  if(L==2){float b=fbm(u,vec2(4),6),rg=0.,k=.5;vec2 w=vec2(5);for(int i=0;i<5;i++){rg+=k*(1.-abs(2.*ns(u*w+b*0.,w)-1.));w*=2.;k*=.5;}
   vec4 v=vor(u+.16*vec2(b,fbm(u.yx,vec2(5),5)),4.,1.);float cr=mix(.55,1.,smoothstep(.0,.05,v.y-v.x+.10*(fbm(u,vec2(9),3)-.42)));h=.25+.45*rg*b+.30*cr*(.6+.4*h1(v.zw));
   c=vec3(.36+.30*b+.10*rg)*mix(.55,1.,cr);c*=mix(vec3(1.02,1.,.96),vec3(.95,1.,1.04),h1(v.zw+2.));r=.82;}
  else{float w=fbm(u,vec2(4,2),4);float s=1.-abs(2.*fbm(vec2(u.x+.05*w,u.y),vec2(14,3),4)-1.);s=pow(s,1.6);h=1.-s;c=vec3(.28+.42*(1.-s))*(.85+.3*w);r=.95;}}
 else if(L==3){ // mass of leaves
  float m=0.;c=vec3(.2);h=0.;for(int k=0;k<3;k++){float n=11.+float(k)*5.;vec4 v=vor(u+float(k)*.137,n,.95);float an=h1(v.zw+float(k))*6.28;
   float l=smoothstep(.52,.18,v.x);float z=l*(.5+.25*float(k))*(.7+.3*h1(v.zw));if(z>h){h=z;c=vec3(.38+.30*h1(v.zw+7.));}}r=.6;}
 else if(L==4||L==7||L==6||L==5||L==8||L==9){
  float d;vec2 id,q;float b=fbm(u,vec2(6),5),f=fbm(u,vec2(36),4);
  if(L==4){blocks(u,6.,3.,.62,.045,.10,d,id,q);d+=.05*(b-.5)+.02*(f-.5);float s=smoothstep(.0,-.07,d);float k=h1(id+1.);
   h=s*(.62+.22*k)+.22*f*s+.10*b;c=mix(vec3(.30),vec3(.40+.24*k)*(.82+.36*f),s);c*=mix(vec3(1.03,1.,.95),vec3(.96,1.,1.03),h1(id+4.));r=.9;}
  if(L==7){blocks(u,24.,8.,.0,.075,.06,d,id,q);d+=.05*(f-.5);float s=smoothstep(.0,-.08,d),k=h1(id+1.);
   h=s*(.7+.15*k)+.15*f;c=mix(vec3(.66,.64,.60),vec3(.38+.30*k)*(.85+.3*f),s);r=.9;}
  if(L==6){float nr=8.,nc=10.,rr=floor(u.y*nr),x=u.x*nc+mod(rr,2.)*.5,cc=floor(x);vec2 g=vec2(fract(x)-.5,fract(u.y*nr));float k=h1(vec2(mod(cc,nc),rr)+3.);
   float edge=smoothstep(.5,.44,abs(g.x)),low=smoothstep(.0,.05,g.y);h=(1.-g.y)*.72*edge*low+.10*f+.10*k;c=vec3(.38+.26*k)*(.82+.32*f)*mix(.55,1.,edge*smoothstep(.0,.10,g.y));r=.72;}
  if(L==5){float n=6.,cc=floor(u.y*n),y=fract(u.y*n)-.5,k=h1(vec2(cc,2.));float gap=smoothstep(.5,.455,abs(y));
   vec2 w=vec2(u.x+k,u.y);float gr=fbm(vec2(w.x,w.y+.012*ns(w*vec2(5,24),vec2(5,24))),vec2(3,90),4),ring=ns(vec2(w.x,w.y)*vec2(4,36),vec2(4,36));
   vec2 kp=vec2(fract(u.x+h1(vec2(cc,5.)))-.5,y/n*1.);float kn=exp(-dot(kp*vec2(30,60),kp*vec2(30,60)));
   h=gap*(.55+.22*gr+.12*k)-kn*.12;c=vec3(.36+.18*gr+.16*k+.08*ring)*mix(.35,1.,gap)*(1.-.45*kn);r=.78;}
  if(L==8){vec4 v=vor(u,34.,1.);float po=smoothstep(.16,.05,v.x)*step(.72,h1(v.zw));float st=fbm(u,vec2(9,2),4);h=.62+.16*f+.1*b-po*.35;c=vec3(.42+.12*b+.08*f)*(.86+.26*st)*(1.-.35*po);r=.88;}
  if(L==9){float s=sin(u.x*6.2832*13.);float ru=smoothstep(.56,.74,fbm(u,vec2(5),6)*.75+.25*fbm(u,vec2(3,20),3));h=.5+.32*smoothstep(-.6,.6,s)+.06*f*ru;
   c=mix(vec3(.50+.05*b),vec3(.40,.25,.15)*(.7+.6*f),ru);r=mix(.42,.95,ru);}}
 else if(L==10){float b=fbm(u,vec2(8),4);vec4 v=vor(u+.012*b,9.,.75);float s=smoothstep(.02,.22,v.y-v.x),k=h1(v.zw+1.);h=s*(.55+.2*k)*(1.15-.6*v.x*v.x)+.12*b;
   c=mix(vec3(.26),vec3(.38+.26*k)*(.8+.4*b),s);r=.75;}
 else if(L==11){float w=fbm(u,vec2(4),3);h=.5*fbm(u+.06*w,vec2(7),5)+.5*(1.-abs(2.*fbm(u.yx-.05*w,vec2(9),4)-1.));r=.05;}
 else if(L==13){ // spray of broad leaves, cut out
  a=0.;h=0.;vec2 p=u-.5;for(int i=0;i<30;i++){vec2 o=h2(vec2(i,3))-.5;float rr=length(o)*2.;if(rr>.98)o/=rr*1.05;o*=.78;float an=atan(o.y,o.x)+(h1(vec2(i,8))-.5)*2.2;
    vec2 q=p-o;q=mat2(cos(an),-sin(an),sin(an),cos(an))*q;float sz=.085+.05*h1(vec2(i,5));vec2 e=q/vec2(sz,sz*.52);float d=length(e*vec2(1.,1.+.55*e.x))-1.;
    if(d<0.){a=1.;float v=smoothstep(.0,.10,abs(e.y));float kk=h1(vec2(i,6));c=vec3(.36+.34*kk)*mix(1.35,1.,v)*(1.-.18*abs(sin(e.x*9.+abs(e.y)*5.)));h=float(i)/30.;}else a=max(a,sat_(1.-d*sz/px*.7));}
  float tw=min(abs(p.x+.06*sin(p.y*9.)),1.);if(tw<.007&&p.y<.25&&a<.5){a=1.;c=vec3(.25,.19,.14);}r=.55;}
 else if(L==14){ // conifer sprig: a stem along x with needles
  a=0.;vec2 p=u-vec2(0.,.5);float st=.010;if(abs(p.y)<st*(1.2-p.x)&&p.x<.95){a=1.;c=vec3(.34,.24,.17);}
  for(int k=0;k<7;k++){float o=float(k)*.143;for(int s=-1;s<=1;s+=2){float q=p.x*42.+o*42./6.;float id=floor(q+float(k)*.37);float x0=(id-float(k)*.37-o*7.)/42.;
    float ln=(.40*(1.-.72*u.x))*(.75+.35*h1(vec2(id,k*2+s)));vec2 d=vec2(p.x-x0,p.y*float(s));float al=.62+.2*h1(vec2(id,k));vec2 dir=vec2(cos(al),sin(al));float t_=dot(d,dir),y=abs(dot(d,vec2(-dir.y,dir.x)));
    if(t_>0.&&t_<ln&&y<.0125*(1.15-t_/ln)&&x0>-.02&&x0<.94){a=1.;c=vec3(.36+.30*h1(vec2(id,k+9)))*(.8+.5*t_/ln);h=.5;}}}r=.6;}
 else if(L==15){ // clump of grass
  a=0.;for(int i=0;i<26;i++){float x0=.12+.76*h1(vec2(i,1)),ln=.45+.52*h1(vec2(i,2)),bn=(h1(vec2(i,3))-.5)*.55;float y=u.y/ln;if(y<1.){float x=x0+bn*y*y;float w=.020*(1.-y*y)+.002;float d=abs(u.x-x);
    if(d<w){a=1.;c=vec3(.24+.46*u.y+.16*h1(vec2(i,4)))*(1.-.3*d/w);}else a=max(a,sat_(1.-(d-w)/px));}}r=.7;}
 else if(L==16){ // palm frond, stem along x
  a=0.;vec2 p=u-vec2(0.,.5);if(abs(p.y)<.016*(1.1-u.x)){a=1.;c=vec3(.52,.50,.34);}
  float q=u.x*34.,wd=.46*sin(PI*min(u.x*.93+.09,1.));float id=floor(q-abs(p.y)*9.);float f=fract(q-abs(p.y)*9.);float k=h1(vec2(id,sign(p.y)));
  if(id>=1.&&abs(p.y)<wd*(.85+.15*k)&&abs(f-.5)<.40*(1.-pow(abs(p.y)/wd,2.)*.85)){a=1.;c=vec3(.36+.26*k)*(1.25-abs(f-.5)*.9);}r=.55;}
 else if(L==17){float b=fbm(u,vec2(5),5);float w=ns(vec2(u.x*3.+b*1.2,u.y*22.+b*5.)*1.,vec2(3,22));h=.45*w+.3*b+.2*fbm(u,vec2(60),2);c=vec3(.46+.08*b+.05*w);r=.95;}
 else if(L==18){float b=fbm(u,vec2(4),6);h=b*.8+.2*fbm(u,vec2(50),2);c=vec3(.48+.05*b);r=.55;}
 else if(L==20){ // thin meadow grass: brightness, how dry the blade is, height along the blade
  a=0.;h=0.;for(int i=0;i<54;i++){float k=h1(vec2(i,21)),x0=.10+.80*h1(vec2(i,22)),ln=mix(.30,.98,k*k),bn=(h1(vec2(i,23))-.5)*(.22+.5*k);float y=u.y/ln;if(y>=1.)continue;float x=x0+bn*y*y+.012*sin(y*5.+k*9.),d=abs(u.x-x);
    bool ear=k>.80;float w=ear?mix(.0022,.0085*sin(PI*sat_((y-.78)/.22)),step(.78,y)):.0068*(1.-y*y)+.0012;
    if(d<w){a=1.;c=vec3(.42+.40*h1(vec2(i,24))+(u.x>x?.16:0.),ear?1.:step(.80,h1(vec2(i,25)))*.7,u.y);h=.5;}else a=max(a,sat_(1.-(d-w)/px));}
  if(a<1.)c=vec3(.6,.15,u.y);r=.6;}
 else{float b=fbm(u,vec2(7),5);h=.6+.15*b;c=vec3(.46+.08*b);r=.8;}
}
void main(){vec3 c,x;float h,r,a,hx,hy,q,w;M(t,c,h,r,a);float e=1.5*px;M(fract(t+vec2(e,0)),x,hx,q,w);M(fract(t+vec2(0,e)),x,hy,q,w);
 float s=L==13||L==14||L==15||L==16||L==20?.0:.022;vec2 g=vec2(h-hx,h-hy)*s/e;vec3 n=normalize(vec3(g,1.));oA=vec4(clamp(c,0.,1.),a);oB=vec4(n.xy*.5+.5,clamp(h,0.,1.),r);}
)";
inline const char* kNoise = R"(#version 330 core
in vec2 t;out vec4 o;
float h1(vec2 p){vec3 q=fract(vec3(p.xyx)*.1031);q+=dot(q,q.yzx+33.33);return fract((q.x+q.y)*q.z);}
float ns(vec2 p,float w){vec2 i=floor(p),f=p-i;f=f*f*(3.-2.*f);
 return mix(mix(h1(mod(i,w)),h1(mod(i+vec2(1,0),w)),f.x),mix(h1(mod(i+vec2(0,1),w)),h1(mod(i+vec2(1),w)),f.x),f.y);}
float fbm(vec2 u,float w,float k){float s=0.,a=.5,t=0.;for(int i=0;i<6;i++){s+=a*ns(u*w+k,w);t+=a;w*=2.;a*=.5;}return s/t;}
void main(){vec4 v=vec4(fbm(t,4.,0.),fbm(t.yx,5.,8.),fbm(t,8.,16.),fbm(t.yx,16.,3.));o=clamp((v-.5)*1.7+.5,0.,1.);}
)";
inline const char* kFull = R"(#version 330 core
out vec2 t;void main(){t=vec2(gl_VertexID==1?2.:0.,gl_VertexID==2?2.:0.);gl_Position=vec4(t*2.-1.,1.,1.);}
)";
// The sun glare is worked out once per picture, in the corners of the triangle.
inline const char* kGlareV = R"(
out vec2 t;flat out vec3 glare;uniform sampler2D uDep;uniform float veil;
void main(){t=vec2(gl_VertexID==1?2.:0.,gl_VertexID==2?2.:0.);gl_Position=vec4(t*2.-1.,1.,1.);
 vec4 q=vp*vec4(sun.xyz*1000.,1.);glare=vec3(0);if(q.w<=0.||veil<=0.)return;
 vec2 u=q.xy/q.w*.5+.5;float s=0.;for(int i=0;i<16;i++){vec2 e=u+PD[i]*vec2(.009*res.y*res.z,.009);s+=all(greaterThan(e,vec2(0)))&&all(lessThan(e,vec2(1)))?step(.99999,textureLod(uDep,e,0.).r):0.;}
 vec2 m=min(u,1.-u);glare=vec3(u,veil*s/16.*smoothstep(-.01,.06,min(m.x,m.y))*(1.-.8*cloudCover(eye.xy+sun.xy/max(sun.z+.10,.12)*480.)*step(.5,o2.w)));}
)";
// ---- geometry ----
inline const char* kStaticV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec3 aUv;layout(location=2) in vec3 aN;layout(location=3) in vec3 aT;layout(location=4) in vec4 aC;layout(location=5) in vec4 aM;
out vec3 wp;out vec3 vn;out vec3 vt;out vec3 uv;out vec4 vc;out vec4 vm;uniform float depthPass;uniform mat4 lm;invariant gl_Position;
void main(){wp=aP;vn=aN;vt=aT;uv=aUv;vc=aC;vm=vec4(floor(aM.x*255.+.5),aM.yzw);
 if(depthPass>.5){gl_Position=lm*vec4(aP,1.);return;}
 gl_ClipDistance[0]=aP.z-sun.w+.02;gl_Position=vp*vec4(turned(aP)-eye.xyz,1.);} // word for word as in hd_real.h, or the two passes disagree
)";
inline const char* kPlantV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec3 aUv;layout(location=2) in vec3 aN;layout(location=3) in vec3 aT;layout(location=4) in vec4 aC;layout(location=5) in vec4 aM;
layout(location=6) in vec4 iP;layout(location=7) in vec4 iS;layout(location=8) in vec4 iC;uniform vec2 crown; // middle and size of the plant
out vec3 wp;out vec3 vn;out vec3 vt;out vec3 uv;out vec4 vc;out vec4 vm;uniform float depthPass;uniform mat4 lm;
void main(){float c=cos(iP.w),s=sin(iP.w);mat2 R=mat2(c,s,-s,c);vec3 p=aP*vec3(iS.x,iS.x,iS.y);p.xy=R*p.xy;
 float t=eye.w,ph=iS.z*6.28;
 if(o3.y>0.){vec2 w=vec2(sin(t*1.1+ph+iP.x*.05),cos(t*.9+ph+iP.y*.05))*.5+vec2(sin(t*2.7+ph),0.)*.2;p.xy+=w*o3.y*aM.z*aM.z*.45;p+=aM.y*o3.y*.05*sin(t*vec3(4.1,3.7,5.3)+aP.yzx*3.+ph);}
 wp=iP.xyz+p;vn=vec3(R*aN.xy,aN.z);vt=vec3(R*aT.xy,aT.z);uv=aUv;vm=vec4(floor(aM.x*255.+.5),aM.y,1.,0.);
 vc=vec4(aM.y>.5?iC.rgb*(aC.rgb*2.):aC.rgb,1.);
 if(o1.x<.5){vec3 r=vec3(aP.xy,aP.z-crown.x)/crown.y;r.xy=R*r.xy;float l=length(r);vm.w=iS.w*mix(.10,1.,smoothstep(-.25,.70,dot(r,sun.xyz)));vm.z=mix(.15,1.,smoothstep(.25,.95,l+.25*r.z));} // the crown shades itself: bright towards the sun, dark inside
 if(depthPass>.5){gl_Position=lm*vec4(wp,1.);return;}
 vec3 q=wp;if(o3.z>.5)q.z=2.*sun.w-q.z;gl_Position=vp*vec4(q-eye.xyz,1.);}
)";
inline const char* kGrassV = R"(
layout(location=0) in vec3 aP;layout(location=1) in vec3 aUv;layout(location=2) in vec3 aN;layout(location=6) in vec4 iP;
uniform vec4 tile;out vec3 wp;out vec3 vn;out vec3 vt;out vec3 uv;out vec4 vc;out vec4 vm;
void main(){vec2 o=tile.xy+iP.xy;vec4 s=textureLod(uSplat,(o/terr.x)*.5+.5,0.);float g=s.g*(1.-s.r);float d=distance(o,eye.xy);
 float k=sat((tile.z-d)/(tile.z*.35))*step(.45+.3*fract(iP.z*7.3),g);float z=ground(o);
 if(k<=.01||z<sun.w+.15){gl_Position=vec4(2.,2.,2.,1.);return;}
 float c=cos(iP.w),sn=sin(iP.w);vec3 p=aP*(.7+.6*iP.z)*vec3(.8,.8,.55*k);p.xy=mat2(c,sn,-sn,c)*p.xy;
 float t=eye.w;vec2 gu,w=vec2(sin(t*1.7+o.x*.35+o.y*.2),cos(t*1.3+o.y*.4))*.5+.35*((gu=textureLod(uNoise,o*.02+t*.04,0.).rg)*2.-1.);
 p.xy+=w*o3.y*.16*aUv.y*aUv.y;wp=vec3(o,z-.02)+p;vn=normalize(vec3(p.xy*.8,1.));vt=vec3(1,0,0);uv=vec3(aUv.xy,1.);vm=vec4(15.,1.,1.,0.);
 float v=textureLod(uNoise,o*.013,0.).r;vec2 hq=(o+terr.x)/terr.y;ivec2 hi=ivec2(hq);vec2 hf=fract(hq);
 #define GC(a,b) texelFetch(uHeight,clamp(hi+ivec2(a,b),ivec2(0),ivec2(int(terr.z)-1)),0).gba
 vec3 gc=mix(mix(GC(0,0),GC(1,0),hf.x),mix(GC(0,1),GC(1,1),hf.x),hf.y);gc=mix(vec3(dot(gc,vec3(.3,.6,.1))),gc,.82);if(o4.x>.5)gc=pow(meadow(real(pow(gc,vec3(2.2))),o)*(iP.z>.93?vec3(1.45,1.20,1.05):vec3(.80+.45*fract(iP.z*13.7))),vec3(1./2.2)); // single dry blades
 vc=vec4(gc*mix(vec3(1.06,1.02,.86),vec3(.94,1.,.94),v)*(1.+(gu.x-.5)*.28*o3.y),aUv.y); // gusts run over the meadow as lighter bands
 gl_Position=vp*vec4(wp-eye.xyz,1.);}
)";
inline const char* kDepthF = R"(
in vec3 uv;in vec4 vm;in vec4 vc;void main(){vec2 u=abs(vm.x-13.)<.5&&o4.z*o4.w>.5?fract(uv.xy*2.):uv.xy;if(vm.y>.5&&texture(uA,vec3(u,vm.x)).a<(abs(vm.x-14.)<.5?.16:.35))discard;}
)";
inline const char* kSurfaceF = R"(
in vec3 wp;in vec3 vn;in vec3 vt;in vec3 uv;in vec4 vc;in vec4 vm;out vec4 o;
const float DEP[20]=float[20](.008,.05,.13,.0,.075,.02,.06,.022,.006,.02,.05,.0,.02,.0,.0,.0,.0,.02,.03,.0);
const float TL[20]=float[20](3.2,3.5,6.,1.7,3.4,1.9,2.4,1.9,4.,2.6,2.6,9.,1.,1.,1.,1.,1.,4.,6.,3.);
vec2 relief(vec2 u,float L,vec3 vts,float dep,float d,vec2 dx,vec2 dy){ // displacement: march the view ray through the height field
 float f=sat((26.-d)/10.)*o1.y;if(f<4.||vts.z<.12)return u;float n=floor(mix(f,f*.5,vts.z));vec2 st=-vts.xy/vts.z*dep/n;float h=1.,dh=1./n,k=1.,pk=1.,ph=1.;vec2 q=u;
 for(float i=0.;i<n;i++){k=textureGrad(uB,vec3(q,L),dx,dy).b;if(k>=h)break;ph=h;pk=k;q+=st;h-=dh;}
 float a=k-h,b=ph-pk;return a<0.?q:q-st*clamp(a/max(a+b,1e-3),0.,1.);}
void surf(float L,vec2 u,vec3 N,vec3 T,vec3 V,float d,float bump,inout vec3 alb,out vec3 n,out float rg,out float cav,out float ht){
 vec3 B=cross(N,T);vec2 dx=dFdx(u),dy=dFdy(u);float dep=DEP[int(L)];
 if(o1.y>.5&&dep>0.)u=relief(u,L,vec3(dot(V,T),dot(V,B),dot(V,N)),dep/TL[int(L)],d,dx,dy);
 vec4 A=textureGrad(uA,vec3(u,L),dx,dy),C=textureGrad(uB,vec3(u,L),dx,dy);
 alb*=mix(vec3(1.),mix(A.rgb*2.,sqrt(A.rgb*2.),.45*o4.x),o3.x);vec2 g=(C.xy*2.-1.)*bump*o3.x*(L==0.?.45:1.);n=normalize(T*g.x+B*g.y+N*sqrt(max(1.-dot(g,g),.05)));rg=C.a;ht=C.b;cav=mix(1.,(L==0.?.8:.55)+(L==0.?.2:.45)*smoothstep(.15,.6,C.b),o3.x*(1.-.35*o4.x));}
void main(){
#ifdef PLANT
 shade_=vm.w;
#endif

 if(o3.z>.5&&wp.z<sun.w-.02)discard;
 vec3 E=eye.xyz;if(o3.z>.5)E.z=2.*sun.w-E.z;vec3 V=E-wp;float d=length(V);V/=d;
 vec3 N=normalize(vn),T=normalize(vt-N*dot(vt,N)+1e-5),n,alb=real(pow(vc.rgb,vec3(2.2)));float rg=.85,cav=1.,f0=.035,thin=0.,ht=.5;
#ifdef TERRAIN
 vec4 s=texture(uSplat,(wp.xy/terr.x)*.5+.5);float nz=texture(uNoise,wp.xy*.11).b-.5,big=texture(uNoise,wp.xy*.006).r;
 alb=mix(alb,mix(vec3(lum(alb)),alb,mix(.80,1.,o4.x)),s.g);alb=mix(alb,meadow(alb,wp.xy),s.g);float path=s.r,gr=s.g,ro=s.b,sn=s.a,di=max(1.-gr-ro-sn,0.);
 if(o1.z>.5){ // texture splatting: every weight competes with the height of its own material
  ro=max(ro,smoothstep(.80,.66,N.z)*(1.-sn));
  vec3 Tx=normalize(vec3(1,0,0)-N*N.x);vec3 acc=vec3(0),an=vec3(0);float ar=0.,ac=0.,wt=0.;
  float bl[5]=float[5](gr,di,ro,sn,path);float ly[5]=float[5](0.,1.,2.,terr.x>0.&&sunCol.w>.5?18.:17.,waterCol.w);float mx=0.;float hh[5];
  for(int i=0;i<5;i++){if(i<4)bl[i]*=1.-path;hh[i]=0.;if(bl[i]<.02)continue;float L=ly[i];vec2 u=wp.xy/TL[int(L)];hh[i]=bl[i]*2.2+texture(uB,vec3(u,L)).b*.6+nz*.5;mx=max(mx,hh[i]);}
  for(int i=0;i<5;i++){if(bl[i]<.02)continue;float w=max(hh[i]-mx+.28,0.);if(w<=0.)continue;float L=ly[i];vec3 a=i==4?real(pow(vec3(fogCol.w,skyLow.w,skyTop.w),vec3(2.2))):alb;
   if(i==1)a=mix(a,vec3(lum(a))*vec3(.90,.83,.74),.8*smoothstep(-.02,.15,(a.g-a.r)/max(a.g,1e-3))); // earth, not green
   if(i==2&&N.z<.93&&vc.a>=0.)a=mix(a,vec3(lum(a))*vec3(1.04,1.,.95),.5);
   vec2 u=wp.xy/TL[int(L)];vec3 Tt=Tx,Nn=N;if(i==2&&N.z<.75){bool xx=abs(N.x)>abs(N.y);u=(xx?wp.yz:wp.xz)/TL[2];Tt=normalize((xx?vec3(0,1,0):vec3(1,0,0))-N*(xx?N.y:N.x));}
   vec3 m;float r2,c2,h2;surf(L,u,N,Tt,V,d,1.1,a,m,r2,c2,h2);
   vec3 fr=texture(uA,vec3(u*.171,L)).rgb*2.;a*=mix(vec3(1.),fr,.55*o3.x*sat(d/18.)); // second scale hides the repeat
   acc+=a*w;an+=m*w;ar+=r2*w;ac+=c2*w;wt+=w;}
  alb=acc/wt;n=normalize(an);rg=ar/wt;cav=ac/wt;
 }else{if(path>.5)alb=pow(vec3(fogCol.w,skyLow.w,skyTop.w),vec3(2.2));surf(path>.5?waterCol.w:gr>.5?0.:ro>.5?2.:1.,wp.xy/3.2,N,normalize(vec3(1,0,0)-N*N.x),V,d,1.,alb,n,rg,cav,ht);}
 alb*=.80+.42*big;
 float wet=smoothstep(.45,.0,wp.z-sun.w);alb*=mix(1.,.45,wet);rg=mix(rg,.25,wet); // wet shore
#else
 float L=floor(vm.x+.5); // blended across the triangle it is only almost a whole number
 if(vm.y>.5){ // leaf card
  bool small=abs(L-13.)<.5&&o4.z*o4.w>.5;vec2 lu=small?fract(uv.xy*2.):uv.xy,ld=small?vec2(2.):vec2(1.);vec4 A=textureGrad(uA,vec3(lu,L),dFdx(uv.xy)*ld,dFdy(uv.xy)*ld);vec2 fx=fwidth(uv.xy)*ld*float(textureSize(uA,0).x);A.a*=1.+max(log2(max(max(fx.x,fx.y),1.)),0.)*(L==14.?.75:.35);if(A.a<.45)discard;alb*=A.rgb*2.;n=N;thin=1.;rg=.62;f0=.04;cav=.55+.45*vm.z;if(abs(L-15.)<.5){soak_=.22*uv.y*sat(1.3-d/45.);float low=mix(.62,1.,sat(uv.y*1.3))*mix(1.,.80,sat(d/40.));cav*=low;alb*=low;rg=1.;f0=0.;} // against the sun a meadow is hardly brighter than the ground
  if(!gl_FrontFacing&&L<14.5)n=normalize(N+V*.3);
  if(o4.z*o4.w>.5&&L<14.5){alb*=1.55*mix(vec3(1.12,.98,.80),vec3(.92,1.,.88),texture(uNoise,wp.xy*.07+wp.z*.05).g);rg=.8;} // leaves let the sky through
  if(L>14.5&&L<15.5){alb=pow(vc.rgb,vec3(2.2))*A.rgb*1.8;vec4 s=texture(uSplat,(wp.xy/terr.x)*.5+.5);cav=.35+.65*vc.a;n=normalize(mix(vec3(0,0,1),N,.35));}
 }else if(vm.z>.5&&L>18.5){ // window pane: slightly wavy glass in front of a dark room
  vec3 q=texture(uNoise,vec2(wp.x+wp.y,wp.z)*.09).rgb-.5,R=reflect(-V,N);n=normalize(N+q*.12);o=light(wp,n,N,V,alb*.22,.05,.26,0.,1.);
#ifdef TRACED
  if(o5.w>.5)return; // the real houses across the street
#endif
  o.rgb*=mix(.38,1.,smoothstep(-.03,.05,R.z-.16+.35*(texture(uNoise,R.xy*.23+wp.xy*.004).g-.5))); // the houses across the street
  return;
 }else{
  surf(L,uv.xy,N,T,V,d,1.,alb,n,rg,cav,ht);
  if(L<3.5&&L>2.5)thin=.6;
  float big=texture(uNoise,(abs(N.z)>.7?wp.xy:vec2(wp.x+wp.y,wp.z))*.045).g;alb*=.82+.36*big;
  vec3 px_=dFdx(wp),py_=dFdy(wp);float ex_=dFdx(uv.z),ey_=dFdy(uv.z);vec3 r1_=cross(py_,N),r2_=cross(N,px_),toEdge=-(r1_*ex_+r2_*ey_)*sign(dot(px_,r1_));toEdge-=N*dot(toEdge,N);toEdge/=max(length(toEdge),1e-7); // in the face, towards the nearest edge
  if(o1.w>.5&&uv.z<900.&&L!=3.&&L!=2.&&L!=12.){ // worn, chipped edges that catch the light, with dust behind them
   float w0=sat(1.4-d*.03);alb*=1.+(.26*smoothstep(.030,.006,uv.z)-.14*smoothstep(.030,.045,uv.z)*smoothstep(.16,.05,uv.z))*w0;float r=1.-sat(uv.z/.06);n=normalize(n+toEdge*r*r*(1.7-.7*r)*w0);
   float k=texture(uNoise,(abs(N.z)>.7?wp.xy:vec2(wp.x-wp.y,wp.z))*.9).b,w=smoothstep(.010+.075*k*k,.0,uv.z)*smoothstep(60.,20.,d);
   if(L==9.){alb=mix(alb,k>.55?vec3(.17,.075,.035):vec3(.42,.43,.45),w*.85);rg=mix(rg,.35,w);}else{alb=mix(alb,alb*1.35+.035,w*.8);n=normalize(mix(n,normalize(n+toEdge*.5),w*.5));}}
  float up=wp.z-ground(wp.xy);alb*=mix(vec3(.50,.475,.43),vec3(1.),smoothstep(-.15,1.5+1.6*big+.5*n.x,up))*mix(.72,1.,smoothstep(-.05,.35,up))*mix(.88,1.09,smoothstep(.3,.75,texture(uNoise,(abs(N.z)>.7?wp.xy:vec2(wp.x+wp.y,wp.z))*.021).r)); // dirt splashed up from the ground
  if(o4.x>.5&&abs(N.z)<.6&&L!=3.&&L!=2.&&L!=12.){ // rain leaves streaks and stains on every wall
   float st=texture(uNoise,vec2((wp.x+wp.y)*.23,wp.z*.021)).b,sp=texture(uNoise,vec2(wp.x-wp.y,wp.z)*.17).a;alb*=mix(vec3(.60,.57,.52),vec3(1.10),smoothstep(.22,.66,st*.6+sp*.4));rg=mix(rg,rg*.8+.2*sp,.6);}
  if(L==9.)f0=mix(.05,.35,sat(1.4-rg*1.6));
  if(L==2.||L==4.){float moss=smoothstep(.62,.80,big+N.z*.22)*sat(N.z*1.4+.25);alb=mix(alb,vec3(.055,.085,.022)*(1.+ht),moss*.55*o3.x*smoothstep(260.,90.,d));}
 }
#endif
 o=light(wp,n,N,V,alb,rg,f0,thin,cav);}
)";
// ---- sky, water, screen passes ----
inline const char* kSkyF = R"(
in vec2 t;out vec4 o;
float dens(vec3 p){vec2 w=eye.w*vec2(.0011,.0006);float n=(o2.w>2.5?.055*(.5-texture(uNoise,p.xy*.016+vec2(p.z*.004,-p.z*.003)-w*4.).b):0.)+texture(uNoise,p.xy*.00042+w).r*.62+texture(uNoise,p.xy*.0013+w*1.7).g*.27+texture(uNoise,p.xy*.0047-w).b*.11;
 float h=(p.z-380.)/150.;return max(n-.565-.085*o4.x-.55*abs(h-.32)*abs(h-.32)*(h>.32?1.:4.),0.)*3.2;}
void main(){vec4 q=ivp*vec4(t*2.-1.,1.,1.);vec3 d=normalize(q.xyz/q.w);if(o3.z>.5)d.z=-d.z;vec3 c=skyBase(d);
 float s=dot(d,sun.xyz);
 if(o2.w>.5&&d.z>.025){vec3 sc=sunCol.rgb;float fade=smoothstep(.025,.16,d.z);
  if(o2.w<1.5){vec2 p=eye.xy+d.xy/(d.z+.10)*480.;float k=cloudCover(p);float k2=cloudCover(p+sun.xy*70.);c=mix(c,mix(skyTop.rgb*.30+skyLow.rgb*.38,sc*(.40+.30*pow(sat(s),6.))+.24,max(1.25-k2*.95-k*.55,.12)),smoothstep(0.,.38,k)*fade*.95);}
  else{ // march through the cloud layer, with a short look towards the sun at every step
   float T=1.;vec3 acc=vec3(0);float j=igt(gl_FragCoord.xy),n=o2.w>2.5?30.:14.;float a=300./d.z,b=min(540./d.z,6000.),ds=(b-a)/n;
   for(float i=0.;i<n&&T>.03;i++){vec3 p=vec3(eye.xy,0.)+d*(a+(i+j)*ds);float r=dens(p);if(r<=.001)continue;float l=dens(p+sun.xyz*26.)+dens(p+sun.xyz*70.);
    float lit=exp(-l*1.5),ex=exp(-r*min(ds,60.)*.055);acc+=T*(1.-ex)*(sc*((.46+.14*o4.x)*lit+.35*lit*pow(sat(s),12.))+mix(skyLow.rgb,skyTop.rgb,.5)*.62);T*=ex;}
   c=mix(c,c*T+acc,fade);}}
 c+=sunCol.rgb*smoothstep(.99955,.9998,s)*14.*(o2.w>.5&&d.z>.02?1.-.9*cloudCover(eye.xy+d.xy/d.z*430.):1.);
 o=vec4(min(c,vec3(40.)),0.);}
)";
inline const char* kWaterV = R"(
layout(location=0) in vec3 aP;out vec3 wp;
void main(){wp=aP;if(o2.z>.5){vec2 p=aP.xy;float t=eye.w,f=sat((180.-distance(p,eye.xy))/80.);wp.z+=f*(.045*sin(p.x*.55+t*1.3)+.035*sin(p.y*.8-t*1.1+p.x*.2)+.025*sin(dot(p,vec2(1.3,.9))+t*2.));}
 gl_Position=vp*vec4(wp-eye.xyz,1.);}
)";
inline const char* kWaterF = R"(
in vec3 wp;out vec4 o;uniform sampler2D uCol,uDep,uRef,uFlow;uniform float hasRef;
vec3 at(vec2 u,float z){vec4 q=ivp*vec4(vec3(u,z)*2.-1.,1.);return q.xyz/q.w;}
vec2 rip(vec2 p,float s){return (texture(uB,vec3(p*s,11.)).xy*2.-1.);}
void main(){vec3 V=eye.xyz-wp;float d=length(V);V/=d;float t=eye.w;vec2 uvs=gl_FragCoord.xy*res.zw;
 vec4 fl=texture(uFlow,(wp.xy/terr.x)*.5+.5);vec2 fw=max(abs(wp.x),abs(wp.y))<terr.x?(fl.xy*2.-1.):vec2(.3,.2);
 vec2 g;float foamN;
 if(o2.z>.5){ // flow map: two copies slide along the current and hand over to each other
  float ph=t*.16+texture(uNoise,wp.xy*.01).a,a=fract(ph),b=fract(ph+.5),k=abs(a*2.-1.);vec2 f=fw*5.;
  vec2 warp=(texture(uNoise,wp.xy*.021+t*.006).rg-.5)*(o2.z>1.5?2.6:1.);vec2 p=wp.xy+warp; // turbulence
  g=mix(rip(p-f*a,.11)+.7*rip(p.yx-f.yx*a+3.1,.31),rip(p-f*b+7.7,.11)+.7*rip(p.yx-f.yx*b+5.3,.31),k)+.5*rip(p+t*.35,.9)*sat(20./d);
  foamN=mix(texture(uNoise,(p-f*a)*.13).b,texture(uNoise,(p-f*b)*.13+.4).b,k);
 }else{g=rip(wp.xy+t*.4,.12)+rip(wp.yx-t*.3,.29);foamN=texture(uNoise,wp.xy*.1).b;}
 vec3 N=normalize(vec3(g*.42*mix(1.,.35,sat(d/250.)),1.));
 float zs=texture(uDep,uvs).r;vec3 fp=at(uvs,zs)+eye.xyz;float deep=max(wp.z-fp.z,0.);
 vec2 off=N.xy*.05*sat(deep)*sat(8./d+.15);vec2 u2=uvs+off;float z2=texture(uDep,u2).r;vec3 f2=at(u2,z2)+eye.xyz;if(f2.z>wp.z)u2=uvs,f2=fp;deep=max(wp.z-f2.z,0.);if(z2>=.99999)deep=12.;
 float path=min(deep/max(V.z,.18),30.);vec3 body=waterCol.rgb,base=texture(uCol,u2).rgb;
 vec3 ab=exp(-path*(vec3(.52,.17,.12)+(1.-body)*.10));float vis=sunVis(vec3(wp.xy,wp.z),vec3(0,0,1));
 vec3 scat=body*(ambient(wp+vec3(0,0,.5),vec3(0,0,1))*.75+sunCol.rgb*vis*.16*max(sun.z,0.));
 if(o2.x>.5)scat+=body*vec3(.6,1.1,.9)*sunCol.rgb*vis*.12*pow(sat(dot(V,-sun.xyz)*.5+.5),3.)*(1.+2.*length(g));
 if(o2.z>.5&&deep>.02&&deep<4.){ // light bundled by the waves dances on the bed
  float a=texture(uNoise,f2.xy*.115+t*.013).b,b=texture(uNoise,f2.yx*.10-t*.011).a,k=sat(1.-abs(a-b)*7.);base*=1.+1.3*k*k*vis*sat(deep*3.)*exp(-deep*.7);}
 vec3 refr=base*ab+scat*(1.-ab);
 float fr=.02+.98*pow(1.-max(dot(N,V),0.),5.);vec3 R=reflect(-V,N);R.z=abs(R.z)+.01;vec3 rc=skyBase(normalize(R));
#ifdef TRACED
 float gl=o5.w>.5?sat(fr):0.;oN=vec4(oct(N),0.,0.);if(gl>0.)rc=vec3(0.);else
#endif
 if(hasRef>.5)rc=texture(uRef,clamp(uvs+N.xy*vec2(.10,.14)*sat(.3+12./d),.002,.998)).rgb;
 vec3 c=mix(refr,rc,sat(fr));vec3 H=normalize(V+sun.xyz);c+=sunCol.rgb*vis*pow(max(dot(N,H),0.),420.)*9.;
 float fo=smoothstep(.55,.0,deep)*smoothstep(.40,.66,foamN+.25*sin(deep*9.-t*1.7)*(1.-sat(deep*2.)))+(o2.z>1.5?smoothstep(.70,.95,foamN)*.10:0.);
 c=mix(c,vec3(.85)*(ambient(wp,vec3(0,0,1))+sunCol.rgb*vis*.7),sat(fo)*.8);
#ifdef TRACED
 oM=vec4(0.,sqrt(gl*(1.-sat(fo)*.8)*smoothstep(.0,.05,deep)),0.,1.);
#endif
 c=mix(base,c,smoothstep(.0,.05,deep));o=vec4(c,.3);}
)";
inline const char* kAoF = R"(
in vec2 t;out vec4 o;uniform sampler2D uDep;uniform float taps;
vec3 at(vec2 u){vec4 q=ivp*vec4(vec3(u,texture(uDep,u).r)*2.-1.,1.);return q.xyz/q.w;}
void main(){float z=texture(uDep,t).r;if(z>=.99999){o=vec4(1);return;}vec3 p=at(t);vec2 e=res.zw*1.5;
 vec3 r=at(t+vec2(e.x,0))-p,l=p-at(t-vec2(e.x,0)),u=at(t+vec2(0,e.y))-p,d=p-at(t-vec2(0,e.y));
 vec3 n=normalize(cross(dot(r,r)<dot(l,l)?r:l,dot(u,u)<dot(d,d)?u:d));if(dot(n,p)>0.)n=-n;
 float dist=length(p),R=clamp(dist*.10,.40,2.6),a=igt(gl_FragCoord.xy)*6.2832,ca=cos(a),sa=sin(a),s=0.;vec2 pr=vec2(res.y*res.z,1.)*R/dist*.62;pr=min(pr,vec2(.12));
 for(float i=0.;i<taps;i++){int k=int(i)&15;vec2 q=mat2(ca,sa,-sa,ca)*PD[k]*(i<16.?1.:.45);vec3 v=at(t+q*pr)-p;float vv=dot(v,v);s+=max(dot(v,n)-.012*dist*.12-.01,0.)/(vv+.02)*sqrt(vv)*step(vv,R*R*4.)*sat(2.-sqrt(vv)/R);}
 o=vec4(pow(sat(1.-s/taps*1.9),1.9));}
)";
inline const char* kRaysF = R"(
in vec2 t;out vec4 o;uniform sampler2D uDep;uniform float steps;
void main(){vec4 q=ivp*vec4(vec3(t,texture(uDep,t).r)*2.-1.,1.);vec3 p=q.xyz/q.w;float d=min(length(p),130.);vec3 v=normalize(p);float mu=dot(v,sun.xyz),g=.72;
 float ph=(1.-g*g)/(4.*PI*pow(1.+g*g-2.*g*mu,1.5))+.035;float j=ign(gl_FragCoord.xy+mod(floor(eye.w*60.),8.)*5.588),s=0.,ds=1./steps;
#ifdef TRACED
 float thick=0.;
#endif
 for(float i=0.;i<steps;i++){float k=(i+j)*ds;k*=k;float w=2.*(i+j)*ds*ds*d;vec3 x=eye.xyz+v*d*k;float vis=1.;
  for(int c=0;c<2;c++){vec3 y=(sm[c]*vec4(x,1.)).xyz*.5+.5;if(all(greaterThan(y,vec3(.01)))&&all(lessThan(y,vec3(.99)))){vis=texture(uSm,vec4(y.xy,float(c),y.z-.0004));break;}}
#ifdef TRACED // thin layers of mist drift over the ground and thin out with height
  float hz=max(x.z-textureLod(uHeight,(x.xy/terr.x)*.5+.5,0.).r,0.),mi=o5.y*exp(-hz*.55)*smoothstep(.25,.8,texture(uNoise,x.xy*.017+eye.w*vec2(.0021,.0013)+hz*.05).g)*2.4;thick+=w*mi;s+=w*vis*mi;
#endif
  if(vis<=0.)continue;
  float gz=max(x.z-texelFetch(uHeight,clamp(ivec2((x.xy+terr.x)/terr.y),ivec2(0),ivec2(terr.z-1.)),0).r,0.);s+=w*vis*(.35+.9*exp(-gz*.11))*cloudShade(x)*(.55+.9*texture(uNoise,x.xy*.012+eye.w*.004+x.z*.013).r);}
#ifdef TRACED
 o=vec4(sunCol.rgb*s*ph*.011,exp(-thick*.011));return;
#endif
 o=vec4(sunCol.rgb*s*ph*.011,1.);}
)";
inline const char* kBlurF = R"(
in vec2 t;out vec4 o;uniform sampler2D uTex,uDep;uniform vec2 dir;
float lin(float z){return clip.z*clip.w/(clip.w-z*(clip.w-clip.z));}
void main(){float z=lin(texture(uDep,t).r);vec4 s=vec4(0);float k=0.;for(int i=-3;i<=3;i++){vec2 u=t+dir*float(i);float w=exp(-float(i*i)*.16)*exp(-abs(lin(texture(uDep,u).r)-z)*6./(z*.12+.1));s+=texture(uTex,u)*w;k+=w;}o=s/k;}
)";
inline const char* kDownF = R"(
in vec2 t;out vec4 o;uniform sampler2D uTex;uniform vec4 k;
void main(){vec2 e=k.xy;vec3 c=texture(uTex,t).rgb*4.;c+=texture(uTex,t+e).rgb+texture(uTex,t-e).rgb+texture(uTex,t+vec2(e.x,-e.y)).rgb+texture(uTex,t-vec2(e.x,-e.y)).rgb;c/=8.;
 if(k.z>0.){float l=max(c.r,max(c.g,c.b));c=min(c,vec3(12.))*smoothstep(k.z,k.z*2.2,l);}o=vec4(c,k.w);}
)";
inline const char* kResolveF = R"(
in vec2 t;flat in vec3 glare;out vec4 o;uniform float haze;uniform sampler2D uCol,uDep,uAo,uRays,uBloom,uEye;uniform vec4 k; // ao, rays, bloom, exposure
uniform float contact;
#ifdef TRACED
uniform sampler2D gM;uniform float lens;
#endif
float lin(float z){return clip.z*clip.w/(clip.w-z*(clip.w-clip.z));}
float touch(vec3 p,float d){ // short march towards the sun through the depth buffer: shadows of blades, joints and pebbles
 float L=.22+.018*d,b=.006+.0022*d,j=igt(gl_FragCoord.xy);
 for(float i=0.;i<14.;i++){vec4 q=vp*vec4(p+sun.xyz*(b*2.+L*(i+j)/14.),1.);vec2 u=q.xy/q.w*.5+.5;if(q.w<=0.||any(lessThan(u,vec2(0)))||any(greaterThan(u,vec2(1))))break;
  float e=q.w-lin(texture(uDep,u).r);if(e>b&&e<L*.9)return mix(1.,.35,1.-i/14.*.7);}
 return 1.;}
vec3 grade(vec3 x){ // measured on photographs and on footage of real drones: pale colours, neutral light, highlights that burn out
 x*=1.05;x=mix(x,x*x*(3.-2.*min(x,1.)),.40);float l=lum(x);x*=mix(vec3(.975,1.,1.045),vec3(1.004,1.,.992),smoothstep(.10,.60,l))*mix(1.,1.20,smoothstep(.42,.80,l));
 float hi=max(x.r,max(x.g,x.b)),s=(hi-min(x.r,min(x.g,x.b)))/max(hi,.02);l=lum(x);
 float air=sat((x.b-x.r)*3.5)*smoothstep(.12,.40,l);x=mix(vec3(l),x,mix(mix(mix(.60,.92,smoothstep(.35,.85,s)),.86,air),1.06,clip.x))*(1.+.16*air*(1.-clip.x)); // paint on a gate stays paint, stone and grass turn as pale as they are
 float leaf=sat((x.g-x.b)*4.)*sat(1.3-abs(x.r-x.g)*5.)*(1.-clip.x);x.r+=.012*leaf;x*=1.-.08*leaf;
 float top=max(x.r,max(x.g,x.b));if(top>.93)x=mix(x*(.93+.07*(1.-exp(-(top-.93)/.07)))/top,vec3(1.),.8*smoothstep(.96,1.20,top));return clamp(x,0.,1.);}
vec3 aces(vec3 x){return clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.,1.);}
void main(){vec4 c=texture(uCol,t);float z=texture(uDep,t).r;vec4 q=ivp*vec4(vec3(t,z)*2.-1.,1.);vec3 p=q.xyz/q.w;float d=length(p);

#ifdef TRACED
 float ao=mix(1.,texture(uAo,t).r,k.x*(texture(gM,t).z>0.?1.:1.7)); // no rays between the blades of grass
#else
 float ao=mix(1.,texture(uAo,t).r,k.x);
#endif
{float x=mix(1.,ao,mix(.25,1.,c.a));vec3 a=min(c.rgb/max(max(c.r,max(c.g,c.b)),1e-4),1.)*.55; // light that bounces in a corner takes the colour of its walls
 c.rgb*=max(vec3(x),((x*(2.0404*a-.3324)-4.7951*a+.6417)*x+2.7552*a+.6903)*x);}
 if(contact>.5&&z<.99999&&d<70.&&c.a<.85)c.rgb*=mix(1.,mix(touch(p,d),1.,smoothstep(45.,70.,d)),1.-c.a);
 if(z<.99999){vec3 v=p/d;float l=d/clip.y;float f=(1.-exp(-l*l))*mix(.90,.74,o4.z*step(.5,o4.w));vec3 h=normalize(vec3(v.xy,max(v.z,.04)));c.rgb=mix(c.rgb,skyBase(h),f);}
 
#ifdef TRACED
 float seen=pow(texture(gM,t).z,3.)*4.;c.rgb=mix(skyLow.rgb*(z<.99999?min(seen*1.2,1.):1.),c.rgb,mix(1.,texture(uRays,t).a,k.y)); // mist takes the light of its surroundings
#endif
 c.rgb+=texture(uRays,t).rgb*k.y*mix(.6,.34,o4.z*step(.5,o4.w));
 if(haze>0.){float mu=dot(p/d,sun.xyz);c.rgb+=sunCol.rgb*haze*min(d,130.)*(.4784/(4.*PI*pow(1.5184-1.44*mu,1.5))+.035)*.0016;} // sunlit air in one step, without the beams
 c.rgb+=texture(uBloom,t).rgb*k.z;
 if(glare.z>0.){vec2 r=(t-glare.xy)*vec2(res.x*res.w,1.);float a=dot(r,r);c.rgb+=sunCol.rgb*glare.z*(.040/(1.+a*70.)+.012/(1.+a*9.)+.020/(1.+a*30.+abs(r.x*r.y)*2600.));} // veil and star of a small lens
#ifdef TRACED
 if(glare.z*lens>0.){vec2 as_=vec2(res.x*res.w,1.),g=(glare.xy-.5)*as_,q2=(t-.5)*as_;float w=glare.z*lens;vec3 f=vec3(0); // light thrown to and fro between the glasses of the lens
  for(int i=0;i<4;i++){float k=float[4](-.38,-.72,.32,-1.25)[i],r=float[4](.030,.062,.022,.12)[i],e=length(q2-g*k);f+=vec3[4](vec3(.9,.7,.4),vec3(.35,.8,.55),vec3(.8,.45,.3),vec3(.4,.5,1.))[i]*(smoothstep(r,r*.82,e)*(.35+.65*smoothstep(r*.55,r,e)))*float[4](.10,.05,.07,.018)[i];}
  float ring=length(q2-g);f+=mix(vec3(1.,.75,.5),vec3(.6,.8,1.),smoothstep(.17,.21,ring))*exp(-pow((ring-.19)*28.,2.))*.05;c.rgb+=sunCol.rgb*f*w;}
#endif
 if(o4.x>.5){ // film response: highlights lose their colour the way they do in a camera
  vec3 x=mat3(.842479,.0423282,.0423757,.0784336,.8784686,.0784336,.0792237,.0791661,.879143)*max(c.rgb*k.w*o4.y*(o4.z>.5?texelFetch(uEye,ivec2(0),0).r:1.),1e-6);
  x=clamp((log2(x)+12.47393)/16.5,0.,1.);vec3 a=x*x,b=a*a;x=15.5*b*a-40.14*b*x+31.96*b-6.868*a*x+.4298*a+.1191*x-.00232;
  x=pow(max(x,0.),vec3(o4.z*o4.w>.5?1.62:1.46));x=mix(vec3(lum(x)),x,1.26);
  x=mat3(1.196879,-.0528969,-.0529716,-.0980209,1.1519031,-.0980435,-.0990297,-.0989612,1.1510737)*x;x=clamp(x,0.,1.);if(o4.z>.5)x=grade(x);o=vec4(x,1.);return;}
 vec3 x=aces(c.rgb*k.w);float l=lum(x),s=max(x.r,max(x.g,x.b))-min(x.r,min(x.g,x.b));
 x=mix(vec3(l),x,1.20-.16*s);x*=mix(vec3(.955,.995,1.075),vec3(1.025,1.,.965),smoothstep(0.,.65,l));x=mix(x,x*x*(3.-2.*x),.10); // cool shadows, warm light, some more punch
 o=vec4(pow(x,vec3(1./2.2)),1.);}
)";
// Every picture is taken a fraction of a pixel aside and laid over the ones before, moved to where things are now. Thin bars,
// wires and leaves come out whole and stand still, which no filter on a single picture can do.
inline const char* kSteadyF = R"(
in vec2 t;out vec4 o;uniform sampler2D uTex,uDep,uHist;uniform vec4 k; // offset of this picture, share of the new picture, history there
vec3 Y(vec3 c){return vec3(dot(c,vec3(.25,.5,.25)),c.r-c.b,dot(c,vec3(-.25,.5,-.25)));}
vec3 RGB(vec3 c){float a=c.x-c.z;return vec3(a+c.y*.5,c.x+c.z,a-c.y*.5);}
void main(){vec2 e=res.zw;ivec2 p=ivec2(gl_FragCoord.xy),m=ivec2(res.xy)-1;vec3 c=texelFetch(uTex,p,0).rgb,y=Y(c),a=y,b=y*y;float z=texelFetch(uDep,p,0).r;vec2 at_=t;
 for(int i=0;i<8;i++){int j=i<4?i:i+1;ivec2 d=ivec2(j%3-1,j/3-1);vec3 q=Y(texelFetch(uTex,clamp(p+d,ivec2(0),m),0).rgb);a+=q;b+=q*q;if(d.x*d.y!=0){float w=texelFetch(uDep,clamp(p+d,ivec2(0),m),0).r;if(w<z){z=w;at_=t+vec2(d)*e;}}}
 a/=9.;b=sqrt(max(b/9.-a*a,0.));vec4 w=ivp*vec4(vec3(at_,z)*2.-1.,1.);vec4 r=pvp*vec4(w.xyz/w.w+eye.xyz-peye.xyz,1.);vec2 v=at_-k.xy*.5-(r.xy/r.w*.5+.5),h=t-v;
 if(k.w<.5||r.w<=0.||any(lessThan(h,vec2(0)))||any(greaterThan(h,vec2(1)))){o=vec4(c,1.);return;}
 vec2 s=h*res.xy,g=floor(s-.5)+.5,f=s-g,w0=f*(-.5+f*(1.-.5*f)),w1=1.+f*f*(-2.5+1.5*f),w2=f*(.5+f*(2.-1.5*f)),w3=f*f*(-.5+.5*f),n=w1+w2,q=(g+w2/n)*e,q0=(g-1.)*e,q3=(g+2.)*e; // sharp lookup
 vec3 x=texture(uHist,vec2(q.x,q0.y)).rgb*n.x*w0.y+texture(uHist,vec2(q0.x,q.y)).rgb*w0.x*n.y+texture(uHist,q).rgb*n.x*n.y+texture(uHist,vec2(q3.x,q.y)).rgb*w3.x*n.y+texture(uHist,vec2(q.x,q3.y)).rgb*n.x*w3.y;
 x/=n.x*w0.y+w0.x*n.y+n.x*n.y+w3.x*n.y+n.x*w3.y;
 float px=length(v*res.xy);vec3 u=b*mix(1.35,1.,sat(px*.1))+.004,l=Y(max(x,0.))-a;vec3 over=abs(l)/u;l/=max(1.,max(over.x,max(over.y,over.z)));
 o=vec4(max(RGB(mix(a+l,y,mix(k.z,k.z*2.5,sat(px*.04)))),0.),1.);}
)";
inline const char* kFinalF = R"(
in vec2 t;out vec4 o;uniform sampler2D uTex,uDep;uniform vec4 k; // fxaa, motion blur, lens, sharpen
vec3 S(vec2 u){return texture(uTex,u).rgb;}
vec3 aa(vec2 u){vec2 e=res.zw;vec3 m=S(u);if(k.x<.5)return m;float a=lum(S(u+vec2(-e.x,-e.y))),b=lum(S(u+vec2(e.x,-e.y))),c=lum(S(u+vec2(-e.x,e.y))),d=lum(S(u+e)),l=lum(m);
 float lo=min(l,min(min(a,b),min(c,d))),hi=max(l,max(max(a,b),max(c,d)));if(hi-lo<max(.04,hi*.10))return m;
 vec2 g=vec2(-((a+b)-(c+d)),(a+c)-(b+d));float r=max((a+b+c+d)*.03125,.0078),q=1./(min(abs(g.x),abs(g.y))+r);g=clamp(g*q,-8.,8.)*e;
 vec3 x=.5*(S(u+g*(1./3.-.5))+S(u+g*(2./3.-.5))),y=x*.5+.25*(S(u-g*.5)+S(u+g*.5));float ly=lum(y);return ly<lo||ly>hi?x:y;}
#ifdef MOVERS
uniform vec4 mP[8],mO[8];uniform int mN; // drones, and where they were
#endif
void main(){vec2 q=t-.5,as_=vec2(res.x*res.w,1.);float bend=.16*k.z,rr=dot(q*as_,q*as_);
 vec2 u=.5+q*(1.+bend*rr)/(1.+bend*.25*dot(as_,as_));vec3 c=aa(u); // a wide lens bends what is straight, hdLens() does the same for signs on the glass
 if(k.w>0.){vec2 e=res.zw;vec3 b=(S(u+vec2(e.x,0))+S(u-vec2(e.x,0))+S(u+vec2(0,e.y))+S(u-vec2(0,e.y)))*.25;c=max(c+clamp((c-b)*k.w,-.12,.12),0.);}
 if(k.y>0.){vec4 w=ivp*vec4(vec3(u,texture(uDep,u).r)*2.-1.,1.);vec3 p=w.xyz/w.w;
#ifdef MOVERS
  for(int i=0;i<mN;i++)if(distance(p+eye.xyz,mP[i].xyz)<mP[i].w)p+=mO[i].xyz-mP[i].xyz;
#endif
  vec4 r=pvp*vec4(p+eye.xyz-peye.xyz,1.);vec2 v=clamp((u-(r.xy/r.w*.5+.5))*k.y,-.05,.05);
  if(r.w>0.&&length(v*res.xy)>1.){vec3 s=c;float j=ign(gl_FragCoord.xy)-.5;for(int i=1;i<8;i++)s+=S(u+v*((float(i)+j)/8.-.5));c=s/8.;}}
 if(k.z>0.){float r=dot(q,q);vec3 A=S(u+q*r*.016*k.z),B=S(u-q*r*.016*k.z);vec3 s=(A+B+c)/3.;c=mix(c,vec3(mix(s.r,A.r,.8),s.g,mix(s.b,B.b,.8)),sat(r*2.4)); // sharp in the middle, softer and fringed towards the corners
  c*=1.-r*1.05*k.z;c+=(ign(gl_FragCoord.xy+mod(eye.w*61.,97.))-.5)*.040*k.z*(1.25-lum(c));}
 o=vec4(c+(ign(gl_FragCoord.xy)-.5)/255.,1.);}
)";
}  // namespace fpv::glsl
