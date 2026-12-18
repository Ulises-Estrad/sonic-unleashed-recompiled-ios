    // Sample the animated drill on the fixed battle clock. The world-space
    // path must survive the hit, a change of camera or a missed render frame.
    V drillTip()
    {
        return machine.pos("DrillBody")+jointAxis("DrillBody",0)*DrillLength;
    }
    struct SwipeSample { V root{},tip{}; int tick=-1; };
    static constexpr int TrailTicks=19;
    std::array<SwipeSample,TrailTicks+1> swipePath{};
    Mesh swipeRibbon;

    void sampleSwipe(const Fight &f)
    {
        const int age=f.swipeAge();
        if (age<-11 || age>(f.open() ? 2 : 15)) return;
        if (age==-11) swipePath={};
        poseMachine(f);
        swipePath[f.tick%swipePath.size()]={machine.pos("DrillBody"),drillTip(),f.tick};
    }
    float sweepPower(const Fight &f) const
    {
        const float t=float(f.swipeAge());
        return ease((t+Fight::SwipeContact)/19.f)*(1-ease(t/(f.open() ? 9.f : 26.f)));
    }
    void swipeEffects(View &g,const Fight &f)
    {
        const int age=f.swipeAge();
        if (age < -Fight::SwipeContact || age>15+TrailTicks) return;
        const float power=sweepPower(f), tick=float(f.tick);
        if (power>0)
        {
            const V root=machine.pos("DrillBody");
            const M rod(jointAxis("DrillBody",1),jointAxis("DrillBody",2),
                        jointAxis("DrillBody",0),XMVectorSet(0,0,0,1));
            const M barrel=scale(.32f)*rot(0,0,tick*.23f)*rod*tr(root);
            g.draw(drillAura,barrel,7,rgba(.42f,.62f,1,power*.74f));
            g.draw(thunder,barrel,7,rgba(.71f,.43f,1,power));
            sprite(g,electric,root,1.7f,rgba(.58f,.36f,1,power),tick*.39f);
            const float width=.11f*power;
            if (width>.005f) arc(g,machine.pos("Elbow_L"),root,width,tick*.73f);
        }
        if (age<-10) return;

        // Sweep the native slash texture along the cutting edge. The broad
        // translucent wake and the two broken arcs are left behind the tip,
        // so turning the camera cannot drag the strike back across Sonic.
        vector<Vertex> vertices;
        vector<unsigned short> indices;
        vertices.reserve(6*(TrailTicks+1));
        indices.reserve(30*TrailTicks);
        const int last=f.open() ? 2 : 15;
        V prev=v(), spark=v();
        bool first=true;
        for (int i=TrailTicks;i>=0;--i)
        {
            const int t=age-i;
            if (t < -11 || t>last || f.tick<i) continue;
            const auto &sample=swipePath[(f.tick-i)%swipePath.size()];
            if (sample.tick!=f.tick-i) continue;
            const float fade=(1-ease(i/float(TrailTicks)))*ease((t+11)/6.f)*
                             (1-ease((t-5)/10.f));
            const V p=sample.tip, axis=unit(sample.tip-sample.root);
            const V bolt=p+camera.up*(.19f*sinf(2.29f*t+tick*.46f))+
                              camera.right*(.12f*cosf(4.73f*t-tick*.3f));
            const int base=int(vertices.size());
            auto add=[&](float offset,float alpha,V color) {
                Vertex a{};
                XMStoreFloat3(&a.p,p+axis*offset);
                XMStoreFloat3(&a.n,color);
                a.uv={alpha*fade,0};
                vertices.push_back(a);
            };
            add(-3.25f,0,v(.19f,.08f,.84f));
            add(-1.1f,.20f,v(.30f,.16f,1));
            add(-.27f,.61f,v(.46f,.28f,1));
            add(0,.93f,v(.80f,.89f,1));
            add(.16f,.53f,v(.34f,.51f,1));
            add(.58f,0,v(.15f,.28f,1));
            if (!first)
            {
                for (int j=0;j<5;++j)
                    for (int k:{-6,0,-5,-5,0,1}) indices.push_back(static_cast<unsigned short>(base+j+k));
                if (fade>.015f)
                {
                    const V stroke=bolt-spark;
                    const M along=XMMatrixScaling(.27f,length3(stroke)*.1f,.27f)*
                                  aim(v(0,1,0),stroke,1)*tr(spark);
                    g.draw(slash,along,7,rgba(.52f,.61f,1,.87f*fade));
                    g.beam(spark,bolt,.12f*fade,rgba(.37f,.24f,1,.82f*fade),7);
                    g.beam(spark,bolt,.054f*fade,rgba(.8f,.95f,1,fade),7);
                    if (!(t%3))
                    {
                        sprite(g,drillFlash,p,.53f,rgba(.64f,.72f,1,fade),t*.83f);
                        // Fork back into the wake as charge separates from
                        // the arm. Dim both the core and fringe as it cools.
                        const float sign=(t%2) ? -.54f : .84f;
                        const V branch=unit(XMVector3Cross(axis,p-prev))*sign-axis*.64f;
                        V step=bolt;
                        for (int j=1;j<=5;++j)
                        {
                            const float u=j*.2f;
                            const float phase=t*3.21f+tick*.54f+j*2.46f;
                            const V next=bolt+branch*u+camera.right*(sinf(phase)*.27f)+
                                         camera.up*(cosf(phase*1.3f)*.18f);
                            const float glow=fade*(1-.57f*u);
                            g.beam(step,next,.077f,rgba(.28f,.22f,1,.84f*glow),7);
                            g.beam(step,next,.034f,rgba(.7f,.94f,1,glow),7);
                            step=next;
                        }
                    }
                    if (!i)
                    {
                        const V tangent=p-prev;
                        sprite(g,g.halo,p,1.47f,rgba(.39f,.57f,1,.53f*fade));
                        arc(g,p,p-tangent*1.4f,.075f*fade,tick*.62f);
                    }
                }
            }
            spark=bolt;
            prev=p;
            first=false;
        }
        if (!indices.empty())
        {
            swipeRibbon.clear();
            g.part(swipeRibbon,"white",vertices,indices);
            g.draw(swipeRibbon,XMMatrixIdentity(),17);
        }
    }
