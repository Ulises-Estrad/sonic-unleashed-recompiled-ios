// sp_sonic_boost from the native SuperSonic archive. The head and travelling
// cones are in Sonic's local metres. Their animation advances in simulation
// ticks so opening the pause menu freezes this exact set of particles.
static void drawPlayerBoost(View &g, const Battle &b, float perspective, V cam, V forward, const M &cameraPlane)
{
    if (b.boostStart < 0 || b.dead || b.stun || b.special || b.win || b.arriving || b.parry)
        return;
    int ticks = b.t - b.boostStart;
    float fade = b.boosting ? 1.f : 1.f - ease((b.t - b.boostEnd) / 7.f);
    if (fade <= .001f || ticks < 0 || g.boostLayers[0].empty())
        return;
    const auto anchor = mix(g.sonic.pos("Hips"),g.sonic.pos("Spine1"),.73f);
    const float metre = .049f * perspective;
    const float speed = length3(b.velocity);
    const V dir = speed > .001f ? unit(b.velocity) : b.forward;
    const V right = unit(XMVector3Cross(fabsf(XMVectorGetY(dir))>.97f ? v(0,0,1) : v(0,1,0),dir));
    const V up = XMVector3Cross(dir,right);
    const M basis(right,up,dir,XMVectorSet(0,0,0,1));
    const float age = ticks / 60.f;
    // The original ring expands behind the emitter on the initial press.
    // Use its native colour map and keep all of the burst in world space.
    if (age < .35f)
    {
        float a = sat((age-.12f)/.06f) * (1.f-ease((age-.21f)/.11f));
        float size = .5f + ease((age-.15f)/.04f) + ease((age-.19f)/.16f);
        V center = anchor + dir * ((.55f-2.5f*ease((age-.15f)/.2f))*metre);
        g.draw(g.boostRing,scale(size * metre)*basis*tr(center),7,XMVectorSet(1,.88f,.48f,a*.61f*fade));
        float flash = ease(age/.09f) * (1.f-ease((age-.11f)/.11f));
        g.draw(g.boostFlash,scale(metre*(.46f+.86f*flash))*cameraPlane*tr(anchor),7,
            XMVectorSet(1.f,.92f,.54f,flash*.64f*fade));
    }

    // The wave material scrolls one wrap over fifteen source frames at 30 fps.
    // The .25 s and .10 s emitters overlap while the input stays down.
    const int last = b.boosting ? ticks : max(0,b.boostEnd - b.boostStart - 1);
    for (int f = last / 15 * 15; f >= 0 && ticks - f < 30; f -= 15)
    {
        float u = (ticks - f) / 30.f;
        float a = ease((u-.1f)/.31f) * (1.f-ease((u-.67f)/.33f)) * fade;
        if(a < .005f) continue;
        g.shotTime = u;
        g.draw(g.cone,scale(1.5f*metre)*basis*tr(anchor),16,
               XMVectorSet(.39f*(1-u),.88f-.59f*u,1.f,.52f*a));
        g.draw(g.cone,XMMatrixScaling(2*metre,2*metre,metre*(.75f+.62f*u))*basis*
               tr(anchor-dir*(metre*(.2f+1.8f*u))),16,XMVectorSet(.86f,.94f,1.f,.29f*a));
    }
    for (int f = last / 6 * 6; f >= 0 && ticks - f < 15; f -= 6)
    {
        float dt = (ticks-f)/60.f;
        float u = dt/.25f;
        float a = sat(dt/.08f) * sat((.25f-dt)/.09f) * fade;
        if(a < .002f) continue;
        for(int j=0;j<4;j++)
        {
            const auto &layer=g.boostCurve[j];
            float r=metre*layer.size*std::lerp(layer.r0,layer.r1,u);
            float z=metre*layer.size*std::lerp(layer.z0,layer.z1,u);
            V center=anchor+dir*(metre*(std::lerp(layer.from,layer.to,u)-.5f));
            // Attenuate near the camera during a forward boost. Do not paint
            // engine glow onto the lens or draw through the posed silhouette.
            float clear=ease((dot3(center-cam,forward)-.035f)/.105f);
            g.draw(g.boostLayers[j],XMMatrixScaling(r,r,z)*basis*tr(center),7,
                XMVectorSet(1.f,1.f,1.f,layer.alpha*a*clear));
        }
    }
}
