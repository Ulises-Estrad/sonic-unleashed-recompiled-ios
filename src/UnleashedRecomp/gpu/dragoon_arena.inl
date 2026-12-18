    // Reuse intact, textured stone formations from the descent. Build
    // the distant rim and low outcrops in a shared vertex buffer at load.
    void buildRim()
    {
        Part rim{};
        rim.tex=cliffs.front().tex;
        auto place=[&](int model,float angle,float distance,float extent,float height,bool hanging) {
            const Part &source=cliffs.at(model);
            float low=FLT_MAX, high=-FLT_MAX;
            V center=v();
            for (auto &a:source.vb)
            {
                center+=XMLoadFloat3(&a.p);
                low=min(low,a.p.y);
                high=max(high,a.p.y);
            }
            center=XMVectorSetY(center/float(source.vb.size()),hanging ? high : low);
            float radius=0;
            for (auto &a:source.vb)
                radius=max(radius,length3(XMVectorSetY(XMLoadFloat3(&a.p)-center,0)));
            const int base=int(rim.vb.size());
            if (rim.tex!=source.tex || radius<.01f || high<=low || base+source.vb.size()>65535)
                throw runtime_error("Invalid Dragoon rim geometry");
            float width=extent/radius;
            float vertical=height/(high-low);
            M turn=rot(0,angle*2.53f,0);
            M normal=XMMatrixScaling(1/width,1/vertical,1/width)*turn;
            float y=hanging ? height+36.f+.52f*distance : -10.7f;
            M world=tr(-center)*XMMatrixScaling(width,vertical,width)*turn*
                    tr(v(cosf(angle)*distance,y,sinf(angle)*distance));
            for (auto a:source.vb)
            {
                XMStoreFloat3(&a.p,XMVector3TransformCoord(XMLoadFloat3(&a.p),world));
                XMStoreFloat3(&a.n,unit(XMVector3TransformNormal(XMLoadFloat3(&a.n),normal)));
                rim.vb.push_back(a);
            }
            for (auto index:source.ib)
                rim.ib.push_back(static_cast<unsigned short>(base+index));
        };
        // Asymmetric chains continue through the centre of the field.
        // The tallest rock remains over six units below the flight floor.
        struct Reef { int model; float x,z,radius,height; };
        constexpr Reef rocks[]={
            {6,-20, 13,4.4f,6.1f},{7,-15, 16,1.8f,3.2f},{0,-24,  7,2.3f,4.2f},
            {4, -7, -4,3.3f,4.6f},{6, -4, -8,1.6f,2.8f},{7,  4, 10,2.9f,3.8f},
            {0, 15,-13,4.5f,6.4f},{4, 20,-10,2.1f,3.3f},{6, 23,  6,3.6f,4.7f},
            {7,-14,-23,3.9f,5.9f},{0, -9,-26,2.2f,3.6f},{4, 10, 25,4.1f,5.6f},
            {6,  0,-30,3.1f,4.3f},{7, 26, 17,3.3f,4.8f}
        };
        for (auto [model,x,z,r,h]:rocks)
            place(model,atan2f(z,x),hypotf(x,z),r,h,false);
        constexpr int shore[]={7,6,4,0,21,6,7,4,0,6,21};
        for (int i=0;i<11;++i)
            place(shore[i],.31f+.5712f*i+.13f*sinf(i*3.7f),47.f+3*(i%4),
                  7.f+1.25f*(i%5),6.2f+2.f*(i%3)+1.3f*sinf(i*2.37f),false);
        constexpr int ridge[]={35,31,9,16,20};
        for (int i=0;i<16;++i)
            place(ridge[i%5],i*.3927f+.065f*cosf(7.f*i),110.f+5*(i%4),
                  25.f+2*(i%5),19.f+3.4f*(i%4),false);
        constexpr int roof[]={1,3,10,12,50};
        for (int i=0;i<13;++i)
            place(roof[i%5],i*.4833f+.18f,103.f+6*(i%3),
                  28.f+4*(i%4),34.f+6*(i%4),true);
        rim.size=int(rim.ib.size());
        cliffs.push_back(std::move(rim));
    }
    // Group the static opaque stone by material after computing the
    // vent footprints and projected light depths.
    static void batchStone(Mesh &parts)
    {
        Mesh batches;
        for (const auto &part:parts)
        {
            if (batches.empty() || batches.back().tex!=part.tex ||
                batches.back().lit!=part.lit || batches.back().vb.size()+part.vb.size()>65535)
            {
                batches.emplace_back();
                batches.back().tex=part.tex;
                batches.back().lit=part.lit;
            }
            auto &batch=batches.back();
            const size_t base=batch.vb.size();
            batch.vb.insert(batch.vb.end(),part.vb.begin(),part.vb.end());
            for (auto index:part.ib) batch.ib.push_back(static_cast<unsigned short>(base+index));
            batch.size=int(batch.ib.size());
        }
        parts=std::move(batches);
    }
    struct Vent { float x=0,z=0,size=0; };
    static constexpr int OuterVents=14;
    static constexpr Vent pools[]={
        {-1,1,.37f},{10,-5,.4f},{-16,-11,.36f},{-8,9,.38f},
        {12,12,.34f},{-4,21,.4f},{4,-18,.39f},{-20,0,.31f}
    };
    std::array<Vent,OuterVents+std::size(pools)> ventSites{};
    void placeVents()
    {
        // Work from the final world vertices (including the hand-placed
        // shoreline). Give the entire animated footprint open lava, even
        // where an overhanging rock could cut off the plume from above.
        const float surface=mantle.front().vb.front().p.y;
        struct Bounds { float x0,x1,z0,z1; };
        vector<Bounds> stone;
        for (const auto &part:cliffs)
            for (size_t k=0;k+2<part.ib.size();k+=3)
            {
                const auto &a=part.vb[part.ib[k]].p;
                const auto &b=part.vb[part.ib[k+1]].p;
                const auto &c=part.vb[part.ib[k+2]].p;
                if (max({a.y,b.y,c.y})<surface || min({a.y,b.y,c.y})>surface+41.f) continue;
                Bounds box{min({a.x,b.x,c.x}),max({a.x,b.x,c.x}),
                           min({a.z,b.z,c.z}),max({a.z,b.z,c.z})};
                if (box.x0<100 && box.x1>-100 && box.z0<100 && box.z1>-100)
                    stone.push_back(box);
            }
        const auto clear=[&](float x,float z,float size) {
            // The largest quad is a 20 x 20 glow. Include its corners,
            // the sideways vapour drift and the landing arc of each drop.
            const float radius=15.f*size;
            for (const auto &s:ventSites)
                if (s.size && hypotf(s.x-x,s.z-z)<15.f*(s.size+size)) return false;
            for (const auto &b:stone)
            {
                const float dx=clamp(x,b.x0,b.x1)-x;
                const float dz=clamp(z,b.z0,b.z1)-z;
                if (dx*dx+dz*dz<radius*radius) return false;
            }
            return true;
        };
        // Search once at load. Prefer a nearby pocket of the same size
        // to shrinking the effect. Never spawn through solid ground.
        ventSites={};
        for (int i=0;i<OuterVents;++i)
        {
            const float a=.4488f*i+.17f*sinf(i*4.17f);
            const float r=39.f+5.f*((i*7)%6);
            auto &site=ventSites[i];
            for (int j=0;j<6 && !site.size;++j)
                for (int k=0;k<132;++k)
                {
                    const float dist=3.6f*sqrtf(float(k));
                    const float x=cosf(a)*r+dist*cosf(a+k*2.39996f);
                    const float z=sinf(a)*r+dist*sinf(a+k*2.39996f);
                    const float size=(.66f+.17f*(i%5))*(1-.134f*j);
                    const float range=hypotf(x,z);
                    if (range<max(34.f,Fight::ArenaRadius+8.f*size) || range>79.f ||
                        !clear(x,z,size)) continue;
                    site={x,z,size};
                    break;
                }
        }
        for (int i=OuterVents;i<int(ventSites.size());++i)
        {
            const auto &pool=pools[i-OuterVents];
            auto &site=ventSites[i];
            for (int j=0;j<4 && !site.size;++j)
                for (int k=0;k<65;++k)
                {
                    const float dist=.94f*sqrtf(float(k));
                    const float x=pool.x+dist*cosf(k*2.39996f);
                    const float z=pool.z+dist*sinf(k*2.39996f);
                    const float size=pool.size*(1-.12f*j);
                    if (hypotf(x,z)>26.f || !clear(x,z,size)) continue;
                    site={x,z,size};
                    break;
                }
        }
    }
    void vents(View &g,int tick)
    {
        // A vent glows under the crust, breaks the surface, then sheds
        // droplets on ballistic arcs. Fixed sites keep the plumes in the
        // same positions in the entrance, manual camera and wide shot.
        const float time=float(tick)/60;
        const float lava=mantle.front().vb.front().p.y;
        for (int i=0;i<int(ventSites.size());++i)
        {
            const auto [x,z,size]=ventSites[i];
            if (!size) continue;
            const float a=atan2f(z,x);
            const V origin=v(x,lava+.04f,z);
            if (dot3(origin-camera.eye,camera.forward)<-9.f) continue;
            const float age=fmodf(time+1.73f*i,4.2f+.42f*(i%6));
            const bool low=i>=OuterVents;
            if (age>3.9f && !low) continue;
            const float power=ease(age/.66f)*(1-ease((age-1.07f)/1.62f));
            const float simmer=low ? .32f+.045f*sinf(time*4.6f+i) : 0;
            const float heat=simmer+(1-simmer)*ease(age/.39f)*(1-ease((age-1.37f)/1.82f));
            g.draw(g.halo,scale((6+4*power)*size)*rot(XM_PIDIV2,0,a)*tr(origin),
                   7,rgba(1,.49f,.06f,heat*.56f));
            if (age>3.9f) continue;
            eruption(g,origin,i,a,age,size);
            if (power>.01f)
            {
                float radius=(1.8f+age)*size;
                g.draw(fallCrown,XMMatrixScaling(radius,(2.5f+.91f*(i%3))*size*power,radius)*
                       scale(1/159.f)*rot(0,a+age,0)*tr(v(x,lava-.025f,z)),7,rgba(1,.68f,.12f,power));
                sprite(g,g.halo,origin+v(0,size*power,0),size*6.f,rgba(1,.35f,.02f,power*.36f));
                for (int j=0;j<7;++j)
                {
                    const float t=age-.36f-.139f*j;
                    const float altitude=t*((10.f+1.42f*(j%4))*size-10*t);
                    if (t<=0 || altitude<=0) continue;
                    const float az=a+2.4f*j;
                    const V drop=origin+v(cosf(az)*2.8f*t,altitude,sinf(az)*2.8f*t);
                    sprite(g,g.finishDust,drop,.43f+.11f*(j%3),rgba(1,.68f,.15f,power),az);
                }
            }
            if (age>.78f)
            {
                float u=(age-.78f)/3.12f;
                const float mist=size*(low ? .65f : 1.f);
                const V drift=v(u*2.5f*mist,1.f+u*7*mist,cosf(a)*u*mist);
                g.draw(ventSmoke,scale((4+u*4.5f)*mist)*rot(0,0,a+.31f*u)*camera.screen*tr(origin+drift),
                       35,rgba(.55f,.245f,.145f,sinf(u*XM_PI)*.36f));
            }
        }
    }
