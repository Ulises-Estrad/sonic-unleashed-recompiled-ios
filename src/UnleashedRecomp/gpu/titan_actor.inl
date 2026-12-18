// The shield can hide the player while processing the last boost hit. Preserve
// only the player material packets for this encounter. Bind() recomputes all
// world, joint palette, view and lighting transforms for the current frame.
struct PlayerDraw
{
    unsigned count = 0, start = 0;
    int base = 0;
    PipelineState pipeline;
    SharedConstants shared;
    RenderVertexBufferView vertex;
    RenderInputSlot slot;
    RenderIndexBufferView indices{{},0,RenderFormat::R16_UINT};
    uint32_t vs[0x400], ps[0x380];

    void capture()
    {
        pipeline = g_pipelineState;
        shared = g_sharedConstants;
        vertex = g_vertexBufferViews[0];
        slot = g_inputSlots[0];
        indices = g_indexBufferView;
        memcpy(vs, g_vertexShaderConstants, sizeof(vs));
        memcpy(ps, g_pixelShaderConstants, sizeof(ps));
    }

    void apply() const
    {
        g_pipelineState = pipeline;
        g_sharedConstants = shared;
        g_vertexBufferViews[0] = vertex;
        g_inputSlots[0] = slot;
        g_indexBufferView = indices;
        memcpy(g_vertexShaderConstants, vs, sizeof(vs));
        memcpy(g_pixelShaderConstants, ps, sizeof(ps));
        g_dirtyStates.vertexShaderConstants = g_dirtyStates.pixelShaderConstants = true;
        g_dirtyStates.pipelineState = g_dirtyStates.sharedConstants = g_dirtyStates.indices = true;
        g_dirtyStates.vertexStreamFirst = 0;
    }
};

#include "dragoon_lava.inl"

static constexpr unsigned playerStrips[] = {329,327,2824,2101,6550,372,747,552,6986,5246,1484,1501};
static PlayerDraw playerDraws[std::size(playerStrips)];
static unsigned playerFrame = ~0u, playerMask = 0;
static bool suppliedPlayer = false;

static void clearPlayerDraws()
{
    for (auto &p : playerDraws)
        p.count = 0;
    Egg::lavaSurface.size = 0;
    playerFrame = ~0u;
    playerMask = 0;
    suppliedPlayer = false;
}

void ForgetPlayerResource(GuestResource *r)
{
    auto &lava = Egg::lavaSurface;
    if (!r || (!fighting && !PhoenixArcade::holdResults && !lava.size))
        return;
    auto referenced = [&](const PlayerDraw &p) {
        if (!p.count) return false;
        if (r->type == ResourceType::VertexBuffer || r->type == ResourceType::IndexBuffer)
        {
            auto buffer = static_cast<GuestBuffer *>(r)->buffer.get();
            return buffer == p.vertex.buffer.ref || buffer == p.indices.buffer.ref;
        }
        if (r->type == ResourceType::Texture)
        {
            auto index = static_cast<GuestTexture *>(r)->descriptorIndex;
            for (unsigned tex : p.shared.texture2DIndices)
                if (index && tex == index) return true;
            return false;
        }
        return r == p.pipeline.vertexShader || r == p.pipeline.pixelShader ||
               r == p.pipeline.vertexDeclaration;
    };
    if (lava.size <= lava.sections.size())
        for (unsigned i = 0; i < lava.size; ++i)
            if (referenced(lava.sections[i].draw)) lava.size = 0;
    if (fighting || PhoenixArcade::holdResults)
        for (const auto &p : playerDraws)
            if (referenced(p)) return clearPlayerDraws();
}

