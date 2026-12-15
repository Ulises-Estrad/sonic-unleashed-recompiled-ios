// The game and the offline rig inspector sample exactly the same player pose.
// Turn into a pass while slowing into a corner. Differencing the current path at
// the turnaround gives a zero vector followed by a 180 degree reversal.
static M burstFacing(const Battle &b, M base)
{
    V home = XMQuaternionRotationMatrix(base);
    V q = home;
    for (int j = 0; j < 8; j++)
    {
        float t = 18.f + j * 14;
        V dir = unit(b.passPosition(t + 14) - b.passPosition(t));
        V side = unit(XMVector3Cross(dir, v(0, 1, 0)));
        if (length3(side) < .5f)
            side = b.burstRight;
        V up = unit(XMVector3Cross(side, dir));
        V next = XMQuaternionRotationMatrix(M(side, up, -dir, XMVectorSet(0, 0, 0, 1)));
        float span = j % 2 ? 4.f : 7.f;
        q = XMQuaternionSlerp(q, next, ease((b.special - t + span) / (2 * span)));
    }
    return XMMatrixRotationQuaternion(XMQuaternionSlerp(q, home, ease((b.special - 124.f) / 19.f)));
}
static M posePlayer(Rig &so, const Battle &b)
{
    float t = b.t / 60.f;
    V forward = b.forward, right = b.right, up = b.up, pos = b.pos;
    float twist = 0, roll = 0, bendBack = 0;
    const bool swatting = b.swat > 0;
    const int clip = swatting ? Rig::ComboFrames + (b.swatSide < 0 ? Rig::ParryFrames : 0)
                                + (Rig::ParryFrames - b.swat) : b.poseTick;
    const float acting = swatting ? ease(b.swat / 4.f) : b.poseWeight();
    float free = 1 - sat(acting);
    float lateral = fabsf(b.lean), reverse = sat(-b.thrust);
    float straight = b.special || b.arriving ? 1.f : sat(b.thrust) * (1 - lateral * .5f);
    so.layer("ssonic_idle", t, 1, true);
    so.layer(b.thrust > 0 ? "ssonic_movef" : "ssonic_moveb", t, fabsf(b.thrust) * .81f * free, true);
    so.layer(b.lean > 0 ? "ssonic_mover" : "ssonic_movel", t, lateral * .91f * free, true);
    so.layer(b.ascend > 0 ? "ssonic_moveu" : "ssonic_moved", t, fabsf(b.ascend) * .88f * free, true);
    so.layer("ssonic_boostf", t, straight * b.boost * free, true);
    if (!b.special && !b.arriving)
    {
        so.layer(b.lean > 0 ? "ssonic_mover" : "ssonic_movel", t * 1.62f, b.boost * lateral * free, true);
        so.layer("ssonic_moveb", t * 1.68f, b.boost * reverse * free, true);
        twist -= .09f * b.lean * b.boost * free;
    }
    if (b.stun && !b.dead)
        so.layer("ssonic_damage", (LaunchTicks - b.stun) / 60.f,
                 ease((LaunchTicks - b.stun) / 8.f) * ease(b.stun / 12.f));
    float limp = b.dead ? ease(b.dead / 12.f) : 0.f;
    if (b.dead)
    {
        // The native clip folds at the waist then rotates head-first. Reach
        // the fold during the profile shot and release all flight banking.
        so.layer("ssonic_dead", (b.dead + 10.f*ease(b.dead/41.f)) / 60.f, limp);
        twist *= 1-limp;
        bendBack *= 1-limp;
    }
    M orientation = b.arriving ? M(right, up, -forward, XMVectorSet(0, 0, 0, 1)) : rot(b.pitch, b.angle, 0);
    if (!b.arriving && !b.special && !b.dead)
    {
        // The face follows the boss independently of the camera. Turn
        // into the player's aim only for the manually directed strikes.
        V flight = XMQuaternionRotationRollPitchYaw(b.flightPitch, b.flightYaw, 0);
        V manual = XMQuaternionRotationMatrix(orientation);
        float weight = b.swat ? 0.f : ease(acting);
        orientation = XMMatrixRotationQuaternion(XMQuaternionSlerp(flight,manual,weight));
    }
    if (b.special)
        orientation = burstFacing(b, orientation);
    if (b.dead)
        orientation = rot(b.pitch*(1-ease(b.dead/24.f)), b.angle, -.24f*ease(b.dead/49.f));
    roll -= (.17f + .25f * b.boost) * b.lean * free;
    M bank = rot(.27f * b.boost * reverse * free * (1-limp) - bendBack, twist,
                  roll*(1-limp));
    M frame = bank*orientation;
    so.place("Hips", v(), .049f, rot(0, XM_PI, 0));
    // Keep the boots side by side through the shield flight blends. Separate
    // around the thigh pivots so the shoe, ankle and cuff all move together.
    V a = so.pos("Foot_L"), c = so.pos("Foot_R");
    V left = mix(a, so.pos("Toe_L"), .56f), rightBoot = mix(c, so.pos("Toe_R"), .56f);
    V longAxis = unit(so.pos("Toe_L") + so.pos("Toe_R") - a - c);
    V sep = rightBoot - left;
    V across = sep - longAxis * dot3(longAxis, sep);
    float extra = .0142f - length3(across);
    if (extra > 0 && length3(sep) < .024f)
    {
        V delta = unit(across) * (.47f * extra * ease((.024f - length3(sep)) / .007f));
        so.bend("Thigh_L", "Foot_L", so.pos("Thigh_L") + unit(a - delta - so.pos("Thigh_L")), 1);
        so.bend("Thigh_R", "Foot_R", so.pos("Thigh_R") + unit(c + delta - so.pos("Thigh_R")), 1);
    }
    if (b.dead)
    {
        float fall = ease(b.dead / 12.f) * ease((75.f - b.dead) / 14.f);
        for (int i = 0; i < 2; i++)
        {
            S side = i ? "_R" : "_L";
            so.bend("UpperArm" + side, "Hand" + side,
                    so.pos("Hand" + side) + v(i ? .0029f : -.0029f, .0006f, 0), fall);
        }
    }
    // The studio exports the edited world transforms before camera projection.
    // Keep every joint (including glove and boot twists) in that same frame.
    if (acting>0 && clip>=0 && clip<Rig::StudioFrames && !so.authored.empty())
    {
        for(int j=0;j<so.N;++j)
        {
            const M &dst=so.authored[clip*so.N+j];
            M &src=so.world[j];
            if(acting>=1.f) src=dst;
            else
            {
                V s,q,p,a,r,d;
                if(XMMatrixDecompose(&s,&q,&p,src) && XMMatrixDecompose(&a,&r,&d,dst))
                    src=XMMatrixScalingFromVector(mix(s,a,acting)) *
                        XMMatrixRotationQuaternion(XMQuaternionSlerp(q,r,acting)) * tr(mix(p,d,acting));
            }
        }
    }
    // Preserve screen readability in the wide shot. Only the drawn Sonic uses
    // this perspective compensation. The path and contact coordinates are unchanged.
    M place = scale(1.f + 17.f * b.burstPull()) * frame * tr(pos + up * ((1-limp)*.0018f * sinf(3.7f * t)));
    for (auto &m : so.world)
        m = m * place;
    return orientation;
}
