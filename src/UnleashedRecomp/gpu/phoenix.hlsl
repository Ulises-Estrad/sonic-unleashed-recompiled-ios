// Stage draw constants have the same binding as Titan's material passes.
// param = surface, cutout, time, albedo. shotTex = GI, normal, glow, ignition.
// shotCurve carries the light position and animation phase of the fire shield.
cbuffer frame : register(b0, space4)
{
    row_major float4x4 VP, Obj;
    float4 eye, param, tint, shotTex, shotCurve, heroLight, lightParams;
}
Texture2D<float4> tex[] : register(t0,space0);
SamplerState samp[] : register(s0,space3);
struct In
{
    float3 p : POSITION;
    float3 n : NORMAL;
    float2 uv : TEXCOORD;
    float4 ids : BLENDINDICES;
    float4 w : BLENDWEIGHT;
};
struct Out
{
    float4 p : SV_Position;
    float3 n : NORMAL;
    float2 uv : TEXCOORD;
    float2 lightUV : TEXCOORD1;
    float3 world : POSITION;
    float3 lamps : COLOR0;
};
// Two views of the same poses and courtyard. The left tile looks down
// Direct01 and the right looks out from beneath the flaming body.
static const float3 moon = float3(-.674062,.728823,.120234);
float4 shadowClip(float3 world, bool fire)
{
    if (fire)
    {
        float3 v = world - shotCurve.xyz;
        float w = -v.y;
        return float4(v.xz * .33, (w - .5) * (96.0 / 95.5), w);
    }
    float3 x = normalize(cross(float3(0,1,0), moon));
    float3 y = cross(moon,x);
    return float4(dot(x,world)/112, dot(y,world)/112, .5-dot(moon,world)/336, 1);
}
#ifdef PHOENIX_CASTER
// This pass runs over two light views. Keep its vertex exports and
// pixel work independent of all the visible material and lighting code.
struct DepthOut
{
    float4 p : SV_Position;
    float2 uv : TEXCOORD;
    float depth : TEXCOORD1;
};
DepthOut vs(In i)
{
    DepthOut o;
    o.p = shadowClip(i.p, param.x == 17);
    o.uv = i.uv;
    o.depth = (shotCurve.y - i.p.y) / 96;
    return o;
}
float4 ps(DepthOut i) : SV_Target
{
    if (param.y > 0)
        clip(tex[(uint)param.w].Sample(samp[0],i.uv).a - .45);
    return (param.x == 17 ? i.depth : i.p.z).xxxx;
}
#else
float shadowVisibility(float3 world, float3 n, bool fire)
{
    // The sign of eye.w specifies the scene depth convention. Its
    // magnitude is one plus the atlas slot, or one without an atlas.
    if (abs(eye.w) <= 1) return 1;
    float4 h = shadowClip(world,fire);
    float2 st = h.xy / max(.01,h.w);
    float outer = max(abs(st.x),abs(st.y));
    if (h.z < 0 || h.z >= h.w || outer >= .99) return 1;
    float3 light = fire ? normalize(shotCurve.xyz - world) : moon;
    float grazing = 1 - saturate(dot(light,n));
    float tile = lightParams.y;
    float texel = fire ? h.w * (2.0 / (.33 * tile)) : 224.0 / tile;
    float bias = (.67 + 2.5 * grazing) * texel;
    float depth = fire ? (h.w - bias) / 96 : h.z - bias / 336;
    float2 p = (st * float2(.5,-.5) + .5) * tile + float2(fire ? tile : 0,0) - .5;
    int2 center = int2(floor(p));
    float2 r = frac(p);
    // Interpolate four comparisons. Depth interpolation itself leaks
    // across thin wing edges and discontinuities in the masonry.
    float visible = 0;
    [unroll] for(int y=0;y<2;++y)
    [unroll] for(int x=0;x<2;++x)
    {
        float2 weight = 1 - abs(float2(x,y) - r);
        float value = tex[uint(abs(eye.w)-1)].Load(int3(center+int2(x,y),0)).r;
        visible += (value >= depth ? 1 : 0) * weight.x * weight.y;
    }
    return lerp(visible,1,smoothstep(.87,.99,outer));
}
Out vs(In i)
{
    Out o;
    float4 world=mul(float4(i.p,1),Obj);
    if (param.x == 14)
    {
        // Water plants bend beneath a grounded wing and float back up.
        float weight = (1 - smoothstep(2,8,shotCurve.y)) *
                       (1 - smoothstep(13,19,length(world.xz - shotCurve.xz)));
        world.y += .012 * sin(param.z * 1.7 + dot(world.xz, float2(.55,.37))) - weight * 1.85;
    }
    o.world=world.xyz;
    o.n=i.n;
    o.uv=i.uv;
    o.lamps = i.ids.z > .5 ? i.w.rgb : 0;
    o.lightUV=i.ids.xy;
    o.p=mul(world,VP);
    if(param.x==1) o.p.z=o.p.w*(eye.w > .5 ? .000001 : .999999);
    if(param.x==7)
    {
        // Original CSD cast positions and corner colours on the 720p canvas.
        o.p=float4(i.p.xy,eye.w > .5 ? 1 : 0,1);
        o.n=i.w.rgb;
        o.lightUV.x=i.w.a;
    }
    return o;
}
float3 detailNormal(Out i, float3 n)
{
    float3 dx=ddx(i.world), dy=ddy(i.world);
    float2 u=ddx(i.uv), v=ddy(i.uv);
    float3 t=cross(dy,n)*u.x+cross(n,dx)*v.x;
    float3 b=cross(dy,n)*u.y+cross(n,dx)*v.y;
    float inv=rsqrt(max(1e-14,max(dot(t,t),dot(b,b))));
    float3 map=tex[(uint)shotTex.y].Sample(samp[0],i.uv).xyz*2-1;
    return normalize(n*max(.18,map.z)+(t*map.x+b*map.y)*inv);
}
// Lighting operates in the original Chun-Nan coordinates. The arena was
// widened in X/Z and stretched separately in Y when packing the terrain.
float3 lamp(float3 n, float3 delta, float3 rgb, float start, float end)
{
    float d2 = max(dot(delta, delta), .0001);
    float incidence = saturate(dot(delta, n) * rsqrt(d2));
    return rgb * incidence * (1 - smoothstep(start, end, sqrt(d2)));
}
// Super Sonic emits a warm light that travels with the current pose.
float3 sonicLight(float3 world, float3 n, float3 view)
{
    float3 delta = heroLight.xyz - world;
    float d2 = max(dot(delta,delta),.001);
    float range = saturate(1 - d2 * lightParams.z);
    float3 l = delta * rsqrt(d2);
    float highlight = saturate(dot(reflect(-view,n),l));
    highlight *= highlight;
    highlight *= highlight;
    float diffuse = .075 + .925 * saturate(dot(n,l));
    float power = heroLight.w * range * range / (1 + .023 * d2);
    return power * (float3(1,.624,.082) * diffuse +
                    float3(.88,.66,.23) * highlight * highlight);
}
float3 phoenixLight(float3 world, float3 n)
{
    // Track the actual animated hip. Use the widened radius vertically
    // too so the high orbit can still light the court and outer walls.
    float3 delta = (shotCurve.xyz - world) / 2.6;
    float3 power = lerp(float3(2.82353,2.364706,1.470588),
                        float3(5.717648,3.2,2.941177) * (lightParams.x / 3), shotTex.w);
    // Preserve the footprint of the boss light when the orbit climbs
    // above the original boss ceiling.
    delta.y *= lerp(1, .76, smoothstep(5,11,delta.y));
    float3 direct = lamp(n,delta,power,3,15);
    // Warm indirect bounce on the wet flagstones extends past the core.
    // Retain some illumination in the penumbra as the boss rises.
    float rebound = 1 - smoothstep(5,32,length(delta));
    float3 bounce = float3(.84,.59,.29) * (.14 + .86 * shotTex.w) * rebound;
    return direct + bounce * (.28 + .72 * saturate(n.y));
}
// The pond uses both scrolling normal layers and the original sea_env
// reflection. Blend over the submerged stone rather than hiding the mosaic.
float4 pond(Out i)
{
    float2 scroll = i.lightUV * param.z;
    float2 first = tex[(uint)shotTex.y].Sample(samp[0], i.uv + scroll).xy * 2 - 1;
    float2 second = tex[(uint)shotTex.z].Sample(samp[0], i.uv * 1.33 + scroll + first * .024).xy * 2 - 1;
    float3 n = normalize(float3(first.x + second.x * .39, 1.55, first.y + second.y * .39));
    float3 view = normalize(eye.xyz - i.world);
    float3 reflected = reflect(-view, n);
    float2 sphere = reflected.xz * .46 + .5;
    float3 sky = tex[(uint)shotTex.x].Sample(samp[0], sphere).rgb;
    float3 deep = tex[(uint)param.w].Sample(samp[0], i.uv + scroll).rgb;
    float fresnel = pow(1 - saturate(dot(view, n)), 3);
    float glint = pow(saturate(dot(reflected, float3(-.674,.729,.120))), 56);
    float3 toFire = shotCurve.xyz - i.world;
    float fire = shotTex.w * pow(saturate(dot(reflected, normalize(toFire))), 20) /
                 (1 + .00078 * dot(toFire,toFire));
    float3 color = deep * deep + sky * sky * float3(.36,.6,.82);
    color *= lerp(.52,1.,shadowVisibility(i.world,n,false));
    float visible = lerp(.14,1.,shadowVisibility(i.world,n,true));
    color += (.055 + deep * .38) * phoenixLight(i.world, n) * visible;
    color += (.105 + deep * .32) * sonicLight(i.world,n,view);
    fire *= visible;
    color += float3(.57,.8,1) * glint + float3(1,.45,.12) * fire;
    float edge = smoothstep(.65,1,abs(second.y) + abs(first.y));
    float radius = length(i.world.xz) + .18 * (first.y + second.x);
    float shore = 1 - smoothstep(0,.43,min(abs(radius - 8.47),abs(radius - 23.3)));
    float wave = .5 + .5 * sin(2.4 * length(toFire.xz) + first.y - param.z * 4.7);
    float wake = pow(wave, 9) * (1 - smoothstep(3,10,shotCurve.y)) *
                 (1 - smoothstep(7,23,length(toFire.xz)));
    color += float3(.26,.44,.48) * (shore * (.26 + .74 * edge) + .53 * wake);
    return float4(color + edge * float3(.09,.16,.19), .42 + .37 * fresnel);
}

