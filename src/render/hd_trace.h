// Ray tracing for the level extreme+: sun shadows, mirrors and nearby light from the triangles of the world itself, in plain
// OpenGL 3.3, so that it runs on cards without special hardware too. The surfaces are painted as on Extreme, but write down
// their direction, gloss and sunlight in pictures of their own; the passes here find out what the rays meet and put it together.
// Included by hd.cpp only.
#include "bvh.h"
namespace fpv::glsl {
// Goes right behind the version line of every shader that paints surfaces. The wrapped main tells the passes behind it nothing
// about a pixel unless the surface has something to say.
inline const char* kTracedHead = R"(
#define TRACED
layout(location=1) out vec4 oN;layout(location=2) out vec3 oS;layout(location=3) out vec4 oM;
#define main paint
)";
inline const char* kTracedTail = R"(
#undef main
void main(){oN=vec4(0.);oS=vec3(0.);oM=vec4(1.,0.,0.,0.);paint();}
)";
// Boxes, triangles and drones along a ray.
inline const char* kCast = R"(
uniform usamplerBuffer tN;uniform samplerBuffer tT;uniform int tA;uniform vec3 tLo,tStep;uniform ivec2 tRoot;
uniform vec4 dP[8],dQ[8],dS[8];uniform int dN;uniform float turn_; // drones; number of the picture
#ifdef COUNT
uniform float count_;int nodes_=0,tris_=0,rays_=0;
#endif
vec3 oct3(vec2 e){vec3 n=vec3(e,1.-abs(e.x)-abs(e.y));if(n.z<0.)n.xy=(1.-abs(n.yx))*vec2(n.x>=0.?1.:-1.,n.y>=0.?1.:-1.);return normalize(n);}
vec2 dice(vec2 p,float k){return fract(vec2(ign(p+k*17.31),ign(p.yx+k*31.7+71.3))+(turn_+k*.5)*vec2(.7548777,.5698403));}
bool open_(uvec4 n,vec3 o,vec3 id,float most,out float at){vec3 a=(vec3(n.x&65535u,n.x>>16u,n.y&65535u)-o)*id,b=(vec3(n.y>>16u,n.z&65535u,n.z>>16u)-o)*id,l=min(a,b),h=max(a,b);
 at=max(max(l.x,l.y),max(l.z,0.));return at<=min(min(h.x,h.y),min(h.z,most));}
#ifdef HOLES
uniform sampler2D uThing;
vec2 half2(uint x){return vec2(float(x&65535u),float(x>>16u))/65535.;}
vec2 span3(uvec4 a,vec2 k){return half2(a.x)*(1.-k.x-k.y)+half2(a.y)*k.x+half2(a.z)*k.y;}
#endif
// Distance to the first triangle, or most when there is none. any: whatever is in the way will do.
float trace(int root,vec3 o,vec3 d,float most,bool any,inout int id,inout vec2 bc){
 if(root<0)return most;
#ifdef COUNT
 rays_++;
#endif
 d=mix(d,vec3(1e-6),lessThan(abs(d),vec3(1e-6)));vec3 qo=(o-tLo)/tStep,qd=tStep/d;int st[27];int sp=0;uint cur=uint(root);
 for(int i=0;i<256;i++){
  if((cur&0x80000000u)!=0u){int f=int((cur&0x7fffffffu)>>3u),n=f+int(cur&7u);
   for(int k=f;k<=n;k++){vec4 v=texelFetch(tT,k*3);vec3 a=texelFetch(tT,k*3+1).xyz,b=texelFetch(tT,k*3+2).xyz,p=cross(d,b),s=o-v.xyz,q=cross(s,a);float e=dot(a,p);
#ifdef COUNT
    tris_++;
#endif
    if(e==0.)continue;e=1./e;float u=dot(s,p)*e,w=dot(d,q)*e,t=dot(b,q)*e;if(u<0.||w<0.||u+w>1.||t<=0.||t>=most)continue;
#ifdef HOLES
    if(v.w>.5&&textureLod(uThing,span3(texelFetch(tN,tA+k*2),vec2(u,w)),1.).a<.42)continue;
#endif
    most=t;id=k;bc=vec2(u,w);if(any)return t;}
  }else{int n=int(cur)*2;uvec4 l=texelFetch(tN,n),r=texelFetch(tN,n+1);float a,b;bool x=open_(l,qo,qd,most,a),y=open_(r,qo,qd,most,b);
#ifdef COUNT
   nodes_++;
#endif
   if(x&&y){bool s=b<a;st[sp++]=int(s?l.w:r.w);cur=s?r.w:l.w;continue;}
   if(x||y){cur=x?l.w:r.w;continue;}}
  if(sp==0)break;cur=uint(st[--sp]);}
 return most;}
