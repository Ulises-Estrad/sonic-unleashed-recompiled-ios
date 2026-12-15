// M8_11_1. Both guest material passes and the effect pass use the original
// world space and 30 Hz camera cut. The stage stays loaded throughout.
static void drawFinale(View &g, const Battle &b, bool prepare)
{
    const float frame = .5f * min(float(EventTicks),float(b.win-EventStart)+b.eventSubtick);
    const bool close = frame >= 75.f;
    const auto &shot = g.finishCamera[close ? 1 : 0];
    const V base = v(0,-471.f,-60.f)*.049f;
    auto world = [&](V p) { return p*.049f+base; };
    const V target=world(XMLoadFloat3(&shot.target));
    const V origin=world(XMLoadFloat3(&shot.eye));
    const V eye=close ? origin-unit(target-origin)*(.007f*ease((frame-130.f)/23.f)) : origin;
    const V forward=unit(target-eye);
    const V up=XMVector3TransformNormal(v(0,1,0),XMMatrixRotationAxis(forward,shot.roll));
    const V right=unit(XMVector3Cross(forward,up));
    const V vertical=XMVector3Cross(right,forward);
    const M plane(right,vertical,-forward,XMVectorSet(0,0,0,1));
    if(g_aspectRatio>0.f) g.aspect=g_aspectRatio;
    const float fov=g.aspect<WIDE_ASPECT_RATIO ? AdjustFieldOfView(shot.fov,g.aspect) : shot.fov;
    if(prepare)
    {
        stageView=XMMatrixLookAtRH(XMVector3TransformCoord(eye,toStage()),
                                   XMVector3TransformCoord(target,toStage()),vertical);
        stageProj=XMMatrixPerspectiveFovRH(fov,g.aspect,.1f,16500.f);
        rockDraws=attackingRocks=0;
        rocksForFrame.clear();
        actorProjection=1.f;
        for(auto *rig:{&g.boss,&g.sonic})
        {
            // Avoid crossfading the unrelated player origins on either side of the cut.
            const float key = !close && rig==&g.sonic ? min(74.f,frame) : frame;
            rig->layer("m8_11_1",key/30.f);
            rig->place("",base,.049f,XMMatrixIdentity());
        }
        return;
    }
    g.begin(eye,target,XMConvertToDegrees(fov),vertical);
    g.cover(g.boss,g.bossMask,g.bindShape);
    if(close)g.cover(g.sonic,g.playerMask,g.playerShape);
    g.flash=0;
    auto glow=[&](Mesh &mesh,V p,float r,V rgb,float alpha,float angle=0.f){
        if(alpha>.002f && r>.00001f && dot3(p-eye,forward)>.005f)
            g.draw(mesh,scale(r)*rot(0,0,angle)*plane*tr(p),7,XMVectorSetW(rgb,sat(alpha)));
    };
    const V pale=v(1.f,.985f,.68f), gold=v(1.f,.75f,.11f);
    const V sonic=g.sonic.pos("Hips");
    auto &light=g.finishLight.empty()?g.halo:g.finishLight;
    auto &soft=g.finishSoft.empty()?g.halo:g.finishSoft;
    auto &circle=g.finishRing.empty()?g.circle:g.finishRing;
    auto ribbon=[&](V a,V z,float halfWidth,V color,float fade){
        const V diff=z-a;
        const float distance=length3(diff);
        if(distance<.002f || fade<.003f)return;
        V x=diff/distance, y=unit(XMVector3Cross(forward,x));
        const M basis(x,y,unit(XMVector3Cross(x,y)),XMVectorSet(0,0,0,1));
        g.draw(light,XMMatrixScaling(distance*.525f,halfWidth,1)*basis*tr((a+z)*.5f),
               7,XMVectorSetW(color,sat(fade)));
    };
    if(!close)
    {
        if(frame<26.f)return;
        const float fl=ease((frame-26.f)/2.5f)*(1.f-ease((frame-32.f)/12.f));
        const float line=ease((frame-27.f)/1.2f)*(1.f-ease((frame-34.f)/10.f));
        const V offset=right*3.95f-vertical*.88f;
        const V emit=world(v(1.6f,424.5f,267.7f))+offset;
        const V center=g.boss.pos("Eye_C")-forward*2.75f;
        const V at=center;
        const V to=mix(emit,at,ease((frame-27.f)/3.f));
        glow(g.halo,center,5.4f,gold,.60f*fl);
        glow(soft,center,1.85f,pale,.68f*fl);
        ribbon(emit,to,.15f,gold,.55f*line);
        ribbon(emit,to,.069f,pale,line);
        glow(g.halo,emit,2.55f,gold,1.f-ease((frame-43.f)/23.f));
        glow(soft,emit,.55f,pale,1.f-ease((frame-40.f)/21.f));
        // m8_11_1_ssbeem02 uses three Sparkle emitters one frame apart.
        const V ringPos[]={world(v(1.6f,424.8f,267.f)),world(v(1.6f,431.4f,240.f)),
                           world(v(1.6f,438.6f,213.7f))};
        const V normal=unit(ringPos[0]-ringPos[2]);
        V x=unit(XMVector3Cross(vertical,normal));
        const M disk(x,unit(XMVector3Cross(normal,x)),normal,XMVectorSet(0,0,0,1));
        for(int i=0;i<3;i++)
        {
            const float age=frame-27.f-i;
            if(age<0.f||age>29.f)continue;
            const float r=(1.55f+.13f*i)*(.43f+.57f*ease(age/5.f)+.40f*ease(age/19.f));
            const float a=1.f-ease((age-5.f)/21.f);
            const auto ring=[&](float radius,V color,float opacity){
                const V p=ringPos[i]+offset+(ringPos[i]-ringPos[0])*.58f;
                g.draw(circle,scale(radius)*disk*tr(p),7,XMVectorSetW(color,sat(opacity)));
            };
            ring(r,pale,.94f*a);
            ring(r*1.03f,gold,.48f*a);
            ring(.47f*r,pale,.93f*(1.f-ease((age-3.f)/9.f)));
        }
        return;
    }
    // Sample all fly-in sprites at the same time as the player skin.
    const V pivot=mix(sonic,g.sonic.pos("Spine"),.48f);
    const float depth=max(.01f,dot3(pivot-eye,forward));
    const float rush=1.f-ease((frame-129.f)/26.f), settle=ease((frame-134.f)/22.f);
    const float r=min(depth*1.12f,.048f+.098f*depth)*(.965f+.035f*cosf(frame*.35f));
    const float energy=.7f+.3f*rush;
    const V front=pivot-forward*min(depth*.29f,.026f);
    const V rear=pivot+forward*min(depth*.14f,.018f);
    glow(g.halo,rear,r*1.82f,gold,.61f*energy);
    glow(soft,rear,r*1.10f,gold,.37f*energy);
    glow(soft,front,r*.73f,pale,.25f*rush+.085f*settle);
    if(!g.finishCells[0].empty())
    {
        const float phase=(frame-75.f)*.47f;
        const int cell=int(phase)&3;
        const float u=ease(phase-floorf(phase));
        for(int i=0;i<2;++i)
        {
            const float weight=i?u:1.f-u;
            Mesh &sprite=g.finishCells[(cell+i)&3];
            glow(sprite,rear,r*1.12f,pale,weight*(.69f-.29f*settle),frame*.029f);
            glow(sprite,front,r*.75f,gold,weight*(.21f-.09f*settle),-frame*.021f);
        }
        glow(g.finishDust,rear,r*1.42f,pale,.38f*energy,frame*.014f);
        glow(g.finishWave,rear,r*.91f,gold,.37f*rush,frame*.049f);
    }
    if(rush>.005f)
    {
        const V tail=mix(world(v(-19.3f,618.7f,-260.3f)),pivot,ease((frame-85.f)/66.f));
        ribbon(tail,pivot,min(.132f,r*.37f),gold,rush*.65f);
        ribbon(tail,pivot,min(.043f,r*.14f),pale,rush*.88f);
        glow(g.halo,front,r*1.24f,gold,rush*.54f);
    }
}
