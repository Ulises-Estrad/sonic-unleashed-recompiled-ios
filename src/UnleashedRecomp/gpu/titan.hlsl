
cbuffer frame:register(b0, space4){row_major float4x4 VP,Obj;float4 eye,param,tint,shotTex,shotCurve;}

Texture2D<float4> tex[] : register(t0,space0); SamplerState samp[] : register(s0,space3);
struct In{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD;float4 ids:BLENDINDICES;float4 w:BLENDWEIGHT;};
struct Out{float4 p:SV_Position;float3 n:NORMAL;float2 uv:TEXCOORD;float3 world:POSITION;};
Out vs(In i){
 Out o;float4x4 mat=Obj;
 float4 p=mul(float4(i.p,1),mat);o.world=p.xyz;o.n=mul(float4(i.n,0),mat).xyz;
 o.uv=i.uv;o.p=mul(p,VP);
 if(param.x==19){
    float4 prev=mul(float4(i.n,1),VP);
    float2 delta=o.p.xy/max(o.p.w,.001)-prev.xy/max(prev.w,.001);
    float2 shutter=delta*float2(shotCurve.x,-1)*shotCurve.y;
    o.uv=shutter/max(1.,length(shutter));
    o.p.xy=o.p.xy*shotTex.xy+o.p.w*shotTex.zw;
 }
 if(param.x==20)o.p=float4(i.p.xy,0,1);
 if(param.x==8){
    // A single full-screen triangle pair. Interpolate the world ray, not
    // the projected corners or the scrolling texture of a tapered tube.
    o.p=float4(i.p.xy,0,1);
    o.world=Obj[0].xyz*i.p.x+Obj[1].xyz*i.p.y+Obj[2].xyz;
 }
 if(param.x>=9 && param.x<=11){
    // Hydra neck. Sweep the shield model along a cubic from the animated
    // eye to its socket behind the crest, with an independent jaw hinge.
    float3 base=tint.xyz, tip=Obj[3].xyz, facing=Obj[2].xyz;
    float3 lateral=Obj[0].xyz;
    float signX=dot(tip-base,lateral);
    float3 curl=lateral*(signX*.34+sin(signX*2.5)*1.7)+float3(0,4.2,0);
    float3 A=tip-4.1*facing+.65*curl, B=lerp(tip,base,.52)-curl*.74-5.3*facing;
    float t=saturate(-i.p.y*.001), s=1-t;
    float3 center=s*s*s*tip+3*s*s*t*A+3*s*t*t*B+t*t*t*base;
    float3 fw=normalize((tip-A)*s*s+2*(A-B)*s*t+(B-base)*t*t);
    float3 right=normalize(cross(Obj[1].xyz,fw)+.00001);
    float3 up=cross(fw,right);
    float jaws=dot(i.w,float4(i.ids==2))-dot(i.w,float4(i.ids==3));
    float open=jaws*clamp(param.z,0,1)*.30;
    float3 q=i.p;
    q.zy=float2(q.z*cos(open)-q.y*sin(open),q.y*cos(open)+q.z*sin(open));
    float3 world=center+.049*(q.x*right+(q.y+1000*t)*fw-q.z*up);
    o.world=world;o.p=mul(float4(world,1),VP);
    o.n=i.n.x*right+i.n.y*fw-i.n.z*up;
 }
 if(param.x==14) {
    float u=saturate(-i.p.z/35.52486);
    o.world+=shotCurve.xyz*u*u;
    o.p=mul(float4(o.world,1),VP);
 }
 if(param.x==15) {
    float frame=fmod(i.ids.x+4*i.ids.y+floor(tint.x*.5),16.0);
    float2 st=clamp(i.uv*4-i.ids.xy,.015,.985);
    o.uv=(st+float2(fmod(frame,4),floor(frame/4)))*.25;
 }
 return o;
}
#include "titan_shot.hlsli"
#include "titan_smear.hlsli"
#include "titan_ready.hlsli"
float4 ps(Out i, out float depth : SV_Depth):SV_Target{
 depth=i.p.z;
 if(param.x==12)return 0;
 if(param.x==19)return float4(i.uv*.5+.5,saturate((1-i.p.z)*24.),1);
 if(param.x==20)return attackMotion(i,depth);
 if(param.x==21)return chargedGold(i.uv);
 float2 uv=i.uv;
 if(param.x==18){
    // Each sample is local to one tile. No history from a previous scene
    // or a neighbouring pose may bleed into the coloured edge.
    const float2 tile=float2(4,3);
    float2 a=(shotCurve.xy+clamp(uv,.025,.975))/tile;
    uint atlas=(uint)param.w;
    float3 g=tex[atlas].SampleLevel(samp[0],a,0).rgb;
    float2 h=float2(.0044/tile.x,0),v=float2(0,.0044/tile.y);
    float2 d=(h+v)*2.65,e=(h-v)*2.65;
    float soft=tex[atlas].SampleLevel(samp[0],a+d,0).g+tex[atlas].SampleLevel(samp[0],a-d,0).g
              +tex[atlas].SampleLevel(samp[0],a+e,0).g+tex[atlas].SampleLevel(samp[0],a-e,0).g;
    float edgeDistance=min(min(uv.x,uv.y),min(1-uv.x,1-uv.y));
    float haze=(soft+g.g)*.122*smoothstep(0,.06,edgeDistance);
    if(g.g<.01 && haze<.01) discard;
    float border=1-min(min(tex[atlas].SampleLevel(samp[0],a+h,0).g,tex[atlas].SampleLevel(samp[0],a-h,0).g),
                       min(tex[atlas].SampleLevel(samp[0],a+v,0).g,tex[atlas].SampleLevel(samp[0],a-v,0).g))/max(g.g,.03);
    float rim=max(saturate(border),g.b*.40);
    float solid=1.22*g.g*(.35+.19*g.r+rim*1.05);
    float opacity=tint.w*(solid+(1-saturate(solid))*haze);
    float3 color=tint.rgb*float3(1,.84+.16*g.r,.75+.25*g.r);
    color=lerp(tint.rgb*float3(1.15,1,.83),color,smoothstep(0,.18,g.g));
    color=lerp(color,float3(1,.825,.29),saturate(rim*1.05)*smoothstep(0,.18,g.g));
    return float4(color*(1+.10*rim),min(.92,opacity));
 }
 if(param.x==14)return shieldShot(i);
 if(param.x==15) {
    float4 fire=tex[(uint)param.w].SampleLevel(samp[0],uv,0);
    return fire*float4(50./255.,31./255.,1,1.7*tint.w);
 }
 if(param.x==17){
    float d=abs(uv.y);
    float aa=clamp(fwidth(d)*.6,.02,.45);
    return float4(i.n,uv.x*(1-smoothstep(.60-aa,1+aa,d)));
 }
 if(param.x==13){
    // u runs from the back of the ribbon to its moving tip. The brightest
    // point leads the trail. Keep a warm edge against the white-hot eye.
    float edge=abs(uv.y*2-1);
    float taper=saturate(min(uv.x*2.1,(1-uv.x)*4.1));
    float d=edge/max(.02,sqrt(taper));
    float aa=clamp(fwidth(d)*.62,.035,.38);
    float cover=1-smoothstep(.76-aa,1+aa,d);
    float center=(1-smoothstep(.16-aa,.60+aa,d))*saturate(.56+uv.x*.86);
    float3 rim=lerp(float3(.87,.17,.018),float3(1,.57,.027),saturate(1.6-d*1.8));
    float3 color=lerp(rim,float3(1,1,.90),center*i.n.y);
    return float4(color,cover*i.n.x*saturate(uv.x*3.4));
 }
 if(param.x==8){
    // Treat the eye beam as a finite circular cylinder in the stage, with
    // the same axis and dimensions as the swept contact test. Work in the
    // transverse plane so vertical shots need no special up vector.
    float3 ray=normalize(i.world), axis=tint.xyz;
    float3 d=eye.xyz-Obj[3].xyz;
    float radius=Obj[3].w, reach=Obj[2].w;
    float z=dot(d,axis), dz=dot(ray,axis);
    float lo=.02, hi=450.;
    if(abs(dz)>1e-6){
       float2 caps=(float2(0,reach)-z)/dz;
       lo=max(lo,min(caps.x,caps.y));
       hi=min(hi,max(caps.x,caps.y));
    } else if(z<0 || z>reach)discard;
    if(hi<=lo)discard;
    float3 offset=d-axis*z, slope=ray-axis*dz;
    float slant=max(dot(slope,slope),1e-12);
    float mid=-dot(offset,slope)/slant;
    // If the camera enters the light, keep a soft, readable opening in
    // front of the lens. Never project a hard end cap across the screen.
    float visibleStart=max(lo,min(hi,radius*2.2));
    float sampleAt=clamp(mid,visibleStart,hi);
    float along=clamp(z+dz*sampleAt,0,reach);
    float radial=length(offset+slope*sampleAt)/radius;
    if(radial>=1.85)discard;
    // Depth comes from the entry into the core, or the nearest point for
    // the soft fringe. It can pass behind the skinned actors and terrain.
    float3 closest=offset+slope*mid;
    float chord=sqrt(max(0.,radius*radius-dot(closest,closest))/slant);
    float front=clamp(mid-chord,visibleStart,hi);
    float4 projected=mul(float4(eye.xyz+ray*front,1),VP);
    depth=saturate(projected.z/max(1e-6,projected.w));
    // The shield laser's scrolling energy texture modulates a white spine
    // and violet falloff. Neither brightness nor width depends on a quad's angle.
    float2 st=frac(float2(along*.085-param.z*2.8,radial*.68+param.z*.32));
    float4 energy=tex[(uint)param.w].SampleLevel(samp[0],st,0);
    float core=1-smoothstep(.24,.71,radial);
    float band=1-smoothstep(.69,1.06,radial);
    float glow=1-smoothstep(.44,1.85,radial);
    float3 rim=lerp(float3(.36,.09,.95),float3(.74,.38,1),band);
    float3 rgb=lerp(rim,float3(1,.91,1),core)+.115*energy.rgb;
    float opacity=saturate(core*.40+band*(.33+.14*energy.a)+glow*.24);
    float ends=smoothstep(0.,1.,along+.35)*smoothstep(0.,5.,reach-along);
    return float4(rgb,tint.w*opacity*ends);
 }
 float4 t=tex[(uint)param.w].Sample(samp[0],frac(uv));
 if(param.x==16)return tex[(uint)param.w].Sample(samp[0],frac(uv-float2(param.z,0)))*tint;
 if(param.x==7)return t*tint;
 float3 N=normalize(i.n),V=normalize(eye.xyz-i.world);
 float rim=pow(saturate(1-abs(dot(N,V))),2.2);
 if(param.x>=9 && param.x<=11){
    float show=tint.w;
    float light=.48+.43*saturate(dot(N,normalize(float3(-.5,.8,.55))));
    float3 hot=float3(.25,.34,.86)*rim;
    if(param.x==10)return float4(t.rgb*1.65+float3(.38,.08,.09),show);
    if(param.x==11)return float4(t.rgb*1.15+hot,t.a*show);
    return float4(t.rgb*light+hot+.18*float3(.52,.12,.85),show);
 }
 if(param.x==3){
  // The opposite hand uses a mirrored transform. Cull by the skinned normal
  // so back-facing triangles do not fill the inside of either silhouette.
  float front=dot(N,V);
  if(front<0)discard;
  float light=saturate(.46+.62*dot(N,normalize(float3(-.45,.81,.32))));
  float3 gold=lerp(float3(.94,.18,.022),float3(1,.70,.24),light);
  float edge=smoothstep(.03,.72,rim);
  return float4(lerp(gold,float3(1,1,.78),edge),tint.a*(.64+.36*edge));
 }
 if(param.x==4){
  float a=tint.a*max(t.a*.86,max(t.r,max(t.b,t.g))*.6);
  if(tint.b>0.4) a*=smoothstep(.55,5.5,distance(eye.xyz,i.world));
  return float4(tint.rgb*(.67+.66*t.rgb),a);
 }
 // Common ring model and baked diffuse from the player archive.
 if(param.x==6){
  float shine=pow(saturate(dot(reflect(-V,N),normalize(float3(.52,.67,.55)))),8);
  return float4(t.rgb*(.83+.35*abs(N.y))+float3(.36,.18,.005)+rim*float3(.5,.34,.07)+shine,1);
 }
 // Fire rock. Keep the lava side incandescent and the upper facets dark.
 float3 stone=t.rgb*(.39+.4*saturate(N.y))+.06*rim;
 float ember=pow(saturate(-N.y*.86+.14),2);
 return float4(stone+ember*float3(1,.41,.05)*(.29+1.2*t.r)+saturate(t.r-.52)*float3(1,.37,.05),1);
}
