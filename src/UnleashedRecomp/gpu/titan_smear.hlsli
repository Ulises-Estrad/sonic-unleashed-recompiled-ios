// V05 Dash cut in projected model units. Both poses use the current
// camera. A still limb, unrelated scene object or HUD cannot seed a dash.
float4 attackMotion(Out i, out float depth)
{
    float2 pixel=i.uv*shotTex.xy;
    float2 texel=shotTex.zw;
    uint field=(uint)param.w;
    uint scene=(uint)shotCurve.x;
    float px=shotCurve.y;
    float2 local=(pixel-shotCurve.zw)/px;
    float4 motion=tex[field].Load(int3(int2(pixel),0));
    float2 v=motion.rg*2-1;
    float speed=length(v)*motion.a,dist=0.;
    const float shutter=.218;
    bool edge=motion.a<.5;
    if(edge)
    {
        if(abs(local.y)>1.1||abs(local.x)>1.2)discard;
        float best=0.;
        [loop] for(int j=0;j<12;j++)
        {
            float a=float(j)*.5235987756;
            float2 ray=float2(cos(a),sin(a));
            [unroll] for(int k=0;k<4;k++)
            {
                float d=(.07+.236*float(k))*shutter;
                float2 probe=clamp(pixel+ray*d*px,0,shotTex.xy-1);
                float4 neighbor=tex[field].Load(int3(int2(probe),0));
                float2 dir=neighbor.rg*2-1;
                float aligned=dot(dir,ray)*neighbor.a;
                if(aligned<.115||aligned*shutter<d*.92)continue;
                float score=aligned-.48*d/shutter;
                if(score>best){best=score;v=dir;speed=aligned;dist=d;motion=neighbor;}
            }
        }
        if(best<=0.)discard;
    }
    if(speed<.065)discard;
    depth=saturate(1.-(motion.b+.004)/24.);
    float hot=smoothstep(.065,.59,speed);
    float tip=lerp(1.,smoothstep(.28,.88,speed),.17);
    float2 dir=normalize(v);
    float lane=dot(local,float2(dir.y,-dir.x));
    float row=floor(lane*96.);
    float grain=frac(sin(row*72.919+3.1)*3971.463);
    float band=frac(lane*60.+.15*grain);
    float dash=.25+.79*smoothstep(.14,.49,band);
    float2 stroke=v*px*shutter*(.75+.42*grain);
    float3 sum=0;
    float weights=0.;
    [loop] for(int k=0;k<16;k++)
    {
        float u=(k+.5)/16.;
        float2 p=clamp(pixel+stroke*(u-.10),.5,shotTex.xy-.5)*texel;
        float4 m=tex[field].SampleLevel(samp[0],p,0);
        float aligned=saturate(.35+dot(m.rg*2-1,v)*2.4);
        float w=m.a*aligned*(1.-.58*u);
        sum+=tex[scene].SampleLevel(samp[0],p,0).rgb*w;
        weights+=w;
    }
    if(weights<.21)discard;
    float3 c=sum/weights;
    float l=dot(c,float3(.28,.57,.15));
    float3 amber=lerp(float3(.92,.32,.025),float3(1.,.97,.64),smoothstep(.0,.93,l));
    float opacity=1.01*tint.w*hot*tip*dash*saturate(weights/(edge?5.6:3.9));
    opacity*=edge?.94-.35*dist/shutter:.83;
    return float4(lerp(c,amber,edge?.1:.038),min(.98,opacity));
}
