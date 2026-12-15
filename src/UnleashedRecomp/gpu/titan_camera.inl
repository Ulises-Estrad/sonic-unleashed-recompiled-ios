struct DuelCamera
{
    V cam, forward, right, up;
    float fov;
};
static DuelCamera duelView(const Battle &b)
{
    const float noise = b.kickback * sinf(b.t * 2.45f) * .00095f;
    V forward = b.forward, right = b.right, up = b.up, focus = b.pos;
    float distance = b.followDepth();
    float claw = b.clawPull();
    float pull = b.burstPull();
    if (b.dead)
    {
        // Show the dropped head and the silhouette of both dangling gloves
        // from the side before pulling up to reveal the lava at the end.
        float follow = ease((b.dead - 1.f)/36.f);
        float dive = ease((b.dead-50.f)/33.f);
        M basis = rot(std::lerp(b.pitch,-.16f,follow)-1.08f*dive,
                      b.angle+1.27f*follow+.22f*dive,0);
        forward = -basis.r[2];
        right = basis.r[0];
        up = basis.r[1];
        distance = std::lerp(distance,.32f,follow) + .33f*dive + 4.38f*ease((b.dead-66.f)/20.f);
    }
    if (b.special)
    {
        // Arc the camera around a moving focus, instead of moving it sideways
        // across the player. The player stays within the frame during the pull.
        V side = b.burstRight;
        V vertical = unit(XMVector3Cross(b.burstDir, side));
        float orbit = ease((b.special - 20) / 54.f) * ease((130 - b.special) / 36.f);
        V away = unit(b.burstDir * (1.f - .26f * orbit) + side * (.20f + .55f * orbit) +
                      vertical * (.04f + .09f * orbit));
        V horizontal = unit(XMVector3Cross(vertical, away));
        V top = unit(XMVector3Cross(away, horizontal));
        V q0 = XMQuaternionRotationMatrix(M(right, up, -forward, XMVectorSet(0, 0, 0, 1)));
        V q1 = XMQuaternionRotationMatrix(M(horizontal, top, away, XMVectorSet(0, 0, 0, 1)));
        M basis = XMMatrixRotationQuaternion(XMQuaternionSlerp(q0, q1, pull));
        forward = -basis.r[2];
        right = basis.r[0];
        up = basis.r[1];
        float slide = pull * sqrtf(pull);
        focus = mix(b.pos, b.eye, .72f * slide);
        distance = std::lerp(distance, std::lerp(max(30.f, b.z + 14.f), 29.f, orbit), slide);
    }
    V cam = focus - forward * distance + right * (noise + .012f * b.pan) + up * (.046f + .384f * claw + noise);
    if (length3(b.lensOffset) > 0 && pull < 1.f)
    {
        V shift = b.lensOffset * (1.f - pull);
        // A physical nudge must never whip the view or change the aim ray.
        float correction = XMVectorGetX(XMVector3AngleBetweenVectors(b.pos - cam, b.pos - cam - shift));
        M recenter = aim(b.pos - cam, b.pos - cam - shift, min(1.f,.012f/max(.00001f,correction)));
        cam += shift;
        forward = XMVector3TransformNormal(forward, recenter);
        right = XMVector3TransformNormal(right, recenter);
        up = XMVector3TransformNormal(up, recenter);
    }
    float fov = b.followFov() + 6 * pull;
    if (b.special)
    {
        // When triggered from a manual camera pointing away from the target,
        // leave enough room for the turn without clipping either screen edge.
        V span = b.pos - cam;
        float halfHeight = tanf(XMConvertToRadians(fov) * .5f);
        float need = max(fabsf(dot3(span, right)) / 1.33f, fabsf(dot3(span, up))) / (.68f * halfHeight);
        float extra = need - dot3(span, forward);
        float soft = distance * .045f;
        cam -= forward * (.5f * (extra + sqrtf(extra * extra + soft * soft)));
    }
    return {cam, forward, right, up, fov};
}

// During the transition the lens may be pulled back for a claw, orbiting for
// a burst, or correcting a manual view. Use the final view-space depth once.
static float screenSize(const Battle &b, V cam, V forward, float fov)
{
    if (!b.special)
    {
        float size = 1.f + 7.15f * b.clawPull();
        if (b.dead)
            return std::lerp(size,1.68f+1.46f*ease((b.dead-65.f)/20.f),ease((b.dead-1.f)/25.f));
        if (length3(b.lensOffset) > 0)
            size *= dot3(b.pos - cam, forward) / b.followDepth();
        return size;
    }
    const float depth = dot3(b.pos - cam, forward);
    const float projection = depth * tanf(XMConvertToRadians(fov) * .5f);
    const float normal = 1.f / (.294f * tanf(XMConvertToRadians(45.f) * .5f));
    const float start = b.special < 75 ? b.burstOriginSize : normal;
    // Leave some perspective on the wide passes. The player reads larger on
    // the near arc, while the far silhouette stays visible against the lava.
    float nearer = ease((dot3(b.pos - b.eye, b.burstDir) + 20.f) / 44.f);
    float wide = normal * (.195f + .094f * nearer);
    const float blend = ease((b.special - 1.f) / 30.f) * ease((BurstTicks - b.special) / 30.f);
    return projection * std::lerp(start, wide, blend);
}
// Projection offsets are evaluated from simulation time. A stopped clock
// holds a single view, and a new pass can never accumulate old camera noise.
static V impactOffset(const Battle &b,float aspect)
{
    if(b.arriving || b.dead || b.retryFrame || b.win || b.stun) return v();
    V sum=v();
    if(b.special)
    {
        static constexpr float strength[]={10,11,12.5f,19}, direction[]={-.85f,.92f,-2.2f,-1.16f};
        int n=(b.special-32)/28;
        if(b.special<32 || n>=4)return v();
        int age=b.special-32-28*n, span=n==3?18:13;
        if(age>=span)return v();
        float envelope=1.f-float(age)/span;
        float amt=strength[n]*envelope*envelope;
        float a=direction[n], j=cosf(age*.96f), k=.22f*sinf(age*1.29f);
        sum=v(cosf(a)*j+sinf(a)*k,sinf(a)*j-cosf(a)*k)*amt;
    }
    else
    {
        static constexpr float light[]={1,.38f,-.35f,-.19f,.09f,.032f};
        static constexpr float heavy[]={1,.86f,.19f,-.49f,-.52f,-.15f,.19f,.23f,.064f,-.071f,-.066f,.014f,.02f};
        static constexpr float strength[]={2.37f,1.82f,2.12f,2.58f};
        for(const auto &h:b.impacts)
        {
            int age=b.t-h.tick;
            if(h.burst || age<0 || age>=(h.kick?13:6))continue;
            float a=h.kick?-.99f:(h.jab%2?-.57f:.42f)+(h.side<0?.24f:0.f);
            float mag=h.kick?heavy[age]*5.55f:light[age]*strength[h.jab];
            sum+=v(cosf(a)*h.side,sinf(a))*mag;
        }
        sum*=100.f/35.f*min(1.f,5.7f/max(.001f,length3(sum)));
    }
    return XMVectorMultiply(sum,v(1.f/(360.f*aspect),1.f/360.f));
}

