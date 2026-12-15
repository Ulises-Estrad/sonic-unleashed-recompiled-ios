// Crosswind Gold (A22G), sampled on the same 60 Hz timebase as Studio.bin.
// Six poses per move, overlapping only with the adjacent move in XXO.
struct CrosswindCopy
{
    V offset, tint;
    float at;
    int region;
};
struct CrosswindPlan
{
    CrosswindCopy copies[12];
    int count = 0;
};

static CrosswindPlan planCrosswind(const Battle &b)
{
    CrosswindPlan plan{};
    const float weight = b.poseWeight();
    if (weight <= 0 || b.arriving || b.swat || b.stun || b.retryFrame || b.dead || b.win || b.special)
        return plan;

    for (int beat = 0; beat < 3; ++beat)
    {
        if (b.trailStarts[beat] < 0) continue;
        const bool kick = beat == 2;
        const float age = float(b.t - b.trailStarts[beat]);
        const float span = kick ? Rig::SpinFrames : Rig::PunchFrames;
        const float start = kick ? .11f * span : 0.f;
        const float crest = span * (kick ? .78f : .46f);
        const float decay = span * (kick ? 1.21f : 1.40f);
        if (age <= start || age >= crest + decay) continue;

        const float elapsed = age - start;
        const float tail = ease((age - crest) / decay);
        const float envelope = ease(elapsed / (kick ? 4.8f : 1.7f)) * (1.f - tail);
        const float spread = (kick ? 1.14f : 1.f) * (1.f + .105f * tail) *
                             (.19f + .81f * ease(elapsed / (kick ? 7.f : 3.8f)));
        // Slow the pose clock through recovery so copies never pile up on the last frame.
        const float release = max(0.f, age - crest);
        const float pose = age - release + decay * .26f * (1 - expf(-release / (decay * .26f)));
        for (int j = 1; j <= 6; ++j)
        {
            const float u = j / 6.f;
            const float gate = ease((elapsed - (j-1) * (kick ? .80f : .29f)) / (kick ? 2.1f : 1.23f));
            const float opacity = weight * .62f * envelope * gate * (1.01f - .68f * u);
            if (opacity < .012f || plan.count == 12) continue;
            const float odd = (j & 1) ? 1.f : -1.f;
            const float x = odd * .31f * (.35f + .65f * u) * (beat ? 1.f : -1.f);
            const float y = .11f * (u + odd * sinf(u * XM_PI));
            const V gold = mix(v(1,203/255.f,49/255.f), v(1,153/255.f,10/255.f), u * (.45f + .55f*u));
            const float frame = float(Rig::PunchFrames * beat) + clamp(pose - u * 10.8f * (kick ? 1.38f : 1.f), 0.f, span-1);
            plan.copies[plan.count++] = {v(x,y,.59f*u) * spread, XMVectorSetW(gold, opacity), frame, kick ? 3 : beat};
        }
    }
    sort(plan.copies, plan.copies + plan.count, [](const CrosswindCopy &a, const CrosswindCopy &b) {
        return XMVectorGetW(a.tint) < XMVectorGetW(b.tint);
    });
    return plan;
}
