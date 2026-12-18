// Member functions of TitanNative::View. Reuse the shield player's bind mesh
// and the exact Studio.bin joint transforms used by the native actor.
static constexpr int EchoTile = 320, EchoColumns = 4, EchoRows = 3, EchoBones = 111;
unique_ptr<RenderPipeline> echoPipeline;
unique_ptr<RenderTexture> echoAtlas, echoDepth, attackColor;
unique_ptr<RenderFramebuffer> echoTarget;
Mesh echoBody, echoPlane;

void initCrosswindPipeline(RenderGraphicsPipelineDesc desc)
{
    auto vs = make_titan_crosswind_vs();
    auto ps = make_titan_crosswind_ps();
    desc.vertexShader = vs.get();
    desc.pixelShader = ps.get();
    desc.renderTargetFormat[0] = BACKBUFFER_FORMAT;
    echoPipeline = g_device->createGraphicsPipeline(desc);
}

void initCrosswindMesh()
{
    if (!echoPipeline || sonic.N != EchoBones || playerMask.empty()) return;
    vector<Vertex> vb;
    vector<unsigned short> ib;
    for (const auto &p : playerMask)
    {
        if (vb.size() + p.vb.size() > 65535) return;
        for (auto i : p.ib) ib.push_back(static_cast<unsigned short>(vb.size()+i));
        vb.insert(vb.end(), p.vb.begin(), p.vb.end());
    }
    part(echoBody, "", vb, ib);

    constexpr int w = EchoColumns * EchoTile, h = EchoRows * EchoTile;
    echoAtlas = g_device->createTexture(RenderTextureDesc::Texture2D(
        w, h, 1, BACKBUFFER_FORMAT, RenderTextureFlag::RENDER_TARGET));
    attackColor = g_device->createTexture(RenderTextureDesc::Texture2D(w,h,1,BACKBUFFER_FORMAT));
    echoDepth = g_device->createTexture(RenderTextureDesc::Texture2D(
        w, h, 1, RenderFormat::D32_FLOAT, RenderTextureFlag::DEPTH_TARGET));
    const RenderTexture *color = echoAtlas.get();
    RenderFramebufferDesc fb;
    fb.colorAttachments = &color;
    fb.colorAttachmentsCount = 1;
    fb.depthAttachment = echoDepth.get();
    echoTarget = g_device->createFramebuffer(fb);
    g_commandLists[g_frame]->barriers(RenderBarrierStage::GRAPHICS,
        RenderTextureBarrier(echoDepth.get(), RenderTextureLayout::DEPTH_WRITE));
    const unsigned index = g_textureDescriptorAllocator.allocate();
    g_textureDescriptorSet->setTexture(index, echoAtlas.get(), RenderTextureLayout::SHADER_READ);
    images["crosswind"] = index;
    const unsigned colorIndex = g_textureDescriptorAllocator.allocate();
    g_textureDescriptorSet->setTexture(colorIndex, attackColor.get(), RenderTextureLayout::SHADER_READ);
    images["attackColor"] = colorIndex;
    bill(echoPlane, "crosswind");
}

// Reuse the atlas before drawing the echoes. Its temporary contents are
// the animated player's local motion, with its own nearest-surface depth.
void renderAttackMotion(V origin,float pixelsPerUnit,float fade)
{
    if (!echoTarget || !attackColor || !g_backBuffer || !g_backBuffer->texture || !width || !height) return;
#ifdef UNLEASHED_RECOMP_IOS
    const auto *source = TitanMetal::attackSource(g_backBuffer->texture,
        g_intermediaryBackBufferTexture.get(), width, height,
        g_intermediaryBackBufferTextureWidth, g_intermediaryBackBufferTextureHeight);
    if (!source) return;
#else
    const auto *source = g_backBuffer->texture;
#endif
    const V screen = XMVector3TransformCoord(origin, f.vp);
    const int aw = EchoColumns * EchoTile, ah = EchoRows * EchoTile;
    const int extent = int(.66f * height);
    const int w = min(min(width,extent),aw), h = min(min(height,extent),ah);
    if (w < 16 || h < 16) return;
    const int x = clamp(int((1+XMVectorGetX(screen))*.5f*width)-w/2,0,width-w);
    const int y = clamp(int((1-XMVectorGetY(screen))*.5f*height)-h/2,0,height-h);
    auto &cmd = g_commandLists[g_frame];
    cmd->barriers(RenderBarrierStage::GRAPHICS,
                  RenderTextureBarrier(echoAtlas.get(), RenderTextureLayout::COLOR_WRITE));
    cmd->setFramebuffer(echoTarget.get());
    // Read only the local colour patch from this frame, before the attack
    // projections, sparks and HUD. No previous framebuffer is retained.
    AddBarrier(g_backBuffer, RenderTextureLayout::COPY_SOURCE);
    FlushBarriers();
    cmd->barriers(RenderBarrierStage::COPY,
                  RenderTextureBarrier(attackColor.get(), RenderTextureLayout::COPY_DEST));
    const RenderBox region(x,y,x+w,y+h);
    cmd->copyTextureRegion(RenderTextureCopyLocation::Subresource(attackColor.get(),0),
                           RenderTextureCopyLocation::Subresource(source,0),0,0,0,&region);
    cmd->barriers(RenderBarrierStage::GRAPHICS,
                  RenderTextureBarrier(attackColor.get(), RenderTextureLayout::SHADER_READ));
    AddBarrier(g_backBuffer, RenderTextureLayout::COLOR_WRITE);
    FlushBarriers();
    cmd->setViewports(RenderViewport(0,0,w,h));
    cmd->setScissors(RenderRect(0,0,w,h));
    cmd->clearColor(0, RenderColor(0,0,0,0));
    cmd->clearDepth(true,1.f);
    V oldTex = f.shotTex, oldCurve = f.shotCurve;
    f.shotTex = XMVectorSet(float(width)/w,float(height)/h,float(width-2*x-w)/w,float(h+2*y-height)/h);
    f.shotCurve = XMVectorSet(float(width)/height, height / (2.f*.178f*pixelsPerUnit), 0, 0);
    draw(playerMask,XMMatrixIdentity(),19);
    cmd->setFramebuffer(g_framebuffer);
    cmd->barriers(RenderBarrierStage::GRAPHICS,
                  RenderTextureBarrier(echoAtlas.get(), RenderTextureLayout::SHADER_READ));
    cmd->setViewports(RenderViewport(x,y,w,h));
    cmd->setScissors(RenderRect(x,y,x+w,y+h));
    f.shotTex = XMVectorSet(float(w),float(h),1.f/aw,1.f/ah);
    f.shotCurve = XMVectorSet(float(images.at("attackColor")),pixelsPerUnit,
        (1+XMVectorGetX(screen))*.5f*width-x,(1-XMVectorGetY(screen))*.5f*height-y);
    draw(echoPlane,XMMatrixIdentity(),20,XMVectorReplicate(fade));
    f.shotTex=oldTex;
    f.shotCurve=oldCurve;
    cmd->setViewports(RenderViewport(0,0,width,height));
    cmd->setScissors(RenderRect(0,0,width,height));
}

