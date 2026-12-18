    // Body-local effects share the live pose of the machine, including
    // the start clip, the ice turn and the tumble on the final launch.
    V jointAxis(const char *joint,int axis)
    {
        return unit(machine.world[machine.id.at(joint)].r[axis]);
    }
    void cockpit(View &g,float tick)
    {
        const V hub=machine.pos("HeadBaria");
        const V canopy=machine.pos("Canopy")+jointAxis("Canopy",1)*.31f;
        // The shell's curved face points along local +X. Centre it over the
        // canopy, allowing its cells to breathe without scaling the pilot.
        const V n=unit(canopy-hub);
        const V z=unit(XMVector3Cross(n,jointAxis("HeadBaria",0)));
        const V y=XMVector3Cross(z,n);
        const M basis(n,y,z,XMVectorSet(0,0,0,1));
        const float pulse=.5f-.5f*cosf(tick*.079f);
        const M shield=scale(.433f+.018f*pulse)*rot(.004f*tick,0,0)*basis*tr(hub);
        g.draw(barrier,shield,29,rgba(.3f,1.08f,1.42f,.42f+.34f*pulse));
        sprite(g,g.halo,canopy,.84f,rgba(.07f,.45f,1,.13f+.12f*pulse));
    }
    void thrusters(View &g,const Fight &f)
    {
        const float tick=float(f.tick);
        const float lunge=f.phase==Phase::Drill ? sinf(f.rush()*XM_PI) : 0.f;
        const int start=f.startMotionAge();
        const float power=start<0 ? 0 : ease((start-86)/10.f)*(1-ease((start-107)/22.f));
        const bool broken=f.vulnerable();
        const float flamePower=(broken ? .62f : 1.f)+.52f*power+.27f*lunge;
        const V right=jointAxis("HeadBaria",0), up=jointAxis("HeadBaria",1);
        const V forward=jointAxis("HeadBaria",2);
        const V hub=(machine.pos("BackBurnerE")+machine.pos("BackBurnerB"))*.5f;
        const M body(right,up,forward,XMVectorSet(0,0,0,1));
        // jet00, 01 and 02 form the inner fan. Each of jet03 and jet04
        // is a single feather from the same authored particle group.
        const float length=.16f+.025f*lunge+.032f*power;
        // jet_aura00 and 01 scroll at 2 and 1 UV cycles per 60 source frames.
        g.shotTime=tick/60.f;
        g.draw(jet,scale(length)*body*tr(hub),28,rgba(.29f,.68f,1.48f,.61f*flamePower));
        g.shotTime=tick/120.f;
        g.draw(jetSheen,scale(length)*body*tr(hub),28,rgba(.24f,.65f,1.34f,.45f*flamePower));
        g.shotTime=tick/60.f;
        g.draw(jetFan,scale(length*.87f)*rot(0,0,tick*.012f)*body*tr(hub),28,
               rgba(.21f,.52f,1.3f,.42f*flamePower));
        static constexpr const char *burners[]={
            "BackBurnerA","BackBurnerB","BackBurnerC","BackBurnerF","BackBurnerE","BackBurnerD"};
        for (int i=0;i<6;++i)
        {
            const int rank=i%3;
            const float s=i<3 ? 1.f : -1.f;
            const V at=machine.pos(burners[i]);
            const float beat=sinf(tick*.079f-rank*.57f);
            const float flicker=.88f+.12f*sinf(tick*.63f+i*4.4f);
            const float a=.69f-.42f*rank+.075f*beat+.09f*power;
            const V vane=right*(s*cosf(a))+up*sinf(a);
            const V axis=unit(XMVector3Cross(vane,forward));
            const M fan(axis,vane,forward,XMVectorSet(0,0,0,1));
            const float size=(.34f-.034f*rank+.018f*beat)*(1+.22f*power);
            const float alpha=flamePower*flicker;
            g.shotTime=tick/120.f;
            g.draw(jetBlade,XMMatrixScaling(.285f,size,length)*fan*tr(at),28,
                   rgba(.26f,.82f,1.66f,.86f*alpha));
            g.shotTime=tick/60.f;
            g.draw(jetEdge,XMMatrixScaling(.27f,size,length)*fan*tr(at),28,
                   rgba(.46f,1.1f,1.68f,.95f*alpha));
            sprite(g,light,at,.73f+.16f*beat,rgba(.18f,.66f,1.5f,.88f*alpha));
            const float t=fmodf(tick*.042f+i*.387f,1.f);
            const V path=vane*(t*5.4f)-forward*(t*4.8f);
            g.draw(jetEmbers,scale(.23f+.12f*lunge)*fan*tr(at+path),7,
                   rgba(.37f,.91f,1.6f,alpha*sinf(t*XM_PI)));
            sprite(g,ion,at+path,.13f,rgba(.51f,.94f,1.48f,alpha*(1-t)));
            // Hot gas leaves each outlet along the rear of the animated body.
            for (int j=0;j<2;++j)
            {
                float u=fmodf(tick*.026f+i*.373f+.5f*j,1.f);
                V p=at-forward*(.33f+u*(4.8f+2.f*lunge))+right*(s*u*.61f)+v(0,u*u*1.72f,0);
                g.draw(j ? exhaust : cloud,scale(.42f+u*1.09f)*rot(0,0,i+s*u)*camera.screen*tr(p),
                       27,rgba(.39f,.42f,.53f,(broken ? .78f : .56f)*sinf(u*XM_PI)));
            }
        }
        if (power>0)
        {
            sprite(g,g.halo,hub,4.5f*power,rgba(.10f,.64f,1,.58f*power));
            sprite(g,ripple,hub,2.2f+6.5f*ease((f.age-Fight::SpreadArms+10)/36.f),
                   rgba(.25f,.7f,1.23f,power*.57f));
        }
    }
    void discharge(View &g,const Fight &f)
    {
        const float tick=float(f.tick);
        const V root=machine.pos("DrillBody");
        const bool opening=f.startMotionAge()>=0;
        const V normal=jointAxis("DrillBody",0);
        const V u=jointAxis("DrillBody",1),w=jointAxis("DrillBody",2);
        const M arm(u,w,normal,XMVectorSet(0,0,0,1));
        const float charge=sweepPower(f);
        const float flicker=.73f+.24f*sinf(tick*.65f);
        const M rod=scale(.32f)*rot(0,0,tick*.155f)*arm*tr(root);
        g.draw(thunder,rod,7,opening ? rgba(1.7f,1.23f,.32f,.96f*flicker) : rgba(.74f,.57f,1.6f,.74f*flicker));
        g.draw(drillWind,rod,7,opening ? rgba(1,.68f,.17f,.39f*flicker) : rgba(.45f,.62f,1.23f,.35f*flicker));
        for (int i=0;i<3;++i)
        {
            const float a=tick*.21f+i*2.0944f;
            const V off=u*cosf(a)+w*sinf(a);
            const V base=root+normal*(1.08f+.52f*i)+off*.48f;
            const V tip=root+normal*(4.32f+.34f*i)+off*.14f;
            const float phase=fmodf(tick*.084f+i*.3333f,1.f);
            const M flash=XMMatrixScaling(.54f,.47f,1.39f)*rot(0,0,a)*arm*tr(mix(base,tip,.5f));
            g.draw(i%2 ? wireA : wireB,flash,7,opening ? rgba(1.8f,1.57f,.32f,.92f*flicker) : rgba(.71f,.74f,1.45f,.73f*flicker));
            sprite(g,drillFlash,mix(base,tip,phase),.36f,opening ? rgba(1.62f,1.26f,.52f,1-phase) : rgba(.66f,.66f,1.55f,1-phase));
            if (i==int(f.tick/3)%3) arc(g,base,tip,opening ? .087f : .047f+.026f*charge,tick*.31f+i,opening);
        }
        sprite(g,g.halo,root+normal*5,.42f+.20f*charge,opening ? rgba(1.32f,.71f,.07f,.96f*flicker) : rgba(.47f,.29f,1,.8f*flicker));
    }
    void malfunction(View &g,const Fight &f)
    {
        if (!f.vulnerable() &&
            !(f.phase==Phase::Knockback && f.age<Fight::Recover)) return;
        static constexpr const char *origins[]={"ShoulderMotor_L","ChestWeekpoint_R","ElbowMotorR_R",
            "ChestWeekpoint_L","MachineGun","Belly3Motor","ShoulderMotor_R","DrillBody"};
        for (int i=0;i<4;++i)
        {
            int timer=f.tick+i*5;
            const int index=(timer/18+3*i)%8;
            const V at=machine.pos(origins[index]);
            const float u=timer%18/18.f;
            sprite(g,hotSpark,at,.64f*(1-u),rgba(.47f,.76f,1.47f,1-u),timer*.27f);
            for (int j=0;j<4;++j)
            {
                const float a=2.4f*j+index*1.75f+i;
                const V path=(camera.right*cosf(a)+camera.up*(.5f+sinf(a)))*(.93f+.26f*j);
                V p=at+path*u-v(0,1.67f*u*u,0);
                g.beam(p,p-(path-v(0,3.34f*u,0))*.095f,.032f,
                       rgba(1.67f,1.11f,.37f,1-u),7);
                sprite(g,brass,p,.087f,rgba(1.53f,.85f,.32f,1-u),a);
            }
        }
    }
