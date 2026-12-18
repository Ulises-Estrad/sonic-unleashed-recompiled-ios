// Replace the resident 3D stage at source. Never draw the encounter into
// the presentation buffer, pause surface or the HUD render callback.
namespace Egg
{
// sp_sonic_forceaura02 contains a second particle in aura1. Its
// dot_common1 material uses packed ARGB (70,255,246,87) at spawn.
// Alpha changes over its 0.35 s lifetime. Match the RGB, never the
// dynamic texture slot or the variable number of live particles.
static bool auraDots(const uint8_t *vertices)
{
    return vertices[21]==255 && vertices[22]==246 && vertices[23]==87;
}
// The guest sometimes culls both the skin and its emitter for a frame.
// Keep the original quads and material state, never an upload-buffer address.
// Rebinding them recomputes the projection and torso anchor for this frame.
struct AuraFrame
{
    // The native emitter submits 17 batches (up to 3,120 vertices).
    std::array<PlayerDraw,20> packets;
    alignas(4) std::array<uint8_t,4096*28> vertices;
    unsigned serial=0, batches=0, bytes=0;
    bool overflow=false, playing=false, supplied=false;
};
static AuraFrame aura;
static bool hasRetainedAura()
{
    return aura.supplied && aura.serial+1==current->serial;
}
static void retainAura(const uint8_t *vertices,unsigned count)
{
    if (aura.playing) return;
    if (aura.serial!=current->serial)
    {
        aura.serial=current->serial;
        aura.bytes=aura.batches=0;
        aura.overflow=aura.supplied=false;
    }
    if (aura.overflow) return;
    if (aura.batches==aura.packets.size() || count%4 ||
        count>(aura.vertices.size()-aura.bytes)/28)
    {
        aura.overflow=true;
        return;
    }
    auto &packet=aura.packets[aura.batches++];
    packet.capture();
    packet.vertex={};
    packet.indices={{},0,RenderFormat::R16_UINT};
    packet.start=aura.bytes;
    packet.count=count;
    memcpy(aura.vertices.data()+aura.bytes,vertices,count*28);
    aura.bytes+=count*28;
}
static void supplyAura()
{
    if (playerMask || !hasNativeEmitter || !aura.batches || aura.overflow ||
        aura.serial+1!=current->serial || aura.supplied || fight.frozen() ||
        fight.vanished() || scene.hero.dead || fight.whiteout()>=1.f) return;
    for (unsigned i=0;i<aura.batches;++i)
    {
        const auto &p=aura.packets[i].pipeline;
        if (p.renderTargetFormat!=g_renderTarget->format || p.depthStencilFormat!=g_depthStencil->format ||
            p.sampleCount!=g_renderTarget->sampleCount) return;
    }
    PlayerDraw before;
    before.capture();
    aura.playing=true;
    g_dirtyStates=DirtyStates(true);
    try
    {
        RenderCommand cmd{};
        auto &args=cmd.drawPrimitiveUP;
        args.primitiveType=D3DPT_QUADLIST;
        args.vertexStreamZeroStride=28;
        args.csdFilterState=CsdFilterState::Unknown;
        for (unsigned i=0;i<aura.batches;++i)
        {
            const auto &packet=aura.packets[i];
            packet.apply();
            args.vertexStreamZeroData=aura.vertices.data()+packet.start;
            args.vertexStreamZeroSize=packet.count*28;
            args.primitiveCount=packet.count;
            ProcDrawPrimitiveUP(cmd);
        }
    }
    catch (...)
    {
        Restore();
        before.apply();
        aura.playing=false;
        throw;
    }
    before.apply();
    aura.playing=false;
    aura.supplied=true;
}
static bool stageTarget()
{
    if (!g_renderTarget || !g_renderTarget->texture || !g_depthStencil || !g_depthStencil->texture ||
        g_renderTarget==g_backBuffer || (g_backBuffer && g_renderTarget->texture==g_backBuffer->texture)) return false;
    // The host first renders a small effects view with the same formats.
    // It must never consume the single full-resolution stage submission.
    float fullHeight=std::round(Video::s_viewportHeight*float(Config::ResolutionScale));
    if (fullHeight>0 && g_renderTarget->height < fullHeight*.75f) return false;
    const auto color=g_renderTarget->format;
    return (color==RenderFormat::R16G16B16A16_FLOAT || color==RenderFormat::R8G8B8A8_UNORM) &&
           g_depthStencil->format==RenderFormat::D32_FLOAT &&
           g_depthStencil->sampleCount==g_renderTarget->sampleCount &&
           g_depthStencil->width==g_renderTarget->width && g_depthStencil->height==g_renderTarget->height &&
           g_viewport.width>g_viewport.height && g_viewport.height>0;
}
static bool queueWorld()
{
    // Bind has already verified the camera projection. Shadow and depth
    // prepasses must not leave any Gaia silhouettes in the new stage.
    if (stageTarget() && !composited && g_pipelineState.zEnable && g_pipelineState.colorWriteEnable)
        pendingWorld=true;
    return true;
}
}

