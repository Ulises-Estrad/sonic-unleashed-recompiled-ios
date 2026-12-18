// Shared world pass for Egg Dragoon. Material indices are per draw.
// Keep the mechanical highlights from egbboss Direct01.light. Use the
// neutral Perfect Dark Gaia light field, with a narrow warm reflection
// on the underside of the hull. The lava is a backdrop, not a floodlight.
cbuffer frame : register(b0, space4)
{
    row_major float4x4 VP, Obj;
    float4 eye, param, tint, shotTex, shotCurve;
}
Texture2D<float4> tex[] : register(t0, space0);
SamplerState samp[] : register(s0, space3);
struct In { float4 p:SV_Position; float3 n:NORMAL; float2 uv:TEXCOORD; float3 world:POSITION; };

static const float3 key=float3(-.29245,.94034,-.17387);
static const float3 direct=float3(.61765,.61176,.22941);
static const float3 horizonColor=float3(.135,.038,.014);

float3 shoulder(float3 x)
{
    float3 excess=max(0,x-.76);
    return min(x,.76)+excess/(1+excess*3.75);
}
// RG stores caster heights in two layers. BA holds soft visibility for
// the lava, so the glowing surface needs just one shadow lookup.
float4 terrain(float3 p)
{
    float2 q=(p.xz-key.xz/key.y*(p.y+10.0012))/320+.5;
    float inside=1-smoothstep(.46,.50,max(abs(q.x-.5),abs(q.y-.5)));
    return tex[(uint)shotTex.x].SampleLevel(samp[0],saturate(q),0)*inside;
}
float3 skyRadiance(float3 ray, float3 stars)
{
    float altitude=smoothstep(-.025,.235,ray.y);
    float3 mist=lerp(horizonColor,float3(.053,.018,.011),smoothstep(-.015,.11,ray.y));
    return lerp(mist,stars*float3(.55,.52,.44)+float3(.005,.003,.004),altitude);
}
float4 ps(In i) : SV_Target
{
    float3 N = normalize(i.n);
    float3 V = normalize(eye.xyz-i.world);
    float distanceToEye = length(eye.xyz-i.world);
    float2 uv = i.uv;
    uint index = (uint)param.w;
    if (param.x==31)
    {
        float3 ray=-V;
        float2 dome=.5+.464*ray.xz/(1+max(-.03,ray.y));
        float3 sky=tex[index].SampleLevel(samp[0],dome,0).rgb;
        // The descent's overhead basalt surrounds the upper dome. Use
        // a continuous world-space projection to avoid a tile seam or
        // visible upper edge as the camera rolls toward the ceiling.
        float2 p=ray.xz/(1+max(ray.y,0));
        float2 stoneUV=p*2.13+eye.xz*.0024;
        float3 rock=tex[(uint)tint.x].SampleLevel(samp[0],frac(stoneUV),0).rgb;
        float2 normal=tex[(uint)tint.y].SampleLevel(samp[0],frac(stoneUV),0).rg*2-1;
        float relief=saturate(.28+.43*normal.y-.24*normal.x);
        float top=smoothstep(.074,.37,ray.y+rock.g*.26-.042);
        float3 vault=rock*float3(.34,.19,.13)*(.53+relief);
        return float4(lerp(skyRadiance(ray,sky),vault,top),1);
    }
    if (param.x==32) return float4(tint.rgb,tint.a*uv.x);
    float4 albedo = tex[index].Sample(samp[0],frac(uv));
    if (param.x==37)
    {
        // Separate the corona and the bright spine. Dissolve both ends of
        // the original lightning cell into the distant wall.
        float pulse=albedo.r;
        float edge=smoothstep(-4,11,i.world.y)*(1-smoothstep(60,74,i.world.y));
        float3 spine=float3(.78,.69,1)*smoothstep(.46,.91,pulse);
        return float4(tint.rgb*pulse+spine,edge*tint.a);
    }
    if (param.x==36)
    {
        // BillboardParticle_da stores the rolling magma in RGB in the top
        // 96 rows. The lower 32 rows supply the separate alpha texture.
        float h=1-uv.y;
        float x=2*uv.x-1;
        float v=.012+.72*frac(uv.y*.84+param.z);
        float2 flowUV=float2(.012+.976*frac(uv.x+.037*sin(param.z*5+h*8)),v);
        float3 fire=tex[index].SampleLevel(samp[0],flowUV,0).rgb;
        float alpha=tex[index].SampleLevel(samp[0],float2(.015+.97*uv.x,.765+.224*uv.y),0).a;
        float edges=(1-smoothstep(.53,.98,abs(x)+.68*h*h))*(1-smoothstep(.77,1,h));
        float heat=saturate((.77+fire.r*.30)*(.59+.41*alpha)-h*.14);
        float striation=tex[index].SampleLevel(samp[0],float2(flowUV.x,.917+.019*sin(param.z*3+h)),0).a;
        float3 core=float3(1,.42,.018)*(1-abs(x))*(1-.47*h)*(.65+.81*striation);
        return float4(tint.rgb*(fire*.58+core),tint.a*heat*edges);
    }
    if (param.x==35)
    {
        // The scrolling smoke strip has no transparent border. Fade its
        // footprint on all sides when using it on a camera-facing vent.
        float2 r=2*uv-1;
        float falloff=1-smoothstep(.19,.96,dot(r,r));
        return albedo*tint*float4(1,1,1,falloff);
    }
    if (param.x==33)
    {
        // Mist is lit from below. Keep its lower edge inside the same
        // atmospheric band as the sky and the far end of the mantle.
        float band=smoothstep(-.12,.025,-V.y)*(1-smoothstep(.14,.38,-V.y));
        return float4(albedo.rgb*tint.rgb,albedo.a*tint.a*band);
    }
    if (param.x == 28)
    {
        // The burner geometry ends on a hard ring. Advect the jet material
        // inside a stationary taper, preserving its bright throat and roots.
        float3 flow = tex[index].Sample(samp[0],frac(uv+float2(0,param.z))).rgb;
        float width = abs(uv.x*2-1);
        float taper = smoothstep(0,.36,uv.y)*(1-smoothstep(.83,1,uv.y));
        float feather = 1-smoothstep(.14,.98,width + .36*(1-uv.y));
        float core = saturate(flow.b*.78 + flow.g*.63);
        float3 energy = flow*float3(.83,1.06,1.12)+float3(.045,.21,.46)*core;
        float fade = smoothstep(.45,3.2,distanceToEye);
        return float4(tint.rgb*energy,tint.a*feather*taper*fade);
    }
    if (param.x == 29)
    {
        // A thin, translucent blue rim keeps the cockpit and pilot visible.
        float rim = pow(1-saturate(abs(dot(V,N))),2.15);
        float band = pow(saturate(.5+.5*sin(uv.y*16-param.z*5)),8);
        float3 field = albedo.rgb*float3(.32,.95,1)+float3(.12,.59,1.1)*(rim+.19*band);
        return float4(field*tint.rgb,tint.a*(.74+.26*rim));
    }
    float3 response = float3(.35,.35,.35);
    if ((param.x==22 || param.x==23 || param.x==25 || param.x==34) && shotCurve.z>.5)
    {
        response=tex[(uint)shotCurve.y].Sample(samp[0],frac(uv)).rgb;
        if (shotCurve.z!=2)
        {
            // Reconstruct the cotangent frame after skinning, including the
            // handedness of each mirrored armour plate in the original model.
            float3 dx = ddx(i.world), dy = ddy(i.world);
            float2 du = ddx(uv), dv = ddy(uv);
            float3 a = cross(dy,N), b = cross(N,dx);
            float3 T = a*du.x+b*dv.x, B = a*du.y+b*dv.y;
            float inv = rsqrt(max(1e-18,max(dot(T,T),dot(B,B))));
            // DayEnemyMetalBody_dspne reconstructs the normal's third
            // component from green and red times alpha.
            float4 packedN=tex[(uint)shotCurve.x].Sample(samp[0],frac(uv));
            float2 xy=float2(packedN.r*packedN.a,packedN.g)*2-1;
            float3 n=float3(xy,sqrt(saturate(1-dot(xy,xy))));
            float fade = param.x==25 ? 1-.92*smoothstep(40,115,distanceToEye) :
                                        1-.84*smoothstep(10,38,distanceToEye);
            N = normalize(N*max(.25,n.z)+(T*n.x+B*n.y)*inv*fade*.78);
        }
    }
    float rim = pow(1-saturate(abs(dot(V,N))),3);

    float facing = saturate(dot(N,key));
    float lava = saturate(-N.y*.85+.15);

    float3 reflected=reflect(-V,N);
    // The two lobes of em_enve_boke and em_enve_pin are stored
    // vertically in a dual-paraboloid atlas. The upper lobe is mirrored.
    float2 envUV=float2(.5,.5)+reflected.xy*float2(.48,-.48);
    if (param.x==22 || param.x==34)
    {
        float side=reflected.z>=0 ? -1 : 1;
        envUV=float2(.5,.5+.25*side)+float2(side*.5,-.25)*reflected.xy/(1+abs(reflected.z));
    }
    if (param.x==34)
    {
        // Original Luminescence_d and Glass_dspne layers. A single
        // constant tint would turn the gun, lamps and belly all teal.
        uint part=(uint)param.y;
        if (part==1 || part==3)
        {
            float4 pin=tex[(uint)shotCurve.w].Sample(samp[0],envUV);
            float3 environment=pin.rgb*(1+3*pin.a);
            float gloss=tex[(uint)shotCurve.z].Sample(samp[0],frac(uv)).r;
            float gleam=pow(saturate(dot(N,normalize(V+key))),8+64*gloss);
            float3 glass=part==3 ? float3(.055,.052,.37) : float3(.17,.065,.037);
            glass+=environment*response*(.09+.26*rim)+float3(.68,.82,1)*gleam;
            return float4(glass,albedo.a*(.48+.43*rim));
        }
        float mask=saturate(uv.x);
        float3 glow=0;
        if (part==2) glow=float3(.89,.465,.399);
        if (part==4) glow=float3(1,.55,.032);
        if (part==5) glow=lerp(float3(.385,.047,.94),float3(.19,.61,1.3),tint.z);
        if (part==6) glow=float3(.025,.94,1.02);
        if (part==7) glow=float3(.33,.99,.017);
        if (part==8)
        {
            glow=uv.y<1.5 ? float3(1.14,.69,.105) : uv.y<2.5 ?
                 lerp(float3(.89,.55,1.29),float3(.54,.9,1.32),tint.z) :
                 uv.y<3.5 ? float3(.72,1.5,.18) : float3(.14,1.11,1.09);
        }
        if (part==9) { mask=albedo.a; glow=albedo.rgb*float3(.95,.32,.14); }
        if (part==0) return float4(albedo.rgb,.32*albedo.a);
        float alarm=tint.x*(.58+.39*tint.y);
        glow=lerp(glow,float3(1.41,.106,.017),alarm);
        float centre=pow(saturate(abs(dot(N,V))),4);
        return float4(glow,mask*(.51+.18*centre+.08*tint.y));
    }
    if (param.x == 24)
    {
        // Two independently advected maps and a low-frequency flow field.
        float t = param.z;
        // The first two original displacement textures store the flow
        // in red and alpha. The third is a tangent-space normal map.
        float2 a=tex[(uint)tint.y].Sample(samp[0],frac(uv*1.12+t)).ra;
        float2 b=tex[(uint)tint.z].Sample(samp[0],frac(uv.yx*.81-t*.42)).ra;
        float2 warp=.027*(a+b-1)+.009*float2(sin(uv.y*16+t*6),sin(uv.x*21-t*8));
        float2 st = uv+warp+float2(t,t*.47);
        float2 aa = min(float2(.026,.026),fwidth(st)*.29);
        float3 base = .5*tex[index].Sample(samp[0],frac(st-aa)).rgb
                    + .5*tex[index].Sample(samp[0],frac(st+aa)).rgb;
        float3 heat = tex[(uint)tint.x].Sample(samp[0],frac(uv.yx*1.48-warp-t*.67)).rgb;
        // The downward death shot gets within a few units of the surface.
        // Recover detail from a closer repeat of the same two lava maps.
        float close = 1-smoothstep(6,32,distanceToEye);
        float2 local = uv*14+float2(t*.79,-t*.42)+warp*3.7;
        float3 grain = tex[index].Sample(samp[0],frac(local)).rgb;
        float3 flow = tex[(uint)tint.x].Sample(samp[0],frac(local.yx*1.39+t*.72)).rgb;
        base = lerp(base,grain,close*.76);
        heat = lerp(heat,flow,close*.7);
        float energy=saturate(.75*base.r+.38*base.g+.65*heat.r-.15);
        // Suppress high-frequency shimmer at grazing incidence. Retain
        // the native crust detail for the close fall and overhead view.
        energy=lerp(energy,.54,.13+.25*smoothstep(19,75,distanceToEye));
        float melt=smoothstep(.58,.845,energy);
        float3 normal=tex[(uint)tint.w].Sample(samp[0],frac(st*3+warp)).xzy*2-1;
        normal=normalize(normal*float3(.63,1,.63));
        float glint=pow(saturate(dot(normal,normalize(V+key))),14);
        float fresnel=pow(1-saturate(dot(normal,V)),3);
        float3 crust=lerp(float3(.035,.009,.006),float3(.52,.15,.025),energy*energy);
        float3 glow=float3(.58,.23,.037)*melt;
        float4 shadow=terrain(i.world);
        float shade=1-.47*shadow.b-.22*shadow.a;
        float3 color=crust*shade+glow+shade*(.065*glint*direct+fresnel*float3(.04,.019,.032));
        float fog=.58*smoothstep(10,84,distanceToEye)+.42*smoothstep(67,162,distanceToEye);
        return float4(lerp(color,horizonColor,fog),1);
    }
    float3 illumination=0;
    float self=(param.x==22 || param.x==23) ? saturate(length(i.n)-1) : 0;
    // Material constants captured from the Werehog stage's hull
    // draws. Its six ambient directions already contain the stage bias.
    float3 field=lerp(.20,.12,saturate(.5+.5*N.y))+.25;
    if (param.x==22)
        field=float3(.365,.265,.20)+N.y*abs(N.y)*float3(-.035,.065,.05);
    if (param.x==22 || param.x==23 || param.x==25)
    {
        float4 mask=terrain(i.world);
        float h=i.world.y+10.0012;
        float2 cast=smoothstep(.47,1.68,mask.rg*float2(64,300)-h);
        float shade=1-.78*max(cast.r,cast.g*.83);
        float3 delta=shotTex.yzw-i.world;
        float rr=dot(delta,delta);
        float spot=saturate(.36+.64*dot(N,delta*rsqrt(rr+.01)));
        float3 hue=tint.a<0 ? float3(.26,.72,1.23) : float3(1,.45,.12);
        illumination=hue*(abs(tint.a)*spot/(1+.085*rr));
        field*=(1-.19*mask.a-.12*cast.r)*(1-.23*self);
        facing*=shade*(1-.84*self);
    }
    if (param.x == 25)
    {
        float edge=1-smoothstep(-10,-5.5,i.world.y);
        float3 bounce=float3(.338,.081,.013)*(.20*lava+.64*edge);
        float shine=pow(saturate(dot(N,normalize(V+key))),13)*response.r;
        float3 rock=albedo.rgb*(field*float3(.52,.57,.76)+direct*facing*.48+bounce+.49*illumination);
        rock+=direct*shine*.17*facing+edge*edge*float3(.18,.034,.005);
        // Only the suspended instances catch the subtle orange reflection
        // across their downward faces. Leave the sky and actors untouched.
        float under=saturate(.16-.84*N.y)*tint.x;
        rock+=under*(.25+albedo.r)*float3(.41,.133,.045);
        float high=smoothstep(12,58,i.world.y);
        float3 mist=lerp(horizonColor,float3(.047,.019,.014),high);
        float veil=.045+.69*smoothstep(33,172,distanceToEye)+.11*high;
        return float4(lerp(rock,mist,saturate(veil)),1);
    }
    if (param.x == 23)
    {
        // Both stage and capture use SuperSonicRoot with the original
        // body falloff, cloth normal map, eye and shoe reflection maps.
        float3 fall=float3(.8,.8,.4),reflection=0;
        if (param.y<4 && shotCurve.w>0)
            fall=tex[(uint)shotCurve.w].Sample(samp[0],frac(uv)).rgb;
        if (param.y>=5 && shotCurve.w>0)
            reflection=tex[(uint)shotCurve.w].Sample(samp[0],envUV).rgb;
        float gloss=param.y==4 ? .2 : param.y==5 ? .4 : param.y==6 ? .65 : param.y==7 ? .50 : .1;
        float shine=pow(saturate(dot(N,normalize(V+key))),50);
        float3 body=albedo.rgb*(.51+.55*field+direct*facing*.65+.25*illumination);
        body+=fall*(.10+.53*rim)+float3(.101,.036,.003);
        body+=response*(shine+.26*rim+reflection*gloss)+float3(.035,.019,.004)*lava;
        if (param.y==5) body=albedo.rgb*(.87+.26*facing)+response*(shine+reflection*.32);
        if (param.y==3) body=albedo.rgb*(field+.33*facing)+response*(.21+.53*shine);
        body*=1-float3(.12,.19,.18)*self;
        return float4(shoulder(body),1);
    }
    if (param.x == 30)
    {
        // The D21 copies use the player albedo and a pale gold edge.
        // Reject the far face of each limb in the translucent pass.
        float front = dot(N,V);
        if (front <= 0) discard;
        float edge = pow(1-front,1.45);
        float3 body = albedo.rgb*(.52+.32*facing) + float3(.22,.13,.042);
        float3 trail = lerp(body,float3(.99,.85,.45),.055+.64*edge);
        return float4(trail,tint.a*(.76+.24*edge)*smoothstep(.62,2.5,distanceToEye));
    }
    if (param.x == 26)
    {
        // Sample in world units so the veins stay continuous across seams.
        // Tint controls growth, fracture, body coating and fragment fade.
        float3 P = i.world;
        float2 q = float2(P.x+.58*P.z,P.y-.41*P.z)*6;
        float2 frost = sin(q.yx*2.3+sin(q*3.7)*.35)*.19;
        float2 cell = abs(frac(q+frost)-.5);
        float seam = min(cell.x+.23*cell.y,cell.y+.17*cell.x);
        float vein = 1-smoothstep(.017,.043+min(.09,fwidth(seam)),seam);
        float fresnel = pow(1-saturate(abs(dot(V,N))),2);
        float gleam = pow(saturate(abs(dot(N,normalize(V+key)))),19);
        float crack = vein*(.12+.7*tint.y);
        if (tint.z>.5)
        {
            float3 ice = lerp(float3(.018,.26,.60),float3(.60,.96,1.15),facing);
            ice += fresnel*float3(.45,.82,.98)+gleam*.52+crack*.55;
            return float4(ice,(.69+.16*fresnel+.10*gleam)*tint.x);
        }
        float shine = pow(saturate(abs(dot(N,normalize(float3(-.21,.56,.77))))),8);
        float tone = saturate(.16+.46*facing+.33*shine+.16*albedo.r);
        float3 ice = lerp(float3(.005,.11,.42),float3(.35,.93,1.29),tone);
        ice += float3(.68,.93,1.0)*(fresnel*.82+gleam+.66*crack);
        return float4(ice,tint.w*(.43+.31*fresnel+.17*shine+.09*albedo.r));
    }
    float3 halfVector=normalize(V+key);
    float gloss=shotCurve.z>2 ? tex[(uint)shotCurve.z].Sample(samp[0],frac(uv)).r : albedo.a;
    float spec=pow(saturate(dot(N,halfVector)),50+20*gloss);
    float3 metal=albedo.rgb*(field+direct*facing+float3(.07,.031,.008)*lava+.42*illumination);
    float4 envLight=0;
    if (shotCurve.w>0) envLight=tex[(uint)shotCurve.w].Sample(samp[0],envUV);
    // Alpha in the reflection texture carries HDR intensity. Avoid a
    // constant rim on unpainted rubber, sockets and recessed vents.
    float3 reflection=envLight.rgb*(1+3*envLight.a);
    metal+=response*(.9*direct*spec*facing*3.8+reflection*(.178+.24*gloss+.105*rim));
    metal+=response*(.064+.21*rim)*float3(.72,.69,.49)+(.036+.20*response)*illumination;
    metal*=1-.14*self;
    return float4(shoulder(metal+.57*tint.rgb),1);
}
