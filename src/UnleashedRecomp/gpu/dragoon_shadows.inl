    // Project into the light space of Egg Dragoon's Direct01.light.
    // Its origin is the lava plane. One texel represents a world-space
    // footprint regardless of the current camera, viewport or MSAA count.
    struct ShadowField
    {
        static constexpr float SlopeX=.29245f/.94034f, SlopeZ=.17387f/.94034f;
        struct Sample { float x,z,h; };
        int width=0;
        float x0=0,z0=0,step=1,perUnit=1,surface=0;
        vector<float> depth,coverage,scratch;
        vector<Sample> projected;
        Mesh surfaceMesh;
        void begin(int n,float cx,float cz,float span,float y)
        {
            width=n;
            step=span/n;
            perUnit=n/span;
            x0=cx-span*.5f;
            z0=cz-span*.5f;
            surface=y;
            depth.assign(n*n,0.f);
        }
        Sample project(const XMFLOAT3 &p) const
        {
            const float h=p.y-surface;
            return {(p.x+h*SlopeX-x0)*perUnit-.5f,(p.z+h*SlopeZ-z0)*perUnit-.5f,h};
        }
        void triangle(Sample a,Sample b,Sample c)
        {
            if (max({a.h,b.h,c.h})<=0) return;
            // Most small pieces of the skin do not cross a texel centre.
            // Reject them on the first axis before setting up the edges.
            const float xMin=max(0.f,min({a.x,b.x,c.x}));
            const float xMax=min(float(width-1),max({a.x,b.x,c.x}));
            const int left=int(xMin)+(int(xMin)<xMin);
            if (left>xMax) return;
            const float zMin=max(0.f,min({a.z,b.z,c.z}));
            const float zMax=min(float(width-1),max({a.z,b.z,c.z}));
            const int top=int(zMin)+(int(zMin)<zMin);
            if (top>zMax) return;
            const int right=int(xMax),bottom=int(zMax);
            const float bx=b.x-a.x,bz=b.z-a.z,cx=c.x-a.x,cz=c.z-a.z;
            const float det=bx*cz-cx*bz;
            if (abs(det)<1e-7f) return;
            const float inv=1/det;
            for (int z=top;z<=bottom;++z)
                for (int x=left;x<=right;++x)
                {
                    const float u=((x-a.x)*cz-(z-a.z)*cx)*inv;
                    const float v=((z-a.z)*bx-(x-a.x)*bz)*inv;
                    if (min(u,v)<0 || u+v>1) continue;
                    auto &sample=depth[z*width+x];
                    sample=max(sample,a.h+u*(b.h-a.h)+v*(c.h-a.h));
                }
        }
        void cast(const Mesh &mesh,const M *world=nullptr,int layer=-1)
        {
            for (const auto &part:mesh)
            {
                projected.resize(part.vb.size());
                for (size_t i=0;i<part.vb.size();++i)
                {
                    auto p=part.vb[i].p;
                    if (world) XMStoreFloat3(&p,XMVector3TransformCoord(XMLoadFloat3(&p),*world));
                    projected[i]=project(p);
                }
                for (size_t i=2;i<part.ib.size();i+=3)
                {
                    const auto a=projected[part.ib[i-2]], b=projected[part.ib[i-1]], c=projected[part.ib[i]];
                    if (layer>=0 && (min({a.h,b.h,c.h})>55.f)!=layer) continue;
                    triangle(a,b,c);
                }
            }
        }
        // Blur the union of the silhouettes, never individual triangles.
        // Mechanical parts, fingers and spines can overlap without stacking
        // alpha. Preserve the unfiltered depth for rock self-shadowing.
        void soften(int radius)
        {
            const int n=width;
            coverage.resize(n*n);
            scratch.resize(n*n);
            for (int i=0;i<n*n;++i) coverage[i]=depth[i]>0 ? 1.f : 0.f;
            const float scale=1.f/(radius*2+1);
            for (int pass=0;pass<4;++pass)
            {
                for (int j=0;j<n;++j)
                {
                    float sum=0;
                    for (int i=-radius;i<n;++i)
                    {
                        if (i+radius<n) sum+=coverage[j*n+i+radius];
                        if (i>radius) sum-=coverage[j*n+i-radius-1];
                        if (i>=0) scratch[i*n+j]=sat(sum*scale);
                    }
                }
                coverage.swap(scratch);
            }
        }
        // Non-uniform scale has already been removed from the animated
        // normals. Carry visibility in their length on the CPU-skinned
        // meshes. The surface shader normalizes the direction separately.
        void shade(Mesh &mesh) const
        {
            for (auto &part:mesh) for (auto &vertex:part.vb)
            {
                const auto q=project(vertex.p);
                if (q.x<0 || q.z<0 || q.x>=width-1 || q.z>=width-1) continue;
                const int x=int(q.x),z=int(q.z);
                const int i=z*width+x;
                const float bias=1.35f*step;
                auto covered=[&](int index){return sat((depth[index]-q.h-bias)*(.5f*perUnit));};
                auto blend=[](float a,float b,float t){return a+(b-a)*t;};
                const float a=blend(covered(i),covered(i+1),q.x-x);
                const float b=blend(covered(i+width),covered(i+width+1),q.x-x);
                const float blocked=blend(a,b,q.z-z);
                XMStoreFloat3(&vertex.n,XMLoadFloat3(&vertex.n)*(1+blocked));
            }
        }
        void buildReceiver()
        {
            const int n=width;
            if (surfaceMesh.empty())
            {
                surfaceMesh.resize(1);
                surfaceMesh.front().tex="white";
            }
            auto &part=surfaceMesh.front();
            part.vb.resize(n*n);
            part.ib.clear();
            for (int j=0;j<n;++j)
                for (int i=0;i<n;++i)
                {
                    const int k=j*n+i;
                    auto &p=part.vb[k];
                    p.p={x0+(i+.5f)*step,surface+.026f,z0+(j+.5f)*step};
                    p.n={0,1,0};
                    p.uv={coverage[k],0};
                    if (!i || !j || max({coverage[k],coverage[k-1],coverage[k-n],coverage[k-n-1]})<.002f) continue;
                    for (int index:{k-n-1,k-n,k,k-n-1,k,k-1})
                        part.ib.push_back(static_cast<unsigned short>(index));
                }
            part.size=int(part.ib.size());
        }
        void submit(View &g,float opacity)
        {
            buildReceiver();
            if (surfaceMesh.front().size) g.draw(surfaceMesh,XMMatrixIdentity(),32,rgba(.095f,.021f,.033f,opacity));
        }
    };
    ShadowField hullShadow,playerShadow;
    Mesh lavaShade;
    void terrainShadows(View &g)
    {
        constexpr int resolution=1024;
        const float surface=mantle.front().vb.front().p.y;
        vector<unsigned> pixels(resolution*resolution);
        ShadowField field;
        for (bool ceiling:{false,true})
        {
            field.begin(resolution,0,0,320.f,surface);
            field.cast(cliffs,nullptr,ceiling);
            field.soften(ceiling ? 13 : 3);
            for (size_t i=0;i<pixels.size();++i)
            {
                const unsigned height=unsigned(255*sat(field.depth[i]/(ceiling ? 300.f : 64.f))+.5f);
                const unsigned shade=unsigned(255*field.coverage[i]+.5f);
                pixels[i]|=(height | (shade<<16))<<(ceiling ? 8 : 0);
            }
        }
        g.uploadTexture("ed/terrain_shadows",resolution,resolution,pixels);
        // The original magma shader has no input for our additional
        // formations. Bake their light-space footprints once. Stop short
        // of the map edges and leave the glow in the molten areas visible.
        constexpr int n=240;
        field.begin(n,0,0,n*4.f*320/resolution,surface);
        field.coverage.resize(n*n);
        for (int y=0;y<n;++y) for (int x=0;x<n;++x)
        {
            constexpr int border=(resolution-n*4)/2;
            float coverage=0;
            for (int j=0;j<4;++j) for (int i=0;i<4;++i)
            {
                const unsigned p=pixels[(border+4*y+j)*resolution+border+4*x+i];
                coverage+=.31f*((p>>16)&255)+.13f*(p>>24);
            }
            field.coverage[y*n+x]=coverage/(16*255);
        }
        field.buildReceiver();
        lavaShade=std::move(field.surfaceMesh);
    }
    void actorShadow(View &g,Mesh &mesh,V center,bool player,float weight=1,const M *world=nullptr,
                     bool nativePlayer=false)
    {
        // The actual animated skins cast onto the receiving surface.
        // At the end of a launch the machine passes beyond the lava mesh.
        const float surface=mantle.front().vb.front().p.y;
        const float h=XMVectorGetY(center)-surface;
        const float x=XMVectorGetX(center)+h*ShadowField::SlopeX;
        const float z=XMVectorGetZ(center)+h*ShadowField::SlopeZ;
        const V to=v(x,surface,z)-camera.eye;
        const float radius=player ? 2.7f : 10.5f;
        if (h< -radius || hypotf(x,z)>155) return;
        const float depth=dot3(to,camera.forward);
        const float halfHeight=max(0.f,depth)*tanf(XMConvertToRadians(camera.fov*.5f))*max(1.f,(16.f/9)/g.aspect);
        const bool inFrame=depth>-radius && abs(dot3(to,camera.up))<=halfHeight+2*radius &&
                           abs(dot3(to,camera.right))<=halfHeight*g.aspect+2*radius;
        // The guest already shades Sonic on the GPU. A second skin on
        // the CPU is only needed for a visible receiver or his frost.
        if (!inFrame && (world || nativePlayer)) return;
        if (nativePlayer) sonic.deform(g.sonic);
        auto &field=player ? playerShadow : hullShadow;
        field.begin(player ? 64 : 96,x,z,2*radius,surface);
        field.cast(mesh,world);
        if (!world && !nativePlayer) field.shade(mesh);
        if (!inFrame) return;
        field.soften(h<8 ? 1 : 2);
        const float fade=1-ease((length3(to)-64.f)/70.f);
        field.submit(g,weight*fade*(.74f-.16f*ease(h/28.f)));
    }