bool MaintainPlayer(const RenderCommand &command)
{
    if (Egg::active || (DragoonRoute::selected && TitanOnResults()))
        Egg::lavaSurface.capture(command);
    const bool phoenix=PhoenixArcade::visible() && PhoenixArcade::ready;
    if ((!live && !phoenix) || !current || !current->ready || failed ||
        (PhoenixArcade::holdResults && !TitanOnResults()))
        return false;
    const auto &args = command.drawIndexedPrimitive;
    unsigned count = args.primCount;
    auto part = std::find(std::begin(playerStrips), std::end(playerStrips), count);
    if (count != 1684 && part == std::end(playerStrips))
        return false;
    auto get = [](int n) { return std::bit_cast<float>(ByteSwap32(g_vertexShaderConstants[n])); };
    if (fabsf(get(11) + 1) > .001f || fabsf(get(15)) > .001f || get(5) < .5f || get(5) > 5.f)
        return false;
    if (playerFrame != current->serial)
    {
        playerFrame = current->serial;
        playerMask = 0;
        suppliedPlayer = false;
    }
    if (count != 1684)
    {
        V actor = v(get(44),get(45),get(46)), camera = v(get(712),get(713),get(714));
        if (get(45) < 0)
            return false;
        // During the title the guest still submits the complete skin at
        // its entrance anchor, 1300 units beyond the flyover camera. The
        // terrain strips sharing count 327 have other roots. Keep the
        // distance check for those and for every normal in-flight pose.
        const bool staged = Egg::active && fabsf(get(45)-329.5f)<.1f && fabsf(get(46)-1500.f)<.1f;
        if (phoenix && (!PhoenixArcade::stageTarget() || !g_pipelineState.colorWriteEnable))
            return false;
        if (!staged && length3(actor - camera) > 95.f)
        {
            // The shield camera stays far from Sonic during the Phoenix intro.
            // His 329 strip leads the color pass. Require its exact world
            // origin on the other strips, since terrain also uses count 327.
            if (!phoenix || PhoenixArcade::holdResults)
                return false;
            if (part != std::begin(playerStrips) &&
                (!(playerMask & 1u) || std::memcmp(playerDraws[0].vs + 44, g_vertexShaderConstants + 44,
                                                  3 * sizeof(uint32_t)) != 0))
                return false;
        }
        if (Egg::active)
        {
            if (!Egg::stageTarget() || !g_pipelineState.colorWriteEnable) return false;
            if (count==2824 && current->sonic.inv.size()>2)
            {
                M view{};
                for (int i=0;i<4;++i)
                    view.r[i]=XMVectorSet(get(16+4*i),get(17+4*i),get(18+4*i),get(19+4*i));
                auto bindPose=[&](Rig &rig,auto &joints,bool) {
                    locateEmitter(rig,joints,XMVector3TransformCoord(actor,view),view,get);
                };
                switch(count)
                {
#include "titan_parts.h"
                }
            }
            SetPrimitiveType(args.primitiveType);
        }
        if (suppliedPlayer)
            return true;
        auto i = part - std::begin(playerStrips);
        playerMask |= 1u << i;
        auto &p = playerDraws[i];
        if (phoenix)
            SetPrimitiveType(args.primitiveType);
        p.capture();
        p.count = count;
        p.start = args.startIndex;
        p.base = args.baseVertexIndex;
        return false;
    }
    if (phoenix || Egg::active) return false;
    // The face is drawn in the same pass, just after the player. Stay on the
    // guest framebuffer and depth target. Never draw a second copy.
    if (fabsf(get(46) + 1000.f) > 2.f || playerMask || suppliedPlayer || !prepared)
        return false;
    for (auto &p : playerDraws)
        if (!p.count || !p.vertex.buffer.ref || !p.indices.buffer.ref ||
            p.pipeline.renderTargetFormat != g_pipelineState.renderTargetFormat ||
            p.pipeline.depthStencilFormat != g_pipelineState.depthStencilFormat ||
            p.pipeline.sampleCount != g_pipelineState.sampleCount)
            return false;

    PlayerDraw savedState;
    savedState.capture();
    for (auto &p : playerDraws)
    {
        p.apply();
        if (!Bind(p.count))
        {
            FlushRenderStateForRenderThread();
            g_commandLists[g_frame]->drawIndexedInstanced(p.count, 1, p.start, p.base, 0);
            Restore();
        }
    }
    savedState.apply();
    suppliedPlayer = true;
    return false;
}

