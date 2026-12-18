    // Scene members. The emitter sets follow the game's vulcan_chage,
    // vulcan_muzzle, vulcan_bullet and vulcan_imp particle groups.
    void burstEffects(View &g,const Fight &f)
    {
        const V mouth=vec(gun);
        const float tick=float(f.tick);
        if (f.phase==Phase::Cannons)
        {
            const V base=machine.pos("MachineGun"), center=machine.pos("GunGuideCenter");
            const M nozzle=axes(unit(center-base));
            const int elapsed=f.age-Fight::FirstFire;
            const int period=f.shotGap()*Fight::Barrels;
            const int until=-elapsed;
            const int buildup=36;
            if (until>=0 && until<=buildup)
            {
                const float u=ease(1-until/float(buildup));
                const M ring=scale(.32f*windUp[1].p.size.x)*rot(0,0,-tick*.25f)*nozzle*tr(base);
                const V glow=base+nozzle.r[2]*(windUp[2].p.offset.z*.32f);
                windUp[2].reset();
                windUp[2].puff(camera,glow,.53f*windUp[2].radius()*u,tick*.11f);
                windUp[2].submit(g,u*.65f);
                g.draw(muzzleRing,scale(windUp[7].p.size.x*.32f*u)*aim(v(0,1,0),nozzle.r[2],1)*
                       tr(center),7,windUp[7].tint(u));
                g.draw(gunAura,ring,7,rgba(1,.84f,.48f,.67f*u));
                g.draw(gunSparks,ring,7,rgba(1.5f,1.27f,1,u));
                sprite(g,chargeCircle,center,1.44f-.65f*u,rgba(1.5f,.71f,.27f,.88f*u),tick*.14f);
                for (int i=0;i<6;++i)
                {
                    const V rim=machine.pos(sockets[i]);
                    const V dir=unit(center-rim);
                    const V particle=rim-dir*((1-u)*.86f);
                    g.draw(chargeLine,scale(.055f+.03f*u)*aim(v(0,1,0),dir,1)*tr(particle),7,
                           rgba(1.53f,.67f,.21f,u*(1-u)*2));
                }
            }
            if (f.fired<f.shotCount())
            {
                const int next=f.fireTick(f.fired);
                const float u=ease(1-(next-f.age)/float(f.fired ? f.shotGap() : 19));
                if (u>0)
                {
                    const V nextTip=machine.pos(sockets[f.fired%Fight::Barrels]);
                    sprite(g,light,nextTip,.19f+.43f*u,rgba(1.7f,.67f,.09f,u));
                    sprite(g,pellet,nextTip,.22f*u,rgba(1.4f,.97f,.58f,u),-tick*.17f);
                }
            }
            // Vent both sides on completion of each full cylinder.
            const int last=elapsed-(Fight::Barrels-1)*f.shotGap();
            const int ventAge=f.age>=f.lastFire() ? f.age-f.lastFire() : last%period;
            if (ventAge>=0 && ventAge<44) vent(g,float(ventAge));
            if (f.fire)
            {
                // Follow the firing socket as the six-way assembly spins.
                // The projectile itself has already detached into world space.
                const float t=muzzleFx[0].age(float(5-f.fire));
                const M face=rot(0,0,.39f*f.fired)*nozzle;
                // All 17 short flashes use one billboard material. The source
                // offsets are relative to the firing barrel, never the hub.
                auto &flash=muzzleFx[0];
                flash.reset();
                for (int i=0;i<17;++i)
                {
                    const auto &e=muzzleFx[i];
                    const V at=mouth+XMVector3TransformNormal(vec(e.p.offset)*.32f,face);
                    flash.puff(camera,at,e.radius()*(1-.44f*t),tick*.41f+i*.59f);
                }
                flash.submit(g,.80f*(1-t));
                sprite(g,light,mouth,.81f,rgba(1.36f,.70f,.27f,.79f*(1-t)));
                for (unsigned i=0;i<muzzleFx[22].p.count;++i)
                {
                    const float a=i*XM_2PI/muzzleFx[22].p.count+.41f*f.fired;
                    const V side=nozzle.r[0]*cosf(a)+nozzle.r[1]*sinf(a);
                    const M slashSize=XMMatrixScalingFromVector(vec(muzzleFx[22].p.size)*.24f);
                    g.draw(gunSlash,slashSize*rot(.44f,0,a)*nozzle*tr(mouth),7,
                           rgba(1.06f,.77f,.57f,.64f*(1-t)));
                    g.draw(gunSmoke,scale(.11f+.16f*t)*rot(0,a,t)*nozzle*
                           tr(mouth+side*(.14f+.49f*t)),27,rgba(.66f,.53f,.45f,.36f*(1-t)));
                }
            }
        }
        for (const auto &shot:f.shots)
        {
            if (!shot.life || shot.ice) continue;
            const V head=vec(shot.position);
            if (dot3(head-camera.eye,camera.forward)<.48f) continue;
            // Both original luminous strips extend behind the nose along -Z.
            // Grow them out of the barrel instead of drawing through the arm.
            const float length=min(.88f,length3(head-vec(shot.source))*.25f);
            if (length>0)
            {
                // Keep the root inside the opening on the source model.
                // A small perspective allowance keeps the far shots visible.
                const float width=bullets[0].p.size.x*(.32f+.13f*ease((length3(head-vec(shot.source))-1.f)/6.f));
                M m=XMMatrixScaling(width,width,length)*rot(0,0,tick*.32f)*
                    axes(unit(vec(shot.velocity)))*tr(head);
                g.draw(vulcan,m,7,bullets[0].tint(.93f));
            }
        }
        // vulcan_imp00 spawns two spark sizes, five clouds, five fire
        // sprites and two short-lived sets of radial streaks per impact.
        for (int i=2;i<6;++i) hitFx[i].reset();
        for (const auto &burst:f.bursts)
        {
            if (!burst.life) continue;
            const V at=vec(burst.position), axis=vec(burst.direction);
            const float ticks=float(Fight::ImpactTicks-burst.life);
            const float t=hitFx[0].age(ticks);
            const float seed=burst.position.x*1.41f+burst.position.z*.68f;
            if (t<1)
            {
                sprite(g,light,at,1.03f*(1-t),rgba(1.47f,.81f,.35f,1-t));
                for (unsigned i=0;i<hitFx[0].p.count;++i)
                {
                    const float a=seed+XM_2PI*i/hitFx[0].p.count;
                    const V dir=camera.right*cosf(a)+camera.up*sinf(a);
                    const M line=aim(v(0,1,0),dir-axis*.38f,1)*tr(at+dir*(.32f*t));
                    g.draw(gunSlash,scale(hitFx[0].p.size.x*.26f)*line,7,hitFx[0].tint(1-t));
                    g.draw(ptLine,scale(hitFx[1].p.size.x*.59f)*line,7,hitFx[1].tint(1-t));
                }
            }
            for (int m=2;m<6;++m)
            {
                auto &e=hitFx[m];
                const float u=e.age(ticks);
                if (u>=1) continue;
                for (unsigned i=0;i<e.p.count;++i)
                {
                    const float a=seed+i*2.4f+m*.67f;
                    const V dir=camera.right*cosf(a)+camera.up*sinf(a);
                    const bool spark=(m==2 || m==4);
                    const float scatter=spark ? .78f+.35f*(i%5) : .54f;
                    const V p=at+dir*(scatter*(.09f+u))-axis*(u*.35f)+v(0,(spark ? -.96f : .57f)*u*u,0);
                    const float growth=spark ? 1-u : (1.2f+3.8f*ease(u*3))*(1-ease(u));
                    e.puff(camera,p,e.radius()*growth,a+u);
                }
            }
        }
        hitFx[3].submit(g,.46f,27);
        hitFx[5].submit(g,.83f);
        hitFx[2].submit(g,.98f);
        hitFx[4].submit(g,.85f);
    }

    void vent(View &g,float elapsed)
    {
        for (int side:{-1,1})
        {
            const V at=machine.pos(side<0 ? "SideBurner_R" : "SideBurner_L");
            const V out=jointAxis("Belly1",0)*float(side);
            for (int k=0;k<6;++k)
            {
                const float t=(elapsed-k*2.f)/34.f;
                if (t<0 || t>=1) continue;
                const float u=1-(1-t)*(1-t), a=side*(k*1.55f+t);
                V p=at+out*(u*(1.87f+.15f*k))+v(0,t*t*1.69f+.15f*sinf(a*2),0);
                const float opacity=ease(t*8)*(1-ease(t));
                const M bill=XMMatrixScaling(.42f+.88f*t,.64f+.96f*t,1)*rot(0,0,a)*camera.screen;
                g.draw(k%2 ? steam : ventSmoke,bill*tr(p),27,rgba(.92f,.91f,1,.91f*opacity));
            }
        }
    }
    void iceEffects(View &g,const Fight &f)
    {
        const bool charging=f.phase==Phase::IceCharge;
        const bool firing=f.phase==Phase::IceFlight;
        if (!charging && !firing && !((f.phase==Phase::Drill || f.phase==Phase::IceReset) && f.age<36))
            return;
        const float tick=float(f.tick);
        const V mouth=vec(gun);
        if (charging || firing)
        {
            const float t=charging ? float(f.age)/Fight::ChargeTicks : 1;
            const float u=charging ? ease((t-.21f)*1.55f) : 1-ease(f.age/9.f);
            // Ice collects along the opened fins while the torso turns.
            const float frostWeight=charging ? ease((t-.17f)*2.7f) : 1-ease(f.age/7.f);
            if (frostWeight>0)
            {
                int i=0;
                for (const char *fin:{"MachineGunFinA1","MachineGunFinB1","MachineGunFinC1",
                                      "MachineGunFinD1","MachineGunFinE1","MachineGunFinF1"})
                {
                    V at=machine.pos(fin);
                    sprite(g,coldLight,at,.47f+.16f*sinf(tick*.18f+i),rgba(.16f,.72f,1.35f,.74f*frostWeight));
                    const V end=mix(at,mouth,.5f+.46f*sinf(i*2.1f+tick*.13f));
                    sprite(g,flakes,end,.25f,rgba(.44f,.88f,1.45f,frostWeight),tick*.17f+i);
                    ++i;
                }
            }
            const V base=machine.pos("MachineGun");
            const M tube=axes(unit(mouth-base));
            const M layer=scale(.32f)*rot(0,0,tick*.18f)*tube*tr(base);
            g.draw(iceCone,layer,7,rgba(.36f,.83f,1.28f,u*.72f));
            g.draw(iceGlow,layer,7,rgba(.56f,.94f,1.36f,u));
            g.draw(iceMist,scale(.22f)*rot(0,tick*.048f,0)*tr(mouth),7,rgba(.44f,.76f,1,u*.55f));
            g.draw(iceRing,scale(.23f+u*.38f)*rot(0,0,tick*.13f)*tube*tr(mouth),7,rgba(.61f,.91f,1.32f,u));
            for (int i=0;i<2;++i)
            {
                float p=fmodf(t*2.45f+.5f*i,1.f);
                g.draw(iceLines,scale(.13f+.36f*(1-p))*rot(0,0,-tick*.15f+i)*tube*
                       tr(mouth+tube.r[2]*(1-p)),7,rgba(.28f,.83f,1.28f,sinf(XM_PI*p)*u));
            }
            for (int i=0;i<19;++i)
            {
                const float p=fmodf(t*3.2f+i*.618f,1.f), a=i*2.4f+tick*.079f;
                const V ring=tube.r[0]*cosf(a)+tube.r[1]*sinf(a);
                V pt=mouth+(ring*3.05f+tube.r[2]*1.5f)*(1-p);
                sprite(g,flakes,pt,.18f+.11f*p,rgba(.38f,.89f,1.37f,u*sinf(XM_PI*p)),a);
            }
            // Contract and flare on the final beat so a late dodge is readable.
            const float pulse=ease((t-.78f)/.22f);
            const V core=mouth+tube.r[2]*(.11f+.25f*u);
            // The two cold-light layers and dark circle sit inside the
            // rotating machine fins, with the mist and sparks outside.
            for (int layer:{7,1,6})
            {
                auto &e=frost[layer];
                e.reset();
                e.puff(camera,core,e.radius()*(.38f+.92f*u),-tick*.073f);
                e.submit(g,u*(layer==7 ? .36f : .92f),layer==7 ? 27 : 7);
            }
            g.draw(sphere,scale(.045f+.056f*u)*rot(tick*.035f,tick*.16f,0)*tr(core),
                   7,rgba(.31f,.87f,1.58f,u*.66f));
            sprite(g,iceFlash,mouth,(1.f+2.56f*pulse)*u,rgba(.48f,.85f,1.38f,u),-tick*.13f);
            if (firing)
            {
                auto &light=iceFire[6];
                light.reset();
                light.puff(camera,mouth,light.radius()*1.65f,tick*.14f);
                light.submit(g,1-light.age(float(f.age)));
                const auto &streaks=iceFire[4];
                for (unsigned i=0;i<streaks.p.count;++i)
                {
                    const float angle=i*2.4f;
                    V axis=tube.r[0]*cosf(angle)+tube.r[1]*sinf(angle);
                    V dir=unit(axis*(.32f+.1f*(i%6))+tube.r[2]);
                    g.draw(ptLine,XMMatrixScaling(.18f,.32f*streaks.p.size.y,.18f)*
                           aim(v(0,1,0),dir,1)*tr(mouth+dir*(f.age*.44f)),7,streaks.tint(u));
                }
                for (int m:{0,1,2,3,5})
                {
                    auto &e=iceFire[m];
                    e.reset();
                    float age=e.age(float(f.age));
                    for (unsigned i=0;i<e.p.count;++i)
                    {
                        float a=i*2.4f+m;
                        V radial=tube.r[0]*cosf(a)+tube.r[1]*sinf(a);
                        V p=mouth+radial*(age*(3.f+i%5))+tube.r[2]*(age*(1.f+i%4));
                        e.puff(camera,p,e.radius()*(.48f+age),a+age);
                    }
                    e.submit(g,(1-age)*(m%2 ? .77f : .25f),m%2 ? 7 : 27);
                }
            }
        }
        if (charging || !f.beamCount) return;
        const float fade=firing ? 1 : 1-ease(f.age/7.f);
        // The original ice ball carries its aura, ring and crystal cloud.
        // Only the already travelled path can leave a fading cold trail.
        V last=vec(f.beam[0]);
        auto &snow=iceBall[1];
        snow.reset();
        for (int i=1;i<f.beamCount;++i)
        {
            V p=vec(f.beam[i]);
            const float tail=1-ease((f.beamCount-i-1)/6.f);
            if (tail>0 && fade>0)
            {
                g.beam(last,p,.26f,rgba(.19f,.69f,1.41f,.46f*tail*fade),7);
                for (unsigned j=0;j<snow.p.count;++j)
                {
                    const float a=i*.7f+j*2.4f;
                    V path=mix(last,p,float(j)/snow.p.count);
                    V out=camera.right*cosf(a)+camera.up*sinf(a);
                    snow.puff(camera,path+out*(.37f+.29f*(1-tail)),snow.radius()*tail,a);
                }
                sprite(g,shards,p+camera.up*(.27f*sinf(tick+i)),.39f,rgba(.42f,.83f,1.24f,fade*tail),i+tick*.18f);
            }
            last=p;
        }
        snow.submit(g,.85f*fade);
        if (firing)
        {
            for (int i:{4,6})
            {
                const auto &shell=iceBall[i];
                const float side=i==4 ? 1.f : -1.f;
                g.draw(sphere,scale(.32f*shell.p.size.x)*rot(.08f*tick,side*.24f*tick,0)*tr(last),
                       7,rgba(.38f,.84f,1.19f,.71f));
            }
            g.draw(ptRing,scale(.47f)*aim(v(0,1,0),unit(vec(f.shots[0].velocity)),1)*tr(last),7,
                   iceBall[2].tint(.8f));
            for (int i:{11,0,5,7})
            {
                auto &e=iceBall[i];
                e.reset();
                e.puff(camera,last,e.radius()*1.33f,tick*.08f*i);
                e.submit(g,i==11 ? .52f : .96f,i==11 ? 27 : 7);
            }
        }
        else
        {
            const float clock=float(f.age);
            const V hit=vec(f.icePoint);
            const float envelope=1-ease(clock/26.f);
            g.draw(iceBurst,scale(.26f+.066f*clock)*rot(0,tick*.15f,0)*tr(hit),7,rgba(.47f,.87f,1,fade));
            g.draw(iceShock,scale(.09f+.018f*clock)*rot(0,tick*.17f,0)*tr(hit),7,rgba(.64f,.93f,1,.8f*envelope));
            g.draw(iceWind,scale(.28f+.023f*clock)*rot(0,-tick*.21f,0)*tr(hit),7,rgba(.47f,.78f,1,.69f*envelope));
            for (int i=0;i<6 && clock<12;++i)
            {
                const float a=i*XM_PI/3;
                V dir=camera.right*cosf(a)+camera.up*sinf(a);
                g.draw(iceSlash,scale(.48f)*aim(v(0,1,0),dir,1)*tr(hit+dir*(clock*.17f)),7,
                       rgba(.6f,.9f,1,1-clock/12));
            }
            for (int m:{0,1,2,3,4,5,6,7})
            {
                auto &e=iceImpact[m];
                e.reset();
                const float t=e.age(clock);
                const bool mist=m==0 || m==3 || m==4 || m==6;
                for (unsigned j=0;j<e.p.count;++j)
                {
                    const float a=j*2.4f+m*.69f;
                    const V radial=camera.right*cosf(a)+camera.up*sinf(a);
                    const V p=hit+radial*((.15f+ease(t*1.84f))*(1.4f+.29f*(j%6)))+v(0,.64f*t*t,0);
                    e.puff(camera,p,e.radius()*(1-.52f*t),a+t);
                }
                e.submit(g,envelope*(mist ? .19f : .62f),mist ? 27 : 7);
            }
        }
    }