// A drone is a body, two crossed arms and four discs that let some light through.
float slab(vec3 o,vec3 d,vec3 h){vec3 a=(-h-o)/d,b=(h-o)/d,l=min(a,b),u=max(a,b);float n=max(l.x,max(l.y,l.z)),f=min(u.x,min(u.y,u.z));return n<=f&&f>0.?max(n,0.):1e9;}
vec3 back(vec4 q,vec3 v){vec3 t=2.*cross(-q.xyz,v);return v+q.w*t+cross(-q.xyz,t);}
float drones(vec3 o,vec3 d,float most,float dice_){float t=most;
 for(int i=0;i<dN;i++){vec3 c=dP[i].xyz-o;float R=dP[i].w+dS[i].x,m=dot(c,d);if(m<-R||dot(c,c)-m*m>R*R||m-R>t)continue;
  vec3 p=back(dQ[i],-c),v=back(dQ[i],d);v=mix(v,vec3(1e-6),lessThan(abs(v),vec3(1e-6)));float r=dP[i].w,h=dS[i].y;
  t=min(t,slab(p,v,vec3(r*.42,r*.20,h)));vec3 p4=vec3((p.x+p.y)*.7071,(p.y-p.x)*.7071,p.z),v4=vec3((v.x+v.y)*.7071,(v.y-v.x)*.7071,v.z);v4=mix(v4,vec3(1e-6),lessThan(abs(v4),vec3(1e-6)));
  t=min(t,min(slab(p4,v4,vec3(r,r*.06,h*.3)),slab(p4,v4,vec3(r*.06,r,h*.3))));
  float k=(h-p.z)/v.z;if(k>0.&&k<t&&dice_<.42){vec2 q=abs((p4+v4*k).xy);if(length((q.x>q.y?q-vec2(r,0.):q-vec2(0.,r)))<dS[i].x)t=k;}}
 return t;}
)";
// What a ray sees when it meets the world: the average or real colour of the photograph under the light worked out in advance.
inline const char* kSeen = R"(
#ifdef REAL
uniform sampler2D rSky;uniform float rTurn;uniform vec3 rEdge;
#ifdef ICE
uniform vec4 ice_;uniform vec2 iceD; // the picture is finished: relief, stains, wear and shadows are in it
#else
uniform sampler2DArray rA;uniform sampler2D rL,rW,rG,rH,rCover;uniform float rLush,rGl,TL[13];uniform vec3 rMean[13];
#endif
vec3 lit3(vec3 e){e*=e*e*3.;float l=lum(e);return mix(vec3(l)*mix(vec3(1.03,1.,.95),vec3(.86,.96,1.20),clip.x),e,smoothstep(.01,.12-.08*clip.x,l))+mix(vec3(.012,.0115,.0105),vec3(.008,.012,.022),clip.x);}
vec3 skySeen(vec3 d,float l){float u=rTurn-atan(d.y,d.x)/(2.*PI),v=acos(clamp(d.z,-1.,1.))/PI*16./9.;vec3 c=textureLod(rSky,vec2(u,min(v,.93)),l).rgb;return mix(fogCol.rgb,c*c*4.,smoothstep(-.05,-.004,d.z));}
#else
vec3 skySeen(vec3 d,float l){return skyBase(d);}
#endif
vec3 byte3(uint x){return vec3(float(x&255u),float((x>>8u)&255u),float((x>>16u)&255u))/255.;}
vec3 seen(vec3 p,vec3 d,float way,int id,vec2 bc,bool full){ // way: distance the ray and the look before it have come
 uvec4 a=texelFetch(tN,tA+id*2),b=texelFetch(tN,tA+id*2+1);vec3 k=vec3(1.-bc.x-bc.y,bc),N=normalize(cross(texelFetch(tT,id*3+1).xyz,texelFetch(tT,id*3+2).xyz));if(dot(N,d)>0.)N=-N;
 uint kind=b.w&15u;float nl=max(dot(N,sun.xyz),0.),foot=way*1.3*res.w/max(-dot(N,d),.15);vec3 S=sunCol.rgb*cloudShade(p);
#ifdef ICE
 if(kind==0u){vec3 q=vec3(span3(a,bc),float((b.w>>8u)&255u));float l=max(log2(max(foot*iceD.x,1.))-.3,0.);vec3 c=thaw(textureLod(uIce,q,l).r,textureLod(uTone,q,max(l-2.,0.)).rg);
  if((b.w&65536u)>0u){vec3 R=reflect(d,N);float fr=.045+.955*pow(1.-abs(dot(N,d)),5.);c=c*(1.-fr)+skySeen(vec3(R.xy,max(R.z,.0)),2.)*fr*1.15;}return c;}
 if(kind==2u){vec2 q=p.xy/ice_.x;vec3 at_;float D;
  if(max(abs(q.x),abs(q.y))<.998){vec2 s=step(0.,q);at_=vec3((q+1.-s)*(1.-2.*ice_.z)+ice_.z,ice_.y+s.x+s.y*2.);D=iceD.y;}else at_=vec3(p.xy*.5/ice_.w+.5,ice_.y+4.),D=iceD.y*ice_.x*.5/ice_.w;
  float l=max(log2(max(foot*D,1.))-.3,0.);return thaw(textureLod(uIce,at_,l).r,textureLod(uTone,at_,max(l-2.,0.)).rg);}
#endif
#if defined(REAL)&&!defined(ICE)
 if(kind==0u){int m=int((b.w>>4u)&15u);vec2 l=span3(a,bc),u=(half2(b.x)*k.x+half2(b.y)*k.y+half2(b.z)*k.z)*512.;
  float lod=log2(max(float(textureSize(rA,0).x)*foot/TL[m],1.));vec3 A=textureLod(rA,vec3(u/TL[m],float(m)),lod).rgb*min(pow(byte3(a.w),vec3(2.2))/rMean[m],vec3(3.));
  return A*(lit3(textureLod(rL,l,0.).rgb)+S*nl*sat((textureLod(rW,l,0.).b-.07)/.88));}
 if(kind==2u){vec4 c=textureLod(rCover,clamp(p.xy/terr.x*.5+.5,.002,.998),0.);float bare=c.x+c.y+c.z,snow=smoothstep(.04,.96,1.-bare);c.xyz/=max(bare,.02);float lod=log2(max(float(textureSize(rA,0).x)*foot/TL[12],1.));
  vec3 A=vec3(0);if(c.x>.02)A+=c.x*textureLod(rA,vec3(p.xy/TL[11],11.),lod).rgb;if(c.y>.02)A+=c.y*textureLod(rA,vec3(p.xy/TL[10],10.),lod).rgb;
  if(c.z>.02)A+=c.z*textureLod(rA,vec3(p.xy/TL[12],12.),lod).rgb*mix(mix(vec3(1.05,.93,.70),vec3(.72,.86,.55),smoothstep(.35,.65,textureLod(uNoise,p.xy*.021,0.).r)),vec3(.50,.74,.32),abs(rLush)*.8)*.75;
  A=mix(A,vec3(.70,.74,.80),snow);vec2 l=p.xy/rGl*.5+.5;float out_=smoothstep(rGl-8.,rGl-1.,max(abs(p.x),abs(p.y)));l=clamp(l,.004,.996);
  return A*(mix(lit3(textureLod(rG,l,0.).rgb),rEdge,out_)+S*nl*mix(sat((textureLod(rH,l,0.).b-.07)/.88),1.,out_));}
#endif
#ifdef REAL
 if(kind==1u){vec2 u=span3(a,bc);float lod=log2(max(float(textureSize(uThing,0).x)*foot*.12,1.));vec3 A=textureLod(uThing,u,min(lod,4.)).rgb;
  vec4 e=vec4(byte3(b.x),float(b.x>>24u)/255.)*k.x+vec4(byte3(b.y),float(b.y>>24u)/255.)*k.y+vec4(byte3(b.z),float(b.z>>24u)/255.)*k.z;return A*(lit3(e.rgb)+S*sat((e.a-.07)/.88)*(a.w>0u?.5:nl));}
 if(kind==4u){vec3 c=byte3(b.x)*k.x+byte3(b.y)*k.y+byte3(b.z)*k.z;return c*c*(S*nl+rEdge*(.6+.4*N.z));}
#endif
 vec3 alb=real(pow(kind==2u?byte3(b.x)*k.x+byte3(b.y)*k.y+byte3(b.z)*k.z:byte3(a.w),vec3(2.2)));if(kind==5u)alb*=.22; // glass, the room behind it is dark
 float v=1.;if(full&&nl>0.){int i=0;vec2 c=bc;v=step(249.,trace(tRoot.x,p+N*.004,sun.xyz,250.,true,i,c));}
#ifdef REAL
 vec3 E=mix(fogCol.rgb*vec3(.34,.30,.24),mix(skyLow.rgb,skyTop.rgb,.55),.5+.5*N.z)*.92;
#else
 vec3 E=ambient(p,N);
#endif
 return alb*(S*nl*v+E);}
)";
inline const char* kSpot = R"(
in vec2 t;uniform sampler2D uDep,gN,gM;
vec3 place(ivec2 p,float z){vec4 q=ivp*vec4((vec2(p)+.5)*res.zw*2.-1.,z*2.-1.,1.);return q.xyz/q.w;}
)";
// Sunlight: one ray per pixel towards a random point of the sun. The blur afterwards is as wide as the shadow is soft.
inline const char* kSunRayF = R"(
layout(location=0) out vec4 o;uniform sampler2D gS;
void main(){ivec2 p=ivec2(gl_FragCoord.xy);o=vec4(0.,0.,0.,1.);if(lum(texelFetch(gS,p,0).rgb)<.003)return;o.x=1.;
 float z=texelFetch(uDep,p,0).r;if(z>=.99999)return;vec3 v=place(p,z),g=oct3(texelFetch(gN,p,0).zw);float d=length(v),e=.004+d*d*3e-6;
 vec2 x=dice(gl_FragCoord.xy,0.);vec3 X=normalize(cross(vec3(0,0,1),sun.xyz)),Y=cross(sun.xyz,X);float a=x.x*6.2832,r=sqrt(x.y)*.0062;
 vec3 l=normalize(sun.xyz+X*cos(a)*r+Y*sin(a)*r),s=eye.xyz+v+(dot(g,l)<0.?-g:g)*e;int id=0;vec2 bc=vec2(0);
 float t=drones(s,l,600.,x.x);if(t>599.)t=trace(tRoot.x,s,l,600.,true,id,bc);
 if(t<599.)o.xy=vec2(0.,sat(t*.0062*res.y*.8/d/28.));
#ifdef COUNT
 if(count_>.5)o=vec4(nodes_,tris_,rays_,1.);
#endif
}
)";
// Nearby light: what a short ray meets takes the light of the sky away and gives its own colour instead.
inline const char* kNearF = R"(
layout(location=0) out vec4 o;
void main(){ivec2 p=min(ivec2(gl_FragCoord.xy)*2+ivec2(int(turn_)&1,(int(turn_)>>1)&1),ivec2(res.xy)-1);o=vec4(1.);float z=texelFetch(uDep,p,0).r;vec4 m=texelFetch(gM,p,0);if(z>=.99999||m.z<=0.)return;
 vec3 v=place(p,z);vec4 q=texelFetch(gN,p,0);vec3 n=oct3(q.xy),g=oct3(q.zw);float d=length(v),R=clamp(.5+d*.03,.6,2.2);if(d>140.)return;
 vec3 X=normalize(cross(abs(n.z)<.9?vec3(0,0,1):vec3(1,0,0),n)),Y=cross(n,X),s=eye.xyz+v+g*(.006+d*d*3e-6);float E=max(m.z*m.z*m.z*4.,.02);vec3 sum=vec3(0);
 for(int i=0;i<2;i++){vec2 x=dice(gl_FragCoord.xy,float(i)*3.+1.);float a=x.x*6.2832,r=sqrt(x.y);vec3 l=normalize(X*cos(a)*r+Y*sin(a)*r+n*sqrt(1.-x.y));if(dot(l,g)<=0.)l=reflect(l,g);
  int id=0;vec2 bc=vec2(0);float t=drones(s,l,R,x.y);if(t<R){sum+=.12;continue;}t=trace(tRoot.x,s,l,R,false,id,bc);
  if(t>=R)sum+=1.;else sum+=mix(min(seen(s+l*t,l,t+d,id,bc,false)/E,vec3(1.6)),vec3(1.),t*t/(R*R));}
 o.rgb=sum*.5;
#ifdef COUNT
 if(count_>.5)o=vec4(nodes_,tris_,rays_,1.);
#endif
}
)";
// Mirrors: rough surfaces scatter the ray, water knows its plants from a picture taken from below.
inline const char* kMirrorF = R"(
layout(location=0) out vec4 o;uniform sampler2D uRef;uniform float size_;
void main(){ivec2 p=min(ivec2(gl_FragCoord.xy*size_),ivec2(res.xy)-1);o=vec4(0.);vec4 m=texelFetch(gM,p,0);if(m.y<.05)discard;float z=texelFetch(uDep,p,0).r;if(z>=.99999&&m.w<.9)discard;
 vec3 v=place(p,z);vec4 q=texelFetch(gN,p,0);vec3 n=oct3(q.xy),g=oct3(q.zw),V=-normalize(v),h=n;float d=length(v),ro=m.x;
 if(ro>.09){vec2 x=dice(gl_FragCoord.xy,2.);x.y*=.92;float a=ro*ro,c=sqrt((1.-x.y)/(1.+(a*a-1.)*x.y)),s=sqrt(max(1.-c*c,0.)),f=x.x*6.2832;vec3 X=normalize(cross(abs(n.z)<.9?vec3(0,0,1):vec3(1,0,0),n));h=X*cos(f)*s+cross(n,X)*sin(f)*s+n*c;}
 vec3 r=reflect(-V,h);float up=dot(r,g);if(up<.015)r=normalize(r+g*(.03-up));vec3 s=eye.xyz+v+g*(.004+d*d*3e-6);
 int id=-1;vec2 bc=vec2(0);const float far_=1600.;float t=trace(tRoot.x,s,r,far_,false,id,bc);t=trace(tRoot.y,s,r,t,false,id,bc);vec3 c;float a=drones(s,r,t,dice(gl_FragCoord.xy,5.).x);
 if(a<t)c=vec3(.03)*(skyTop.rgb+skyLow.rgb),t=a;else if(t<far_){c=seen(s+r*t,r,t+d,id,bc,true);float l=t/clip.y;c=mix(c,skySeen(normalize(vec3(r.xy,max(r.z,.04))),4.),(1.-exp(-l*l))*.8);}
 else c=skySeen(r,1.+ro*6.);
 if(m.w>.9){vec4 e=textureLod(uRef,clamp((vec2(p)+.5)*res.zw+n.xy*vec2(.10,.14)*sat(.3+12./d),.002,.998),0.);if(e.a>0.&&e.a<d+t)c=e.rgb;}
 o=vec4(min(c,vec3(12.)),t);
#ifdef COUNT
 if(count_>.5)o=vec4(nodes_,tris_,rays_,1.);
#endif
}
)";
// Lays the noisy picture over the ones before, moved to where things are now. For mirrors that is not where the glass is but
// where the thing in it seems to be. What does not fit the surroundings any more is thrown away, so nothing drags behind.
inline const char* kKeepF = R"(
in vec2 t;layout(location=0) out vec4 o;uniform sampler2D uDep,gM,uNew,uHist;uniform vec4 k; // full pixels per pixel, share of the new picture, mirrors, history there
void main(){ivec2 p=ivec2(gl_FragCoord.xy),e=textureSize(uNew,0)-1,f=min(ivec2(gl_FragCoord.xy*k.x),ivec2(res.xy)-1);vec4 c=texelFetch(uNew,p,0);float z=texelFetch(uDep,f,0).r;if(z>=.99999&&texelFetch(gM,f,0).w<.9){o=vec4(c.rgb,0.);return;}
 vec4 q=ivp*vec4((vec2(f)+.5)*res.zw*2.-1.,z*2.-1.,1.);vec3 v=q.xyz/q.w,to=v+eye.xyz-peye.xyz;float d=length(to),ro=texelFetch(gM,f,0).x,sh=k.y;if(k.z>.5){to+=normalize(v)*min(c.a,800.)*(1.-sat(ro*2.));sh=mix(.45,k.y,sat(ro*4.));}
 vec3 a=c.rgb,b=a*a;float n=1.;for(int i=0;i<8;i++){int j=i<4?i:i+1;vec4 s=texelFetch(uNew,clamp(p+ivec2(j%3-1,j/3-1),ivec2(0),e),0);if(k.z>.5&&s.a<=0.)continue;a+=s.rgb;b+=s.rgb*s.rgb;n+=1.;}
 a/=n;b=sqrt(max(b/n-a*a,0.));vec4 r=pvp*vec4(to,1.);vec2 h=r.xy/r.w*.5+.5;o=vec4(c.rgb,length(v));
 if(k.w<.5||r.w<=0.||any(lessThan(h,vec2(0)))||any(greaterThan(h,vec2(1))))return;
 vec4 x=textureLod(uHist,h,0.);if(abs(x.a-d)>.05*d+.04)return;vec3 w=b*(k.z>.5?1.3:1.8)+.01;o.rgb=mix(clamp(x.rgb,a-w,a+w),c.rgb,sh);}
)";
inline const char* kSoftF = R"(
in vec2 t;layout(location=0) out vec4 o;uniform sampler2D uTex,gN;uniform vec2 k; // width, full pixels per pixel
void main(){ivec2 p=ivec2(gl_FragCoord.xy),e=textureSize(uTex,0)-1,m=ivec2(res.xy)-1;vec4 c=texelFetch(uTex,p,0);o=c;if(c.a<=0.)return;vec2 n=texelFetch(gN,min(p*2,m),0).xy;vec4 s=vec4(c.rgb,1.);
 for(int i=0;i<8;i++){int j=i<4?i:i+1;ivec2 q=clamp(p+ivec2(j%3-1,j/3-1)*int(k.x),ivec2(0),e);vec4 x=texelFetch(uTex,q,0);vec2 u=texelFetch(gN,min(q*2,m),0).xy-n;float w=exp(-abs(x.a-c.a)*20./(c.a+.2)-dot(u,u)*12.);s+=vec4(x.rgb,1.)*w;}
 o=vec4(s.rgb/s.w,c.a);}
)";
// Puts indirect light, sunlight and their shadows together again.
inline const char* kJoinF = R"(
in vec2 t;layout(location=0) out vec4 o;uniform sampler2D uCol,uDep,gN,gS,gM,uSun,uNear;uniform vec2 k; // shadows and nearby light are there
vec3 oct3(vec2 e){vec3 n=vec3(e,1.-abs(e.x)-abs(e.y));if(n.z<0.)n.xy=(1.-abs(n.yx))*vec2(n.x>=0.?1.:-1.,n.y>=0.?1.:-1.);return normalize(n);}
vec3 at(ivec2 p){vec4 q=ivp*vec4((vec2(p)+.5)*res.zw*2.-1.,texelFetch(uDep,p,0).r*2.-1.,1.);return q.xyz/q.w;}
void main(){ivec2 p=ivec2(gl_FragCoord.xy),m=ivec2(res.xy)-1;vec4 c=texelFetch(uCol,p,0);vec3 s=texelFetch(gS,p,0).rgb,a=c.rgb;vec3 me=at(p);float d=length(me);vec4 nn=texelFetch(gN,p,0);vec2 n=nn.xy;
 if(k.y>.5&&texelFetch(gM,p,0).z>0.){ivec2 h=textureSize(uNear,0)-1;vec4 w=vec4(0);vec2 g=(vec2(p)+.5)*.5-.5,f=fract(g);ivec2 b=ivec2(floor(g));
  for(int i=0;i<4;i++){ivec2 u=ivec2(i&1,i>>1),q=clamp(b+u,ivec2(0),h);vec4 x=texelFetch(uNear,q,0);vec2 e=texelFetch(gN,min(q*2,m),0).xy-n;float y=(u.x==1?f.x:1.-f.x)*(u.y==1?f.y:1.-f.y)+.01;w+=vec4(x.rgb,1.)*y*exp(-abs(x.a-d)*20./(d+.2)-dot(e,e)*6.);}
  if(w.a>1e-4)a*=w.rgb/w.a;}
 if(k.x>.5&&lum(s)>.003){vec2 v=texelFetch(uSun,p,0).xy;float y=igt(gl_FragCoord.xy)*6.2832,r=0.,n1=0.,f=v.x;mat2 R=mat2(cos(y),sin(y),-sin(y),cos(y)); // how wide is the edge of the shadow around here
  for(int i=0;i<8;i++){float e=texelFetch(uSun,clamp(p+ivec2(R*PD[i]*(i<3?3.5:i<6?10.:22.)),ivec2(0),m),0).y;if(e>0.)r+=e,n1+=1.;}
  if(v.y>0.)r+=v.y,n1+=1.;r=n1>0.?r/n1*28.:0.;
  if(r>.6){vec3 g=oct3(nn.zw);int taps=r<5.?8:16;float w=1.;for(int i=0;i<taps;i++){ivec2 q=clamp(p+ivec2(R*PD[i]*r),ivec2(0),m);float e=exp(-abs(dot(at(q)-me,g))*60./(d*.3+.2));f+=texelFetch(uSun,q,0).x*e;w+=e;}f/=w;}
  s*=f;}
 vec3 x=a+s;o=vec4(x,c.a*lum(a)/max(lum(x),1e-4));}
)";
// Adds the mirrors: glossy ones as they are, dull ones smoothed as wide as they scatter.
inline const char* kGlossF = R"(
in vec2 t;layout(location=0) out vec4 o;uniform sampler2D gN,gM,uTex,uWay;uniform float size_;
void main(){ivec2 p=ivec2(gl_FragCoord.xy),e=textureSize(uTex,0)-1,m=ivec2(res.xy)-1;vec4 g=texelFetch(gM,p,0);if(g.y<.05)discard;vec2 n=texelFetch(gN,p,0).xy,f=vec2(p)/size_;ivec2 h=clamp(ivec2(f),ivec2(0),e);vec4 c=texelFetch(uTex,h,0);
 float way=texelFetch(uWay,h,0).a,d=max(c.a,.3),r=g.x<.09?0.:min(g.x*g.x*way/(way+d)*res.y*.5,10.)/size_;vec4 s=vec4(c.rgb,1.)*(c.a>0.?1.:1e-3);
 if(size_>1.5)r=max(r,1.);if(r>.6){float y=igt(gl_FragCoord.xy)*6.2832;mat2 R=mat2(cos(y),sin(y),-sin(y),cos(y));for(int i=0;i<10;i++){ivec2 q=clamp(ivec2(f+R*PD[i]*r),ivec2(0),e);vec4 x=texelFetch(uTex,q,0);if(x.a<=0.)continue;vec2 u=texelFetch(gN,min(ivec2(vec2(q)*size_),m),0).xy-n;float w=exp(-abs(x.a-d)*20./d-dot(u,u)*40.);s+=vec4(x.rgb,1.)*w;}}
 o=vec4(s.rgb/s.w*g.y*g.y,0.);}
)";
}  // namespace fpv::glsl
namespace fpv {
namespace {
struct TraceJob {  // the thread only touches this block
  std::atomic<bool> stop{false}, done{false};
  bvh::Tree tree;
  std::thread t;
  double took = 0;
  ~TraceJob() {
    stop = true;
    if (t.joinable()) t.join();
  }
};
struct TraceGL {
  std::string problem;
  bool linked = false, linkedReal = false;
  Prog stat, terr, plant, grass, far_, below, water, rays, resolve, final_, sun, near_[3], mirror[3], keep, soft, join, gloss;
  std::unique_ptr<TraceJob> job;
  std::vector<std::unique_ptr<TraceJob>> old;  // told to stop, on their way out
  GLuint ice = 0;    // the finished picture its walls point into
  uint32_t uid = 0;  // of the world whose triangles are on the graphics card
  uint32_t asked = 0;
  GLuint buf[2] = {}, tex_[2] = {}, fG = 0;
  int attr = 0, root[2] = {-1, -1};
  float lo[3], step[3];
  Tex gN, gS, gM, sunT, near_T[2], nearH[2], glint, glintH[2];
  int w = 0, h = 0, half = 0, turn = 0;
  uint32_t frame = 0;
  int since = 0;  // pictures since the history was thrown away
  std::vector<HdDrone> drones, before;
} T;
constexpr int kUnit = 16;  // the units of the other passes stay as they are
std::string tracedF(const std::string& f) {
  return f.substr(0, f.find('\n') + 1) + glsl::kTracedHead + f.substr(f.find('\n') + 1) + glsl::kTracedTail;
}
std::string withDefine(const std::string& f, const char* d) { return f.substr(0, f.find('\n') + 1) + d + f.substr(f.find('\n') + 1); }
void traceLink(bool real) {
  using namespace glsl;
  const std::string C = kCommon;
  std::string VC = C;
  for (size_t q; (q = VC.find("gl_FragCoord")) != std::string::npos;) VC.replace(q, 12, "vec4(0.)");
#ifdef FPV_COUNT
  const std::string M = "#define COUNT\n";
#else
  const std::string M;
#endif
  if (!T.linked) {
    T.stat = link(VC + kStaticV, tracedF(C + kSurfaceF)), T.terr = link(VC + kStaticV, tracedF(C + "#define TERRAIN\n" + kSurfaceF));
    T.plant = link(VC + kPlantV, tracedF(C + kSurfaceF)), T.grass = link(VC + kGrassV, tracedF(C + kSurfaceF));
    T.below = link(VC + kPlantV, withDefine(C, "#define main paint\n") + kSurfaceF +
                                     "\n#undef main\nvoid main(){paint();vec3 e=eye.xyz;e.z=2.*sun.w-e.z;o.a=length(e-wp);}\n");
    T.water = link(VC + kWaterV, tracedF(C + kWaterF));
    // These paint a single picture, but know that there is more to it.
    T.rays = link(kFull, withDefine(C, "#define TRACED\nvec4 oN,oM;vec3 oS;\n") + kRaysF);
    T.resolve = link(VC + kGlareV, withDefine(C, "#define TRACED\nvec4 oN,oM;vec3 oS;\n") + kResolveF);
    T.final_ = link(kFull, withDefine(C, "#define MOVERS\n") + kFinalF);
    T.sun = link(kFull, C + M + kCast + kSpot + kSunRayF), T.keep = link(kFull, C + kKeepF), T.soft = link(kFull, C + kSoftF);
    T.join = link(kFull, C + kJoinF), T.gloss = link(kFull, C + kGlossF);
    T.near_[0] = link(kFull, C + M + kCast + kSeen + kSpot + kNearF), T.mirror[0] = link(kFull, C + M + kCast + kSeen + kSpot + kMirrorF);
    T.linked = true;
  }
  if (real && !T.linkedReal) {
    const std::string L = C + kRealSun + kSigns + kRealLight, H = C + M + "#define REAL\n#define HOLES\n" + kCast + kSeen + kSpot;
    R.traced[0] = link(VC + kRealV, tracedF(L + kRealF)), R.traced[1] = link(VC + kThingV, tracedF(L + kThingF));
    R.traced[2] = link(VC + kRealGroundV, tracedF(L + kRealGroundF)), R.traced[3] = link(VC + kRealFarV, tracedF(L + kRealFarF));
    R.traced[4] = link(withDefine(VC, "#define WASH\n") + kRealGrassV, tracedF(C + kRealSun + kRealGrassF));
    T.near_[1] = link(kFull, H + kNearF), T.mirror[1] = link(kFull, H + kMirrorF);
    const std::string K = withDefine(H, "#define ICE\n");
    auto thawed = [&](std::string f) { return f.insert(f.find("vec3 byte3("), kThaw); };
    T.near_[2] = link(kFull, thawed(K) + kNearF), T.mirror[2] = link(kFull, thawed(K) + kMirrorF);
    T.linkedReal = true;
  }
}
struct TraceIce {  // where the pieces of wall lie in the finished picture
  std::shared_ptr<std::vector<IceSpot>> spots;
  double dens = 0;
  int page = 1;
};
// Everything a ray can meet, taken from the same meshes as the picture.
bvh::Tree traceTree(const World& w, bool real, bool coarse, const TraceIce& ice, const std::atomic<bool>& stop) {
  std::vector<bvh::Tri> v;
  std::vector<uint32_t> first, second;
  auto unit = [](double x) { return uint32_t(clampv(x, 0., 1.) * 65535 + .5); };
  auto two = [&](double x, double y) { return unit(x) | unit(y) << 16; };
  auto rgb = [](Color3 c) { return uint32_t(c.r) | uint32_t(c.g) << 8 | uint32_t(c.b) << 16; };
  auto add = [&](bvh::Tri& t, bool near_) { (near_ ? first : second).push_back((uint32_t)v.size()), v.push_back(t); };
  if (real) {
    const std::string dir = w.light + "/";
    const RealLayout L = realLayout(w);
    const RealMesh m = realMesh(w, L);
    for (size_t i = 0; i + 2 < m.v.size() && !stop; i += 3) {
      bvh::Tri t{};
      const int mat = m.v[i].m[0];
      double lo[2];
      for (int k = 0; k < 2; k++) lo[k] = std::floor(std::min({m.v[i].uv[k], m.v[i + 1].uv[k], m.v[i + 2].uv[k]}) / w.tile[mat]) * w.tile[mat];
      for (int c = 0; c < 3; c++) {
        const RealVtx& x = m.v[i + c];
        std::copy(x.p, x.p + 3, t.p[c]);
        t.a[c] = two(x.lm[0], x.lm[1]), t.a[4 + c] = two((x.uv[0] - lo[0]) / 512, (x.uv[1] - lo[1]) / 512);
      }
      const size_t ci = size_t(m.v[i].m[2]) | size_t(m.v[i].m[3]) << 8;
      if (ice.spots && ci < ice.spots->size() && ci < L.charts.size()) {
        const IceSpot& s = (*ice.spots)[ci];
        const Chart& h = L.charts[ci];
        for (int c = 0; c < 3; c++) {
          const RealVtx& x = m.v[i + c];
          const double u = (double(x.lm[0]) * L.w - h.x - 1.5) * h.du, v = (double(x.lm[1]) * L.h - h.y - 1.5) * h.dw;
          t.a[c] = two((s.x + u * ice.dens) / ice.page, (s.y + v * ice.dens) / ice.page);
        }
        t.a[7] = uint32_t(s.page) << 8 | uint32_t(s.pane) << 16;
        add(t, true);
        continue;
      }
      t.a[3] = rgb({m.v[i].c[0], m.v[i].c[1], m.v[i].c[2]}), t.a[7] = uint32_t(mat) << 4;
      add(t, true);
    }
    if (stop) return {};
    const ThingMesh tm = thingMesh(w, L,
                                   {loadPicture(dir + "light.jpg"), loadPicture(dir + "way.jpg"), loadPicture(dir + "ground.jpg"),
                                    loadPicture(dir + "groundway.jpg")},
                                   coarse);
    for (size_t i = 0; i + 2 < tm.v.size() && !stop; i += 3) {
      bvh::Tri t{};
      for (int c = 0; c < 3; c++) {
        const ThingVtx& x = tm.v[i + c];
        std::copy(x.p, x.p + 3, t.p[c]);
        t.a[c] = uint32_t(x.uv[0]) | uint32_t(x.uv[1]) << 16;
        t.a[4 + c] = uint32_t(x.e[0]) | uint32_t(x.e[1]) << 8 | uint32_t(x.e[2]) << 16 | uint32_t(x.e[3]) << 24;
      }
      t.holes = (int)i >= tm.solid, t.a[3] = t.holes, t.a[7] = 1;
      add(t, !t.holes);
    }
    const auto land = landMesh(w, 1);
    for (size_t i = 0; i + 2 < land.size(); i += 3) {
      bvh::Tri t{};
      for (int c = 0; c < 3; c++) {
        auto b = [&](int q) { return uint8_t(clampv(std::sqrt((double)land[i + c].c[q]), 0., 1.) * 255 + .5); };
        for (int k = 0; k < 3; k++) t.p[c][k] = (float)land[i + c].p[k];
        t.a[4 + c] = rgb({b(0), b(1), b(2)});
      }
      t.a[7] = 4;
      add(t, false);
    }
  }
  std::vector<char> skip(w.solids.size(), 0);  // plants grow in their own way and are no boxes
  for (auto& p : w.plants)
    for (uint32_t i = p.s0; i < p.s1 && i < skip.size(); i++) skip[i] = 1;
  for (size_t si = 0; si < w.solids.size() && !stop; si++) {
    auto& s = w.solids[si];
    if (skip[si] || (real && photographed(w.faces[s.f0].mat))) continue;
    for (int f = 0; f < s.nf; f++) {
      auto& F = w.faces[s.f0 + f];
      const Color3 q = F.c;
      const bool pane = s.hard && q.r > 70 && q.r < 106 && q.g > 104 && q.g < 148 && q.b > q.g + 8 && q.b < 170 && q.b > q.r + 40;
      for (int k = 1; k + 1 < F.nv; k++) {
        bvh::Tri t{};
        const V3 c[3] = {w.verts[F.v0], w.verts[F.v0 + k], w.verts[F.v0 + k + 1]};
        for (int i = 0; i < 3; i++)
          for (int a = 0; a < 3; a++) t.p[i][a] = (float)c[i][a];
        t.a[3] = rgb(F.c), t.a[7] = pane ? 5 : 3;
        add(t, true);
      }
    }
  }
  const Terrain& g = w.terrain;
  for (int j = 0; j + 1 < g.n; j++)
    for (int i = 0; i + 1 < g.n; i++)
      for (int half = 0; half < 2; half++) {
        const int x[2][3] = {{0, 1, 1}, {0, 1, 0}}, y[2][3] = {{0, 0, 1}, {0, 1, 1}};
        bvh::Tri t{};
        for (int c = 0; c < 3; c++) {
          const int a = i + x[half][c], b = j + y[half][c];
          t.p[c][0] = float(a * g.cell - g.half), t.p[c][1] = float(b * g.cell - g.half), t.p[c][2] = float(g.h[size_t(b) * g.n + a]);
          t.a[4 + c] = rgb(g.col[(size_t(j) * (g.n - 1) + i) * 2 + half]);
        }
        t.a[7] = 2;
        add(t, false);
      }
  return stop ? bvh::Tree{} : bvh::build(v, first, second, stop);
}
void traceDrop() {
  if (T.buf[0]) glDeleteBuffers(2, T.buf), glDeleteTextures(2, T.tex_);
  T.buf[0] = T.buf[1] = T.tex_[0] = T.tex_[1] = 0, T.uid = 0;
  for (Tex* t : {&T.gN, &T.gS, &T.gM, &T.sunT, &T.near_T[0], &T.near_T[1], &T.nearH[0], &T.nearH[1], &T.glint, &T.glintH[0], &T.glintH[1]}) drop(*t);
  T.w = 0;
}
void traceSizes(int w, int h) {
  if (T.w == w && T.h == h && T.half == S.o.rayMirrors) return;
  for (Tex* t : {&T.gN, &T.gS, &T.gM, &T.sunT, &T.near_T[0], &T.near_T[1], &T.nearH[0], &T.nearH[1], &T.glint, &T.glintH[0], &T.glintH[1]}) drop(*t);
  T.w = w, T.h = h, T.half = S.o.rayMirrors, T.since = 0;
  auto hdr = [](int x, int y) { return tex(x, y, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, nullptr, true, false); };
  const int a = std::max(1, w / 2), b = std::max(1, h / 2), mw = T.half > 1 ? w : a, mh = T.half > 1 ? h : b;
  T.gN = hdr(w, h), T.gS = tex(w, h, GL_R11F_G11F_B10F, GL_RGB, GL_HALF_FLOAT, nullptr, false, false);
  T.gM = tex(w, h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, false, false);
  T.sunT = tex(w, h, GL_RG8, GL_RG, GL_UNSIGNED_BYTE, nullptr, false, false);
  for (Tex* t : {&T.near_T[0], &T.near_T[1], &T.nearH[0], &T.nearH[1]}) *t = hdr(a, b);
  for (Tex* t : {&T.glint, &T.glintH[0], &T.glintH[1]}) *t = hdr(mw, mh);
  if (!T.fG) glGenFramebuffers(1, &T.fG);
  glBindFramebuffer(GL_FRAMEBUFFER, T.fG);
  const GLenum four[4] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3};
  const GLuint id[4] = {S.col.id, T.gN.id, T.gS.id, T.gM.id};
  for (int i = 0; i < 4; i++) glFramebufferTexture2D(GL_FRAMEBUFFER, four[i], GL_TEXTURE_2D, id[i], 0);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, S.dep.id, 0);
  glDrawBuffers(4, four);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("four pictures at a time are too many for it");
}
void traceStop() {  // without waiting for it
  if (T.job) T.job->stop = true, T.old.push_back(std::move(T.job));
  T.old.erase(std::remove_if(T.old.begin(), T.old.end(), [](auto& j) { return j->done.load(); }), T.old.end());
}
// Called for every picture. True when the rays are ready for this world; until then the picture is that of Extreme.
bool traceBegin(const World& world, int w, int h) {
  if (!S.o.traced() || !T.problem.empty()) {
    if (!S.o.traced() && (T.uid || T.job)) traceStop(), T.asked = 0, traceDrop();
    return false;
  }
  try {
    const bool real = realMap(world);
    if (!T.linked || (real && !T.linkedReal)) traceLink(real);
    if (real && iceBudget() && !R.ice && R.uid == world.uid) return false;  // the picture of the map comes first
    if (T.asked != world.uid || T.ice != (real ? R.ice : 0)) {
      T.asked = world.uid, T.ice = real ? R.ice : 0, T.uid = 0;
      TraceIce ice;
      if (T.ice) ice = {R.spots, R.iceDens, R.icePage};
      traceStop();
      T.job = std::make_unique<TraceJob>();
      TraceJob* j = T.job.get();
      auto W = std::make_shared<World>(world);
      j->t = std::thread([j, W, real, ice, coarse = S.o.texSize <= 512] {
        const double t0 = now();
        try {
          j->tree = traceTree(*W, real, coarse, ice, j->stop);
        } catch (std::exception&) {  // out of memory: an empty tree is reported below
          j->tree = {};
        }
        j->took = now() - t0, j->done = true;
      });
    }
    if (T.job && T.job->done) {
      const bvh::Tree& t = T.job->tree;
      GLint most = 0;
      glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &most);
      const size_t n = (t.node.size() + t.attr.size()) / 4;
      if (t.tri.empty()) throw std::runtime_error("not enough memory");
      if (std::max(n, t.tri.size() / 4) > (size_t)most) throw std::runtime_error("this map has too many triangles for the graphics card");
      if (T.buf[0]) glDeleteBuffers(2, T.buf), glDeleteTextures(2, T.tex_);
      glGenBuffers(2, T.buf), glGenTextures(2, T.tex_);
      while (glGetError() != GL_NO_ERROR) {}
      glBindBuffer(GL_TEXTURE_BUFFER, T.buf[0]);
      glBufferData(GL_TEXTURE_BUFFER, GLsizeiptr(n * 16), nullptr, GL_STATIC_DRAW);
      glBufferSubData(GL_TEXTURE_BUFFER, 0, GLsizeiptr(t.node.size() * 4), t.node.data());
      glBufferSubData(GL_TEXTURE_BUFFER, GLintptr(t.node.size() * 4), GLsizeiptr(t.attr.size() * 4), t.attr.data());
      glBindBuffer(GL_TEXTURE_BUFFER, T.buf[1]);
      glBufferData(GL_TEXTURE_BUFFER, GLsizeiptr(t.tri.size() * 4), t.tri.data(), GL_STATIC_DRAW);
      glActiveTexture(GL_TEXTURE0);
      for (int i = 0; i < 2; i++) glBindTexture(GL_TEXTURE_BUFFER, T.tex_[i]), glTexBuffer(GL_TEXTURE_BUFFER, i ? GL_RGBA32F : GL_RGBA32UI, T.buf[i]);
      glBindBuffer(GL_TEXTURE_BUFFER, 0), glBindTexture(GL_TEXTURE_BUFFER, 0);
      if (glGetError() != GL_NO_ERROR) throw std::runtime_error("not enough video memory");
      T.attr = int(t.node.size() / 4);
      for (int i = 0; i < 2; i++) T.root[i] = t.root[i];
      for (int i = 0; i < 3; i++) T.lo[i] = t.lo[i], T.step[i] = t.step[i];
#ifdef FPV_COUNT
      fprintf(stderr, "rays: %zu triangles, %zu nodes, depth %d, %.1f MB, built in %.2f s\n", t.tri.size() / 12, t.node.size() / 8, t.depth,
              (t.node.size() + t.attr.size() + t.tri.size()) * 4 / 1e6, T.job->took);
#endif
      T.uid = world.uid, T.since = 0, T.job.reset();
    }
    if (T.uid != world.uid) return false;
    traceSizes(w, h);
    return true;
  } catch (std::exception& e) {
    T.problem = e.what();
    fprintf(stderr, "no ray tracing: %s\n", e.what());
    traceStop(), traceDrop();
    while (glGetError() != GL_NO_ERROR) {}
    return false;
  }
}
void traceScene(Prog& p) {  // what every program that sends rays needs to know
  p.use();
  auto b = [&](const char* n, int unit, GLenum kind, GLuint t) {
    glActiveTexture(GL_TEXTURE0 + unit), glBindTexture(kind, t), glUniform1i(p.at(n), unit);
  };
  b("tN", kUnit, GL_TEXTURE_BUFFER, T.tex_[0]), b("tT", kUnit + 1, GL_TEXTURE_BUFFER, T.tex_[1]);
  glUniform1i(p.at("tA"), T.attr), glUniform2i(p.at("tRoot"), T.root[0], T.root[1]);
  glUniform3fv(p.at("tLo"), 1, T.lo), glUniform3fv(p.at("tStep"), 1, T.step);
  p.tex("uDep", kUnit + 2, S.dep.id), p.tex("gN", kUnit + 3, T.gN.id), p.tex("gM", kUnit + 4, T.gM.id);
  p.f("turn_", float(T.frame % 1024));
  float a[8][4], q[8][4], s[8][4];
  const int n = std::min<int>(8, (int)T.drones.size());
  for (int i = 0; i < n; i++) {
    const HdDrone& d = T.drones[i];
    for (int k = 0; k < 3; k++) a[i][k] = (float)d.pos[k];
    a[i][3] = (float)d.radius, q[i][0] = (float)d.q.x, q[i][1] = (float)d.q.y, q[i][2] = (float)d.q.z, q[i][3] = (float)d.q.w;
    s[i][0] = (float)d.prop, s[i][1] = (float)d.height, s[i][2] = s[i][3] = 0;
  }
  glUniform1i(p.at("dN"), n);
  if (n) glUniform4fv(p.at("dP"), n, a[0]), glUniform4fv(p.at("dQ"), n, q[0]), glUniform4fv(p.at("dS"), n, s[0]);
}
int traceKind() { return !realMap(*S.world) ? 0 : T.ice ? 2 : 1; }
void traceSurfaces(Prog& p) {  // and those that ask what the thing they met looks like
  if (!realMap(*S.world)) return;
  auto arr = [&](const char* n, int unit, GLuint t) { glActiveTexture(GL_TEXTURE0 + unit), glBindTexture(GL_TEXTURE_2D_ARRAY, t), glUniform1i(p.at(n), unit); };
  p.tex("rSky", kUnit + 11, R.pano.id), p.tex("uThing", kUnit + 12, R.things.id), p.f("rTurn", R.turn), glUniform3fv(p.at("rEdge"), 1, R.edge);
  if (T.ice) {
    arr("uIce", kUnit + 5, R.ice), arr("uTone", kUnit + 6, R.tone);
    p.f("ice_", (float)S.world->groundLight, float(R.icePages - 5), 8.f / R.icePage, (float)S.world->terrain.half);
    p.f("iceD", (float)R.iceDens, (float)R.iceGround);
    return;
  }
  arr("rA", kUnit + 5, R.colour);
  p.tex("rL", kUnit + 6, R.light.id), p.tex("rW", kUnit + 7, R.way.id), p.tex("rG", kUnit + 8, R.gLight.id), p.tex("rH", kUnit + 9, R.gWay.id);
  p.tex("rCover", kUnit + 10, R.cover.id);
  p.f("rLush", (float)S.world->lush), p.f("rGl", (float)S.world->groundLight);
  glUniform3fv(p.at("rMean"), 13, R.mean[0]), glUniform1fv(p.at("TL"), 13, R.tile);
}
#ifdef FPV_COUNT
void traceCount(Prog& p, const char* what) {  // work per pixel of the pass that was just drawn
  if (T.frame % 8 != 3) return;
  p.f("count_", 1);
  std::vector<float> v(size_t(S.w) * S.h * 4, 0.f);
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  Tex t = tex(S.w, S.h, GL_RGBA32F, GL_RGBA, GL_FLOAT, v.data(), false, false);
  target(S.fAny, t.id, vp[2], vp[3]), full();
  glReadPixels(0, 0, vp[2], vp[3], GL_RGBA, GL_FLOAT, v.data());
  double s[3] = {}, most = 0;
  for (int i = 0; i < vp[2] * vp[3]; i++) {
    for (int k = 0; k < 3; k++) s[k] += v[i * 4 + k];
    most = std::max<double>(most, v[i * 4]);
  }
  const double n = double(S.w) * S.h, r = std::max(s[2], 1.);
  fprintf(stderr, "count %-7s per screen pixel: %.3f rays, %.1f nodes, %.1f triangles; per ray %.1f nodes, %.1f triangles; most nodes %.0f\n", what, s[2] / n, s[0] / n, s[1] / n,
          s[0] / r, s[1] / r, most);
  drop(t), p.f("count_", 0);
}
#else
void traceCount(Prog&, const char*) {}
#endif
void keep(const Tex& fresh, Tex* hist, float scale, float share, bool mirrors) {
  target(S.fAny, hist[T.turn].id, fresh.w, fresh.h);
  T.keep.use(), T.keep.tex("uDep", 0, S.dep.id), T.keep.tex("gM", 1, T.gM.id), T.keep.tex("uNew", 2, fresh.id), T.keep.tex("uHist", 3, hist[1 - T.turn].id);
  T.keep.f("k", scale, share, mirrors, T.since > 1);
  full();
}
// After the surfaces: shadows and nearby light, then everything laid together in S.col.
void traceLight() {
  T.frame++, T.since++, T.turn ^= 1;
  glDisable(GL_DEPTH_TEST), glDepthMask(false), glDisable(GL_CULL_FACE), glDisable(GL_BLEND);
  if (S.o.rayShadows) {
    target(S.fAny, T.sunT.id, S.w, S.h);
    traceScene(T.sun), T.sun.tex("gS", kUnit + 5, T.gS.id);
    full(), traceCount(T.sun, "sun");
  }
  if (S.o.rayLight) {
    Prog& p = T.near_[traceKind()];
    target(S.fAny, T.near_T[0].id, T.near_T[0].w, T.near_T[0].h);
    traceScene(p), traceSurfaces(p);
    full(), traceCount(p, "near");
    keep(T.near_T[0], T.nearH, 2, .10f, false);
    for (int i = 0; i < 2; i++) {
      target(S.fAny, T.near_T[1 - i].id, T.near_T[0].w, T.near_T[0].h);
      T.soft.use(), T.soft.tex("uTex", 0, i ? T.near_T[1].id : T.nearH[T.turn].id), T.soft.tex("gN", 1, T.gN.id), T.soft.f("k", i ? 3.f : 1.f, 2);
      full();
    }
  }
  target(S.fAny, S.col2.id, S.w, S.h);
  T.join.use(), T.join.tex("uCol", 0, S.col.id), T.join.tex("uDep", 1, S.dep.id), T.join.tex("gN", 2, T.gN.id), T.join.tex("gS", 3, T.gS.id);
  T.join.tex("gM", 14, T.gM.id), T.join.tex("uSun", 15, T.sunT.id), T.join.tex("uNear", kUnit, T.near_T[0].id), T.join.f("k", S.o.rayShadows, S.o.rayLight);
  full();
  std::swap(S.col, S.col2);
  for (auto& [f, t] : {std::pair{S.fCol, S.col.id}, std::pair{S.fCopy, S.col2.id}, std::pair{T.fG, S.col.id}})
    glBindFramebuffer(GL_FRAMEBUFFER, f), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
  glEnable(GL_DEPTH_TEST), glDepthMask(true);
}
// After the water, so that it shares the pass with puddles, glass and metal.
void traceMirrors() {
  if (!S.o.rayMirrors) return;
  Prog& p = T.mirror[traceKind()];
  const float scale = float(S.w) / T.glint.w;
  glDisable(GL_BLEND);
  target(S.fAny, T.glint.id, T.glint.w, T.glint.h);
  glClearColor(0, 0, 0, 0), glClear(GL_COLOR_BUFFER_BIT);
  traceScene(p), traceSurfaces(p), p.tex("uRef", kUnit + 13, S.refl.id), p.f("size_", scale);
  full(), traceCount(p, "mirror");
  keep(T.glint, T.glintH, scale, .12f, true);
  target(S.fAny, S.col.id, S.w, S.h);
  glEnable(GL_BLEND), glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
  T.gloss.use(), T.gloss.tex("gN", 0, T.gN.id), T.gloss.tex("gM", 1, T.gM.id), T.gloss.tex("uTex", 2, T.glintH[T.turn].id), T.gloss.tex("uWay", 3, T.glint.id);
  T.gloss.f("size_", scale);
  full();
  glDisable(GL_BLEND);
}
void tracePlants() {  // trees upside down below the water, with how far away they are; the rays know only what is made of large triangles
  glEnable(GL_DEPTH_TEST), glDepthMask(true), glDepthFunc(GL_LEQUAL), glDisable(GL_BLEND), glDisable(GL_CULL_FACE);
  glClearColor(0, 0, 0, 0), glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  T.below.use(), T.below.f("depthPass", 0);
  drawPlants(T.below, S.full, true, true, 1, 260);
}
void traceWash(Prog& p) {  // the air of the props bends the grass
  float o[4] = {};
  if (!T.drones.empty()) {
    const HdDrone& d = T.drones[0];
    for (int i = 0; i < 3; i++) o[i] = (float)d.pos[i];
    o[3] = float(S.o.wind ? clampv(d.wash, 0., 1.3) : 0);
  }
  p.f("wash", o[0], o[1], o[2], o[3]);
}
void traceMovers(Prog& p) {  // a drone that flies along with the camera stays sharp while the ground smears
  float a[8][4] = {}, b[8][4] = {};
  const int n = T.before.size() == T.drones.size() ? std::min<int>(8, (int)T.drones.size()) : 0;
  for (int i = 0; i < n; i++)
    for (int k = 0; k < 3; k++) a[i][k] = (float)T.drones[i].pos[k], b[i][k] = (float)T.before[i].pos[k], a[i][3] = float(T.drones[i].radius + T.drones[i].prop) * 1.2f;
  glUniform1i(p.at("mN"), n);
  if (n) glUniform4fv(p.at("mP"), n, a[0]), glUniform4fv(p.at("mO"), n, b[0]);
}
void traceDone() {
  for (int i = 0; i < 14; i++) glActiveTexture(GL_TEXTURE0 + kUnit + i), glBindTexture(GL_TEXTURE_2D, 0), glBindTexture(GL_TEXTURE_2D_ARRAY, 0), glBindTexture(GL_TEXTURE_BUFFER, 0);
  glActiveTexture(GL_TEXTURE0);
}
}  // namespace
}  // namespace fpv
