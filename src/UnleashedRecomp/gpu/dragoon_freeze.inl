    // The frost skin follows the deformed player, including the glove and
    // quill silhouettes. Leave both eye boards clear in the reverse shot.
    Mesh glaze,coldDust;
    void buildIce(View &g)
    {
        for (const auto &part:sonic.parts)
        {
            if (part.tex=="ed/chr_supersonic_eye_dif") continue;
            auto vertices=part.vb;
            auto indices=part.ib;
            g.part(glaze,part.tex,vertices,indices);
        }
    }
    void freezeEffects(View &g,const Fight &f)
    {
        const float t=float(f.age), split=max(0.f,t-Fight::Shatter);
        const float cracks=ease((t-Fight::Shatter+24)/21);
        const float melt=1-ease(split/26.f);
        if (melt<=0) return;
        const V center=vec(f.player), up=hero.up, right=hero.right, front=hero.forward;
        if (f.frozen())
        {
            size_t i=0;
            for (const auto &part:sonic.parts)
            {
                if (part.tex=="ed/chr_supersonic_eye_dif") continue;
                auto &coat=glaze[i++].vb;
                for (size_t j=0;j<coat.size();++j)
                {
                    const auto &base=part.vb[j];
                    V p=XMLoadFloat3(&base.p), n=unit(XMLoadFloat3(&base.n));
                    XMStoreFloat3(&coat[j].p,p+n*.007f);
                    coat[j].n=base.n;
                }
            }
            g.draw(glaze,XMMatrixIdentity(),26,rgba(ease(t/15),cracks,1,1));
        }

        // evil_damage_ice00 / 01 use the same loop mesh. Centre it on
        // the captured pose and expand the authored 2:2:4 scale to cover
        // the Super Sonic quills. The leading face remains translucent.
        const float growth=ease(t/12.f);
        const M basis(right,up,front,XMVectorSet(0,0,0,1));
        const V origin=center+up*.08f+front*.09f;
        if (growth>.002f && split<6)
        {
            const float width=3.96f*growth;
            const M shell=XMMatrixScaling(width,width*1.11f,width*1.88f)*
                          rot(.05f,.17f,-.08f)*basis*tr(origin);
            g.draw(crystal,shell,26,rgba(1,cracks,0,.57f*(1-ease(split/6))));
        }
        // Smaller deposits follow the rim, then spin away with the
        // shattering shell. Their origin stays fixed during damage recoil.
        for (int i=0;i<17;++i)
        {
            const float angle=i*2.39996f;
            const V out=up*cosf(angle)+right*sinf(angle);
            float grow=ease((t-3-i%6)/12.f);
            if (grow<.005f || (!split && i%2)) continue;
            const float fly=split*(.061f+.026f*(i%4));
            const float radius=i%2 ? .32f : .83f;
            const float scale=grow*melt*(.41f+.11f*(i%4));
            const V p=origin+out*(radius*grow+fly)+front*((.24f+.47f*fly)*sinf(4*angle))
                      +up*(.043f*split-.006f*split*split);
            const M piece=XMMatrixScaling(.92f*scale,scale*(i%2 ? 1.1f : 1.86f),1.47f*scale)*
                          rot(.36f*sinf(angle)+split*.14f,angle*3+split*.17f,-angle)*basis*tr(p);
            g.draw(crystal,piece,26,rgba(1,cracks,0,melt));
        }
        for (int i=0;i<4;++i)
        {
            const float a=i*XM_PIDIV2+.24f;
            float age=fmodf(t*.033f+i*.25f,1.f);
            const V p=origin+(right*cosf(a)+up*sinf(a))*(.68f+.61f*age)-up*age*.41f;
            sprite(g,exhaust,p,.51f+.69f*age,rgba(.36f,.77f,1.f,.26f*melt*sinf(age*XM_PI)),a);
        }
        const float pulse=t<Fight::Shatter ? 1-ease(t/14) : 1-ease(split/13);
        sprite(g,iceFlash,center+front*.49f,1.86f+pulse*.6f,rgba(.63f,1,1.41f,pulse),.17f*t);
        if (split>0)
            sprite(g,ripple,center,.44f+split*.156f,rgba(.49f,.83f,1.22f,melt));
        // Tiny flakes drift downward as the large chunks spin outwards.
        for (int i=0;i<25;i++)
        {
            const float a=i*2.39996f;
            float k=fmodf(t*.019f+i*.371f,1.f);
            V dir=right*cosf(a)+up*sinf(a);
            V p=center+dir*(.43f+.57f*k+.15f*(i%4)+split*.083f)+
                front*(.57f*sinf(a*5))-up*(k*k*.61f+.004f*split*split);
            sprite(g,i%4 ? coldDust : flakes,p,.083f+.037f*(i%5),
                   rgba(.46f,.86f,1.34f,melt*sinf(k*XM_PI)),a+t*.064f);
        }
    }