bool View::drawDragoonPlayer()
{
    // A missing packet can occur before the first unoccluded guest draw.
    // Never switch just one part of the character to a different shader.
    if (!stagePass || !Egg::active || !live || !Egg::stageTarget()) return false;
    for (const auto &p : playerDraws)
        if (!p.count || !p.vertex.buffer.ref || !p.indices.buffer.ref ||
            p.pipeline.renderTargetFormat!=g_renderTarget->format ||
            p.pipeline.depthStencilFormat!=g_depthStencil->format ||
            p.pipeline.sampleCount!=g_renderTarget->sampleCount)
            return false;
    PlayerDraw before;
    before.capture();
    Egg::drawingPlayer=true;
    g_dirtyStates=DirtyStates(true);
    try
    {
        for (const auto &p : playerDraws)
        {
            p.apply();
            if (!Bind(p.count))
            {
                FlushRenderStateForRenderThread();
                g_commandLists[g_frame]->drawIndexedInstanced(p.count,1,p.start,p.base,0);
                Restore();
            }
        }
    }
    catch (...)
    {
        Restore();
        Egg::drawingPlayer=false;
        before.apply();
        throw;
    }
    Egg::drawingPlayer=false;
    before.apply();
    g_dirtyStates=DirtyStates(true);
    FlushSceneFramebuffer(g_renderTarget,g_depthStencil);
    auto &cmd=g_commandLists[g_frame];
    cmd->setGraphicsPipelineLayout(g_pipelineLayout.get());
    for (unsigned i=0;i<3;i++) cmd->setGraphicsDescriptorSet(g_textureDescriptorSet.get(),i);
    cmd->setGraphicsDescriptorSet(g_samplerDescriptorSet.get(),3);
    return true;
}

// Called before the guest copies the scene for bloom/DOF, or unbinds one
// of its attachments. Do not touch surfaces belonging to subsequent passes.
void FinishDragoonStage()
{
    if (!Egg::pendingWorld && !Egg::pendingRank) return;
    const bool rank=Egg::pendingRank && !fighting && TitanOnResults() && DragoonRoute::selected;
    const bool playing=Egg::pendingWorld && Egg::active && fighting && live && !composited;
    Egg::pendingRank=Egg::pendingWorld=false;
    if ((!rank && !playing) || !current || failed || !Egg::scene.ready ||
        !g_swapChainValid || !Egg::stageTarget()) return;
    try
    {
        // Only the last fully opaque hold can skip its 3D pass. Leave
        // every partial fade and the Results camera's first frame intact.
        if (playing && Egg::fight.whiteout()>=1.f)
        {
            composited=true;
            Egg::scene.effectsPending=false;
            return;
        }
        // The Results director resolves the world and then the actor on
        // the same target. A second scenery pass would cover the first
        // one after the native magma bindings have already been consumed.
        if (rank)
        {
            // The HUD callback goes idle once the reveal finishes. Use
            // the renderer's rotating frame buffers for the entire rank.
            if (Egg::rankTarget==g_renderTarget && Egg::rankBuffer==g_frame) return;
            Egg::rankTarget=g_renderTarget;
            Egg::rankBuffer=g_frame;
            const auto now=titanMillis();
            if (!Egg::rankEpoch) Egg::rankEpoch=now;
            const auto white=resultFadeStart.load();
            if (dragoonAwaitingRank || (white && now>=white && now-white<350))
            {
                Egg::lavaSurface.size=0;
                return;
            }
        }
        Egg::scene.reverseDepth=g_viewport.minDepth>g_viewport.maxDepth;
        current->beginDragoonPass();
        if (rank)
        {
            const int tick=Egg::fight.tick+int((titanMillis()-Egg::rankEpoch)*60/1000);
            Egg::scene.rankArena(*current,tick,AdjustFieldOfView(XM_PIDIV4,current->aspect));
        }
        else
        {
            Egg::scene.draw(*current,Egg::fight);
            composited=true;
            Egg::supplyAura();
        }
    }
    catch (const std::exception &error)
    {
        LOGFN("Egg Dragoon stage error {}",error.what());
        failed=true;
    }
    current->stagePass=nullptr;
    g_dirtyStates=DirtyStates(true);
}
