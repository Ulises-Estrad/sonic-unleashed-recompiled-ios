// Transformed stage triangles, grouped by the original terrain instances.
// The same faces that block flight occlude the late effect pass.
struct StageTerrain
{
    struct Face { XMFLOAT3 p[3]; };
    struct Group
    {
        V lo, hi;
        vector<Face> faces;
    };
    vector<Group> groups;
    void load(File &file)
    {
        groups.clear();
        for (int count=file.n(); count>0; --count)
        {
            Group g{XMVectorReplicate(FLT_MAX), XMVectorReplicate(-FLT_MAX), file.many<Face>(file.n())};
            for (auto &face : g.faces)
                for (auto &point : face.p)
                {
                    V p = XMLoadFloat3(&point);
                    g.lo = XMVectorMin(g.lo,p);
                    g.hi = XMVectorMax(g.hi,p);
                }
            groups.push_back(std::move(g));
        }
    }
    static V closest(V p, V a, V b, V c)
    {
        V ab=b-a, ac=c-a, ap=p-a;
        float d1=dot3(ab,ap), d2=dot3(ac,ap);
        if (d1<=0 && d2<=0) return a;
        float d3=dot3(ab,p-b), d4=dot3(ac,p-b);
        if (d3>=0 && d4<=d3) return b;
        float vc=d1*d4-d3*d2;
        if (vc<=0 && d1>=0 && d3<=0) return a+ab*(d1/max(.0000001f,d1-d3));
        float d5=dot3(ab,p-c), d6=dot3(ac,p-c);
        if (d6>=0 && d5<=d6) return c;
        float vb=d5*d2-d1*d6;
        if (vb<=0 && d2>=0 && d6<=0) return a+ac*(d2/max(.0000001f,d2-d6));
        float va=d3*d6-d5*d4;
        if (va<=0 && d4>=d3 && d5>=d6)
            return b+(c-b)*((d4-d3)/max(.0000001f,d4-d3+d5-d6));
        return a+(ab*vb+ac*vc)/max(.0000001f,va+vb+vc);
    }
    V move(V start, V end, float radius=.44f) const
    {
        if (groups.empty()) return end;
        const int n=max(1,int(ceilf(length3(end-start)/(.45f*radius))));
        const V inc=(end-start)/float(n);
        V p=start;
        // The launch may cover several game units in a tick. Advance by less
        // than half a radius, removing only motion into each contact plane.
        for(int i=0;i<n;++i)
        {
            V prev=p;
            p+=inc;
            for(int pass=0;pass<4;++pass)
            {
                bool touched=false;
                for(auto &g:groups)
                {
                    V gap=p-XMVectorClamp(p,g.lo,g.hi);
                    if(dot3(gap,gap)>=radius*radius) continue;
                    for(auto &f:g.faces)
                    {
                        V a=XMLoadFloat3(f.p), b=XMLoadFloat3(f.p+1), c=XMLoadFloat3(f.p+2);
                        V q=closest(p,a,b,c), diff=p-q;
                        float d2=dot3(diff,diff);
                        if(d2>=radius*radius)continue;
                        if (d2<1e-10f || dot3(prev-q,diff)<0) { p=prev; break; }
                        p=q+diff*((radius+.0001f)/sqrtf(d2));
                        touched=true;
                    }
                }
                if(!touched) break;
                if(pass==3) p=prev;
            }
        }
        return p;
    }
};
static StageTerrain arenaTerrain;
