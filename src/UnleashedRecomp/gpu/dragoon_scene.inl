// Included by titan.inl inside TitanNative. Keep the optional meshes and
// motion tracks out of the Gaia loader and leave its live palettes untouched.
namespace Egg
{
using Dragoon::Fight;
using Dragoon::Point;
using Dragoon::Phase;
using Dragoon::Cue;
static bool active = false;
static bool drawingPlayer = false;
static bool pendingWorld = false, pendingRank = false;
static std::uint64_t rankEpoch = 0;
static const GuestSurface *rankTarget = nullptr;
static unsigned rankBuffer = ~0u;
static bool queueWorld();
static bool stageTarget();
static bool auraDots(const uint8_t *vertices);
static void retainAura(const uint8_t *vertices,unsigned count);
static bool hasRetainedAura();
static Fight fight;

static V vec(Point p) { return v(p.x,p.y,p.z); }
static Point point(V p) { return {XMVectorGetX(p), XMVectorGetY(p), XMVectorGetZ(p)}; }
static V rgba(float r,float g,float b,float a=1) { return XMVectorSet(r,g,b,a); }
static M axes(V facing)
{
    V x = unit(XMVector3Cross(v(0,1,0),facing));
    return M(x,XMVector3Cross(facing,x),facing,XMVectorSet(0,0,0,1));
}

struct Skin
{
    Mesh parts;
    vector<vector<Vertex>> bind;
    void read(View &g, File &file)
    {
        g.load(file,parts);
        for (auto &part:parts)
            bind.push_back(part.vb);
    }
    void deform(const Rig &rig)
    {
        deform(rig,rig.world.data(),parts);
    }
    void deform(const Rig &rig,const M *pose,Mesh &dest) const
    {
        M palette[256];
        for (int i=0;i<rig.N;i++) palette[i]=rig.inv[i]*pose[i];
        for (size_t j=0;j<parts.size();j++)
        {
            for (size_t i=0;i<bind[j].size();i++)
            {
                auto &src=bind[j][i];
                V p=XMLoadFloat3(&src.p), normal=XMLoadFloat3(&src.n), q=v(), n=v();
                // Rigid vertices on the machine have exactly one influence.
                // Keep the weighted path intact on articulated seams.
                if (src.w.x==1.f && src.w.y==0.f && src.w.z==0.f && src.w.w==0.f &&
                    unsigned(src.ids.x)<unsigned(rig.N))
                {
                    const M &m=palette[int(src.ids.x)];
                    XMStoreFloat3(&dest[j].vb[i].p,XMVector3TransformCoord(p,m));
                    XMStoreFloat3(&dest[j].vb[i].n,unit(XMVector3TransformNormal(normal,m)));
                    continue;
                }
                const float ids[]={src.ids.x,src.ids.y,src.ids.z,src.ids.w};
                const float weights[]={src.w.x,src.w.y,src.w.z,src.w.w};
                for (int k=0;k<4;k++)
                {
                    if (weights[k]<=0 || unsigned(ids[k])>=unsigned(rig.N)) continue;
                    const M &m=palette[int(ids[k])];
                    q+=XMVector3TransformCoord(p,m)*weights[k];
                    n+=XMVector3TransformNormal(normal,m)*weights[k];
                }
                XMStoreFloat3(&dest[j].vb[i].p,q);
                XMStoreFloat3(&dest[j].vb[i].n,unit(n));
            }
        }
    }
};

static constexpr float SceneScale=1.55f/.049f;
struct Camera
{
    V eye, focus, forward, right, up;
    M screen, projection;
    float fov;

