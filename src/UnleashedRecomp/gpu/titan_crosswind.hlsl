// Draw the authored pose into its own depth-tested tile. Store lighting,
// limb coverage and silhouette highlights separately for the gold pass.
cbuffer Pose : register(b0,space4)
{
    float4 rows[333];
    float4 region;
};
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
    float3 signal : TEXCOORD;
};
Out vs(In i)
{
    float4 x=0, y=0, z=0;
    float3 mask=0;
    [unroll] for (uint j=0; j<4; ++j)
    {
        uint id=min(110u, uint(i.ids[j]));
        float w=i.w[j];
        x+=rows[3*id]*w;
        y+=rows[3*id+1]*w;
        z+=rows[3*id+2]*w;
        bool limb=region.x<.5 ? (id>=47 && id<=67) :
                  region.x<1.5 ? (id>=68 && id<=88) : (id>=97 && id<=102);
        bool tip=(id>=50 && id<=66) || (id>=71 && id<=87) ||
                 (id>=93 && id<=95) || (id>=99 && id<=101);
        mask+=float3(limb,tip,id>=15 && id<=26)*w;
    }
    float4 p=float4(i.p,1);
    float3 n=float3(dot(x.xyz,i.n),dot(y.xyz,i.n),dot(z.xyz,i.n));
    n*=rsqrt(max(dot(n,n),.000001));
    Out o;
    o.p=float4(dot(x,p),dot(y,p),.5-.25*dot(z,p),1);
    float light=clamp(.45+.52*dot(n,normalize(float3(-.38,.72,.65))),.05,1.);
    float coverage=.25+.75*max(mask.x,max(mask.y,mask.z));
    o.signal=float3(light,saturate(coverage),(1-abs(n.z))*(1-abs(n.z)));
    return o;
}
float4 ps(Out i) : SV_Target { return float4(i.signal,1); }
