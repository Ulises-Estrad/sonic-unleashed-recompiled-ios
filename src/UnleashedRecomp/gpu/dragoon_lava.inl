// The host submits all nine Perfect Dark Gaia mantle sections before
// resolving the HDR scene. Keep this frame's bindings, including the GI
// atlas, animated texture coordinates and the native sampler settings.
namespace Egg
{
struct LavaSurface
{
    // Lava_@u@.xvu and Lava_dnE@@.xpu in the supplied shader archive.
    static constexpr uint64_t Vertex = 0x258D5809044B999Dull;
    static constexpr uint64_t Pixel = 0x3B64C0FCE9FFE637ull;
    struct Section { PlayerDraw draw; uint32_t primitive; };
    std::array<Section, 9> sections;
    unsigned serial = ~0u, size = 0;

    void capture(const RenderCommand &command)
    {
        if (!current || !current->ready || failed || !g_pipelineState.zEnable ||
            !g_pipelineState.colorWriteEnable || !g_pipelineState.pixelShader ||
            !g_pipelineState.vertexShader || !g_pipelineState.pixelShader->shaderCacheEntry ||
            g_pipelineState.pixelShader->shaderCacheEntry->hash != Pixel ||
            !g_pipelineState.vertexShader->shaderCacheEntry ||
            g_pipelineState.vertexShader->shaderCacheEntry->hash != Vertex || !stageTarget())
            return;
        if (serial != current->serial)
        {
            serial = current->serial;
            size = 0;
        }
        if (size >= sections.size())
        {
            size = unsigned(sections.size()) + 1;
            return;
        }
        const auto &args = command.drawIndexedPrimitive;
        auto &section = sections[size++];
        section.primitive = args.primitiveType;
        auto &p = section.draw;
        p.capture();
        p.count = args.primCount;
        p.start = args.startIndex;
        p.base = args.baseVertexIndex;
    }
};
static LavaSurface lavaSurface;
}

// Keep the same depths as the Eggmanland cliffs and vents. The original
// shader computes fog, displacement and reflection in Titan world units.
bool View::drawDragoonLava(M view, M projection, float surface)
{
    auto &field = Egg::lavaSurface;
    if (!stagePass || field.serial + 1 != serial || field.size != field.sections.size() ||
        !Egg::stageTarget()) return false;
    for (unsigned i = 0; i < field.size; ++i)
    {
        const auto &p = field.sections[i].draw;
        if (!p.count || !p.vertex.buffer.ref || !p.indices.buffer.ref ||
            p.pipeline.renderTargetFormat != g_renderTarget->format ||
            p.pipeline.depthStencilFormat != g_depthStencil->format ||
            p.pipeline.sampleCount != g_renderTarget->sampleCount)
            return false;
    }

    // Place the flight centre at Titan's original (0,471,-940) without
    // changing any of the source mesh UVs or the optical depth of the sea.
    const float units = 471.f / (Dragoon::Fight::Altitude - surface);
    view.r[3] = XMVectorSetW(view.r[3] * units, 1);
    view = tr(v(0, surface * units, 940)) * view;
    projection.r[3] *= units;
    M inverse = XMMatrixInverse(nullptr, view);
    inverse.r[3] = XMVectorSet(0, 0, 0, 1);
    auto put = [](unsigned n, M m) {
        uint32_t words[16];
        memcpy(words, &m, sizeof(words));
        for (int j = 0; j < 16; ++j)
            g_vertexShaderConstants[4*n+j] = ByteSwap32(words[j]);
    };
    PlayerDraw before;
    before.capture();
    g_dirtyStates = DirtyStates(true);
    try
    {
        for (unsigned i = 0; i < field.size; ++i)
        {
            const auto &section = field.sections[i];
            const auto &p = section.draw;
            p.apply();
            put(0, projection);
            put(4, view);
            put(12, inverse);
            put(16, view);
            SetPrimitiveType(section.primitive);
            FlushRenderStateForRenderThread();
            g_commandLists[g_frame]->drawIndexedInstanced(p.count, 1, p.start, p.base, 0);
        }
    }
    catch (...)
    {
        before.apply();
        throw;
    }
    before.apply();
    FlushSceneFramebuffer(g_renderTarget, g_depthStencil);
    auto &cmd = g_commandLists[g_frame];
    cmd->setGraphicsPipelineLayout(g_pipelineLayout.get());
    for (unsigned i = 0; i < 3; ++i)
        cmd->setGraphicsDescriptorSet(g_textureDescriptorSet.get(), i);
    cmd->setGraphicsDescriptorSet(g_samplerDescriptorSet.get(), 3);
    return true;
}
