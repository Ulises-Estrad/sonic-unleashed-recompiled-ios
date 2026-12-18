// Integration with Titan's fixed clock, pause/death fades, sound bus and HUD.
namespace Egg
{
static_assert(Fight::PunchFrames==Rig::PunchFrames && Fight::KickStart==Rig::KickStart &&
              Fight::ComboFrames==Rig::ComboFrames && Fight::ParryTicks==ParryTicks &&
              Fight::SwatFrames==Rig::ParryFrames && Fight::LeftHit==Rig::FistContact[0] &&
              Fight::RightHit==Rig::FistContact[1] && Fight::KickHit==Rig::SlashContact[0] &&
              Fight::KickFollow==Rig::SlashContact[1]);

static TitanMix::Bank sounds;
static vector<short> vulcanChime;
static int replyAt=-1, impactAt=0, hurtAt=0, vulcanHurtAt=0;
static void effort(Audio &a,const char *key,float gain)
{
    const auto cue=TitanMix::selectCue(a.snd,key,Config::VoiceLanguage.Value==EVoiceLanguage::Japanese);
    if (cue.samples) a.trigger(*cue.samples,gain,0,false);
}
static int play(Audio &audio, const char *key, float gain, bool voice=false)
{
    auto clip=sounds.end();
    if (voice && Config::VoiceLanguage.Value==EVoiceLanguage::Japanese)
        clip=sounds.find(S("ja/")+key);
    if (clip==sounds.end()) clip=sounds.find(key);
    if (clip==sounds.end()) return 0;
    audio.trigger(clip->second,gain,0,voice);
    // One game tick is 800 stereo frames. Use the selected language's
    // actual clip length so a longer take gets to finish.
    return int((clip->second.size()+1599)/1600);
}
static void line(Battle &b, Audio &a, const char *key, float gain=.58f)
{
    b.voiceReady=fight.tick+play(a,key,gain,true)+5;
}
static void start(Battle &b, Audio &audio)
{
    fight=Fight{};
    DragoonRoute::clearTicks=-1;
    replyAt=-1;
    impactAt=hurtAt=vulcanHurtAt=0;
    // Titan's ring loss cue lasts three seconds. Keep its first transient
    // with a short taper for the rapid Vulcan, prepared once off the mixer.
    if (vulcanChime.empty() && audio.snd.contains("rings"))
    {
        const auto &source=audio.snd.at("rings");
        constexpr int frames=6000, fade=3600;
        const int count=min(frames,int(source.size()/2));
        vulcanChime.resize(2*count);
        for (int i=0;i<count;++i)
        {
            const float gain=ease((count-1-i)/float(fade))*ease(i/48.f);
            for (int c=0;c<2;++c) vulcanChime[2*i+c]=short(source[2*i+c]*gain);
        }
    }
    scene.hero=Battle{};
    scene.effectsPending=false;
    scene.swipePath={};
    scene.shatteredAt={};
    scene.updatePlayer(fight);
    b.approach=-1;
    static_assert(Fight::BossHP==MaxBoss);
    b.boss=fight.bossPoints();
    if (sounds.empty())
    {
        try
        {
            File file("SoloGaia/Dragoon/Audio.bin");
            if (file.n()!=48000) throw runtime_error("Expected stereo 48 kHz");
            TitanMix::Bank bank;
            for (int n=file.n(); n--;)
            {
                S name=file.text();
                int samples=file.n();
                if (!samples || samples%2 || samples>48000*2*12)
                    throw runtime_error("Invalid Egg Dragoon clip");
                bank[name]=file.many<short>(samples);
            }
            sounds.swap(bank);
        }
        catch (const exception &error)
        {
            LOGFN("Egg Dragoon effects unavailable: {}",error.what());
        }
    }
    play(audio,"motor1",.42f);
}
static void sound(Battle &b, Audio &a)
{
    if (fight.phase==Phase::Intro && fight.age==1) line(b,a,"V_EGG_038");
    if (fight.phase==Phase::Cannons && fight.tick>=b.voiceReady && replyAt<0)
    {
        if (fight.age==10) line(b,a,"V_EGG_012");
        if (fight.age==Fight::FirstFire-12) line(b,a,"V_EGG_027");
    }
    // Let the full intro motion and the first return to hover finish before Sonic replies.
    // A subsequent failed dodge must not replay the exchange.
    if (fight.tick==replyAt)
    {
        line(b,a,"V_WHG_084",.65f);
        replyAt=-1;
    }
    if (fight.boost && !b.boosting) a.play("boost",.33f);
    if (fight.phase==Phase::Cannons && fight.age==Fight::CockStart+12) play(a,"napalm_charge",.27f);
    if (fight.phase==Phase::IceCharge && fight.age==17) play(a,"bazooka_open",.35f);
    // Nonverbal exertion and damage can coexist with the other actor.
    // Keep them out of the single speech slot, which replaces its previous
    // clip. Never restart a long vocal on each rapid punch.
    if (fight.phase==Phase::Storm)
    {
        if (fight.age==Fight::StormStart) effort(a,fight.leftSwipe() ? "punch2" : "punch1",.42f);
        if (fight.age==Fight::LastPunch-150) effort(a,"triangle_growl",.47f);
    }
    if (fight.hitTime==9)
    {
        // Use the same short impact for the first bullet and the guard.
        // The machine's metal damage cue belongs to Eggman. Keep the
        // longer blast and Sonic effort from stacking on rapid recaptures.
        a.play("impactS",fight.blockedHit ? .21f : .31f);
        if (fight.barrel==0) play(a,"explosionnaparm",.14f);
        if (!fight.blockedHit && fight.tick>=vulcanHurtAt)
        {
            vulcanHurtAt=fight.tick+42;
            effort(a,b.voiceCount[2]++%2 ? "hurt2" : "hurt1",.48f);
        }
    }
    if (fight.cue==Cue::Shatter || fight.cue==Cue::Crush) a.play("rings",.5f);
    switch(fight.cue)
    {
        case Cue::None: break;
        case Cue::Fire:
            play(a,fight.fired==fight.shotCount() ? "fire" : "vulcan",.123f);
            break;
        case Cue::Cold:
            line(b,a,"V_EGG_021");
            play(a,"ice_charge1",.46f);
            break;
        case Cue::Ice: play(a,"ice_shoot",.50f); break;
        case Cue::Freeze: play(a,"iced",.48f); break;
        case Cue::Shatter:
            play(a,"ice_crush",.45f);
            effort(a,b.voiceCount[2]++%2 ? "hurt2" : "hurt1",.48f);
            break;
        case Cue::Miss:
            play(a,"ice_explsn",.30f);
            if (fight.phase==Phase::Drill) line(b,a,"V_EGG_029");
            break;
        case Cue::Charge: play(a,"thndr_charge",.44f); break;
        case Cue::Swing: play(a,"thndr_swing1",.51f); break;
        case Cue::Crush:
            play(a,"drill_crush1",.46f);
            effort(a,b.voiceCount[2]++%2 ? "hurt2" : "hurt1",.48f);
            break;
        case Cue::Parry:
            a.play("parry",.47f);
            play(a,"machinebreak",.41f);
            // Replacing the voice here cuts the swipe on the exact first
            // malfunction tick. A connected swipe keeps its original take.
            line(b,a,fight.lastRound() ? "V_EGG_042" :
                     fight.round==1 ? "V_EGG_046" : "V_EGG_052",.60f);
            hurtAt=b.voiceReady;
            break;
        case Cue::Punch:
            if (fight.open())
            {
                b.voice(a,0);
                play(a,"body_hit2",.22f);
            }
            if (fight.launched())
            {
                a.play("impactL",.52f,.17f);
                play(a,"machinebreak",.4f);
                if (fight.finishing()) play(a,"cockpit_throw",.48f);
                const char *reaction=fight.finishing() ? "V_EGG_051" :
                                     fight.round==1 ? "V_EGG_044" : "V_EGG_041";
                line(b,a,reaction);
                if (fight.round==1)
                    replyAt=max(fight.tick+Fight::KnockbackTicks,b.voiceReady+5);
            }
            else if (fight.open()) a.play("impactS",.42f,fight.pose<16 ? -.17f : .17f);
            else if (fight.tick>=impactAt)
            {
                // Group several visual contacts per audible beat. Keep the
                // original tails alive and alternate across the stereo field.
                const int gap=fight.age<76 ? 12 : fight.age<140 ? 10 : 9;
                impactAt=fight.tick+gap;
                const bool right=fight.age/gap%2;
                a.play("impactS",.32f,right ? .19f : -.19f);
                if (right) play(a,"body_hit2",.13f);
                if (!fight.lastRound() && fight.tick>=max(hurtAt,b.voiceReady))
                {
                    const int room=Fight::LastPunch-fight.age;
                    // Reserve the last jab for the knockback line. A fast
                    // combo can leave less room after the long Japanese take.
                    if (room>82 && fight.round) line(b,a,"V_EGG_015",.55f);
                    else if (room>52 && !fight.round && fight.age<88) line(b,a,"V_EGG_014",.55f);
                    else if (room>48) line(b,a,"V_EGG_022",.54f);
                    hurtAt=fight.tick+(fight.round ? Fight::LastPunch : 91);
                }
            }
            break;
        case Cue::Kick:
        case Cue::Ready:
            a.play("impactL",.44f);
            // Keep the first and final third combos free of Eggman cries.
            // Longer combo gaps can expose a second kick after the dialogue.
            if (fight.pose==Fight::KickHit)
            {
                if (fight.combos==2 && fight.tick>=max(hurtAt,b.voiceReady))
                    line(b,a,"V_EGG_022",.56f);
                else b.voice(a,1);
            }
            if (fight.cue==Cue::Ready) a.play("unfurl",.33f);
            break;
        case Cue::Flurry:
            impactAt=fight.tick;
            a.play("triangle_fx",.35f);
            break;
        case Cue::Explosion:
            play(a,"explosion_flash",.42f);
            play(a,"explosion_death",.59f);
            break;
        case Cue::Reboot: play(a,"motor1",.41f); break;
    }
}
static void advance(Battle &b,Audio &audio,Dragoon::Input input,int releaseAt)
{
    if (b.retryFrame)
    {
        const int next=b.retryFrame+1;
        if (next==ResetOut)
        {
            b.reset(audio);
            start(b,audio);
        }
        b.retryFrame=next<ResetOut+ResetBlack+ResetIn ? next : 0;
        return;
    }
    auto muzzle=[](const Fight &tick) {
        scene.poseMachine(tick);
        return Dragoon::Outlet(scene.gun,point(scene.machine.pos("GunGuideCenter")));
    };
    bool breakSound=false;
    auto sweepHull=[&](const Fight &tick){return scene.launchContact(tick,breakSound);};
    fight.step(input,muzzle,sweepHull);
    if (!fight.age && fight.launched()) scene.lastHull=scene.launchHull(fight);
    if (breakSound && fight.cue!=Cue::Explosion) play(audio,"explosionnaparm",.17f);
    if (fight.chimeTick==fight.tick)
        audio.trigger(vulcanChime,.23f,0,false);
    if (fight.phase==Phase::Launch && fight.age==0)
        DragoonRoute::clearTicks=fight.tick-Fight::IntroTicks;
    if (fight.phase==Phase::Down)
    {
        // Let the same Battle that animates Sonic own the fatal hit, sounds,
        // SSonic_dead clock and reset. No retargeting to Eggman mid-fall.
        if (!scene.hero.dead)
        {
            if (fight.cue==Cue::Shatter) play(audio,"ice_crush",.45f);
            else if (fight.cue==Cue::Crush) play(audio,"drill_crush1",.46f);
            else play(audio,"explosionnaparm",.16f);
            scene.beginFall(fight,audio);
            if (fight.cue==Cue::Crush) effort(audio,"hurt1",.53f);
        }
        else scene.hero.advance(audio,0,0,0,0,0,0);
        if (scene.hero.retryFrame)
        {
            b.reset(audio);
            start(b,audio);
            b.retryFrame=ResetOut;
            return;
        }
        fight.player=fight.origin+point(scene.hero.pos)*scene.fallUnit;
        // The fall scales to the available height but Sonic stays full size.
        // Preserve the full sink distance once his hips cross the surface.
        const float depth=GaiaLavaY-XMVectorGetY(scene.hero.pos);
        if (depth>0) fight.player.y-=depth*max(0.f,1.f-scene.fallUnit);
        b.dead=scene.hero.dead;
        auto &attack=scene.fallAttack;
        if (b.dead>1)
            attack.followThrough(fight.player,scene.mantle.front().vb.front().p.y,muzzle);
        if (attack.cue==Cue::Fire)
            play(audio,attack.fired==attack.shotCount() ? "fire" : "vulcan",.123f);
    }
    else scene.updatePlayer(fight);
    scene.sampleSwipe(b.dead ? scene.fallAttack : fight);
    b.t=fight.tick;
    if (!b.dead) sound(b,audio);
    b.hp=fight.health;
    b.boss=fight.bossPoints();
    b.z=Dragoon::length(fight.boss-fight.player);
    b.kind=int(fight.phase);
    b.boosting=fight.boost;
    b.stun=b.dead ? scene.hero.stun : fight.stun;
    if (fight.phase==Phase::Blast && fight.age==Fight::BlastTicks-25) audio.fadeOut();
    if (fight.finishing() && fight.phase==Phase::Clear) b.win=releaseAt+1;
}
static void display(View &g,Battle &b)
{
    if (!scene.ready)
    {
        g.box(0,0,1280,720,0);
        return;
    }
    if (fight.phase==Phase::Intro)
    {
        // Keep the retry fade over the entrance while its clock is held.
        if (b.retryFrame) g.box(0,0,1280,720,0,b.blackout());
        else g.box(0,0,1,1,0,.005f);
        return;
    }
    if (fight.finishing())
    {
        g.box(0,0,1280,720,0xffffff,max(.005f,fight.whiteout()));
        return;
    }
    if (b.dead) g.box(0,0,1280,720,0xeb1040,.14f*ease((b.stun-31)/11.f));
    else if (fight.stun) g.box(0,0,1280,720,0xdc1430,.16f*sat(fight.stun/12.f));
    // Clear the lower edge of the idle boots in the flight camera.
    g.shieldGauge(true,float(fight.health),100,"mat_playscreen_en_005",0.f,82.f);
    g.shieldGauge(false,float(fight.bossPoints()),Fight::BossHP,"mat_dragoon_name",0.f,137.f,true);
    if (b.dead || b.retryFrame)
    {
        g.box(0,0,1280,720,0,b.blackout());
        return;
    }
}
} // namespace Egg
