    // Independent left and right contacts leave the live pose untouched.
    Mesh smear, strikeImages[2];
    void dashPunches(View &g,const Fight &f)
    {
        const float age=float(f.age);
        const auto next=std::upper_bound(Fight::Contacts.begin(),Fight::Contacts.end(),f.age);
        const int i=int(next-Fight::Contacts.begin())-1;
        if (i>=0 && next!=Fight::Contacts.end() && !g.sonic.authored.empty())
        {
            // Just one exposure of the actual left or right D21 contact.
            // Pin its striking hand to the receding armour at impact.
            const int last=Fight::Contacts[i];
            const float elapsed=age-last;
            const float fade=1-ease(elapsed/min(4.f,float(*next-last)));
            if (fade>.001f)
            {
                const int frame=Fight::contactPose(i);
                const M *pose=g.sonic.authored.data()+frame*g.sonic.N;
                auto &strikeImage=strikeImages[i&1];
                V wrist=pose[g.sonic.id.at(frame==Fight::LeftHit ? "Hand_L" : "Hand_R")].r[3];
                V line=vec(f.strikeDirection(i));
                V side=unit(XMVector3Cross(line,v(0,1,0)));
                V up=XMVector3Cross(side,line);
                const float bank=.35f*dot3(side,vec(f.direction));
                M body=scale(actorScale)*rot(0,0,bank)*M(side,up,-line,XMVectorSet(0,0,0,1));
                V goal=vec(f.stormTarget(i));
                V origin=goal-XMVector3TransformNormal(wrist,body)-line*(.16f*elapsed);
                M exposure=body*tr(origin);
                actorShadow(g,strikeImage,origin,true,fade,&exposure);
                g.draw(strikeImage,exposure,30,rgba(1,1,1,.97f*fade));
                sprite(g,g.spark,goal,.81f,rgba(1,.78f,.29f,fade),i*2.4f);
            }
        }
        // Sample subframes of the actual dash. Even a two-tick crossing
        // has distinct outgoing, passing and incoming segments.
        const float span=min(age-Fight::StormStart,4.1f);
        if (span<=0) return;
        constexpr int Samples=24;
        V path[Samples+1],normal[Samples+1];
        for (int j=0;j<=Samples;++j)
            path[j]=vec(f.dashPosition(age-span*j/Samples));
        for (int j=0;j<=Samples;++j)
        {
            V tangent=path[min(Samples,j+1)]-path[max(0,j-1)];
            V n=XMVector3Cross(tangent,camera.eye-path[j]);
            normal[j]=dot3(n,n)>.000001f ? unit(n) : camera.right;
            if (j && dot3(normal[j-1],normal[j])<0) normal[j]=-normal[j];
        }
        auto &trail=smear.front();
        auto &vertices=trail.vb;
        auto &indices=trail.ib;
        vertices.clear();
        indices.clear();
        auto ribbon=[&](float width,float opacity,V color) {
            const int first=int(vertices.size());
            for (int j=0;j<=Samples;++j)
            {
                const float t=float(j)/Samples;
                const float taper=sqrtf(1-t);
                for (int s:{-1,1})
                {
                    Vertex vertex{};
                    XMStoreFloat3(&vertex.p,path[j]+normal[j]*(width*taper*s));
                    XMStoreFloat3(&vertex.n,color);
                    vertex.uv={opacity*(1-t),float(s)};
                    vertices.push_back(vertex);
                }
                if (j) for (int index:{0,1,2,1,3,2})
                    indices.push_back(static_cast<unsigned short>(first+j*2-2+index));
            }
        };
        ribbon(.195f,.52f,v(1,.48f,.04f));
        ribbon(.046f,.90f,v(1,.91f,.56f));
        trail.size=int(indices.size());
        g.draw(smear,XMMatrixIdentity(),17);
        sprite(g,g.halo,path[0],.68f,rgba(1,.71f,.065f,.84f));
    }
