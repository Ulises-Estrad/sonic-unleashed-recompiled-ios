    // Keep both scales of stone. The original suspended islands belong to
    // the descent. The smaller burning fragments use Titan's mesh and orbit.
    struct Island
    {
        Mesh model;
        V center;
        float radius;
    };
    vector<Island> islands;
    Mesh plumeArch,tower,spiral,spray,skyFlash[4];
    void openAtmosphere(View &g)
    {
        g.bill(tower,prominences[1].material.c_str());
        g.bill(spiral,prominences[3].material.c_str());
        g.bill(spray,lavaArcs[4].material.c_str());
        for (int i=0;i<4;++i)
        {
            g.bill(skyFlash[i],lightning[0].material.c_str());
            for (auto &a:skyFlash[i].front().vb)
            {
                a.uv.x=(a.uv.x*62+1+64*(i&1))/128.f;
                a.uv.y=(a.uv.y*62+1+64*(i>>1))/128.f;
            }
        }
    }
    void prepareIslands(Mesh &suspended)
    {
        islands.clear();
        for (auto &part:suspended)
        {
            V lo=v(FLT_MAX,FLT_MAX,FLT_MAX),hi=-lo;
            for (auto &a:part.vb)
            {
                V q=XMLoadFloat3(&a.p);
                lo=XMVectorMin(q,lo);
                hi=XMVectorMax(q,hi);
            }
            islands.emplace_back(Island{{},(lo+hi)*.5f,length3(hi-lo)*.5f});
            islands.back().model.push_back(std::move(part));
        }
    }
    bool visible(V delta,float r,float slope,float aspect) const
    {
        float z=dot3(delta,camera.forward);
        float h=max(0.f,z)*slope;
        return z>-r && abs(dot3(delta,camera.up))<h+(1+slope)*r &&
                       abs(dot3(delta,camera.right))<h*aspect+(1+slope*aspect)*r;
    }
    #include "dragoon_contacts.inl"
    void floatingField(View &g,int tick,float fov,float light,bool playing)
    {
        const float slope=tanf(.5f*fov);
        int index=0;
        for (auto &island:islands)
        {
            const V offset=islandOffset(index++,tick);
            if (visible(island.center+offset-camera.eye,island.radius,slope,g.aspect))
                g.draw(island.model,tr(offset),25,rgba(1,0,0,light));
        }
        for (int j=0;j<Battle::LooseCount;++j)
        {
            if (shatteredAt[j])
            {
                if (playing) meteorBurst(g,j,tick,slope);
                continue;
            }
            const auto [center,radius]=meteor(j,tick);
            if (!visible(center-camera.eye,1.4f*radius,slope,g.aspect)) continue;
            const float spin=tick*(.21f/60)+j;
            M world=scale(radius/2.64f)*rot(.57f*spin,spin,.19f*spin)*tr(center);
            g.draw(g.rock,world,0,XMVectorSplatOne(),true);
        }
    }

    // The two map prominence groups share the same cleared vent footprints
    // as the magma crown. The long column uses a separate packed alpha band.
    void eruption(View &g,V origin,int i,float angle,float age,float size)
    {
        const float unitScale=.031f*size;
        const auto &jet=prominences[1].p;
        const bool column=i%3==1 || i==8;
        if (column && age<jet.seconds)
        {
            float t=age/jet.seconds;
            float rise=ease(t/.27f)*(1-ease((t-.56f)/.44f));
            if (rise<.004f) return;
            // Titan uses .049 per effect unit. Reserve the top of the
            // clearance volume for the vent heat haze and drifting islands.
            // Low springs stay underneath the free camera and Sonic's feet.
            float height=min(i>=OuterVents ? 5.4f : 38.f,.049f*size*jet.size.y)*rise;
            float width=.049f*size*jet.size.x*(2.19f+.12f*sinf(age*12));
            V center=origin+v(0,height*.5f,0);
            V up=v(0,1,0),right=unit(XMVector3Cross(origin-camera.eye,up));
            M upright=M(right,up,XMVector3Cross(right,up),XMVectorSet(0,0,0,1))*tr(center);
            const float previous=g.shotTime;
            g.shotTime=age*1.32f;
            for (int j=1;j<=2;++j)
            {
                float sign=prominences[j].p.size.x<0 ? -1.f : 1.f;
                g.draw(tower,XMMatrixScaling(sign*width,height*.5f,1)*upright,
                       36,rgba(1,.82f,.52f,1.04f*ease(rise/.5f)));
                g.shotTime+=.47f;
            }
            g.shotTime=previous;
            for (int j=3;j<7;++j)
            {
                auto &ring=prominences[j].p;
                float phase=fmodf(age*1.46f/ring.seconds+.25f*j,1.f);
                float r=.049f*size*ring.size.x*(1.95f-.8f*phase);
                g.draw(spiral,XMMatrixScaling(r,abs(r),1)*rot(XM_PIDIV2-.06f,age*2+j,0)*
                       tr(origin+up*(height*phase)),7,rgba(1,.33f,.033f,.44f*rise*sinf(phase*XM_PI)));
            }
        }
        else if (!column && age<lavaArcs[0].p.seconds+.42f)
        {
            M basis=rot(0,angle*.73f,0)*tr(origin);
            for (int j=0;j<2;++j)
            {
                const auto &arc=lavaArcs[j].p;
                float t=sat((age-.09f*j)/arc.seconds);
                float heat=ease(t/.25f)*(1-ease((t-.52f)/.48f));
                if (heat>.01f)
                {
                    M shape=XMMatrixScaling(arc.size.x,arc.size.y*heat,arc.size.z);
                    g.draw(plumeArch,shape*tr(vec(arc.offset))*scale(unitScale)*basis,
                           7,rgba(1,.76f,.51f,.83f*heat));
                }
                const auto &crown=lavaArcs[2+j].p;
                float fall=sat((age-.31f-j*.09f)/crown.seconds);
                float burst=sinf(fall*XM_PI);
                if (burst<.01f) continue;
                M local=scale(unitScale)*basis;
                M shape=XMMatrixScaling(crown.size.x,crown.size.y*burst,crown.size.z);
                g.draw(fallCrown,shape*tr(vec(crown.offset))*local,7,rgba(1,.68f,.16f,burst));
                const auto &grain=lavaArcs[4+j].p;
                for (unsigned k=0;k<grain.count;++k)
                {
                    float a=angle+2.4f*k;
                    V drop=vec(grain.offset)+v(32*cosf(a)*fall,burst*(44+16*k),32*sinf(a)*fall);
                    sprite(g,spray,XMVector3TransformCoord(drop,local),grain.size.x*unitScale,
                           rgba(1,.48f,.21f,burst),a+t);
                }
            }
        }
    }

    void airborne(View &g,const Fight &f,float fov)
    {
        const int tick=f.tick;
        const float slope=tanf(.5f*fov);
        const float hush=f.finishing() ? (f.phase==Phase::Launch ? 1-ease(f.age/49.f) : 0) : 1;
        // The violet wall bolts are half-second events, each offset around
        // the cavern. Use one atlas cell per discharge, with a dim afterglow.
        const auto &bolt=lightning[0].p;
        for (int i=0;i<5 && hush>0;++i)
        {
            int clock=tick+1190-310-i*57;
            float t=(clock%238)/(60*bolt.seconds);
            if (t>=1) continue;
            int wave=clock/238;
            float a=-.36f+1.25664f*i+.43f*sinf((wave-5)*1.46f+i);
            V axis=v(sinf(a),0,-cosf(a));
            V at=axis*(-bolt.offset.z*.049f)+v(0,bolt.offset.y*.049f,0);
            if (!visible(at-camera.eye,80,slope,g.aspect)) continue;
            V right=v(cosf(a),0,sinf(a));
            M world=M(right,v(0,1,0),-axis,XMVectorSet(0,0,0,1))*tr(at);
            float pulse=hush*ease(t/.07f)*(1-ease((t-.16f)/.84f))*(.7f+.3f*cosf((t-.12f)*19));
            g.draw(skyFlash[(wave+i)%4],XMMatrixScaling(bolt.size.x*.0142f,bolt.size.y*.0134f,1)*world,
                   37,rgba(.52f,.33f,1,pulse));
            sprite(g,g.halo,at,36,rgba(.28f,.19f,.72f,pulse*.27f));
        }
        // Preserve the far/near warm cinder colours, relative sizes and
        // one-second cohorts. A periodic volume keeps them in world space
        // when the player turns, with no spawning on the edges of the view.
        for (int layer=0;layer<2;++layer)
        {
            auto &fx=cinders[layer];
            fx.reset();
            float span=layer ? fx.p.offset.z : 54.f;
            auto wrap=[&](float a){return a-2*span*floorf(a/(2*span)+.5f);};
            const Point eye=point(camera.eye);
            const float time=tick/60.f;
            for (int i=0;i<int(fx.p.count)*(layer ? 28 : 38);++i)
            {
                float phase=i*2.399963f;
                float cycle=time/fx.p.seconds+i*.618034f;
                float life=cycle-floorf(cycle);
                float drift=phase+time*1.89f;
                float x=span*1.1683f*i+time*.61f+1.11f*sinf(drift);
                float z=span*.71823f*i+.93f*cosf(.71f*drift);
                float y=span*1.9167f*i+time*(2.2f+.54f*(i%9))+.46f*sinf(phase+time);
                V d=v(wrap(x-eye.x),wrap(y-eye.y),wrap(z-eye.z));
                if (!visible(d,.5f,slope,g.aspect)) continue;
                float dist=length3(d);
                float fade=ease((dist-(layer ? 2:12))/(layer ? 3:9))*(1-ease((dist/span-.76f)/.24f));
                fade*=ease((XMVectorGetY(d)+eye.y+10)/3)*ease(life/.18f)*(1-ease((life-.59f)/.41f));
                if (fade<.02f) continue;
                float radius=fx.p.size.x*(.071f+.019f*(i%5))*sqrtf(fade);
                fx.puff(camera,camera.eye+d,radius,.65f*sinf(drift),1.3f+.53f*(i%4),(i+int(4*life))&3);
            }
            fx.submit(g,1.21f*(.42f+.58f*hush));
        }
    }
