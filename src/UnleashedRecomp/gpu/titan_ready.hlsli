// R03 Gold. The original stage emitter supplies the underlying aura.
// These flame tips and sparks share its torso anchor and gameplay clock.
float readyHash(float2 p)
{
    return frac(sin(dot(p,float2(13.97,72.83)))*4371.17);
}
float readyNoise(float2 p)
{
    float2 i=floor(p),f=frac(p);
    f=f*f*(3.-2.*f);
    return lerp(lerp(readyHash(i),readyHash(i+float2(1,0)),f.x),
                lerp(readyHash(i+float2(0,1)),readyHash(i+1),f.x),f.y);
}
float4 chargedGold(float2 uv)
{
    float2 p=float2(uv.x-.5,.5-uv.y)*3.85;
    float phase=tint.x, power=tint.y, radius=tint.z;
    float a=phase*6.283185;
    float r=length(p*float2(1,.78))/radius;
    float n=readyNoise(p*6.+float2(cos(a),sin(a))*.84);
    float n2=readyNoise(p*float2(14,4)+float2(sin(a),cos(a+1.)));
    float tongues=readyNoise(float2(p.x*14.+n*.68,p.y*3.+sin(a)*.6));
    float heat=smoothstep(.105,.305,r)*(1.-smoothstep(.24,.59+max(0.,p.y)*tongues*.24,r))
        *(.28+1.4*tongues)*(.41+.82*n2);
    float specks=0;
    [loop] for(int k=0;k<22;k++){
        float j=float(k),s=readyHash(float2(j,3.36)),u=frac(phase+readyHash(float2(j,1.6)));
        float side=(k&1)?1.:-1.;
        float2 z=float2(side*(.12+.28*s+.067*sin(j+a)),u*.83-.31+.13*s);
        float dd=length((p/radius-z)*float2(1.,.51));
        specks+=sin(3.14159*u)*(.55*exp(-dd*112.)+.31*exp(-dd*55.));
    }
    float emission=power*(heat+1.83*specks);
    float3 radiant=lerp(float3(1,.56,.045),float3(1,.925,.38),smoothstep(.08,1.12,emission));
    radiant=lerp(radiant,float3(1,.985,.82),saturate(1.55*specks*power));
    return float4(radiant,saturate(emission));
}
