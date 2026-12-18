// A stage may be rendered at a different resolution, colour format and
// sample count than the present surface. Use the active world attachments.
struct StagePipelines
{
    std::unique_ptr<RenderPipeline> solid, alpha, additive, metal, ice, energy;
    RenderPipeline *get(int mode, bool opaque) const
    {
        switch (stageProgram(mode,opaque))
        {
        case StagePass::Solid: return solid.get();
        case StagePass::Alpha: return alpha.get();
        case StagePass::Additive: return additive.get();
        case StagePass::Surface: return metal.get();
        case StagePass::Translucent: return ice.get();
        case StagePass::Energy: return energy.get();
        default: throw runtime_error("Unexpected stage shader pass");
        }
    }
};
std::map<std::tuple<RenderFormat, RenderSampleCounts, bool>, StagePipelines> stageVariants;
StagePipelines *stagePass = nullptr;
bool drawDragoonPlayer();
bool drawDragoonLava(M view, M projection, float surface);

// Terrain and rigid effects are never deformed. Keep a device-local pair
// of vertex/index buffers for them across frames and retries.
unique_ptr<RenderBuffer> dragoonVertices,dragoonIndices;
void cacheScenery(initializer_list<Mesh *> meshes)
{
    uint32_t vsize=0,isize=0;
    for (auto *mesh:meshes) for (const auto &p:*mesh)
    {
        vsize+=uint32_t(p.vb.size()*sizeof(Vertex));
        isize+=(uint32_t(p.ib.size()*2)+3u)&~3u;
    }
    if (!vsize || !isize || vsize>16u*1024*1024 || isize>16u*1024*1024) return;
    auto &upload=g_uploadAllocators[g_frame];
    auto vertices=upload.allocate(vsize,16);
    auto indices=upload.allocate(isize,4);
    dragoonVertices=g_device->createBuffer(RenderBufferDesc::VertexBuffer(vsize,RenderHeapType::DEFAULT));
    dragoonIndices=g_device->createBuffer(RenderBufferDesc::IndexBuffer(isize,RenderHeapType::DEFAULT));
    if (!dragoonVertices || !dragoonIndices) return;
    uint32_t vo=0,io=0;
    for (auto *mesh:meshes) for (auto &p:*mesh)
    {
        const uint32_t vn=uint32_t(p.vb.size()*sizeof(Vertex)),in=uint32_t(p.ib.size()*2);
        if (!vn || !in) continue;
        memcpy(vertices.memory+vo,p.vb.data(),vn);
        memcpy(indices.memory+io,p.ib.data(),in);
        p.vertex=RenderVertexBufferView(dragoonVertices->at(vo),vn);
        p.index=RenderIndexBufferView(dragoonIndices->at(io),in,RenderFormat::R16_UINT);
        p.resident=true;
        vo+=vn;
        io+=(in+3u)&~3u;
    }
    auto &cmd=g_commandLists[g_frame];
    auto copy=[&](RenderBuffer *dst,const UploadAllocation &src,uint32_t bytes) {
        cmd->barriers(RenderBarrierStage::COPY,RenderBufferBarrier(dst,RenderBufferAccess::WRITE));
        cmd->copyBufferRegion(dst->at(0),src.buffer->at(src.offset),bytes);
        cmd->barriers(RenderBarrierStage::GRAPHICS,RenderBufferBarrier(dst,RenderBufferAccess::READ));
    };
    copy(dragoonVertices.get(),vertices,vsize);
    copy(dragoonIndices.get(),indices,isize);
}

void beginDragoonPass()
{
    const bool reverse=g_viewport.minDepth>g_viewport.maxDepth;
    auto &passes = stageVariants[{g_renderTarget->format, g_renderTarget->sampleCount,reverse}];
    if (!passes.solid)
    {
        auto vs = make_titan_vs();
        auto ps = make_titan_ps();
        auto surface = make_dragoon_ps();
        RenderInputElement elements[] = {{"POSITION", 0, 0, RenderFormat::R32G32B32_FLOAT, 0, 0},
                                         {"NORMAL", 0, 1, RenderFormat::R32G32B32_FLOAT, 0, 12},
                                         {"TEXCOORD", 0, 2, RenderFormat::R32G32_FLOAT, 0, 24},
                                         {"BLENDINDICES", 0, 3, RenderFormat::R32G32B32A32_FLOAT, 0, 32},
                                         {"BLENDWEIGHT", 0, 4, RenderFormat::R32G32B32A32_FLOAT, 0, 48}};
        RenderInputSlot slot(0, sizeof(Vertex));
        RenderGraphicsPipelineDesc desc;
        desc.pipelineLayout = g_pipelineLayout.get();
        desc.vertexShader = vs.get();
        desc.pixelShader = surface.get();
        desc.inputElements = elements;
        desc.inputElementsCount = std::size(elements);
        desc.inputSlots = &slot;
        desc.inputSlotsCount = 1;
        desc.renderTargetFormat[0] = g_renderTarget->format;
        desc.renderTargetCount = 1;
        desc.depthTargetFormat = g_depthStencil->format;
        desc.multisampling.sampleCount = g_renderTarget->sampleCount;
        desc.depthFunction = reverse ? RenderComparisonFunction::GREATER_EQUAL : RenderComparisonFunction::LESS_EQUAL;
        desc.depthEnabled = desc.depthWriteEnabled = desc.depthClipEnabled = true;
        desc.cullMode = RenderCullMode::NONE;
        passes.metal = g_device->createGraphicsPipeline(desc);
        desc.pixelShader = ps.get();
        passes.solid = g_device->createGraphicsPipeline(desc);
        desc.depthWriteEnabled = false;
        desc.renderTargetBlend[0] = RenderBlendDesc::AlphaBlend();
        passes.alpha = g_device->createGraphicsPipeline(desc);
        desc.pixelShader = surface.get();
        passes.ice = g_device->createGraphicsPipeline(desc);
        desc.renderTargetBlend[0].dstBlend = RenderBlend::ONE;
        passes.energy = g_device->createGraphicsPipeline(desc);
        desc.pixelShader = ps.get();
        passes.additive = g_device->createGraphicsPipeline(desc);
        if (!passes.solid || !passes.alpha || !passes.additive || !passes.metal || !passes.ice || !passes.energy)
            throw runtime_error("Egg Dragoon stage pipeline unavailable");
    }
    g_dirtyStates.viewport = g_dirtyStates.scissorRect = g_dirtyStates.renderTargetAndDepthStencil = true;
    FlushSceneFramebuffer(g_renderTarget,g_depthStencil);
    auto &cmd = g_commandLists[g_frame];
    cmd->setGraphicsPipelineLayout(g_pipelineLayout.get());
    for (unsigned i=0;i<3;i++) cmd->setGraphicsDescriptorSet(g_textureDescriptorSet.get(),i);
    cmd->setGraphicsDescriptorSet(g_samplerDescriptorSet.get(),3);
    aspect = g_viewport.width / g_viewport.height;
    stagePass = &passes;
    ++serial;
}
