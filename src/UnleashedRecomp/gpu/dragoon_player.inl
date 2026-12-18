    // Member functions of Egg::Scene. One fixed-clock Battle supplies the same
    // free-flight blends, D21 palette and projection history as the Gaia duel.
    static constexpr float actorScale=SceneScale;
    Battle hero;
    Fight fallAttack;
    float fallUnit=1.f;
    // Keep the entire Dark Gaia fall in its original coordinate system.
    // Map its origin to the lethal hit and its splash to this lava surface.
    void beginFall(const Fight &f,Audio &audio)
    {
        updatePlayer(f);
        fallAttack.resumeAttack(f);
        const float surface=mantle.front().vb.front().p.y;
        fallUnit=(f.origin.y-surface)/(-GaiaLavaY);
        hero.eye-=hero.pos;
        hero.pos=v();
        hero.stun=0;
        // On a lethal swipe the damage effort is mixed separately so the
        // falling player cannot interrupt the rest of Eggman's line.
        hero.push(audio,hero.hp,true,f.cue!=Cue::Crush,f.fatalAttack!=Phase::Cannons);
    }
    void fallCamera(const Fight &f)
    {
        // Frame the fatal hit and its landing together. The lens is fixed
        // in the arena throughout the fall, including the splash and fade.
        const V hit=vec(f.origin), vertical=v(0,1,0);
        const V surface=hit+XMVectorSetY(hero.launchTo,GaiaLavaY)*fallUnit;
        const V away=unit(XMVectorSetY(hero.launchTo,0));
        // Wide with Dragoon (camera 11). Match the selected long lens
        // and bank. Frame the machine's shoulder and the splash using
        // the positions on impact only, even for an off-centre death.
        const float height=-GaiaLavaY*fallUnit;
        const float azimuth=XMConvertToRadians(42.f);
        const V side=XMVector3Cross(vertical,away)*cosf(azimuth)+away*sinf(azimuth);
        camera.eye=hit+side*(1.36f*height)-vertical*(.16f*height);
        auto aim=unit(unit(hit-camera.eye)+unit(surface-camera.eye));
        V right=unit(XMVector3Cross(aim,vertical));
        aim=unit(aim+right*.061f);
        right=unit(XMVector3Cross(aim,vertical));
        V up=XMVector3Cross(right,aim);
        camera.right=right*cosf(.085f)-up*sinf(.085f);
        camera.up=XMVector3Cross(camera.right,aim);
        float lo=0,hi=0,halfWidth=0;
        auto include=[&](V p,float radius) {
            const V ray=p-camera.eye;
            const float depth=max(.1f,dot3(aim,ray));
            const float y=atan2f(dot3(camera.up,ray),depth);
            const float margin=atan2f(radius,depth);
            lo=min(lo,y-margin);
            hi=max(hi,y+margin);
            halfWidth=max(halfWidth,(fabsf(dot3(camera.right,ray))+radius)/depth);
        };
        include(hit,1.65f);
        include(surface,1.25f);
        include(vec(f.anchor),4.1f);
        // Leave room above the cockpit for the returning drill, which
        // keeps moving in this fixed shot. Keep both gauges out of its
        // path and leave the splash above the bottom of the frame.
        const float span=hi-lo;
        camera.forward=unit(aim+camera.up*tanf(lo+.56f*span));
        camera.up=XMVector3Cross(camera.right,camera.forward);
        camera.focus=camera.eye+camera.forward*12;
        camera.screen=M(camera.right,camera.up,-camera.forward,XMVectorSet(0,0,0,1));
        const float verticalFov=2*atanf(max(tanf(.44f*span)/.64f,tanf(.56f*span)/.80f));
        const float horizontalFit=2*atanf(halfWidth*(9.f/16.f)*1.13f);
        camera.fov=max(48.481f,XMConvertToDegrees(max(verticalFov,horizontalFit)));
    }
    void updatePlayer(const Fight &f)
    {
        Battle &h=hero;
        h.t=f.frozen() ? f.tick-f.age : f.tick;
        h.pos=vec(f.player);
        h.charge=f.open() ? f.combos : 0;
        if (f.open()) h.updateGold();
        else h.gold=0;
        h.eye=vec(f.boss);
        h.velocity=vec(f.velocity);
        // The drill uses a faster recoil. Thaw plays the original 46 ticks.
        static_assert(LaunchTicks==Fight::BreakTicks);
        h.stun=LaunchTicks*f.stun/f.stunDuration;
        h.swat=f.swat;
        h.parry=f.parry;
        h.swatSide=f.leftSwipe() ? 1 : -1;
        h.parried=f.open() ? max(0,Rig::ParryFrames-f.age) : 0;
        if (f.boost && !h.boosting) h.boostStart=h.t;
        if (!f.boost && h.boosting) h.boostEnd=h.t;
        h.boosting=f.boost;
        if (!f.frozen() || !f.age)
        {
            h.boost+=((f.boost ? 1.f : 0.f)-h.boost)*.18f;
            V offset=h.pos-h.eye;
            h.angle=f.orbit ? f.yaw : atan2f(XMVectorGetX(offset),XMVectorGetZ(offset));
            h.pitch=f.orbit ? f.pitch : atan2f(-XMVectorGetY(offset),hypotf(XMVectorGetX(offset),XMVectorGetZ(offset)));
            h.orient();
            h.blendFlight(offset,vec(f.travel));
        }
        if (!f.open())
        {
            h.hits.clear();
            h.poseTick=f.pose;
            h.releaseTicks=0;
            for (int &tick:h.trailStarts) tick=-1;
            return;
        }

        for (auto &hit:h.hits)
        {
            ++hit.age;
            if (hit.age==hit.impact)
            {
                hit.connectedAt=hit.age;
                hit.landed=true;
                hit.contact=hit.start+hit.dir*(hit.reach()*hit.stopped);
                h.impacts[h.impactCursor++ % std::size(h.impacts)]=
                    {hit.contact,hit.dir,hit.across,h.t,hit.side,hit.jab,hit.kick,hit.big,false};
            }
        }
        std::erase_if(h.hits,[](const Hit &hit){return hit.age>hit.length;});
        if (f.pose==0 || f.pose==Rig::PunchFrames || f.pose==Rig::KickStart)
        {
            // Use all four P22 lanes and both Sundial arcs. Only their travel
            // distance changes to meet the front plate at the new range.
            auto first=h.hits.size();
            ++h.swings;
            h.projectStudio(f.pose/Rig::PunchFrames,0,false);
            for (size_t i=first;i<h.hits.size();i++)
            {
                Hit &hit=h.hits[i];
                hit.stopped=sat((length3(h.eye-h.pos)-1.43f)/hit.reach());
            }
        }
        if (f.pose<0 && h.poseTick>=0)
        {
            if (!h.releaseTicks) h.cancelMotion();
            h.tickMotion();
        }
        else h.poseTick=f.pose;
    }
    // Cross the forearms in front of the upper chest. Reach from the
    // animated shoulders using each arm's actual two segment lengths. The
    // cuffs, glove twists and fingers stay attached to the original joints.
    void guardPose(Rig &so,const Fight &f)
    {
        const float w=f.guardBlend();
        const float pulse=f.hitTime ? sinf(float(9-f.hitTime)*XM_PI/9.f) : 0.f;
        if (!w && !pulse) return;
        const V x=hero.right, y=hero.up, z=hero.forward;
        const V hip=so.pos("Hips");
        const M brace=tr(-hip)*XMMatrixRotationAxis(x,.11f*w+(.19f-.12f*w)*pulse)*tr(hip);
        for (auto &joint:so.world) joint=joint*brace;
        if (!w) return;
        const V chest=so.pos("Spine1");
        for (int side:{-1,1})
        {
            const S suffix=side<0 ? "_L" : "_R";
            const S shoulder="Shoulder"+suffix, arm="UpperArm"+suffix, fore="ForeArm"+suffix;
            const S hand="Hand"+suffix, knuckle="Middle1"+suffix;
            so.bend(shoulder,arm,so.pos(shoulder)+x*(side*.69f)+z*.79f,w);
            const V root=so.pos(arm);
            const float a=length3(so.pos(fore)-root), b=length3(so.pos(hand)-so.pos(fore));
            const V wrist=chest-x*(side*.047f)+y*(.137f+side*.019f)
                         +z*(.262f+side*.037f-pulse*.021f);
            const V axis=unit(wrist-root);
            const float d=clamp(length3(wrist-root),fabsf(a-b)+.001f,a+b-.001f);
            const float along=(d*d+a*a-b*b)/(2*d);
            const V pole=x*(side*.51f)-y+z*.22f;
            const V elbow=root+axis*along+unit(pole-axis*dot3(axis,pole))*sqrtf(max(0.f,a*a-along*along));
            so.bend(arm,fore,elbow,w);
            so.bend(fore,hand,wrist,w);

            // Use the clenched fists from the matching D21 contact frames.
            const int palm=so.id.at(hand);
            const int frame=side<0 ? Fight::LeftHit : Fight::RightHit;
            if (so.authored.size()>=size_t((frame+1)*so.N))
            {
                const M *pose=so.authored.data()+frame*so.N;
                const M toPalm=XMMatrixInverse(nullptr,pose[palm])*so.world[palm];
                for (int i=0;i<so.N;++i)
                {
                    if (i==palm || !so.child(i,palm)) continue;
                    const M closed=pose[i]*toPalm;
                    V s,q,p,t,r,u;
                    if (w>=1) so.world[i]=closed;
                    else if (XMMatrixDecompose(&s,&q,&p,so.world[i]) && XMMatrixDecompose(&t,&r,&u,closed))
                        so.world[i]=XMMatrixScalingFromVector(mix(s,t,w))*
                            XMMatrixRotationQuaternion(XMQuaternionSlerp(q,r,w))*tr(mix(p,u,w));
                }
            }
            so.bend(hand,knuckle,so.pos(hand)-x*(side*.81f)+y*.64f+z*.18f,w);
            so.bend("Thigh"+suffix,"Foot"+suffix,so.pos("Foot"+suffix)-z*.25f+x*(side*.1f),.58f*w);
        }
        // Present one shoulder against the stream. The crossed gloves
        // stay visible beside the quills from the ordinary flight camera.
        const M angle=tr(-hip)*XMMatrixRotationAxis(y,-.91f*w)*
                      XMMatrixRotationAxis(z,-.25f*w)*tr(hip);
        for (auto &joint:so.world) joint=joint*angle;
        so.bend("Head","Nose",so.pos("Head")+z,.54f*w);
    }
    M poseSonic(View &g,const Fight &f)
    {
        M orientation=posePlayer(g.sonic,hero);
        M place=tr(-hero.pos)*scale(actorScale)*tr(vec(f.player));
        // Finish with the live right hand. Close the remaining gap between
        // the flight pivot and the chest on the final contact, then let the
        // original D21 release animation take over without moving the lens.
        if (f.launched() && f.age<10)
        {
            const V wrist=g.sonic.authored[Fight::RightHit*g.sonic.N+g.sonic.id.at("Hand_R")].r[3];
            V end=vec(f.origin)+XMVector3TransformNormal(wrist,scale(actorScale)*orientation);
            if (!f.age) end=XMVector3TransformCoord(g.sonic.pos("Hand_R"),place);
            place=place*tr((vec(f.impact)-end)*(1-ease(f.age/10.f)));
        }
        for (auto &joint:g.sonic.world) joint=joint*place;
        if (!hero.dead) guardPose(g.sonic,f);
        return orientation;
    }
    bool effectsPending=false;
    M effectsOrientation{};
    void finishPlayerEffects(View &g,const Fight &f)
    {
        effectsPending=false;
        const auto &c=camera;
        // Match the Titan effect pass after the host's bloom and DOF. Reuse
        // the posed frame and its shake, never resample the animation.
        g.begin(c.eye,c.focus,c.fov,c.up);
        g.f.vp=XMMatrixLookAtRH(c.eye,c.focus,c.up)*c.projection;
        const M orientation=effectsOrientation;
        const V center=g.sonic.pos("Hips");
        const bool prior=coverPlayer(g,hero,center,actorScale,orientation);
        if (f.phase!=Phase::Blast && f.phase!=Phase::Clear)
            g.draw(steel.parts,XMMatrixIdentity(),12);
        drawPlayerMotionAndGold(g,hero,center,actorScale,c.eye,c.forward,c.screen,
                                XMConvertToDegrees(2.f*atanf(1.f/XMVectorGetY(c.projection.r[1]))),prior);
        if (!f.frozen()) drawPlayerBoost(g,hero,actorScale,c.eye,c.forward,c.screen);
        // Hold each shot at its own impact point even if Sonic boosts out
        // of guard. The shorter flight keeps the rapid stream legible.
        for (const auto &hit:f.bursts)
        {
            const int age=Fight::ImpactTicks-hit.life;
            if (hit.ring<0 || age>=Fight::RingTicks) continue;
            drawLostRing(g,vec(hit.position),orientation,c.screen,actorScale*.5f,
                         hit.ring,age/float(Fight::RingTicks));
        }
        if (hero.dead)
        {
            drawDamageEffects(g,hero,orientation,c.screen,actorScale,vec(f.origin),fallUnit,
                              &fallCrown,f.fatalAttack!=Phase::Cannons);
            return;
        }
        if (hero.stun)
            drawDamageEffects(g,hero,orientation,c.screen,actorScale);
        if (!f.open()) return;
        g.renderCrosswind(planCrosswind(hero),orientation,c.screen,center,c.eye,c.forward,actorScale);
        drawImpacts(g,hero,c.eye,c.forward,c.screen,actorScale,orientation);
    }
