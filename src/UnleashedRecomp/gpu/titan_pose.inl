// Solve the same pose for the fixed-step contact test and for native skinning.
// Arm chains keep their shoulders anchored. Stage the elbow outside the silhouette
// and clear the crown before the hand sweeps inward.
static float attackWeight(const Battle &b)
{
    float fade = b.kind == Rocks ? float(b.recover) : b.kind == Laser ? float(BeamTicks) : b.kind == Claw ? 38.f : 36.f;
    float off = b.special ? 1 - ease(b.special / 18.f) : 1;
    return ease((b.duration - b.left) / 31.f) *
           ease((b.left + fade) / (b.kind == Claw ? 27.f : min(fade, 34.f))) * off;
}
static void poseBoss(Rig &rig, Battle &b)
{
    static const char *sockets[] = {"Eye_C", "Eye1_L", "Eye2_L", "Eye3_L", "Eye1_R", "Eye2_R", "Eye3_R"};
    static const char *wrists[] = {"Wrist_L", "Wrist_R", "Wrist_L2", "Wrist_R2", "Wrist_L3", "Wrist_R3"};
    float elapsed = float(b.duration - b.left), weight = attackWeight(b);
    V eyeDrift = v();
    rig.layer("las2_wait_l", b.t / 60.f, 1, true);
    if (b.kind == Rocks)
        rig.layer("las2_rock_throw", .03f + min(2.1f, elapsed * 1.05f / max(1, b.duration)), weight);
    if (b.kind == Laser)
    {
        // Keep the same idle clock through the entire attack. Recover the
        // eye's travel relative to the hips before place() centers the head.
        // The reference is the mean of las2_wait_l over its 128 intervals.
        rig.place("Hips", v(), .049f, XMMatrixIdentity());
        V idleOffset = rig.pos("Eye_C") - v(0,4.546f,14.656f);
        eyeDrift = idleOffset * (.70f * weight);

        // The shot clip only has nine samples. Use it as a brief recoil,
        // then release its weight instead of holding the final sample.
        float charge = .82f * weight * ease((14 + b.left) / 22.f);
        float recoil = .76f * weight * ease((8 - b.left) / 14.f) * ease((43 + b.left) / 35.f);
        rig.layer("las2_laser_charge_s", elapsed / 55, charge);
        rig.layer("las2_laser_charge_l", max(0.f, (elapsed - 40) / 60), ease((elapsed - 33) / 12) * charge, true);
        rig.layer("las2_laser_shot", max(0.f, (6 - b.left) / 60.f), recoil);
    }
    if (b.kind == Roar)
        rig.layer("las2_damage", elapsed * .017f, .82f * weight);
    if (b.parried)
        rig.layer("las2_damage", (24 - b.parried) / 60.f,
                  ease((24 - b.parried) / 7.f) * ease(b.parried / 12.f) * .28f);
    // Only recoil after an actual pass through the eye. Use a short segment
    // of the native damage clip and let the fourth hit settle before Results.
    if (b.special >= 32)
    {
        int pass = min(3, (b.special - 32) / 28);
        int age = b.special - (32 + 28 * pass);
        float hit = ease(age / 7.f) * ease(((pass == 3 ? 32.f : 26.f) - age) / 17.f);
        rig.layer("las2_damage", (.5f + age) / 65.f, (pass == 3 ? .245f : .154f) * hit);
    }
    // Carry the shoulders and spine into the swing. Apply before solving
    // all six arms, the eye sockets and the collision chain.
    const float ready = ease(elapsed / max(1.f,b.duration - SwipeTicks - 13.f));
    const float drive = ease((SwipeTicks + 3.f - b.left) / (SwipeTicks + 6.f));
    const float load = b.kind == Claw ? ready * weight * (1 - 1.54f * drive) : 0;
    float sideSign = b.armIndex % 2 ? -1.f : 1.f;
    // Pitch back around a point down the stem, then carry the shoulder
    // forward just ahead of the hand. The stem stays planted in the lava.
    M facing = rot(-.093f*load,b.facing+.119f*sideSign*load,0);
    V pivot = b.eye - v(0,19.f,0);
    V center = pivot + facing.r[1]*19.f + XMVector3TransformNormal(eyeDrift, facing);
    b.bodyFrame = facing;
    rig.place("Eye_C", center, .049f, facing);
    for (int j = 0; j < 7; j++)
        b.eyes[j] = rig.pos(sockets[j]);
    b.muzzle = b.eyes[0];

    auto joint = [&](int i) { return XMVectorSetW(rig.world[i].r[3], 0); };
    // The rock clip includes clasped hands around the original prop. Open the
    // palms around the new volley. Fold the unused pairs clear of the active
    // arm's path. Keep each palm and its full chain rigid.
    auto stageArm = [&](int row, float x, float y, float z, float amount) {
        if (amount <= 0)
            return;
        int j = rig.id.at(wrists[row]);
        V delta = XMVector3TransformNormal(v(row % 2 ? -x : x, y, z), facing) * amount;
        rig.world[rig.parent[j]].r[3] += delta * .58f;
        for (int n = j; n <= j + 20; n++)
            rig.world[n].r[3] += delta;
    };
    if (b.kind == Claw)
    {
        int side = b.armIndex % 2;
        float prep = weight * ease(elapsed / 35.f);
        if (b.armIndex >= 2)
            stageArm(side, 3.9f, 9.05f, -5.05f, prep);
        if (b.armIndex >= 4)
            stageArm(side + 2, -5.68f, 4.55f, -3.70f, prep);
    }
    for (int i = 0; i < 2; i++)
    {
        if (b.kind == Rocks)
        {
            stageArm(i, 2.9f, 1.7f, 1.5f, weight);
            stageArm(i + 2, .1f, -.7f, -1.7f, weight);
            stageArm(i + 4, 3.5f, -1.7f, 0, weight);
            stageArm(i + 4, .2f, -3.4f, -2.7f, 4.f * weight * (1.f - weight));
        }
    }
    b.hand = rig.pos("Hand_R");
    for (int i = 0; i < 6; i++)
        b.hands[i] = joint(rig.id.at(wrists[i]) + 1);
    if (b.kind != Claw)
        return;
    int i = b.armIndex;
    int w = rig.id.at(wrists[i]), e = rig.parent[w], u = rig.parent[e];
    auto local = [&](float x, float y, float z) {
        return center + XMVector3TransformNormal(v(x, y, z), facing);
    };
    float sign = i % 2 ? -1.f : 1.f;
    float height = i >= 4 ? -9.f : i >= 2 ? -5.4f : 1.3f;
    // One draw-back, a 13-tick hold, then a 12-tick straight thrust.
    // The hand is already pointing along the striking line at release.
    const float swing = ease((SwipeTicks - b.left) / float(SwipeTicks)) * ease((33.f + b.left) / 24.f);
    V shoulder = joint(u), oldElbow = joint(e), oldWrist = joint(w);
    V newElbow = mix(oldElbow, local(sign * 12.15f, height, -3.8f + 6.5f * swing), ready * weight);
    if (i >= 4)
        newElbow += facing.r[0] * (sign * 1.65f * 4.f * ready * weight * (1 - ready * weight));
    V open = local(sign * 11.65f, height + 1.55f, 1.62f);
    V through = unit(b.target - open);
    float reach = length3(joint(w + 11) - oldWrist);
    // The middle claw sweeps through the last tracking sample, never the skull.
    V tip = b.target + through * (.15f + ease(-b.left / 8.f) * 1.36f);
    // During hit stop keep the exact contact pose. On release, follow the
    // swatting arm outward instead of driving the fingers through the lens.
    if (b.blockedAt >= b.left)
    {
        float t = float(b.blockedAt - b.left);
        float pull = 1.f - powf(.79f, t);
        float flick = ease(t / 10.f);
        tip += -through * (pull * 5.25f) + facing.r[0] * (sign * flick * 3.2f)
               + v(0, (i >= 4 ? -1.15f : 1.15f) * flick, 0);
    }
    V end = tip - through * reach;
    V newWrist = mix(oldWrist, mix(open, end, swing), ready * weight);
    V oldDir = joint(w + 11) - oldWrist;
    M upper = tr(-shoulder) * aim(oldElbow - shoulder, newElbow - shoulder, 1) * tr(shoulder);
    M fore = tr(-oldElbow) * aim(oldWrist - oldElbow, newWrist - newElbow, 1) * tr(newElbow);
    V dir = through;
    M palm = tr(-oldWrist) * aim(oldDir, dir, weight * ready) * tr(newWrist);
    for (int j = 0; j < rig.N; ++j)
        if (rig.child(j, u))
            rig.world[j] = rig.world[j] * (rig.child(j, w) ? palm : rig.child(j, e) ? fore : upper);
    // Against steep pitches, pull the whole wrist outward as a unit to keep
    // the curled fingers outside the crown, including along the return arc.
    float gap = 0;
    for (int j = w; j <= w + 20; j++)
    {
        V q = XMVector3TransformNormal(joint(j) - center, XMMatrixTranspose(facing));
        float y = XMVectorGetY(q) / 3.3f, z = (XMVectorGetZ(q) + 1.25f) / 3.5f;
        float edge = 8.64f * sqrtf(max(0.f, 1 - y * y - z * z));
        if (edge > 0)
            gap = max(gap, edge - sign * XMVectorGetX(q));
    }
    if (gap > 0)
    {
        V shift = facing.r[0] * (sign * gap);
        for (int j = w; j <= w + 20; j++)
            rig.world[j].r[3] += shift;
    }
    for (int j = 0; j < 22; j++)
    {
        // The thumb has three segments, so duplicate its tip at the end.
        int n = (j < 5 ? j : j - 1);
        b.claw.joints[j] = joint(w + n);
    }
}
