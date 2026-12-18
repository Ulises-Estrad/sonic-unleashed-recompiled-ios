    // Parameters sampled from the original Sparkle groups, in archive order.
    struct Emitter
    {
        struct Params
        {
            unsigned count;
            float seconds;
            Point offset, size;
            float r,g,b,a;
        } p{};
        S material;
        Mesh batch;
        V tint(float weight=1) const { return rgba(p.r,p.g,p.b,p.a*weight); }
        float age(float ticks) const { return sat(ticks/(60.f*p.seconds)); }
        float radius() const { return p.size.x*.16f; } // diameter at the machine's .32 scale
        void read(File &file)
        {
            static_assert(sizeof(Params)==48);
            material=file.text();
            p=file.many<Params>(1).front();
            if (!p.count || p.count>64 || !(p.seconds>0 && p.seconds<=400000))
                throw runtime_error("Invalid Dragoon particle record");
        }
        // A single dynamic batch per material and emitter, including when
        // successive hits overlap. Draw once per frame so its upload stays valid.
        void reset()
        {
            if (batch.empty())
            {
                batch.emplace_back();
                batch[0].tex=material;
            }
            auto &part=batch.front();
            part.ib.clear();
            part.vb.clear();
        }
        void puff(const Camera &c,V center,float radius,float angle,float height=1,int cell=-1)
        {
            auto &part=batch.front();
            const V x=(c.right*cosf(angle)+c.up*sinf(angle))*radius;
            const V y=(c.up*cosf(angle)-c.right*sinf(angle))*(radius*height);
            const auto index=static_cast<unsigned short>(part.vb.size());
            for (int j=0;j<4;++j)
            {
                Vertex q{};
                const bool right=j==1 || j==2, top=j>=2;
                XMStoreFloat3(&q.p,center+(right ? x : -x)+(top ? y : -y));
                q.n={0,0,1};
                q.uv={right ? 1.f : 0.f,top ? 0.f : 1.f};
                if (cell>=0)
                {
                    // Keep the bilinear footprint inside its 64x64 atlas cell.
                    q.uv.x=(q.uv.x*63+.5f+64*(cell&1))/128.f;
                    q.uv.y=(q.uv.y*63+.5f+64*(cell>>1))/128.f;
                }
                part.vb.push_back(q);
            }
            for (int i:{0,1,2,0,2,3}) part.ib.push_back(static_cast<unsigned short>(index+i));
        }
        void submit(View &g,float weight,int mode=7)
        {
            auto &part=batch.front();
            part.size=int(part.ib.size());
            if (part.size && weight>.001f) g.draw(batch,XMMatrixIdentity(),mode,tint(weight));
        }
    };
    std::array<Emitter,1> bullets;
    std::array<Emitter,8> windUp, frost, iceFire, iceImpact;
    std::array<Emitter,25> muzzleFx;
    std::array<Emitter,6> hitFx;
    std::array<Emitter,12> iceBall;
    std::array<Emitter,7> prominences;
    std::array<Emitter,6> lavaArcs;
    std::array<Emitter,2> cinders;
    std::array<Emitter,1> lightning;
    void readEmitters(File &file)
    {
        auto group=[&](auto &items) {
            if (file.n()!=int(items.size())) throw runtime_error("Unexpected Dragoon emitter count");
            for (auto &e:items) e.read(file);
        };
        group(bullets);
        group(windUp);
        group(muzzleFx);
        group(hitFx);
        group(frost);
        group(iceBall);
        group(iceFire);
        group(iceImpact);
        group(prominences);
        group(lavaArcs);
        group(cinders);
        group(lightning);
        if (prominences[1].material!="ed/eff_boss_dg_promi00" ||
            lavaArcs[0].material!="eff_boss_dg_promi01" ||
            cinders[0].material!="ed/eff_com_meltblock_pt04_00" ||
            lightning[0].material!="ed/eff_com_thunder_03")
            throw runtime_error("Unrecognized Gaia environment emitters");
        if (bullets[0].material!="boss_egb_vulcan_bullet00" ||
            muzzleFx[16].material!="ed/eff_boss_egb_vulcan_muzzle00" ||
            hitFx[5].material!="ed/eff_em_chse_exp_fire01" ||
            iceBall[4].material!="boss_egb_ice_ball00")
            throw runtime_error("Unrecognized Egg Dragoon particle layout");
    }