// The eye socket and iris have different UV sets. Sweep the upper lid
// across the socket, covering the separate pupil and transparent lens first.
float4 closedLid(float2 uv, float4 eyeColor, float close)
{
    float x = saturate((frac(uv.x) - .08) / .87);
    float seam = .655 - .412 * x + .091 * sin(3.14159 * x);
    float crease = abs(uv.y - seam);
    float edge = max(.007, fwidth(uv.y) * .63);
    float fold = 1 - smoothstep(.022, .039 + edge, crease);
    float3 lid = float3(.39,.225,.60) + float3(.22,.158,.23) * saturate(1 - crease * 5);
    lid = lerp(lid, float3(.018,.004,.038), fold);
    float coverage = smoothstep(-.032,.032,seam - uv.y + .60 * close - .52);
    coverage = max(coverage, smoothstep(.72,1,close));
    return float4(lerp(eyeColor.rgb, lid, coverage), eyeColor.a);
}
// The opening cry bends the scene behind a narrow moving band of air.
// Keep the beak, name cast, and gaps between pressure fronts unfiltered.
float4 pressure(Out i)
{
    float2 invSize = shotTex.yz;
    float2 radial = i.n.xy;
    float x = i.uv.x;
    float strength = i.uv.y;
    float2 cell = float2(.5,.5) + radial * (.335 + .115 * x);
    float detail = tex[(uint)param.w].SampleLevel(samp[0],cell,0).a;
    float compression = 1 - smoothstep(.015,.64,abs(x - .07));
    float wake = 1 - smoothstep(.01,.46,abs(x + .45));
    float bend = (.016 * compression - .009 * wake) * strength * (.82 + .48 * detail);
    float2 uv = (i.p.xy + radial * (bend / invSize.y)) * invSize;
    uv = clamp(uv,.5 * invSize,1 - .5 * invSize);
    float3 scene = tex[(uint)shotTex.x].SampleLevel(samp[0],uv,0).rgb;
    float aa = max(.016,fwidth(x));
    float rim = 1 - smoothstep(.006,.076 + aa,abs(x - .22));
    float glint = 1 - smoothstep(.01,.23,abs(x - .19));
    float trough = 1 - smoothstep(.01,.16,abs(x + .03));
    float coverage = 1 - smoothstep(.57,1,abs(x));
    float3 color = scene * (1 - .30 * trough - .09 * wake);
    color += (.26 * rim + .071 * glint + .022 * wake) * (.65 + detail);
    return float4(color,coverage * strength);
}
float4 ps(Out i) : SV_Target
{
    if (param.x == 20) return pressure(i);
    if (param.x == 8) return pond(i);
    float2 uv = i.uv;
    if (param.x == 9 || param.x == 10) uv += i.lightUV * param.z;
    float4 base=tex[(uint)param.w].Sample(samp[0],uv)*tint;
    if (param.x == 9)
    {
        float2 ripple = tex[(uint)shotTex.y].Sample(samp[0], uv).xy;
        float3 light = float3(.110,.227,.312) + .16 * i.lamps +
                       .14 * phoenixLight(i.world, normalize(i.n)) +
                       .14 * sonicLight(i.world,normalize(i.n),normalize(eye.xyz-i.world));
        return float4(base.rgb * light * (.62 + .56 * ripple.x), base.a * .79);
    }
    if (param.x == 10) return float4(base.rgb * float3(.14,.21,.29),base.a * .75);
    if (param.x == 11) base = closedLid(uv,base,shotCurve.w);
    if (param.x == 12 || param.x == 13)
        clip(uv.y - 1.12 * shotCurve.w);

    if(param.x==7)
    {
        // The last slide keys fade to black in the CSD. Convert that
        // fade to coverage for the HDR pass to avoid opaque black slivers.
        float intensity = max(i.n.r,max(i.n.g,i.n.b));
        return base * float4(i.n * (.60 / max(.001,intensity)),i.lightUV.x * intensity);
    }
    if(param.x==6)
    {
        // Contact shadows follow the two heights of the center platform.
        float2 offset=i.uv*2-1;
        float density=saturate(1-dot(offset,offset));
        return float4(tint.rgb, density*density*tint.a);
    }
    if(param.x==4 || param.x==5)
    {
        // Feather the sides and ends of the original tail and thunder cells.
        float2 st=i.uv*2-1;
        float fade=saturate((1-abs(st.x))*4);
        float core=saturate(1-st.y*st.y);
        if(param.x==5)
        {
            // The connected filament has no end fade at internal joints.
            // Filter the edge as the ribbon passes through subpixel widths.
            float aa=clamp(fwidth(st.y)*.5,.01,1.);
            float coverage=1.-smoothstep(.46-aa,.46+aa,abs(st.y));
            float detail=tex[(uint)param.w].Sample(samp[0],i.uv).a;
            return float4(tint.rgb*(1.6+.55*core),coverage*tint.a*(.78+.22*detail));
        }
        return float4(lerp(base.rgb,tint.rgb,.66),fade*core*core*core*tint.a);
    }
    if(param.x==0) return base; // alpha and additive particle cells
    if(param.x==1) return float4(base.rgb * (.54 + base.rgb * .46), base.a);
    if(param.y>0) clip(base.a-.45);
    float3 n=normalize(i.n+float3(.00001,0,0));
    if(shotTex.y>0) n=detailNormal(i,n);
    float3 view=normalize(eye.xyz-i.world);
    // Direct01.light is stored as the ray direction, not the surface-to-light vector.
    float3 key = float3(.1,.241177,.287059) * saturate(dot(n,moon));
    float3 color;
    if(param.x==2 || param.x==14 || param.x==15)
    {
        // Both GIA and diffuse are stored as unorm bytes. Decode the
        // texels before multiplying. Alpha is directional light visibility.
        float3 gi = float3(.033,.045,.066);
        float visibility = .66;
        if(shotTex.x>0)
        {
            float4 baked = tex[(uint)shotTex.x].Sample(samp[0],i.lightUV);
            gi = baked.rgb * (.58 + .42 * baked.rgb);
            visibility = baked.a;
        }
        float direct = shadowVisibility(i.world,n,false);
        float fireLit = shadowVisibility(i.world,n,true);
        float3 lighting = gi * lerp(.49,1.,direct) + key * visibility * direct +
                          i.lamps + float3(.037,.055,.072);
        // The moon casts a distinct silhouette even in the fire's
        // indirect fill. The direct component keeps its own occluders.
        float3 moving = phoenixLight(i.world,n) * lerp(.135,1.,fireLit) * lerp(.82,1.,direct);
        float3 diffuse = base.rgb * (.66 + .34 * base.rgb);
        // 180 is the overhead lamp on the mosaic. Add its warm diffuse
        // return across the paving, strongest at the inner ring.
        float floorWeight = saturate(n.y) * (1 - smoothstep(2,12,abs(i.world.y)));
        float court = floorWeight * (1 - smoothstep(8,63,length(i.world.xz)));
        lighting += float3(.905882,.866667,.647059) * court * (.31 + .47 * shotTex.w) * lerp(.36,1.,direct);
        color = diffuse * (lighting + moving);
        color += (diffuse + .072) * sonicLight(i.world,n,view);
        // Emission masks for paper lanterns, temple doors and windows.
        if (shotTex.z > 0)
        {
            float3 source = tex[(uint)shotTex.z].Sample(samp[0],i.uv).rgb;
            color += source * source * 1.9;
        }
        // Wet paving catches the broad highlight from the fire above it.
        float3 reflected = reflect(-view,n);
        float3 incident = normalize(shotCurve.xyz - i.world + float3(0,.001,0));
        float gloss = pow(saturate(dot(reflected,incident)), 12);
        color += moving * (.26 * gloss + .035) * saturate(n.y);
        if(param.x==15)
            color += float3(.08,.14,.2) * pow(saturate(dot(reflected,moon)),25);
    }
    else
    {
        float direct = shadowVisibility(i.world,n,false);
        float3 fill = float3(.25,.25,.25) * lerp(.62,1.,direct) + key * direct +
                      i.lamps * .38;
        color = base.rgb * (.45 + .55 * base.rgb) * (fill + .24 + .28 * saturate(n.y*.6+.4));
        float edge = 1 - saturate(abs(dot(n,view)));
        color += float3(.35,.25,.05) * pow(edge,5) * 2;
        if(shotTex.z>0)
        {
            // BossPhoenix_dnE[b], body_glare and fur_glare. Preserve their
            // purple falloff and emission textures; the fire cells add red.
            float3 heat = tex[(uint)shotTex.z].Sample(samp[0],i.uv).rgb;
            float3 rim = float3(.5,.25,1) * pow(edge,7);
            float3 radiant = base.rgb * (.10 + .26 * fill) + rim * 2.1;
            radiant += float3(.50,.15,.41) * edge * edge;
            radiant += heat * (.2 + .8 * heat) * lightParams.x * float3(1.86,1.46,1.37);
            // The Phoenix always uses body_glare and fur_glare. Only
            // projectiles fade with the shield, never the bird's skin.
            color = (param.x==18 || param.x==19) ? radiant : lerp(color,radiant,shotTex.w);
        }
        if (param.x == 11)
            color = lerp(color, base.rgb * (.64 + .35 * fill), shotCurve.w);
        if (param.x==3 || param.x==18 || param.x==19)
            color += float3(1,.68,.31) * shotCurve.w;
    }
    // The original scattering begins at 100 in stage units.
    float mist = saturate(1-exp(-max(length((eye.xyz-i.world)/float3(2.6,1.5,2.6))-100,0)*.0091));
    return float4(lerp(color,float3(.01,.01,.01),mist),base.a);
}
#endif
