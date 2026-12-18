    // Contact volumes follow the animated arm assemblies, including the
    // tip of the spinning drill. Two poses bound one 60 Hz simulation step.
    struct Ball { V center; float radius; };
    using Hull=std::array<Ball,14>;
    Hull lastHull{};
    std::array<int,Battle::LooseCount> shatteredAt{};
    Hull launchHull(const Fight &f)
    {
        poseMachine(f);
        Hull h;
        h[0]={machine.pos("Chest1"),1.74f};
        h[1]={machine.pos("Shoulder_L"),.84f};
        h[2]={machine.pos("Shoulder_R"),.84f};
        const V gunBase=machine.pos("MachineGun"), end=machine.pos("GunGuideCenter");
        for (int i=0;i<3;++i) h[i+3]={mix(gunBase,end,i*.5f),.98f};
        const V drill=machine.pos("DrillBody"), tip=drillTip();
        for (int i=0;i<8;++i)
        {
            const float t=i/7.f;
            h[6+i]={mix(drill,tip,t),1.04f-.76f*t};
        }
        return h;
    }

    static V islandOffset(int i,int tick)
    {
        return v(0,.73f*sinf(tick*.0035f+i*1.79f),0);
    }
    Ball meteor(int j,int tick) const
    {
        const V pos=hero.drift(j,tick)-hero.eye;
        const V radial=XMVectorSetY(pos,0);
        const V center=radial+unit(radial)*10.f+
                       v(0,13.f+.14f*(length3(radial)-32.f)+XMVectorGetY(pos)*.81f,0);
        return {center,hero.driftRadius(j)*.81f};
    }

    // Normalized time along a relative segment. Values above one are misses.
    static float ballEntry(V q,V motion,float radius)
    {
        const float c=dot3(q,q)-radius*radius;
        if (c<=0) return 0;
        const float b=dot3(q,motion);
        if (b>=0) return 2;
        const float disc=b*b-dot3(motion,motion)*c;
        if (disc<0) return 2;
        return min(2.f,c/(sqrtf(disc)-b));
    }
    static float triangleEntry(V from,V motion,float r,V a,V b,V c)
    {
        // Sweep against both face planes, then the three rounded edges
        // and vertices. This also catches a grazing hit between poses.
        float first=2;
        V normal=XMVector3Cross(b-a,c-a);
        const float area=length3(normal);
        if (area>1e-7f)
        {
            normal/=area;
            const float d=dot3(from-a,normal), speed=dot3(motion,normal);
            const float t=abs(d)<=r ? 0 : d*speed<0 ? (copysignf(r,d)-d)/speed : 2;
            if (t<=1)
            {
                const V p=from+motion*t;
                auto inside=[&](V x,V y) {
                    return dot3(XMVector3Cross(y-x,p-x),normal)>=-1e-5f;
                };
                if (inside(a,b) && inside(b,c) && inside(c,a)) first=t;
            }
        }
        auto edge=[&](V x,V y) {
            const V q=from-x, e=y-x;
            first=min(first,ballEntry(q,motion,r));
            const float len2=dot3(e,e);
            if (len2<1e-10f) return;
            const float u=dot3(q,e)/len2, v=dot3(motion,e)/len2;
            const float t=ballEntry(q-e*u,motion-e*v,r);
            if (t<first && u+t*v>=0 && u+t*v<=1) first=t;
        };
        edge(a,b);
        edge(b,c);
        edge(c,a);
        return first;
    }
    float islandEntry(const Hull &next,int tick) const
    {
        float first=2;
        for (int i=0;i<int(islands.size());++i)
        {
            const auto &island=islands[i];
            const V old=islandOffset(i,tick-1), now=islandOffset(i,tick);
            for (int j=0;j<int(next.size());++j)
            {
                const V from=lastHull[j].center-old, to=next[j].center-now;
                const float r=next[j].radius;
                if (!sweep(from,to,island.center,island.radius+r)) continue;
                const V low=XMVectorMin(from,to)-XMVectorReplicate(r);
                const V high=XMVectorMax(from,to)+XMVectorReplicate(r);
                for (const auto &part:island.model)
                {
                    auto vertex=[&](size_t n){return XMLoadFloat3(&part.vb[part.ib[n]].p);};
                    for (size_t k=0;k+2<part.ib.size();k+=3)
                    {
                        const V a=vertex(k), b=vertex(k+1), c=vertex(k+2);
                        if (!XMVector3LessOrEqual(XMVectorMin(a,XMVectorMin(b,c)),high) ||
                            !XMVector3GreaterOrEqual(XMVectorMax(a,XMVectorMax(b,c)),low)) continue;
                        first=min(first,triangleEntry(from,to-from,r,a,b,c));
                    }
                }
            }
        }
        return first;
    }
    float launchContact(const Fight &f,bool &breakSound)
    {
        const Hull next=launchHull(f);
        const float stop=islandEntry(next,f.tick);
        for (int j=0;j<Battle::LooseCount;++j)
        {
            if (shatteredAt[j]) continue;
            const auto old=meteor(j,f.tick-1), now=meteor(j,f.tick);
            for (int k=0;k<int(next.size());++k)
            {
                const V a=lastHull[k].center-old.center, b=next[k].center-now.center;
                if (ballEntry(a,b-a,next[k].radius+now.radius)<=min(stop,1.f))
                {
                    shatteredAt[j]=f.tick;
                    breakSound=true;
                    break;
                }
            }
        }
        lastHull=next;
        return stop;
    }

    void meteorBurst(View &g,int j,int tick,float slope)
    {
        const int elapsed=tick-shatteredAt[j];
        if (elapsed<0 || elapsed>=43) return;
        const auto [center,r]=meteor(j,shatteredAt[j]);
        if (!visible(center-camera.eye,6*r,slope,g.aspect)) return;
        const float t=elapsed/43.f, heat=1-ease(t/.69f), expansion=1-std::pow(.87f,float(elapsed));
        sprite(g,g.halo,center,r*(2.5f+4*expansion),rgba(1,.54f,.11f,.98f*heat));
        for (int i=0;i<7;++i)
        {
            const float a=i*2.4f+j;
            const V out=camera.right*cosf(a)+camera.up*sinf(a);
            const V p=center+out*r*expansion*(.6f+.19f*i);
            sprite(g,flame,p,r*(.76f+expansion*.57f),rgba(1.36f,.58f,.15f,heat),a-t);
            sprite(g,smoke,p+v(0,t*r*2,0),r*(1+expansion),rgba(.32f,.115f,.055f,.47f*sinf(t*XM_PI)),a);
            const V chip=center+out*r*(1+4*t)+v(0,r*t*(1-2*t),0);
            if (t<.84f)
                g.draw(g.rock,scale(r*.086f*(1-ease(t/.84f)))*rot(a,t*11,a+t*6)*tr(chip),
                       0,XMVectorSplatOne(),true);
        }
    }
