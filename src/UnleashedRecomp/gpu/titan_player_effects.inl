static V playerCenter(const Battle &b, float perspective)
{
    return b.pos + b.up * (.0018f * sinf(3.7f * (b.t / 60.f)) * perspective);
}

static constexpr int shutterEnd = Rig::KickStart + Rig::SpinFrames + 4;
static bool activeStroke(const Battle &b)
{
    const int tick=b.poseTick;
    const int attack = clamp(tick/Rig::PunchFrames,0,2);
    return tick>0 && tick<shutterEnd &&
        !b.releaseTicks && !b.swat && !b.stun && !b.special && !b.dead && !b.win && !b.retryFrame &&
        b.t-b.trailStarts[attack] == tick-attack*Rig::PunchFrames;
}

static bool coverPlayer(View &g, const Battle &b, float perspective, M orientation, V actorCenter)
{
    auto &so = g.sonic;
    const int tick = b.poseTick;
    const M *prior = activeStroke(b) && !so.authored.empty() ? &so.authored[(tick-1)*so.N] : nullptr;
    g.cover(so,g.playerMask,g.playerShape,prior,scale(perspective)*orientation*tr(actorCenter));
    return prior != nullptr;
}

static void drawPlayerMotion(View &g, int tick, V actorCenter, V cam, V forward, float perspective, float fov)
{
    const float studioUnit=.074f*perspective;
    float depth=max(.001f,dot3(actorCenter-cam,forward));
    float pixels=studioUnit*g.height/(2.f*depth*tanf(XMConvertToRadians(fov)*.5f));
    g.renderAttackMotion(actorCenter,max(1.f,pixels),sat((shutterEnd-tick)/6.f));
}

// The arenas use different world units. Keep the shader, animation
// clock and depth bias in the same units as the posed Super Sonic rig.
static void drawReadyGold(View &g, const Battle &b, V cam, V forward, M cameraPlane, float perspective)
{
    if (b.gold <= .001f || b.arriving || b.dead || b.special || b.win)
        return;
    const float studioUnit = .074f * perspective;
    V torso = mix(g.sonic.pos("Hips"), g.sonic.pos("Spine1"), .73f);
    float depth = max(.001f, dot3(torso - cam, forward));
    float ratio = 1.f + .23f * studioUnit / depth;
    V anchor = cam + (torso - cam) * ratio;
    g.draw(g.halo, scale(1.925f * studioUnit * ratio) * cameraPlane * tr(anchor), 21,
           XMVectorSet(float(b.t % Rig::ComboFrames) / Rig::ComboFrames, b.gold, 1.5f, 1));
}

// Dragoon retains the player depth until the HDR pass has resolved.
static bool coverPlayer(View &g,const Battle &b,V actorCenter,float perspective,M orientation)
{
    return coverPlayer(g,b,perspective,orientation,actorCenter);
}
static void drawPlayerMotionAndGold(View &g,const Battle &b,V actorCenter,float perspective,
                                    V cam,V forward,const M &cameraPlane,float fov,bool prior)
{
    if (prior)
        drawPlayerMotion(g,b.poseTick,actorCenter,cam,forward,perspective,fov);
    drawReadyGold(g,b,cam,forward,cameraPlane,perspective);
}
