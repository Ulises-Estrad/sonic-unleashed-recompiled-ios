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

static constexpr unsigned playerStrips[] = {329,327,2824,2101,6550,372,747,552,6986,5246,1484,1501};
static PlayerDraw playerDraws[std::size(playerStrips)];
static unsigned playerFrame = ~0u, playerMask = 0;
static bool suppliedPlayer = false;

static void clearPlayerDraws()
{
    for (auto &p : playerDraws)
        p.count = 0;
    playerFrame = ~0u;
    playerMask = 0;
    suppliedPlayer = false;
}

void ForgetPlayerResource(GuestResource *r)
{
    if (!r || !fighting)
        return;
    for (const auto &p : playerDraws)
    {
        if (!p.count)
            continue;
        if (r->type == ResourceType::VertexBuffer || r->type == ResourceType::IndexBuffer)
        {
            auto buffer = static_cast<GuestBuffer *>(r)->buffer.get();
            if (buffer == p.vertex.buffer.ref || buffer == p.indices.buffer.ref)
                return clearPlayerDraws();
        }
        else if (r == p.pipeline.vertexShader || r == p.pipeline.pixelShader ||
                 r == p.pipeline.vertexDeclaration)
            return clearPlayerDraws();
        else if (r->type == ResourceType::Texture)
        {
            auto index = static_cast<GuestTexture *>(r)->descriptorIndex;
            for (unsigned tex : p.shared.texture2DIndices)
                if (index && tex == index)
                    return clearPlayerDraws();
        }
    }
}

bool MaintainPlayer(const RenderCommand &command)
{
    if (!live || !current || !current->ready || failed)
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
        // The same primitive count also occurs on a distant terrain strip.
        V actor = v(get(44),get(45),get(46)), camera = v(get(712),get(713),get(714));
        if (get(45) < 0 || length3(actor - camera) > 95.f)
            return false;
        if (suppliedPlayer)
            return true;
        auto i = part - std::begin(playerStrips);
        playerMask |= 1u << i;
        auto &p = playerDraws[i];
        p.capture();
        p.count = count;
        p.start = args.startIndex;
        p.base = args.baseVertexIndex;
        return false;
    }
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