    void track(const Fight &f)
    {
        const V player=vec(f.framingPlayer()), boss=vec(f.boss);
        V d=unit(boss-player), y=v(0,1,0), x=unit(XMVector3Cross(d,y));
        float age=float(f.age);
        // Blocking, ice and the damage recovery stay on the flight camera.
        float back=5.55f, shoulder=1.45f, height=1.75f;
        // Open the two-shot for the drill and the parry.
        fov=55;
        const int sweep=f.swipeAge();
        float pull=f.phase==Phase::Drill ? ease((age-12)/27) : 1-ease(sweep/41.f);
        // Let both outer arcs clear the lens before closing on the pair.
        fov+=pull*5;
        back+=pull*2.5f;
        shoulder+=pull*2.5f;
        float stance=f.open() ? ease(age/21) : f.phase==Phase::Storm ? 1-ease(age/25) : 0;
        back+=stance*1.4f;
        shoulder+=stance*1.8f;
        eye=player-d*back+x*shoulder+y*height;
        const float lift=.24f+.60f*max(stance,pull);
        focus=mix(player,boss,min(.46f,7.f/max(1.f,length3(boss-player))))+y*lift;
        if (f.orbit)
        {
            // The right stick sets the flight axis. Ease the shoulder
            // framing into Gaia's camera while retaining the chosen heading.
            const V axis=vec(f.viewForward()), across=unit(XMVector3Cross(axis,y));
            const V vertical=XMVector3Cross(across,axis);
            const float manual=ease(float(f.orbit)/Fight::ViewTicks);
            const float flightDepth=(.294f+.036f*f.speedBlend)*SceneScale;
            const V rest=-axis*back+across*shoulder+y*height;
            const V free=-axis*flightDepth+vertical*(.046f*SceneScale);
            const V offset=mix(rest,free,manual);
            // Shorten the arm looking up at the bottom of the shaft.
            // Keep the aim ray above the highest central rock and geyser.
            const float arm=min(1.f,(f.player.y+2.6f)/max(.01f,-XMVectorGetY(offset)));
            eye=player+offset*arm;
            focus=eye+mix(axis*min(.46f*length3(boss-player),7.f)+y*lift-rest,axis*12,manual);
            fov+=(45.f+7.f*f.speedBlend-fov)*manual;
        }
        if (f.phase==Phase::Intro)
        {
            // The retail opening looks across the shaft at a 55 degree FOV.
            // Keep the clip in this arena and curve around the flying player
            // on the way back to the exact flight camera.
            const float reveal=ease((age-148)/(Fight::IntroTicks-148));
            const float swing=ease(age/150);
            const float lift=ease(age/28)*(1-ease((age-35)/23));
            const float distance=9.82f+2.05f*(1-ease((age-35)/36))-1.82f*ease((age-131)/34);
            const V close=boss-d*distance+x*(1.5f-2.4f*swing)-y*.31f;
            eye=mix(close,eye,reveal)+x*(4.3f*sinf(reveal*XM_PI));
            focus=mix(boss-x*.52f+y*(.075f+.56f*lift),focus,reveal);
        }
        float bank=0;
        // Continue the pullback smoothly even on an early island impact.
        const bool blast=f.phase==Phase::Blast;
        const bool released=f.launched() || blast;
        if (blast) age+=f.launchAge;
        if (f.phase==Phase::Storm || released)
        {
            // Arc up past the fists, then dive beneath the contact line.
            // Alternate sides and keep the camera on the same arc at impact.
            const float t=released ? 1.f : age/Fight::LastPunch;
            const float side=f.leftSwipe()!=released ? 1.f : -1.f;
            const float join=released ? 1 : ease(t/.175f);
            const float climb=ease((t-.08f)/.29f);
            const float dive=ease((t-.40f)/.26f);
            const float sweep=ease((t-.68f)/.26f);
            const float out=ease((t-.90f)/.10f);
            // Cross the front of the hull, keeping both flanks in view.
            const float angle=side*(.78f-.92f*climb+.55f*dive-.62f*sweep+1.16f*out);
            const float tilt=-.22f+.66f*climb-.55f*dive+.16f*sweep+.15f*out;
            const float dist=5.28f+climb*1.15f-dive*1.62f-sweep*.46f+out*4.22f;
            const V pivot=player+d*(1.26f+.24f*climb)+y*(.24f-.15f*climb);
            const V axis=(x*sinf(angle)-d*cosf(angle))*cosf(tilt)+y*sinf(tilt);
            const float orbit=join*(1-out);
            V closeFocus=mix(pivot,boss-d*.82f,orbit);
            V closeEye=closeFocus+axis*(dist+3.85f*orbit);
            float lens=49.f-6.f*climb+7.f*dive-6.f*sweep+16.f*out;
            bank=side*join*(.074f-.18f*climb+.22f*dive-.19f*sweep+.076f*out);
            if (released)
            {
                // Follow the last jab out without a cut or a charge pose.
                const bool finish=f.finishing();
                const float pullback=ease(age/(finish ? 34.f : 41.f));
                const V toEye=finish ? player+x*1.88f+y*1.18f-d*6.15f : eye;
                const V toFocus=finish ? player+d*16.f+y*.62f : focus;
                closeEye=mix(closeEye,toEye,pullback);
                closeFocus=mix(closeFocus+d*(1.67f*ease(age/7.f)),toFocus,pullback);
                lens+=((finish ? 43.f : 55.f)-lens)*pullback;
                bank*=1-pullback;
            }
            eye=mix(eye,closeEye,join);
            focus=mix(focus,closeFocus,join);
            fov+=(lens-fov)*join;
        }
        if (f.phase==Phase::Clear)
        {
            eye=player+x*1.88f+y*1.18f-d*6.15f;
            focus=player+d*16.f+y*.62f;
            fov=43.f;
        }

        forward=unit(focus-eye);
        right=unit(XMVector3Cross(forward,y));
        up=XMVector3Cross(right,forward);
        right=right*cosf(bank)+up*sinf(bank);
        up=XMVector3Cross(right,forward);
        screen=M(right,up,-forward,XMVectorSet(0,0,0,1));
    }
};

#include "dragoon_title.inl"

struct Scene
{
    Title title;
    bool reverseDepth=false;
    V startOrigin{}, swingCenter[2]{};
    static constexpr float DrillLength=16.f*.32f;
    static const char *swingClip(bool left) { return left ? "drill_swing_left" : "drill_swing_right"; }
    bool ready=false;
    Rig machine{};
    Skin steel, glass, sonic;
    Mesh sky, mantle, cliffs, clouds, backdrop, horizon;
    Mesh shards, pellet, flame, smoke, light, electric, ripple;
    Mesh crystal, drillAura, thunder, slash, shock, sphere, iceWave, jet, vulcan;
    Mesh gunAura, gunSparks, gunSlash, gunSmoke, iceRing, iceLines;
    Mesh iceCone, iceGlow, iceMist, iceBurst, brass, flakes, iceFlash;
    Mesh trails,ptLine,ptRing,muzzleRing,iceWind,iceSlash,iceShock;
    #include "dragoon_particles.inl"
    Mesh jetSheen,jetFan,jetBlade,jetEdge,jetEmbers,drillWind,wireA,wireB,chargeLine,barrier;
    Mesh steam,ventSmoke,exhaust,cloud,hotSpark,ion,chargeCircle;
    Mesh drillFlash,coldLight,fallCrown;
    #include "dragoon_freeze.inl"
    #include "dragoon_atmosphere.inl"
    #include "dragoon_arena.inl"
    Camera camera;
    #include "dragoon_shadows.inl"
    Point gun{};
    static constexpr const char *sockets[Fight::Barrels]={
        "GunGuideA","GunGuideB","GunGuideC","GunGuideD","GunGuideE","GunGuideF"};
    void open(View &g)
    {
        File file("SoloGaia/Dragoon/Scene.bin");
        if (file.n()!=110) throw runtime_error("Egg Dragoon scene version mismatch");
        g.loadTextures(file,"mat_dragoon_name","EGG DRAGOON");
        machine.read(file);
        machine.readClips(file);
        for (auto skin:{&steel,&glass,&sonic}) skin->read(g,file);
        // The archived eye boards lack the guest's per-material gaze offsets.
        // Centre each iris in its own visible opening for the reverse angle.
        for (size_t i=0;i<sonic.parts.size();++i)
            if (sonic.parts[i].tex=="ed/chr_supersonic_eye_dif")
                for (auto &vertex:sonic.parts[i].vb)
                {
                    vertex.uv.x+=vertex.p.x<0 ? .105f : -.105f;
                    vertex.uv.y-=.045f;
                }
        for (auto mesh:{&sky,&mantle,&cliffs,&clouds}) g.load(file,*mesh);
        // Recess the ground spires under the launch path. Preserve the
        // suspended Egg Dragoon islands at the scale of the descent.
        const size_t terrainCount=cliffs.size();
        for (auto &part:cliffs)
        {
            float low=FLT_MAX, sink=0, clearance=-FLT_MAX;
            for (auto &vert:part.vb)
            {
                const auto &p=vert.p;
                low=min(low,p.y);
                clearance=max(clearance,.22f*hypotf(p.x,p.z)-4.5f-p.y);
                sink=max(sink,p.y-(.22f*hypotf(p.x,p.z)-7.8f));
            }
            float shift=low>0 ? max({clearance,9.f-low,-.44f*low}) : -sink;
            for (auto &vert:part.vb) vert.p.y+=shift;
        }
        buildRim();
        placeVents();
        for (auto mesh:{&drillAura,&thunder,&slash,&shock,&sphere,&iceWave,&jet,&vulcan,
                       &gunAura,&gunSparks,&gunSlash,&gunSmoke,&iceRing,&iceLines,
                       &iceCone,&iceGlow,&iceMist,&iceBurst,&jetSheen,&jetFan,&jetBlade,&jetEdge,
                       &jetEmbers,&drillWind,&wireA,&wireB,&chargeLine,&barrier,
                       &ptLine,&ptRing,&muzzleRing,&iceWind,&iceSlash,&iceShock,&crystal,&plumeArch})
            g.load(file,*mesh);
        readEmitters(file);
        openAtmosphere(g);
        title.read(g,file);
        if (machine.N!=121 || g.sonic.N!=111 || machine.clips.size()!=23 ||
            machine.clips.at("balkan_s").size()!=size_t(machine.N)*((Fight::FirstFire-Fight::CockStart)/2+1) ||
            machine.clips.at("start").size()!=size_t(machine.N)*(Fight::StartMotion/2+1) ||
            sky.empty() || mantle.empty() || mantle.front().vb.empty() || cliffs.empty())
            throw runtime_error("Egg Dragoon scene incomplete");
        for (const char *socket:sockets)
            if (!machine.id.contains(socket)) throw runtime_error("Missing Dragoon barrel");
        for (auto socket:{"MachineGun","GunGuideCenter","DrillBody","HeadBaria","Canopy",
                          "SideBurner_L","SideBurner_R","BackBurnerA","BackBurnerB","BackBurnerC",
                          "BackBurnerD","BackBurnerE","BackBurnerF"})
            if (!machine.id.contains(socket)) throw runtime_error("Missing Dragoon emitter");
        for (int i=0;i<2;++i)
        {
            if (machine.clips.at(swingClip(i!=0)).size()!=size_t(machine.N)*69)
                throw runtime_error("Incomplete Egg Dragoon drill swing");
            machine.layer(swingClip(i!=0),Fight::swingFrame(0)/30.f);
            machine.place("Chest1",v(),.32f,XMMatrixIdentity());
            swingCenter[i]=drillTip();
        }
        machine.layer("start",0);
        machine.place("",v(),1,XMMatrixIdentity());
        startOrigin=machine.pos("Chest1");
        // The crown's upper atlas cell is clear. Use the lower cell here
        // without editing the original mesh used by the Gaia route.
        fallCrown=g.splash;
        for (auto &part:fallCrown)
            for (auto &vertex:part.vb) vertex.uv.y+=.5f;
        buildIce(g);
        // The 64 contacts use two authored poses. Build each once while
        // loading. Only the transform and the shadow change with each hit.
        if (g.sonic.authored.size()<size_t((Fight::RightHit+1)*g.sonic.N))
            throw runtime_error("Missing D21 contact poses");
        for (int i=0;i<2;++i)
        {
            strikeImages[i]=sonic.parts;
            sonic.deform(g.sonic,g.sonic.authored.data()+Fight::contactPose(i)*g.sonic.N,strikeImages[i]);
        }
        // Reserve the maximum ribbon sizes once. Reuse both CPU arrays
        // while the GPU continues to consume independent frame uploads.
        for (auto *strip:{&trails,&smear})
        {
            strip->resize(1);
            strip->front().tex="white";
            strip->front().vb.reserve(17*12);
            strip->front().ib.reserve(17*30);
        }
        g.prepareEffectDepth();
        terrainShadows(g);
        g.bill(horizon,sky.front().tex.c_str());
        g.bill(backdrop,"white");
        g.bill(shards,"ed/eff_boss_egb_ice_pt02");
        g.bill(pellet,"ed/eff_boss_egb_vulcan_pt01");
        g.bill(brass,"ed/eff_boss_egb_pt00");
        g.bill(flakes,"ed/eff_boss_egb_ice_pt01");
        g.bill(iceFlash,"ed/eff_boss_egb_ice_light00");
        g.bill(flame,"ed/eff_em_chse_exp_fire00");
        g.bill(smoke,"ed/eff_em_chse_exp_cloud00");
        g.bill(light,"ed/eff_em_chse_exp_light00");
        g.bill(electric,"ed/eff_boss_egb_drill_thunder06");
        g.bill(ripple,"ed/eff_boss_egb_ice_shock01");
        g.bill(steam,"ed/eff_common_steam00");
        g.bill(ventSmoke,"ed/eff_boss_egb_smoke00");
        g.bill(exhaust,"ed/eff_boss_col_breath00");
        g.bill(cloud,"ed/eff_common_cloud00");
        g.bill(hotSpark,"ed/eff_em_span_thunder_pt00");
        g.bill(ion,"ed/eff_boss_egb_jet_pt01");
        g.bill(chargeCircle,"ed/eff_boss_egb_drill_circle00");
        g.bill(drillFlash,"ed/eff_boss_egb_drill_light00");
        g.bill(coldLight,"ed/eff_boss_col_ice_ball00");
        g.bill(coldDust,"ed/eff_cmn_cold_dust");
        // Retain the suspended models as independently moving instances
        // after the original terrain has contributed to light and clearance.
        Mesh suspended;
        for (size_t i=0;i<terrainCount;++i)
            if (std::all_of(cliffs[i].vb.begin(),cliffs[i].vb.end(),[](auto &a){return a.p.y>0;}))
            {
                suspended.push_back(std::move(cliffs[i]));
                cliffs[i].vb.clear();
            }
        std::erase_if(cliffs,[](auto &part){return part.vb.empty();});
        batchStone(cliffs);
        g.cacheScenery({&strikeImages[0],&strikeImages[1],&mantle,&lavaShade,&cliffs,&clouds,&horizon,
                        &fallCrown,&drillAura,&thunder,
                        &slash,&shock,&sphere,&iceWave,&jet,&vulcan,&gunAura,&gunSparks,&gunSlash,
                        &gunSmoke,&iceRing,&iceLines,&iceCone,&iceGlow,&iceMist,&iceBurst,
                        &jetSheen,&jetFan,&jetBlade,&jetEdge,&jetEmbers,&drillWind,&wireA,&wireB,
                        &chargeLine,&barrier,&ptLine,&ptRing,&muzzleRing,&iceWind,&iceSlash,
                        &iceShock,&crystal,&plumeArch,&suspended,&tower,&spiral,&spray});
        prepareIslands(suspended);
        ready=true;
    }
    void poseMachine(const Fight &f)
    {
        const V boss=vec(f.boss), player=vec(f.framingPlayer()), face=unit(player-boss);
        auto &r=machine;
        float age=float(f.age);
        if (const int start=f.startMotionAge(); start>=0)
        {
            // Opening and both recoveries share the full motion and anchor.
            // Recentering Chest1 each frame would erase the lift and sweep.
            r.layer("start",start/60.f);
            M facing=axes(face);
            r.place("",boss-XMVector3TransformNormal(startOrigin*.32f,facing),.32f,facing);
            return;
        }
        // Preserve the authored wait_l vertical and fore/aft excursions.
        // Root travel down the original shaft belongs to the old arena.
        const int chest=r.id.at("Chest1");
        const auto &base=r.clips.at("wait_l")[chest].p;
        const float hoverTime=max(0,f.tick-f.hoverStart)/60.f;
        r.layer("wait_l",hoverTime,1,true);
        const auto idle=r.pose[chest].p;
        float bob=1, aimWeight=0, lift=0;
        if (f.phase==Phase::Cannons)
        {
            const float firing=age-Fight::FirstFire;
            const float stop=age-f.lastFire();
            if (firing<0)
            {
                // Keep the arm free during the original backswing.
                const float cock=max(0.f,age-Fight::CockStart);
                r.layer("balkan_s",cock/60.f,ease(cock/8.f));
                aimWeight=ease((firing+21)/19.f);
            }
            else
            {
                const float windDown=ease((stop-4)/7.f);
                const float beat=firing/(f.shotGap()*7.5f);
                r.layer("balkan_pose",firing/60.f,1,true);
                r.layer("balkan_shot",beat,1-windDown,true);
                r.layer(f.leftSwipe() ? "balkan_shot_move_r" : "balkan_shot_move_l",
                        beat,.46f*ease(firing/16)*(1-windDown),true);
                if (stop>4) r.layer("balkan_e",(stop-4)*(29.f/44.f/30.f),windDown);
                aimWeight=1-ease((stop-5)/10.f);
                if (!f.health) r.layer("wait_l",hoverTime,ease((stop-39)/12),true);
            }
        }
        if (f.phase==Phase::IceCharge)
        {
            // bazooka_s contains the complete torso turn and fin opening.
            // The similarly named bazooka_pose has already closed the fins.
            r.layer("bazooka_s",min(1.f,age/60.f)*(34.f/30.f),ease(age/7.f));
            if (age>=60) r.layer("bazooka_s_pose",(age-60)/60.f,ease((age-60)/5));
            aimWeight=ease((age-42)/18.f);
            lift=(r.pose[chest].p.y-base.y)*.32f;
            bob=1-ease(age/10.f);
        }
        if (f.phase==Phase::IceFlight)
        {
            r.layer("bazooka_s_pose",(Fight::ChargeTicks-60)/60.f);
            r.layer("bazooka_shot",age/39.f,ease(age/3));
            lift=(r.pose[chest].p.y-base.y)*.32f;
            aimWeight=1-ease(age/10);
            bob=0;
        }
        if (f.phase==Phase::IceReset)
        {
            r.layer("bazooka_shot",.21f+age/36.f,1-ease((age-63)/10));
            if (age>61) r.layer("bazooka_e",(age-61)/60.f,ease((age-61)/9)*(1-ease((age-101)/12)));
            if (!f.iceCaught) r.layer("wait_l",hoverTime,ease(age/Fight::MissTicks),true);
            bob=ease(age/18);
        }
        const int swing=f.swipeAge();
        if (f.phase==Phase::Drill && swing<0)
        {
            // Continue from the actual ice release pose as the body banks.
            r.layer("bazooka_shot",(f.iceFlightTicks+age)/39.f,1-ease(age/16));
            r.layer("drill_s",1.6f*ease(age/16),ease(age/14));
            r.layer("drill_s_loop",max(0.f,age-16)/60.f,ease((age-14)/4),true);
            lift=(r.pose[chest].p.y-base.y)*.32f*(1-ease(age/16));
            bob=ease(age/16);
        }
        if (f.vulnerable())
        {
            r.layer("tired",f.tick/60.f,1,true);
            if (f.open() && age<36) r.layer("damage_big",age/40.f,1-ease(age/36));
            if (f.flash) r.layer("damage_small",.1f+(13-f.flash)*.023f,.54f*ease(f.flash/8.f));
        }
        if (f.phase==Phase::Recovering && f.age<Fight::RestartBlend)
        {
            r.layer("tired",f.tick/60.f,1,true);
            r.layer("start",0,ease(age/Fight::RestartBlend));
            bob=0;
        }
        if (f.launched())
        {
            r.layer("tired",f.tick/60.f,1,true);
            if (f.finishing())
            {
                r.layer("destroy_s",age/24.f,ease(age/6));
                // destroy_shot ejects the drill 100 model units from its
                // joint. Retain the seated local mount throughout the roll.
                const int drill=r.id.at("DrillBody");
                const auto mount=r.pose[drill].p;
                r.layer("destroy_shot",age/72.f,ease((age-4)/14));
                r.pose[drill].p=mount;
            }
            else if (f.age<Fight::Recover)
            {
                r.layer("damage_big",age/52.f,ease(age/6));
                r.layer("start",0,ease((age-Fight::Recover+14)/14));
            }
            else r.layer("wait_l",hoverTime,1,true);
            bob=!f.finishing() && f.age>Fight::Hover ? 1.f : 0.f;
        }
        // Carry the swing over the next state. A parry deflects the
        // arm and blends into damage_big. A hit plays the whole return.
        const bool counter=f.open();
        const float swingWeight=ease((swing+38)/7.f)*
            (1-ease(counter ? swing/11.f : (swing-40)/float(Fight::SwipeEnd-40)));
        if (swingWeight>0)
        {
            const float frame=counter ? 38.f-.91f*ease(swing/7.f) : Fight::swingFrame(swing);
            r.layer(swingClip(f.leftSwipe()),frame/30.f,swingWeight);
        }
        const float hoverRoll=.055f*sinf(f.tick*.054f);
        const float roll=f.phase==Phase::Launch ? age*.19f :
                         counter ? hoverRoll*swingWeight+.035f*sinf(age*1.87f)*(1-swingWeight) : hoverRoll;
        const float sway=f.phase==Phase::Recovering ? ease((age-Fight::RestartBlend-Fight::StartMotion)/24.f) :
                         f.phase==Phase::Intro ? ease((age-Fight::StartMotion)/24.f) :
                         f.phase!=Phase::Knockback ? 1.f : f.age<Fight::Recover ?
                         1-ease((age-Fight::Recover+14)/14) : ease((age-Fight::Hover)/24.f);
        M orientation=rot(0,0,roll*sway)*axes(face);
        // Aim the centre pose of the arc once, leaving the elbow and tip
        // free to travel past Sonic on either side of the contact frame.
        const float align=ease((swing+16)/12.f)*(1-ease(swing/(counter ? 10.f : 15.f)));
        if (align>0)
        {
            const V center=XMVector3TransformNormal(swingCenter[f.leftSwipe()],orientation);
            orientation*=aim(center,face,align);
        }
        if (f.phase==Phase::Storm) bob=1-ease(age/Fight::StormStart);
        if (f.open()) bob=1-ease((age-10)/18);
        bob*=1-align;
        const V offset=v(0,lift+(idle.y-base.y)*(.32f*bob),0)+face*((idle.z-base.z)*(.32f*bob));
        r.place("Chest1",boss+offset,.32f,orientation);
        if (aimWeight>0)
        {
            const V aimPoint=vec(f.sight);
            r.bend("Shoulder_R","GunGuideCenter",aimPoint,.49f*aimWeight);
            r.bend("Elbow_R","GunGuideCenter",aimPoint,.84f*aimWeight);
            // Finish on the assembly itself so its forward axis coincides
            // with the sight line used at release, even at the arena edge.
            r.bend("MachineGun","GunGuideCenter",aimPoint,aimWeight);
        }
        // GunGuideA through F inherit the rotation of MachineGun. The
        // larger central emitter is only used by the charged ice attack.
        gun=point(r.pos(f.phase==Phase::Cannons ? sockets[f.barrel] : "GunGuideCenter"));
    }
    #include "dragoon_player.inl"
    void sprite(View &g,Mesh &mesh,V pos,float radius,V color,float angle=0)
    {
        g.draw(mesh,scale(radius)*rot(0,0,angle)*camera.screen*tr(pos),7,color);
    }
    void arc(View &g,V from,V to,float width,float seed,bool gold=false)
    {
        V p=from;
        for (int i=1;i<=7;i++)
        {
            V next=mix(from,to,float(i)/7);
            const float t=seed+2.47f*i;
            if (i<7) next+=(camera.right*cosf(t)+camera.up*sinf(t*2.48f))*width*3.3f;
            g.beam(p,next,width*1.6f,gold ? rgba(1.64f,.75f,.012f,.95f) : rgba(.30f,.15f,1.f,.66f),7);
            g.beam(p,next,width*.52f,gold ? rgba(1.3f,1.2f,.51f,1) : rgba(.74f,.96f,1.f,1),7);
            p=next;
        }
    }
    #include "dragoon_thrusters.inl"
    #include "dragoon_volley.inl"
    #include "dragoon_swipe.inl"
    void weapons(View &g,const Fight &f)
    {
        const V boss=vec(f.boss);
        const float tick=float(f.tick), age=float(f.age);
        if (f.phase!=Phase::Blast && f.phase!=Phase::Clear)
        {
            const float savedTime=g.shotTime;
            g.shotTime=tick/60.f;
            cockpit(g,tick);
            thrusters(g,f);
            g.shotTime=savedTime;
            discharge(g,f);
            malfunction(g,f);
        }
        if (f.phase==Phase::Down) return;
        burstEffects(g,f);
        iceEffects(g,f);
        if (f.phase==Phase::IceReset && f.iceCaught) freezeEffects(g,f);
        if ((f.phase==Phase::Drill || f.phase==Phase::IceReset) && age<15)
        {
            sprite(g,ripple,vec(f.icePoint),age*.21f,rgba(.38f,.88f,1,1-age/15));
            g.draw(iceWave,scale(.038f*age)*rot(0,tick*.05f,0)*tr(vec(f.icePoint)),7,
                   rgba(.56f,.95f,1,1-age/15));
        }
        swipeEffects(g,f);
        if (f.vulnerable())
        {
            const char *joints[]={"MachineGun","Shoulder_R","Chest1","Shoulder_L","DrillBody"};
            int i=(f.tick/4)%4;
            arc(g,machine.pos(joints[i]),machine.pos(joints[i+1]),.068f,tick);
            sprite(g,smoke,boss+camera.up*(2.25f+fmodf(age*.043f,2.f)),1.85f,
                   rgba(.45f,.23f,.15f,.6f),tick*.021f);
        }
        if (f.open() && age<12)
        {
            const float hit=age/12.f;
            g.draw(shock,scale(.14f+.13f*hit)*camera.screen*tr(vec(f.impact)),7,
                   rgba(.58f,.38f,1,.62f*(1-hit)));
        }
    }
    #include "dragoon_storm.inl"
    void strikes(View &g,const Fight &f)
    {
        if (f.vanished())
        {
            dashPunches(g,f);
            return;
        }
        const float tick=float(f.tick);
        if (f.flash && !f.open())
        {
            V at=vec(f.impact);
            float u=f.flash/18.f;
            sprite(g,g.spark,at,.65f+u*2.65f,rgba(1,.66f,.19f,.93f),tick*.28f);
            sprite(g,g.finishWave,at,3.7f*(1-u),rgba(1,.7f,.35f,sat(2*u)),tick*.07f);
            for (int i=0;i<8;i++)
            {
                float a=i*2.4f;
                V ray=(camera.right*cosf(a)+camera.up*sinf(a))*((1-u)*(2.4f+i*.13f));
                g.beam(at+ray*.64f,at+ray,.054f,rgba(1,.59f,.08f,sat(2*u)),7);
            }
        }
    }
    void speedLines(View &g,const Fight &f)
    {
        // Use the same antialiased, depth-tested ribbon pass as Dark Gaia.
        // The trailing edge tapers to zero so thrust has no visible end caps.
        if (f.phase!=Phase::Launch) return;
        const V p=vec(f.player), d=unit(vec(f.boss)-p);
        const V right=unit(XMVector3Cross(d,v(0,1,0))), up=XMVector3Cross(right,d);
        auto &line=trails.front();
        auto &vertices=line.vb;
        auto &indices=line.ib;
        vertices.clear();
        indices.clear();
        auto streak=[&](V head,V tail,float width,float alpha,V color) {
            V tangent=unit(XMVector3Cross(head-tail,camera.eye-head));
            const int base=int(vertices.size());
            for (int i=0;i<6;i++)
            {
                float t=i*.2f;
                float cover=sinf(t*XM_PI);
                V center=mix(tail,head,t);
                for (int sign:{-1,1})
                {
                    Vertex a{};
                    XMStoreFloat3(&a.p,center+tangent*(width*cover*sign));
                    XMStoreFloat3(&a.n,color);
                    a.uv={alpha*cover*cover,float(sign)};
                    vertices.push_back(a);
                }
                if (!i) continue;
                for (int k:{0,1,2,1,3,2}) indices.push_back(static_cast<unsigned short>(base+2*i-2+k));
            }
        };
        for (int i=0;i<17;i++)
        {
            float a=i*2.4f;
            float length=16+f.age*.17f;
            float radius=1.6f+.24f*(i%6);
            V radial=right*cosf(a)+up*sinf(a);
            float phase=fmodf(f.tick*.062f+i*.37f,1.f);
            V start=vec(f.boss)+radial*radius-d*(phase*length*.45f);
            float opacity=(.54f+.4f*sinf(phase*XM_PI))*
                (1-ease((f.age-52)/49.f));
            float width=(.021f+.012f*(i%5))*(1+f.age*.046f);
            streak(start,start-d*length+radial*.23f,width,opacity,v(1,.6f,.1f));
        }
        line.size=int(indices.size());
        g.draw(trails,XMMatrixIdentity(),17);
    }
    void ending(View &g,const Fight &f)
    {
        V at=vec(f.boss);
        const float age=float(f.age);
        if (f.phase==Phase::Launch)
        {
            // A short wake marks the receding machine even after the
            // moving pieces become smaller than the distant cinders.
            V line=unit(at-vec(f.player));
            float rise=ease(age/78), flare=ease((age-Fight::LaunchTicks+12)/12);
            sprite(g,light,at,2+rise*5+flare*11,rgba(1,.45f,.06f,.53f*rise+flare));
            for (int i=0;i<11;++i)
            {
                const float p=fmodf(age*.046f+i*.091f,1.f), a=i*2.4f;
                V offset=camera.right*cosf(a)+camera.up*sinf(a);
                V c=at+offset*(1.3f+p*3.5f)-line*(p*(9+26*rise));
                sprite(g,smoke,c,1.6f+3*p,rgba(.61f,.14f,.03f,.5f*rise*(1-p)),a+age*.04f);
                sprite(g,flame,c,1.4f+rise,rgba(1,.54f,.11f,rise*(1-p)*(1-p)),a);
            }
            return;
        }
        if (f.phase!=Phase::Blast) return;
        const float t=age/60, fade=1-ease((age-77)/63);
        float shock=1-std::pow(.95f,age);
        const float size=clamp(length3(at-camera.eye)/156.f,.16f,1.f);
        sprite(g,g.halo,at,size*(26+64*ease(age/22)),rgba(1.5f,.8f,.39f,1-ease(age/48)));
        for (int i=0;i<35;i++)
        {
            const float delay=(i*17)%36, life=age-delay;
            if (life<0) continue;
            const float a=i*2.4f, u=1-std::pow(.956f,life);
            V outward=camera.right*cosf(a)+camera.up*sinf(a);
            V c=at+(outward*(u*(8+float(i%6)*4.33f))+camera.up*(.135f*life))*size;
            float r=(10.4f+(i%7)*1.8f)*ease(life/13)*size;
            g.draw(smoke,scale(r*1.54f)*rot(0,0,a+t*.43f)*camera.screen*tr(c+camera.up*(5*size)),4,
                   rgba(.21f,.058f,.033f,fade*(.29f+.59f*ease((life-28)/60))));
            sprite(g,flame,c,r,rgba(1.61f,.66f,.13f,fade*(1-ease((life-26)/75))),a-t*.6f);
        }
        sprite(g,g.halo,at,(46+18*shock)*size,rgba(1,.36f,.04f,.9f*fade));
    }
    void environment(View &g,float tick,float radians,float light)
    {
        const auto &c=camera;
        // Interpolate a ray in world space. Sampling the supplied sky by
        // direction avoids the UV split at the top of the descent dome.
        const float height=684.f*tanf(radians*.5f)*1.10f;
        g.draw(horizon,XMMatrixScaling(height*g.aspect,height,1)*c.screen*
                       tr(c.eye+c.forward*684.f),31,
               rgba(float(g.images.at("ed/egbboss_stone_hh_skycriff01_dif")),
                    float(g.images.at("ed/egbboss_stone_hh_skycriff01_nrm")),0));
        const auto view=XMMatrixLookToRH(c.eye,c.forward,c.up);
        if (!g.drawDragoonLava(view,c.projection,mantle.front().vb.front().p.y))
        {
            // Keep the local descent surface during a missing host pass.
            g.shotTime=tick*.00023f;
            g.draw(mantle,XMMatrixIdentity(),24,rgba(float(g.images.at("ed/lava02_dif")),
                   float(g.images.at("ed/lava_nrm")),float(g.images.at("ed/lava_nrm02")),
                   float(g.images.at("ed/lava_nrm03"))));
        }
        else
            g.draw(lavaShade,XMMatrixIdentity(),32,rgba(.095f,.021f,.033f,1));
        g.draw(cliffs,XMMatrixIdentity(),25,rgba(0,0,0,light));
        g.draw(clouds,rot(0,tick*.00013f,0),33,rgba(.34f,.151f,.074f,.44f));
    }
    void rankArena(View &g,int tick,float fov)
    {
        // The Results camera is measured in the player's local frame.
        // Match its projection exactly so the host victory animation and
        // animated arena share depth on either side of the white fade.
        auto &c=camera;
        c.eye=v(.3882f,.3713f,2.9246f);
        c.forward=unit(v(.1576f,.16535f,-.97357f));
        c.right=unit(XMVector3Cross(c.forward,v(0,1,0)));
        c.up=XMVector3Cross(c.right,c.forward);
        c.screen=M(c.right,c.up,-c.forward,XMVectorSet(0,0,0,1));
        c.fov=XMConvertToDegrees(fov);
        c.projection=XMMatrixPerspectiveFovRH(fov,g.aspect,.1f,10000.f);
        g.f.eye=c.eye;
        g.f.vp=XMMatrixLookToRH(c.eye,c.forward,v(0,1,0))*c.projection;
        if (reverseDepth) g.f.vp=g.f.vp*XMMatrixScaling(1,1,-1)*XMMatrixTranslation(0,0,1);
        const V savedTex=g.f.shotTex;
        g.f.shotTex=rgba(float(g.images.at("ed/terrain_shadows")),0,0,0);
        environment(g,float(tick),fov,0);
        floatingField(g,tick,fov,0,false);
        g.f.shotTex=savedTex;
        vents(g,tick);
    }
    float lightSource(View &g,const Fight &f)
    {
        // A signed intensity selects warm impacts or the cold charge.
        V source=vec(f.boss);
        float intensity=0;
        if (f.phase==Phase::Blast) intensity=6.f*(1-ease(f.age/64.f));
        else if (f.flash) { source=vec(f.impact); intensity=.68f*min(1.f,f.flash/5.f); }
        else if (f.phase==Phase::IceCharge || f.phase==Phase::IceFlight)
        {
            source=machine.pos("GunGuideCenter");
            intensity=f.phase==Phase::IceCharge ? -.82f*ease(f.age/82.f) : -1.f;
            for (const auto &shot:f.shots) if (shot.ice && shot.life) source=vec(shot.position);
        }
        else if (f.iceCaught) { source=vec(f.player); intensity=-(1-ease((f.age-Fight::Shatter)/16.f)); }
        else if (f.hitTime) { source=vec(f.shotContact); intensity=f.hitTime*.055f; }
        else if (f.fire) { source=vec(gun); intensity=f.fire*.19f; }
        g.f.shotTex=rgba(float(g.images.at("ed/terrain_shadows")),XMVectorGetX(source),
                         XMVectorGetY(source),XMVectorGetZ(source));
        return intensity;
    }
    V impactShake(const Fight &f,float aspect) const
    {
        if (hero.dead || f.phase==Phase::Down) return v();
        // Keep the aim and the HUD still. Use Gaia's actual hit history
        // for the D21 combinations and its decaying impulse for other hits.
        if (f.open() && f.age>=18) return impactOffset(hero,aspect);
        V displacement=v();
        auto pulse=[&](int age,int span,float strength,float angle) {
            if (age<0 || age>=span) return;
            const float fade=1-float(age)/span;
            const float j=cosf(age*.96f), k=.22f*sinf(age*1.29f);
            displacement+=v(cosf(angle)*j+sinf(angle)*k,sinf(angle)*j-cosf(angle)*k)
                         *(strength*fade*fade);
        };
        if (f.hitTime) pulse(9-f.hitTime,6,f.blockedHit ? 2.55f : 6.f,(f.fired&1) ? -.72f : -2.36f);
        if (f.iceCaught && f.phase==Phase::IceReset)
        {
            pulse(f.age,13,9.f,-1.37f);
            pulse(f.age-Fight::Shatter,13,11.f,.93f);
        }
        if (f.open() || f.phase==Phase::Cannons)
            pulse(f.swipeAge(),18,f.open() ? 15.f : 17.f,f.leftSwipe() ? -2.44f : -.71f);
        if (f.phase==Phase::Storm)
        {
            // Short, alternating taps keep the accelerating flurry readable.
            for (int i=int(Fight::Contacts.size())-1;i>=0;--i)
            {
                const int age=f.age-Fight::Contacts[i];
                if (age>=6) break;
                pulse(age,6,4.2f-1.6f*f.stormSpeed(),i%2 ? -.45f : -2.65f);
            }
        }
        if (f.launched()) pulse(f.age,18,19.f,-1.16f);
        if (f.phase==Phase::Blast) pulse(f.age,44,18.f,-1.22f);
        return XMVectorMultiply(displacement,v(1.f/(360.f*aspect),1.f/360.f));
    }
    void draw(View &g,const Fight &f)
    {
        const Fight &action=hero.dead ? fallAttack : f;
        if (hero.dead) fallCamera(f);
        else camera.track(f);
        const auto &c=camera;
        float fov=XMConvertToRadians(c.fov);
        if (g.aspect<16.f/9) fov=2*atanf(tanf(fov*.5f)*(16.f/9)/g.aspect);
        const float nearZ=.1f*(Fight::Altitude-mantle.front().vb.front().p.y)/471.f;
        camera.projection=XMMatrixPerspectiveFovRH(fov,g.aspect,nearZ,720.f)*tr(impactShake(f,g.aspect));
        g.f.eye=c.eye;
        g.f.vp=XMMatrixLookAtRH(c.eye,c.focus,c.up)*c.projection;
        if (reverseDepth) g.f.vp=g.f.vp*XMMatrixScaling(1,1,-1)*XMMatrixTranslation(0,0,1);
        const float tick=float(f.tick);
        M ident=XMMatrixIdentity();
        // The original terrain, pilot, machine and player all write to
        // the same world depth attachment, before the game's resolve.
        const bool machinePresent=f.phase!=Phase::Blast && f.phase!=Phase::Clear;
        if (machinePresent) poseMachine(action);
        const V savedTex=g.f.shotTex;
        const float light=lightSource(g,action);
        environment(g,tick,fov,light);
        effectsPending=false;
        floatingField(g,f.tick,fov,light,true);
        vents(g,f.tick);
        airborne(g,f,fov);
        if (machinePresent)
        {
            steel.deform(machine);
            actorShadow(g,steel.parts,machine.pos("Chest1"),false);
            glass.deform(machine);
            float hit=f.flash*.016f;
            g.draw(steel.parts,ident,22,rgba(hit,hit*.48f,hit*.2f,light));
            g.draw(glass.parts,ident,34,rgba(f.vulnerable() ? 1.f : 0.f,
                   .5f+.5f*sinf(.092f*tick),f.phase==Phase::IceCharge ? ease(f.age/70.f) : 0.f));
        }
        if (!f.vanished())
        {
            M orientation=poseSonic(g,f);
            // Draw the full set of native materials together. Retain
            // the same posed source mesh for frost and projected shadows.
            const bool native=g.drawDragoonPlayer();
            if (!native || f.frozen()) sonic.deform(g.sonic);
            actorShadow(g,sonic.parts,g.sonic.pos("Hips"),true,1,nullptr,native && !f.frozen());
            if (!native) g.draw(sonic.parts,ident,23,rgba(1,1,1,light));
            effectsOrientation=orientation;
            effectsPending=hero.dead || hero.stun || f.open() || f.boost ||
                (hero.boostStart>=0 && hero.t-hero.boostEnd<7 && !f.frozen()) ||
                any_of(begin(f.bursts),end(f.bursts),[](const auto &hit) {
                    return hit.ring>=0 && Fight::ImpactTicks-hit.life<Fight::RingTicks;
                });
        }
        g.f.shotTex=savedTex;
        speedLines(g,f);
        weapons(g,action);
        strikes(g,f);
        ending(g,f);
        if (f.phase==Phase::Intro) title.draw(g,f.age-Fight::TitleStart,reverseDepth);
    }
};
static Scene scene;
} // namespace Egg