template<class Plan>
void renderCrosswind(const Plan &plan, M orientation, M plane, V center, V cam, V forward, float perspective)
{
    if (!plan.count || !echoTarget || sonic.authored.size() < Rig::ComboFrames * EchoBones) return;
    auto &cmd = g_commandLists[g_frame];
    auto &upload = g_uploadAllocators[g_frame];
    cmd->barriers(RenderBarrierStage::GRAPHICS,
                  RenderTextureBarrier(echoAtlas.get(), RenderTextureLayout::COLOR_WRITE));
    cmd->setFramebuffer(echoTarget.get());
    cmd->clearColor(0, RenderColor(0,0,0,0));
    cmd->clearDepth(true, 1.f);
    cmd->setPipeline(echoPipeline.get());
    bindPart(echoBody.front());

    // Rotations are evaluated from this frame's camera even when the pose
    // is historical. Each silhouette resolves its own overlapping limbs.
    constexpr float unit = .074f;
    const M toPlane = scale(1.f/unit) * orientation * XMMatrixTranspose(plane);
    struct Palette { V rows[3*EchoBones]; V region; } cb;
    for (int i = 0; i < plan.count; ++i)
    {
        const auto &copy = plan.copies[i];
        const int x = (i % EchoColumns) * EchoTile, y = (i / EchoColumns) * EchoTile;
        cmd->setViewports(RenderViewport(x,y,EchoTile,EchoTile));
        cmd->setScissors(RenderRect(x,y,x+EchoTile,y+EchoTile));
        const M *a = &sonic.authored[int(copy.at) * EchoBones];
        const M *b = a + EchoBones;
        const float blend = copy.at - int(copy.at);
        for (int j = 0; j < EchoBones; ++j)
        {
            M bone;
            for (int k = 0; k < 4; ++k)
                bone.r[k] = XMVectorLerp(a[j].r[k], b[j].r[k], blend);
            const M local = XMMatrixTranspose(sonic.inv[j] * bone * toPlane);
            for (int k = 0; k < 3; ++k) cb.rows[j*3+k] = local.r[k];
        }
        cb.region = v(float(copy.region));
        SetRootDescriptor(upload.allocate<false>(&cb, sizeof(cb), 256), 0);
        cmd->drawIndexedInstanced(echoBody.front().size, 1, 0, 0, 0);
    }
    cmd->setFramebuffer(g_framebuffer);
    cmd->barriers(RenderBarrierStage::GRAPHICS,
                  RenderTextureBarrier(echoAtlas.get(), RenderTextureLayout::SHADER_READ));
    if (stagePass || stageEffect)
    {
        g_dirtyStates.viewport=g_dirtyStates.scissorRect=true;
        FlushViewport();
    }
    else
    {
        cmd->setViewports(RenderViewport(0,0,width,height));
        cmd->setScissors(RenderRect(0,0,width,height));
    }

    // Shift the history behind the live player without changing its projected
    // size. The existing scene depth still masks rocks, claws and terrain.
    const V oldCurve = f.shotCurve;
    const float depth = XMVectorGetX(XMVector3Dot(center-cam,forward));
    const float size = unit * perspective;
    const float ratio = 1.f + 1.02f * size / max(.001f,depth);
    const M basis = scale(size*ratio) * plane;
    for (int i = 0; i < plan.count; ++i)
    {
        const auto &copy = plan.copies[i];
        V delta = XMVector3TransformNormal(copy.offset, orientation);
        delta -= forward * XMVectorGetX(XMVector3Dot(delta,forward));
        V back = cam + (center - cam + delta * size) * ratio;
        f.shotCurve = v(float(i % EchoColumns),float(i / EchoColumns));
        draw(echoPlane, basis * tr(back), 18, copy.tint);
    }
    f.shotCurve = oldCurve;
}
