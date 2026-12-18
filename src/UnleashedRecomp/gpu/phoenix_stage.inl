// Submission runs on the video thread at the end of the guest's perspective
// pass. The following guest resolve, exposure, bloom, pause and CSD passes see
// these objects as part of the same scene and share its depth buffer.
namespace PhoenixArcade
{
using Mode = Phoenix::Mode;
struct Pipelines
{
    unique_ptr<RenderPipeline> solid, alpha, additive, boost, echo, caster;
    void create(bool reverseDepth)
    {
        auto vs = make_phoenix_vs(), ps = make_phoenix_ps();
        RenderInputElement elements[] = {{"POSITION", 0, 0, RenderFormat::R32G32B32_FLOAT, 0, 0},
                                         {"NORMAL", 0, 1, RenderFormat::R32G32B32_FLOAT, 0, 12},
                                         {"TEXCOORD", 0, 2, RenderFormat::R32G32_FLOAT, 0, 24},
                                         {"BLENDINDICES", 0, 3, RenderFormat::R32G32B32A32_FLOAT, 0, 32},
                                         {"BLENDWEIGHT", 0, 4, RenderFormat::R32G32B32A32_FLOAT, 0, 48}};
        RenderInputSlot slot(0, sizeof(Vertex));
        RenderGraphicsPipelineDesc desc;
        desc.pipelineLayout = g_pipelineLayout.get();
        desc.vertexShader = vs.get();
        desc.pixelShader = ps.get();
        desc.inputElements = elements;
        desc.inputElementsCount = std::size(elements);
        desc.inputSlots = &slot;
        desc.inputSlotsCount = 1;
        desc.renderTargetFormat[0] = g_renderTarget->format;
        desc.renderTargetCount = 1;
        desc.depthTargetFormat = g_depthStencil->format;
        desc.multisampling.sampleCount = g_renderTarget->sampleCount;
        desc.depthFunction = reverseDepth ? RenderComparisonFunction::GREATER_EQUAL
                                          : RenderComparisonFunction::LESS_EQUAL;
        desc.depthEnabled = desc.depthWriteEnabled = desc.depthClipEnabled = true;
        desc.cullMode = RenderCullMode::NONE;
        auto shadowVS = make_phoenix_shadow_vs(), shadowPS = make_phoenix_shadow_ps();
        auto shadow = desc;
        shadow.vertexShader = shadowVS.get();
        shadow.pixelShader = shadowPS.get();
        shadow.renderTargetFormat[0] = RenderFormat::R32_FLOAT;
        shadow.depthTargetFormat = RenderFormat::D32_FLOAT;
        shadow.depthFunction = RenderComparisonFunction::LESS_EQUAL;
        shadow.multisampling = {};
        caster = g_device->createGraphicsPipeline(shadow);
        solid = g_device->createGraphicsPipeline(desc);
        desc.depthWriteEnabled = false;
        desc.renderTargetBlend[0] = RenderBlendDesc::AlphaBlend();
        alpha = g_device->createGraphicsPipeline(desc);
        desc.renderTargetBlend[0].dstBlend = RenderBlend::ONE;
        additive = g_device->createGraphicsPipeline(desc);
        auto titanVS = make_titan_vs(), titanPS = make_titan_ps();
        desc.vertexShader = titanVS.get();
        desc.pixelShader = titanPS.get();
        boost = g_device->createGraphicsPipeline(desc);
        desc.renderTargetBlend[0] = RenderBlendDesc::AlphaBlend();
        echo = g_device->createGraphicsPipeline(desc);
        if (!caster || !solid || !alpha || !additive || !boost || !echo)
            throw runtime_error("Phoenix scene pipeline creation failed");
    }
    RenderPipeline *get(Mode mode)
    {
        return mode == Mode::Glow ? additive.get() : mode == Mode::Alpha ? alpha.get() : solid.get();
    }
};
// Fixed light sources in the original Chun-Nan coordinates. Store the
// irradiance on the existing terrain stream once instead of evaluating
// each lantern, torch and wall light at every shaded pixel.
static Phoenix::Vec fixtureLighting(Phoenix::Vec world, Phoenix::Vec n, const Phoenix::Data &data)
{
    using namespace Phoenix;
    Vec p{world.x / 2.6f, world.y / 1.5f + .34821f, world.z / 2.6f};
    Vec sum{};
    auto add = [&](Vec delta, Vec rgb, float start, float end) {
        const float d2 = dot(delta,delta);
        if (d2 >= end * end)
            return;
        const float d = std::sqrt(std::max(.0001f,d2));
        float diffuse = std::max(0.f,dot(n,delta) / d);
        sum += rgb * (diffuse * (1 - Phoenix::ease((d - start)/(end - start))));
    };
    // Direct01 is still shaded per pixel. These are the nine rt_*.light
    // records, including the red lamps at the three courtyard entrances.
    add(Vec{.350459f,12.699223f,.539982f} - p,{.905882f,.866667f,.647059f},7,15);
    add(Vec{-15.531066f,5.048955f,24.362944f} - p,{.772549f,.231373f,.086275f},4,7);
    const Vec red{.927059f,.277647f,.103529f};
    for (Vec at : {Vec{31.574875f,6.380810f,-.280479f}, Vec{-.032719f,6.380810f,-34.668011f},
                   Vec{-32.446846f,6.380810f,4.853845f}})
        add(at - p,red,3,15);
    for (Vec at : {Vec{16.359051f,6.769674f,9.931772f}, Vec{-15.836266f,7.225438f,10.672721f},
                   Vec{.527201f,9.041830f,-19.183315f}})
        add(at - p,{.584706f,.581961f,.263529f},2,5);
    add(Vec{-99.416618f,18.01437f,-23.086714f} - p,{1.54f,.846667f,.193333f},1,10);
    // Exterior lantern clusters at the cliff and gate. Their paper surfaces
    // have their own authored illumination masks in the texture bank.
    for (Vec at : {Vec{-96.04f,21.28f,-15.14f},Vec{-91.52f,21.28f,-19.28f},
                   Vec{-91.18f,21.22f,-26.51f},Vec{-95.32f,21.22f,-31.02f},
                   Vec{85.83f,40.4f,-13.16f},Vec{59.78f,40.4f,-55.95f}})
        add(at - p,red,1,at.x > 0 ? 13.f : 6.f);
    for (auto at : data.torches)
        add(at + Vec{0,1.6f,0} - world,{2.25f,.68f,.125f},2,16);
    return sum;
}

struct Landscape
{
    struct Strip
    {
        const Phoenix::Part *source;
        RenderVertexBufferView vertices;
        RenderIndexBufferView indices;
        bool sky;
        V center, extent;
        bool moonCaster;
        // A camera rejection cannot discard a caster. Test each perspective
        // independently and retain the entire strip on any intersection.
        bool inView(const V (&planes)[6]) const
        {
            for (auto plane : planes)
                if (XMVectorGetX(XMVector4Dot(plane, center)) + dot3(XMVectorAbs(plane), extent) < 0)
                    return false;
            return true;
        }
        bool inFlame(V source) const
        {
            // Same .33 focal scale and .5..96 range as shadowClip().
            V delta = source - center;
            const float depth = XMVectorGetY(delta), reach = XMVectorGetY(extent);
            if (depth + reach < .5f || depth - reach > 96.f)
                return false;
            V nearSide = XMVectorAbs(delta) - extent;
            return .33f * max(XMVectorGetX(nearSide), XMVectorGetZ(nearSide)) <= depth + reach;
        }
    };
    unique_ptr<RenderBuffer> buffer;
    vector<Strip> strips;
    void build(Phoenix::Data &data)
    {
        size_t size = 0;
        for (auto key : {"sky", "arena"})
            for (auto &part : data.meshes.at(key))
                size += part.vertices.size() * sizeof(Vertex) + part.indices.size() * 2 + 16;
        // The main view and both lights reuse the same stream every frame.
        // Copy it to local memory once instead of repeatedly fetching upload
        // pages across PCIe. Retire staging with the frame's existing fence.
        auto staging = g_device->createBuffer(RenderBufferDesc::UploadBuffer(size));
        buffer = g_device->createBuffer(
            RenderBufferDesc::VertexBuffer(size, RenderHeapType::DEFAULT, RenderBufferFlag::INDEX));
        if (!buffer || !staging)
            throw runtime_error("Phoenix terrain allocation failed");
        auto ptr = static_cast<uint8_t *>(staging->map());
        // Fixed moon frustum from phoenix.hlsl. Only the fire frustum moves.
        const V moon = v(-.674062f, .728823f, .120234f);
        const V east = XMVector3Normalize(XMVector3Cross(v(0, 1, 0), moon));
        const V north = XMVector3Cross(moon, east);
        size_t offset = 0;
        for (auto key : {"sky", "arena"})
            for (auto &part : data.meshes.at(key))
            {
                const auto a = uint32_t(part.vertices.size() * sizeof(Vertex));
                const auto b = uint32_t(part.indices.size() * 2);
                auto dst = reinterpret_cast<Vertex *>(ptr + offset);
                V lo = XMVectorReplicate(1.e10f), hi = -lo;
                for (const auto &orig : part.vertices)
                {
                    auto p = orig.position, n = orig.normal;
                    V pos = vectorOf(p);
                    lo = XMVectorMin(lo, pos);
                    hi = XMVectorMax(hi, pos);
                    const auto lamps = fixtureLighting(p,n,data);
                    *dst++ = {{p.x, p.y, p.z},
                              {n.x, n.y, n.z},
                              {orig.u, orig.v},
                              {orig.lightU, orig.lightV, 1, 0},
                              {lamps.x, lamps.y, lamps.z, 0}};
                }
                memcpy(ptr + offset + a, part.indices.data(), b);
                const V center = XMVectorSetW((lo + hi) * .5f, 1);
                V extent = (hi - lo) * .5f + v(.05f, .05f, .05f);
                // Account for both the bob and the depression beneath a wing.
                if (Phoenix::materialPass(2, part.texture) == 14)
                    extent += v(0, 1.9f, 0);
                auto spans = [&](V axis, float halfWidth) {
                    return fabsf(dot3(center, axis)) <= halfWidth + dot3(extent, XMVectorAbs(axis));
                };
                const bool casts = spans(east, 112) && spans(north, 112) && spans(moon, 168);
                strips.push_back({&part, RenderVertexBufferView(buffer->at(offset), a),
                                  RenderIndexBufferView(buffer->at(offset + a), b, RenderFormat::R16_UINT),
                                  string_view(key) == "sky", center, extent, casts});
                offset = (offset + a + b + 15) & ~size_t(15);
                vector<Phoenix::SkinVertex>().swap(part.vertices);
                vector<uint16_t>().swap(part.indices);
            }
        staging->unmap();
        auto &cmd = g_commandLists[g_frame];
        cmd->barriers(RenderBarrierStage::COPY, RenderBufferBarrier(buffer.get(), RenderBufferAccess::WRITE));
        cmd->copyBufferRegion(buffer->at(0), staging->at(0), offset);
        cmd->barriers(RenderBarrierStage::GRAPHICS, RenderBufferBarrier(buffer.get(), RenderBufferAccess::READ));
        g_tempBuffers[g_frame].emplace_back(std::move(staging));
    }
};
// Reuse one atlas on the scene queue. Each tile has its own projection
// and a scissor to prevent long wings from crossing the atlas boundary.
struct ShadowAtlas
{
    static constexpr int tile = 1536;
    unique_ptr<RenderTexture> map, depth;
    unique_ptr<RenderFramebuffer> target;
    unsigned index = 0;
    void begin()
    {
        auto &cmd = g_commandLists[g_frame];
        if (!target)
        {
            map = g_device->createTexture(RenderTextureDesc::Texture2D(
                tile * 2, tile, 1, RenderFormat::R32_FLOAT, RenderTextureFlag::RENDER_TARGET));
            depth = g_device->createTexture(RenderTextureDesc::Texture2D(
                tile * 2, tile, 1, RenderFormat::D32_FLOAT, RenderTextureFlag::DEPTH_TARGET));
            if (!map || !depth)
                throw runtime_error("Phoenix shadow allocation failed");
            const RenderTexture *color = map.get();
            RenderFramebufferDesc fb;
            fb.colorAttachments = &color;
            fb.colorAttachmentsCount = 1;
            fb.depthAttachment = depth.get();
            target = g_device->createFramebuffer(fb);
            if (!target)
                throw runtime_error("Phoenix shadow framebuffer failed");
            index = g_textureDescriptorAllocator.allocate();
            g_textureDescriptorSet->setTexture(index, map.get(), RenderTextureLayout::SHADER_READ);
            cmd->barriers(RenderBarrierStage::GRAPHICS,
                          RenderTextureBarrier(depth.get(), RenderTextureLayout::DEPTH_WRITE));
        }
        cmd->barriers(RenderBarrierStage::GRAPHICS,
                      RenderTextureBarrier(map.get(), RenderTextureLayout::COLOR_WRITE));
        cmd->setFramebuffer(target.get());
        cmd->setViewports(RenderViewport(0, 0, tile * 2, tile));
        cmd->setScissors(RenderRect(0, 0, tile * 2, tile));
        cmd->clearColor(0, RenderColor(1, 1, 1, 1));
        cmd->clearDepth(true, 1.f);
    }
    void end()
    {
        auto &cmd = g_commandLists[g_frame];
        cmd->setFramebuffer(g_framebuffer);
        cmd->barriers(RenderBarrierStage::GRAPHICS,
                      RenderTextureBarrier(map.get(), RenderTextureLayout::SHADER_READ));
        g_dirtyStates.viewport = g_dirtyStates.scissorRect = true;
        FlushViewport();
    }
};
struct Geometry
{
    RenderVertexBufferView vb{};
    RenderIndexBufferView ib{};
};
struct Resources
{
    map<tuple<RenderFormat, RenderSampleCounts, bool>, Pipelines> pipelines;
    Landscape landscape;
    ShadowAtlas shadows;
    GuestTexture *refraction = nullptr;
    // Allocate before the close-up, share one HDR resolve across all
    // crests, then retire it behind the normal frame fence.
    void prepareCry(bool active)
    {
        auto *target = g_renderTarget;
        if (refraction && (!active || refraction->format != target->format ||
                           refraction->width != target->width || refraction->height != target->height))
        {
            g_tempResources[g_frame].push_back(refraction);
            refraction = nullptr;
        }
        if (active && !refraction)
        {
            auto format = target->format == RenderFormat::R16G16B16A16_FLOAT
                              ? D3DFMT_A16B16G16R16F : D3DFMT_A8B8G8R8;
            refraction = CreateTexture(target->width, target->height, 1, 1, 1, format, 0, 0);
        }
    }
    bool resolveCry()
    {
        auto &cmd = g_commandLists[g_frame];
        auto *target = g_renderTarget;
        if (!target || !target->texture || target == g_backBuffer ||
            (g_backBuffer && target->texture == g_backBuffer->texture) ||
            !refraction || !refraction->texture || refraction->texture == target->texture ||
            !target->width || !target->height || target->width != refraction->width ||
            target->height != refraction->height || target->format != refraction->format)
            return false;
        const bool msaa = target->sampleCount != RenderSampleCount::COUNT_1;
        bool captured = true;
        cmd->setFramebuffer(nullptr);
        AddBarrier(target, msaa ? RenderTextureLayout::RESOLVE_SOURCE : RenderTextureLayout::COPY_SOURCE);
        AddBarrier(refraction, msaa ? RenderTextureLayout::RESOLVE_DEST : RenderTextureLayout::COPY_DEST);
        FlushBarriers();
        if (msaa)
#ifdef UNLEASHED_RECOMP_IOS
            // The scene still needs the multisample attachment after this
            // mid-frame read. A final resolve may discard the original.
            captured = cmd->resolveAndKeep(refraction->texture, target->texture);
#else
            cmd->resolveTexture(refraction->texture, target->texture);
#endif
        else
            cmd->copyTextureRegion(RenderTextureCopyLocation::Subresource(refraction->texture, 0),
                                   RenderTextureCopyLocation::Subresource(target->texture, 0));
        AddBarrier(refraction, RenderTextureLayout::SHADER_READ);
        AddBarrier(target, RenderTextureLayout::COLOR_WRITE);
        FlushBarriers();
        cmd->setFramebuffer(g_framebuffer);
        g_dirtyStates.viewport = g_dirtyStates.scissorRect = true;
        FlushViewport();
        return captured;
    }
    size_t uploadFrame = NUM_FRAMES;
    vector<Geometry> batches, actor;
    map<S, unsigned> textures;
    float texture(const S &name) const
    {
        return name.empty() ? 0.f : float(textures.at(name));
    }
};
static Resources *resources = nullptr;

static bool stageTarget()
{
    if (!g_renderTarget || !g_renderTarget->texture || !g_depthStencil || !g_depthStencil->texture ||
        g_renderTarget == g_backBuffer || (g_backBuffer && g_renderTarget->texture == g_backBuffer->texture))
        return false;
    // The host draws the same perspective scene into a quarter-size
    // effects target first. That pass must not consume the one world
    // submission for this frame, even when both targets use the same format.
    const auto fullHeight = std::round(Video::s_viewportHeight * float(Config::ResolutionScale));
    if (fullHeight > 0 && g_renderTarget->height < fullHeight * .75f)
        return false;
    auto format = g_renderTarget->format;
    return (format == RenderFormat::R16G16B16A16_FLOAT || format == RenderFormat::R8G8B8A8_UNORM) &&
           g_depthStencil->format == RenderFormat::D32_FLOAT &&
           g_depthStencil->sampleCount == g_renderTarget->sampleCount &&
           g_depthStencil->width == g_renderTarget->width &&
           g_depthStencil->height == g_renderTarget->height && g_viewport.width > g_viewport.height &&
           g_viewport.height > 0;
}
static void prepareAssets()
{
    if (!active || !current || ready || renderError || !g_swapChainValid)
        return;
    try
    {
        if (!current->ready)
            current->init();
        if (!resources)
            resources = new Resources;
        // BeginArcadeStage runs after the fence for g_frame has retired.
        // Keep the opening under the existing loading fade until the upload
        // slot comes around again. Do not issue a blocking wait or re-upload.
        if (resources->uploadFrame != NUM_FRAMES)
        {
            if (resources->uploadFrame == g_frame)
                ready = true;
            return;
        }
        auto &data = runtime->data;
        for (auto &[name, image] : data.textures)
        {
            // Share identical resident Dark Gaia effect slots. The Phoenix
            // materials receive separate descriptors for both flame states.
            const auto key = current->images.contains(name) ? name : "phoenix/" + name;
            if (!current->images.contains(key))
                current->uploadRGBA(key, image.w, image.h, image.pixels);
            resources->textures[name] = current->images.at(key);
            vector<uint32_t>().swap(image.pixels);
        }
        resources->landscape.build(data);
        resources->uploadFrame = g_frame;
    }
    catch (const exception &e)
    {
        LOGFN("Phoenix material upload failed: {}", e.what());
        renderError = true;
    }
}

struct Animate
{
    Rig &rig;
    Rig &sonic;
    static Phoenix::Vec xyz(V p)
    {
        return {XMVectorGetX(p), XMVectorGetY(p), XMVectorGetZ(p)};
    }
    Phoenix::Vec joint(const char *name)
    {
        return xyz(rig.pos(name));
    }
    Phoenix::Vec bindPoint(const char *name, const Phoenix::SkinMatrix *bones, Phoenix::Vec point)
    {
        return bones[rig.id.at(name)].transform(point);
    }
    Phoenix::Vec limb(const char *name)
    {
        return xyz(sonic.pos(name));
    }
    // Only the vertical component of the guest skinning palette is
    // needed here. Quills, glove tips and soles all move during impact.
    float playerBottom(const std::vector<Phoenix::SupportPoint> &points)
    {
        XMFLOAT4 rows[256]{};
        for (int i = 0; i < sonic.N; ++i)
            XMStoreFloat4(&rows[i], XMMatrixTranspose(sonic.inv[i] * sonic.world[i]).r[1]);
        float bottom = 1.e6f;
        for (const auto &p : points)
        {
            float y = 0;
            int sum = 0;
            for (int j = 0; j < 4; ++j)
                if (int w = p.weights[j])
                {
                    const auto &row = rows[p.joints[j]];
                    y += (row.x * p.position.x + row.y * p.position.y + row.z * p.position.z + row.w) * w;
                    sum += w;
                }
            if (sum)
                bottom = std::min(bottom, y / sum);
        }
        return bottom;
    }
    void translatePlayer(Phoenix::Vec offset)
    {
        M shift = tr(vectorOf(offset));
        for (auto &joint : sonic.world)
            joint = joint * shift;
    }
    void layer(const char *name, float time, float weight, bool loop)
    {
        rig.layer(name, time, weight, loop);
    }
    void react(float frame, float weight)
    {
        // Play tired_damage through the chest and its descendants. Let the
        // hips, feet and long tail finish the current wingbeat undisturbed.
        std::array<Pose, 256> base;
        std::copy(rig.pose.begin(), rig.pose.end(), base.begin());
        rig.layer("tired_damage", frame / 30.f, weight, false);
        int spine = rig.id.at("Spine");
        for (int i = 0; i < rig.N; ++i)
            if (!rig.child(i, spine))
                rig.pose[i] = base[i];
    }
    void fatigue(const Phoenix::Hover &h)
    {
        if (h.weight <= 0)
            return;
        // Work on the posed chains before inverse-bind skinning. Rotate around
        // their joints to preserve bone lengths and carry the feather sockets.
        auto follow = [&](const char *root, const char *tip, V delta) {
            rig.bend(root, tip, rig.pos(tip) + delta, h.weight);
        };
        follow("Neck", "Head", v(h.neckSway, h.nod, 0));
        follow("Neck4", "Head", v(h.neckSway * .3f, h.nod * .46f, 0));
        follow("UpperArm_L", "FxC1_L", v(0, h.lag, 0));
        follow("UpperArm_R", "FxC1_R", v(0, -h.lag, 0));
        follow("Thight_L", "Foot_L", v(h.neckSway, 0, h.tailLift * .5f - h.lag * .18f));
        follow("Thight_R", "Foot_R", v(h.neckSway, 0, h.tailLift * .5f + h.lag * .18f));
        follow("Tail", "TailC6", v(h.tailSway, h.tailLift, 0));
    }
    // Each angle is relative to the sampled clip. Carry only the preceding
    // segment's displacement into the next pivot so bends do not accumulate
    // down a long plume. The original bone lengths and skin weights survive.
    template <class Bend> void plume(const char *root, const char *tip, Bend bend)
    {
        int first = rig.id.at(root), last = rig.id.at(tip);
        M carry = XMMatrixIdentity();
        for (int i = first; i <= last; ++i)
        {
            V pivot = rig.world[i].r[3];
            V moved = XMVector3TransformCoord(pivot, carry);
            carry = tr(-pivot) * bend(i - first) * tr(moved);
            rig.world[i] = rig.world[i] * carry;
        }
    }
    void plumage(const Phoenix::Fight &b, const Phoenix::Frame &body)
    {
        if (!b.flaming())
            return;
        using P = Phoenix::Phase;
        float weight = ease(b.airspeed / .92f);
        if (b.phase == P::Recoil)
            weight *= 1 - ease(b.frame / 14.f);
        if (weight <= 0)
            return;
        float time = b.featherPhase;
        // TailA through TailE are five distinct chains. In the stock short
        // glide their local poses are static. Delay the flight direction
        // progressively along each one, in the bird's own rolling frame.
        auto tail = [&](const char *root, const char *tip, float fan) {
            plume(root, tip, [&](int segment) {
                float w = (segment + 1) / 13.f;
                Phoenix::Vec past = b.previousHeading(segment + 1);
                float phase = time - .41f * segment - .51f * std::abs(fan);
                float lift = .085f + (.13f + .18f * w) * std::sin(phase + .21f * fan) +
                             .055f * std::sin(2 * phase - .7f * fan);
                float drift = (.046f + .095f * w) * std::sin(phase - 1.25f + .26f * fan);
                float pitch = lift - .78f * Phoenix::dot(past, body.y);
                float yaw = drift + .68f * Phoenix::dot(past, body.x);
                // Keep the low fly-through clear of the paving.
                float low = 1 - ease((b.bird.y - 6.f) / 5.f);
                pitch += low * std::max(0.f, .13f - pitch);
                return rot(pitch * weight, yaw * weight, 0);
            });
        };
        tail("TailA1", "TailA12", -2);
        tail("TailB1", "TailB12", -1);
        tail("TailC1", "TailC13", 0);
        tail("TailD1", "TailD12", 1);
        tail("TailE1", "TailE12", 2);

        // The long breast feathers stream back in flight. The tips trail
        // the roots, then fall out of the slipstream as the wings flare.
        auto breast = [&](const char *root, const char *tip, float offset) {
            plume(root, tip, [&](int segment) {
                float wave = std::sin(time - .54f * segment + offset);
                return rot(weight * (.65f + .067f * segment + .16f * wave), weight * .11f * wave, 0);
            });
        };
        breast("ChestHairA1_L", "ChestHairA7_L", 0);
        breast("ChestHairA1_R", "ChestHairA7_R", .42f);
        breast("ChestHairB1_L", "ChestHairB7_L", .87f);
        breast("ChestHairB1_R", "ChestHairB7_R", 1.19f);

        // Flex the distal feathers in sequence from elbow to wingtip.
        // Thumb2 also carries the outer flame socket.
        auto wing = [&](float sign, std::initializer_list<const char *> tips) {
            int index = 0;
            for (auto name : tips)
            {
                float span = index++ / 7.f;
                float flutter = weight * b.wingFlex(span, sign);
                int joint = rig.id.at(name);
                V pivot = rig.world[joint].r[3];
                M flex = tr(-pivot) * rot(flutter, 0, sign * span * flutter * .68f) * tr(pivot);
                rig.world[joint] = rig.world[joint] * flex;
                if (index == 8)
                {
                    int socket = rig.id.at(sign > 0 ? "FxD1_L" : "FxD1_R");
                    rig.world[socket] = rig.world[socket] * flex;
                }
            }
        };
        wing(1, {"UpperFin2_L", "ElbowFin2_L", "ForeFin2_L", "Pinky2_L", "Ring2_L", "Middle2_L", "Index2_L",
                 "Thumb2_L"});
        wing(-1, {"UpperFin2_R", "ElbowFin2_R", "ForeFin2_R", "Pinky2_R", "Ring2_R", "Middle2_R",
                  "Index2_R", "Thumb2_R"});
    }
    void palette(Phoenix::SkinMatrix *matrices, Phoenix::Frame &body, const Phoenix::Hover &h,
                 const Phoenix::Fight &b)
    {
        // Retain the source lift, bow and rise in the opening. Keep the
        // rig hip-relative during combat so the beak meets the parry point.
        if (b.phase == Phoenix::Phase::Arrival)
        {
            rig.place("", v(), 1, XMMatrixIdentity());
            auto hip = rig.pos("Hip");
            float blend = 1 - ease((b.frame - Phoenix::Fight::IntroClip) /
                                   float(Phoenix::Fight::IntroTime - Phoenix::Fight::IntroClip));
            body.p += xyz(hip - v(0, 4.6f, 0)) * blend;
            // The centre tail sweeps down through the paving at key 43.5.
            // Carry the bow on a gentle lift without shortening the plume.
            body.p.y += 2.18f * ease((b.frame - 60.f) / 26) * (1 - ease((b.frame - 88.f) / 28));
            M center = tr(-hip);
            for (auto &bone : rig.world)
                bone = bone * center;
        }
        else
            rig.place("Hip", v(), 1, XMMatrixIdentity());
        fatigue(h);
        plumage(b, body);
        for (int i = 0; i < rig.N; ++i)
        {
            auto m = XMMatrixTranspose(rig.inv[i] * rig.world[i]);
            memcpy(&matrices[i], &m, sizeof(Phoenix::SkinMatrix));
        }
    }
};

static_assert(Phoenix::Fight::ComboEnd == Rig::ComboFrames);
static_assert(Phoenix::Fight::HurtTicks == LaunchTicks);
static_assert(Phoenix::Fight::ParryTicks == ParryTicks);
static M poseSonic(Rig &rig, const Phoenix::Fight &f, Battle &motion)
{
    using P = Phoenix::Phase;
    const int age = f.slamAge();
    motion.t = f.tick;
    motion.gold = f.gold;
    motion.pos = v();
    motion.lean = f.bank;
    motion.thrust = f.speed;
    motion.ascend = f.ascend;
    motion.boost = f.boostWeight;
    motion.boosting = f.boosted;
    motion.boostStart = f.boostStart;
    motion.boostEnd = f.boostEnd;
    motion.velocity = vectorOf(f.travel);
    motion.poseTick = f.releaseTicks ? f.releasing : f.pose;
    motion.releaseTicks = f.releaseTicks;
    motion.swat = f.parryAnim;
    motion.parry = f.parry;
    motion.parried = f.parried;
    motion.swatSide = f.parrySide;
    motion.stun = f.hurt;
    if (f.phase == P::Fall)
    {
        // Keep the initial collapse. Bring the inverted portion of the
        // original clip forward in time so it resolves before contact.
        float fold = ease((f.frame - 16.f) / (Phoenix::Fight::Land - 16.f));
        motion.dead = int(f.frame + (110.f - f.frame) * fold + .5f);
    }
    else
        motion.dead = 0;
    auto dir = f.heading;
    if (f.finisher())
    {
        motion.boost = 1 - ease((age + 9.f) / 8);
        motion.thrust = 1 - ease((age - 3.f) / 20);
        if (age >= Phoenix::Fight::Apex - Phoenix::Fight::Slam)
        {
            // Carry the first Studio punch down through the Phoenix's back.
            // Keep the extended glove planted until the chest rebounds.
            constexpr int contact = Phoenix::Fight::Strike - Phoenix::Fight::Slam;
            motion.poseTick = age < contact ? max(0, age - contact + 5) : 5 + max(0, age - 6);
            motion.releaseTicks = clamp(min(age - contact + 6, 19 - age), 0, 6);
            if (!motion.releaseTicks)
                motion.poseTick = -1;
            dir = Phoenix::unit(Phoenix::lerp(-Phoenix::Y - f.axis * .001f, Phoenix::unit(f.bird - f.sonic),
                                              ease((age - 7.f) / 21)));
        }
    }
    if (f.finalRound() && f.phase == P::Down && age > 6)
    {
        // Roll out of the plunge with the shield fight's directional
        // clips. Sample the path on both sides so skipped draws and hit
        // stop cannot change the pose. The feet trail the rise and bank.
        auto travel = (f.slamHero(age + 1) - f.slamHero(age - 1)) * .5f;
        auto toward = Phoenix::unit(Phoenix::flat(f.bird - f.sonic), -f.axis);
        auto across = Phoenix::cross(toward, Phoenix::Y);
        float release = ease((age - 7.f) / 14);
        motion.thrust =
            std::lerp(motion.thrust, clamp(Phoenix::dot(travel, toward) * 4.f, -.82f, .82f), release);
        motion.lean = clamp(Phoenix::dot(travel, across) * 5.f, -.78f, .78f) * release;
        motion.ascend = clamp(travel.y * 2.2f, -.85f, .85f) * release;
        // Unfold to a loose upright hover, then tip back toward the Phoenix.
        float pitch = -XM_PIDIV2 + .001f + 1.49f * ease((age - 7.f) / 31) - .14f * ease((age - 37.f) / 26) +
                      .5f * travel.y * ease((age - 31.f) / 17);
        dir = toward * std::cos(pitch) + Phoenix::Y * std::sin(pitch);
    }
    motion.flightYaw = motion.angle = atan2f(-dir.x, -dir.z);
    motion.flightPitch = motion.pitch = atan2f(dir.y, hypotf(dir.x, dir.z));
    motion.orient();
    if (!f.finisher())
    {
        motion.flightYaw = f.flightYaw;
        motion.flightPitch = f.flightPitch;
    }
    // Briefly brace against the pressure front using the original
    // directional flight blend. This is a push, not player damage.
    if (f.phase == P::Ignite && f.stormTime() && f.frame >= Phoenix::Fight::Burst)
    {
        float t = float(f.pushAge());
        float brace = ease((t + 1) / 4) * (1 - ease((t - 6) / 16));
        motion.thrust -= .7f * brace;
        motion.pitch += .28f * brace;
    }
    M orientation = posePlayer(rig, motion);
    if (f.phase == P::Fall && f.frame > 30)
    {
        // Turn the head-first fall onto the chest. The gloves and shoes
        // carry on after the torso lands, then settle against the stone.
        float t = float(f.frame - Phoenix::Fight::Land);
        float turn = ease((t + 24.f) / 24);
        M prone = XMMatrixRotationY(-motion.angle) * rot((XM_PIDIV2 - .21f) * turn, 0, 0) *
                  XMMatrixRotationY(motion.angle);
        for (auto &joint : rig.world)
            joint = joint * prone;
        V front = vectorOf(f.axis), pivot = rig.pos("Head");
        M cheek = tr(-pivot) * XMMatrixRotationAxis(front, 1.26f * turn) * tr(pivot);
        int head = rig.id.at("Head");
        for (int j = 0; j < rig.N; ++j)
            if (rig.child(j, head))
                rig.world[j] = rig.world[j] * cheek;
        for (int i = 0; i < 2; ++i)
        {
            S suffix = i ? "_R" : "_L";
            V out = vectorOf(f.side) * (i ? -1.f : 1.f);
            float hands = ease((t + 6 - i) / 11);
            float feet = ease((t + 2 + i) / 12);
            rig.bend("UpperArm" + suffix, "Hand" + suffix,
                     rig.pos("UpperArm" + suffix) + out * .41f + front * (i ? .09f : .035f) +
                         v(0, .18f - .2865f * hands, 0),
                     turn);
            rig.bend("Thigh" + suffix, "Foot" + suffix,
                     rig.pos("Thigh" + suffix) - front * .53f + out * (i ? .12f : .18f) +
                         v(0, .19f - .408f * feet, 0),
                     turn);
            rig.bend("Foot" + suffix, "Toe" + suffix,
                     rig.pos("Foot" + suffix) - front * .15f + out * .17f + v(0, -.01f, 0), turn);
        }
    }
    // Dark Gaia is authored at 0.049 of the original model scale.
    float cinematic =
        f.finisher() ? ease((age + Phoenix::Fight::Slam) / 15.f) * (1 - ease((age - 15.f) / 43.f)) : 0;
    M placement = scale((1.48f + .96f * cinematic) / .049f) * tr(vectorOf(f.sonic));
    for (auto &joint : rig.world)
        joint = joint * placement;
    motion.pos = vectorOf(f.sonic);
    return orientation;
}

static void drawAura(View &g, float size, float tick, float boost, V eye, V forward, M plane)
{
    // Results retires the gameplay particle system. Reuse the
    // Dark Gaia force-aura cells behind the posed torso, independent of XXO.
    if (!g.finishCells[0].empty())
    {
        V core = mix(g.sonic.pos("Hips"), g.sonic.pos("Spine1"), .73f);
        float depth = max(.01f, dot3(core - eye, forward));
        float radius = size * (1.02f + .043f * sinf(tick * .145f));
        float ratio = 1 + radius * .23f / depth;
        float phase = tick * .235f;
        float blend = ease(phase - floorf(phase));
        M anchor =
            scale(radius * ratio) * rot(0, 0, tick * .0145f) * plane * tr(eye + (core - eye) * ratio);
        for (int i = 0; i < 2; ++i)
        {
            float alpha = (i ? blend : 1 - blend) * (.51f - .23f * boost);
            g.draw(g.finishCells[(int(phase) + i) & 3], anchor, 7, XMVectorSet(1, .985f, .68f, alpha));
        }
    }
}

static void drawMoves(View &g, Battle &motion, const Phoenix::Fight &fight, M orientation, V eye, V forward,
                      M camera)
{
    // The game resolves the world at a different scale from the shield.
    // Pass the same projected actor size to the boost, trails and impacts.
    using P = Phoenix::Phase;
    using Fight = Phoenix::Fight;
    float cinematic = fight.finisher() ? ease((fight.slamAge() + Fight::Slam) / 15.f) *
                                             (1 - ease((fight.slamAge() - 15.f) / 43.f))
                                       : 0;
    float perspective = (1.48f + .96f * cinematic) / .049f;
    M plane = XMMatrixInverse(nullptr, camera);
    plane.r[3] = XMVectorSet(0, 0, 0, 1);
    auto &stage = *runtime;
    stage.emitterTime = motion.t / 60.f;
    stage.emitterSize = emitterRadius(stage.emitterTime, motion.boost, motion.dead, .049f * perspective);
    stage.emitterChest = XMVector3TransformCoord(mix(g.sonic.pos("Hips"), g.sonic.pos("Spine1"), .73f), camera);
    drawReadyGold(g, motion, eye, forward, plane, perspective);
    if (fight.phase == P::Rush && fight.frame >= Fight::PassStart)
    {
        // Bind the same boost jet and contact particles as Dark Gaia to
        // the local diagonal path. Never replay the shield's world-space path.
        int start = fight.frame - Fight::PassStart;
        motion.boostStart = fight.tick - start;
        motion.boostEnd = motion.boostStart + Fight::Climb - Fight::PassStart;
        motion.boosting = fight.frame < Fight::Climb;
        motion.velocity = vectorOf(fight.heading);
        if (fight.passHits)
        {
            int last = Fight::PassStart + (fight.passHits - 1) * Fight::PassTicks + Fight::PassTicks / 2;
            if (fight.frame - last < Fight::PassTicks)
            {
                auto &hit = motion.impacts[motion.impactCursor++];
                hit.at = vectorOf(fight.origin);
                auto dir = Phoenix::unit(fight.rushPos(last + 1) - fight.rushPos(last - 1));
                hit.dir = vectorOf(dir);
                hit.right = vectorOf(Phoenix::unit(Phoenix::cross(Phoenix::Y, dir), fight.side));
                hit.tick = fight.tick - (fight.frame - last);
                hit.kick = false;
                hit.jab = fight.passHits;
            }
        }
    }
    drawPlayerBoost(g, motion, perspective, eye, forward, plane);
    drawDamageRings(g, motion, plane.r[0], plane.r[1], forward, orientation, perspective);
    if (!fight.finisher() && (fight.pose >= 0 || fight.releaseTicks))
    {
        motion.hits.reserve(10); // Four rays per punch and two slashes.
        for (int beat = 0; beat < 3; beat++)
        {
            motion.trailStarts[beat] = fight.trailStarts[beat];
            if (fight.trailStarts[beat] < 0)
                continue;
            int elapsed = fight.tick - fight.trailStarts[beat];
            // Use the same P22 glove lanes and S08 slash curves. Limit each
            // ray to the Phoenix contact point instead of the shield radius.
            auto first = motion.hits.size();
            motion.projectStrike(beat, 0, false);
            for (auto j = first; j < motion.hits.size(); ++j)
            {
                auto &h = motion.hits[j];
                h.age += elapsed;
                h.stopped = sat((fight.distance() - 2.1f) / h.reach());
                if (h.age >= h.impact)
                {
                    h.contact = h.point(h.impact);
                    h.landed = true;
                    h.connectedAt = h.impact;
                    if (!h.jab || (h.kick && h.jab == 1))
                    {
                        auto &hit = motion.impacts[motion.impactCursor++];
                        hit.at = h.contact;
                        hit.dir = h.dir;
                        hit.right = h.across;
                        hit.tick = fight.tick - h.age + h.impact;
                        hit.kick = h.kick;
                        hit.jab = h.jab;
                    }
                }
            }
        }
        erase_if(motion.hits, [](const Hit &h) { return h.age > h.length; });
        const V center = playerCenter(motion, perspective);
        if (activeStroke(motion) && !g.sonic.authored.empty())
        {
            stage.strokeTick = motion.poseTick;
            stage.strokeCenter = center;
            stage.strokeOrientation = orientation;
            stage.strokeScale = perspective;
        }
        g.renderCrosswind(planCrosswind(motion), orientation, plane, center, eye, forward, perspective);
    }
    drawImpacts(g, motion, eye, forward, plane, perspective, orientation);
}

static void drawPlayer()
{
    PlayerDraw savedState;
    savedState.capture();
    drawingPlayer = true;
    g_dirtyStates = DirtyStates(true);
    try
    {
        for (auto &p : playerDraws)
        {
            if (!p.count || !p.vertex.buffer.ref || !p.indices.buffer.ref ||
                p.pipeline.renderTargetFormat != g_renderTarget->format ||
                p.pipeline.depthStencilFormat != g_depthStencil->format ||
                p.pipeline.sampleCount != g_renderTarget->sampleCount)
                continue;
            p.apply();
            if (!Bind(p.count))
            {
                FlushRenderStateForRenderThread();
                g_commandLists[g_frame]->drawIndexedInstanced(p.count, 1, p.start, p.base, 0);
                Restore();
            }
        }
    }
    catch (...)
    {
        Restore();
        drawingPlayer = false;
        savedState.apply();
        throw;
    }
    drawingPlayer = false;
    savedState.apply();
}

static void beginScene()
{
    g_dirtyStates.renderTargetAndDepthStencil = true;
    g_dirtyStates.viewport = g_dirtyStates.scissorRect = true;
    FlushSceneFramebuffer(g_renderTarget, g_depthStencil);
    auto &cmd = g_commandLists[g_frame];
    cmd->setGraphicsPipelineLayout(g_pipelineLayout.get());
    for (unsigned i = 0; i < 3; i++)
        cmd->setGraphicsDescriptorSet(g_textureDescriptorSet.get(), i);
    cmd->setGraphicsDescriptorSet(g_samplerDescriptorSet.get(), 3);
}
// The 60 Hz glare animation is uniform across the entire scene.
static float glarePulse(int tick)
{
    // em_boss_chn_glare_wait.lit-anim. The last key repeats the first.
    static constexpr float keys[] = {
        3.00000f, 2.97920f, 2.92960f, 2.87040f, 2.82080f, 2.80000f, 2.84687f, 2.95000f, 3.05312f,
        3.10000f, 3.06880f, 2.99440f, 2.90560f, 2.83120f, 2.80000f, 2.86250f, 3.00000f, 3.13750f,
        3.20000f, 3.17037f, 3.09630f, 3.00000f, 2.90370f, 2.82963f, 2.80000f, 2.81134f, 2.84074f,
        2.88125f, 2.92593f, 2.96782f, 3.00000f, 3.02585f, 3.05280f, 3.07995f, 3.10640f, 3.13125f,
        3.15360f, 3.17255f, 3.18720f, 3.19665f, 3.20000f, 3.17037f, 3.09630f, 3.00000f, 2.90370f,
        2.82963f, 2.80000f, 2.82080f, 2.87040f, 2.92960f, 2.97920f, 3.00000f, 2.97920f, 2.92960f,
        2.87040f, 2.82080f, 2.80000f, 2.83125f, 2.90000f, 2.96875f, 3.00000f
    };
    return keys[tick % (std::size(keys) - 1)];
}

struct StageFrame : Frame
{
    V heroLight, lightParams;
};
static_assert(sizeof(StageFrame) <= 256);

// Read the current native Results animation before the game resolves the
// world. Its palette is local to a practice-stage root. Rebase each joint
// on one courtyard mark, at the same 1.48 scale as the playable character.
// Both shadow views, the gold light and the visible strips use this pose.
static bool poseResults(Phoenix::Scene &scene, float seconds)
{
    // The strip with the hip joint supplies the trajectory for every pass.
    constexpr auto hipsStrip = std::find(std::begin(playerStrips), std::end(playerStrips), 2824);
    constexpr unsigned hipsMask = 1u << (hipsStrip - std::begin(playerStrips));
    if (!rankStart || playerFrame != current->serial || !(playerMask & hipsMask))
        return false;
    auto &rig = current->sonic;
    const auto &mark = scene.resultMark;
    const M world(vectorOf(mark.x), vectorOf(mark.y), vectorOf(mark.z), XMVectorSetW(vectorOf(mark.p), 1));
    const float t = Phoenix::ease((seconds - 5.83f) / .82f);
    const V head = v(.118f, .895f, .54f);
    const V sight = XMVector3TransformNormal(vectorOf(scene.camera.eye - mark.p), XMMatrixTranspose(world)) -
                    head * 1.48f;
    const float yaw = atan2f(XMVectorGetX(sight), XMVectorGetZ(sight));
    const float pitch = -atan2f(XMVectorGetY(sight), std::hypot(XMVectorGetX(sight), XMVectorGetZ(sight)));
    // The native clip dips behind its origin before rebounding. Delay
    // the pose turn until the flip has cleared the paving.
    const float settle = Phoenix::ease((seconds - 6.28f) / .48f);
    const float turn = .41f * Phoenix::ease((seconds - 1.93f) / .76f);
    const M place = tr(-head) * XMMatrixRotationX((pitch - .218f) * settle) *
                    XMMatrixRotationY(turn + (yaw - .09f - turn) * t) *
                    tr(head) * scale(1.48f) * world;
    for (size_t i = 0; i < std::size(playerDraws); ++i)
    {
        if (!(playerMask & (1u << i)))
            continue;
        const auto &p = playerDraws[i];
        auto bindPose = [&](Rig &, auto &joints, bool boss) {
            if (boss) return;
            auto read = [&](int n) { return std::bit_cast<float>(ByteSwap32(p.vs[n])); };
            auto row = [&](int n) { return XMVectorSet(read(n), read(n + 1), read(n + 2), read(n + 3)); };
            int n = 28 * 4;
            for (unsigned joint : joints)
            {
                M skin = XMMatrixTranspose(M(row(n), row(n + 4), row(n + 8), XMVectorSet(0, 0, 0, 1)));
                rig.world[joint] = XMMatrixInverse(nullptr, rig.inv[joint]) * skin * place;
                n += 12;
            }
        };
        switch (p.count)
        {
#include "titan_parts.h"
        }
    }
    auto hips = Animate::xyz(rig.pos("Hips"));
    if (!resultEntered)
    {
        if (seconds < 1.7f && Phoenix::len(hips - mark.p) < 6.f)
            return false;
        resultEntered = true;
    }
    auto chest = Animate::xyz(rig.pos("Spine1"));
    scene.playerRoot = Phoenix::lerp(hips, chest, .73f);
    if (seconds > 4.5f && seconds < 7.2f)
    {
        // Round the bottom of the flight path in world space so the
        // camera, warm pool of light and both shadows follow the rebound.
        float gap = scene.playerRoot.y - mark.p.y;
        float rise = .5f * (1.04f - gap + sqrtf((gap - 1.04f) * (gap - 1.04f) + .065f));
        rise *= Phoenix::ease((seconds - 4.5f) / .5f) * (1 - Phoenix::ease((seconds - 6.7f) / .5f));
        M shift = tr(v(0, rise, 0));
        for (auto &joint : rig.world)
            joint = joint * shift;
        hips.y += rise;
        scene.playerRoot.y += rise;
        scene.camera.trackFlip(scene.playerRoot, mark.p, seconds);
    }
    scene.shadow(hips, 2.7f);
    return true;
}

// V05 samples the resolved backbuffer. Submit once, before CSD, with
// the exact pose retained by the MSAA stage pass. No readback or history
// of the previous rendered frame is needed, even when a draw is skipped.
static void resolveStroke()
{
    if (!runtime || runtime->strokeTick < 0 || !composited || !current ||
        !current->ready || renderError || !g_swapChainValid || !g_backBuffer)
        return;
    auto &r = *runtime;
    const int tick = std::exchange(r.strokeTick, -1);
    auto &cam = r.scene.camera;
    V eye = vectorOf(cam.eye), forward = vectorOf(cam.forward);
    AddBarrier(g_backBuffer, RenderTextureLayout::COLOR_WRITE);
    FlushBarriers();
    current->begin(eye, eye + forward, cam.fov, vectorOf(cam.up));
    auto &so = current->sonic;
    current->cover(so, current->playerMask, current->playerShape, &so.authored[(tick - 1) * so.N],
                   scale(r.strokeScale) * r.strokeOrientation * tr(r.strokeCenter));
    drawPlayerMotion(*current, tick, r.strokeCenter, eye, forward, r.strokeScale, cam.fov);
    g_dirtyStates = DirtyStates(true);
}

static void drawWorld()
{
    auto &r = *runtime;
    auto &bank = *resources;
    const bool reverseDepth = g_viewport.minDepth > g_viewport.maxDepth;
    auto &passes = bank.pipelines[{g_renderTarget->format, g_renderTarget->sampleCount, reverseDepth}];
    if (!passes.solid)
        passes.create(reverseDepth);
    const auto fight = r.state();
    bank.prepareCry(fight.phase == Phoenix::Phase::Arrival &&
                    fight.roarAge() < Phoenix::Fight::Pulses.back() + Phoenix::Fight::PulseLife);
    auto &scene = r.scene;
    Battle motion;
    const bool results = fight.phase == Phoenix::Phase::Results;
    const float seconds = results && rankStart ? float(titanMillis() - rankStart) * .001f : 0.f;
    const float stageTick = fight.tick + seconds * 60;
    M orientation = results ? XMMatrixIdentity() : poseSonic(current->sonic, fight, motion);
    Animate animator{r.phoenix, current->sonic};
    r.strokeTick = -1;
    r.emitterSize = 0;
    // The director loads Results under solid white. Leave its CSD and
    // animation clock running, but do not rebuild the hidden courtyard.
    // Resume well before the first partially transparent reveal frame.
    if (results && holdResults && seconds < .25f && Phoenix::Fight::revealRank(seconds) == 1.f)
    {
        ++current->serial;
        return;
    }
    scene.compose(fight, animator, g_viewport.width / g_viewport.height, seconds, true);
    if (!results)
        resultEntered = false;
    // The opening camera pulls back past Sonic before Arrival ends. Use
    // the same visibility for his body, light, shadow and aura throughout.
    const bool actor = !results || poseResults(scene, seconds);
    if (actor && results)
        scene.forceMotes(fight, scene.playerRoot, seconds);
    auto &cam = scene.camera;
    V eye = vectorOf(cam.eye);
    r.camera = XMMatrixLookToRH(eye, vectorOf(cam.forward), vectorOf(cam.up));
    r.projection = XMMatrixPerspectiveFovRH(XMConvertToRadians(cam.fov),
                                            g_viewport.width / g_viewport.height, .12f, 1800.f);
    r.player = vectorOf(scene.playerRoot);
    ++current->serial;

    auto &cmd = g_commandLists[g_frame];
    auto &upload = g_uploadAllocators[g_frame];
    RenderInputSlot slot(0, sizeof(Vertex));
    StageFrame params{};
    float charge = fight.vulnerable() ? fight.gold : (fight.charges == 3 ? 1.f : 0.f);
    if (fight.phase == Phoenix::Phase::Down)
        charge *= 1 - Phoenix::ease(fight.frame / 24.f);
    // Soften the near-field reflection while hovering just over the
    // wet mosaic. The full light follows the entrance high above it.
    const float hover = 1.35f + 1.5f * Phoenix::ease((scene.playerRoot.y - 2.5f) / 4.f);
    const float strength = !actor ? 0.f : results ? hover : 2.85f + .55f * fight.boostWeight + 3.6f * charge;
    const float radius = 21.f + (results ? 0.f : 7.f * charge);
    params.heroLight = XMVectorSetW(r.player, strength);
    params.lightParams = XMVectorSet(glarePulse(fight.tick), float(ShadowAtlas::tile), 1.f / (radius * radius), 0);
    // The translated player shader applies SPEC_CONSTANT_REVERSE_Z
    // itself. Only the native terrain, boss and effects need the matching
    // projection here. Leave the borrowed player projection unchanged.
    M projection = reverseDepth
                       ? XMMatrixPerspectiveFovRH(XMConvertToRadians(cam.fov),
                                                 g_viewport.width / g_viewport.height, 1800.f, .12f)
                       : r.projection;
    params.vp = r.camera * projection;
    params.eye = XMVectorSetW(eye, reverseDepth ? 1.f : 0.f);
    const M clip = XMMatrixTranspose(params.vp);
    const V planes[] = {clip.r[3] + clip.r[0], clip.r[3] - clip.r[0], clip.r[3] + clip.r[1],
                        clip.r[3] - clip.r[1], clip.r[2], clip.r[3] - clip.r[2]};
    const float fire = scene.fire;
    V source = vectorOf(scene.lightOrigin);
    auto submit = [&](RenderVertexBufferView vb, RenderIndexBufferView ib) {
        cmd->setVertexBuffers(0, &vb, 1, &slot);
        cmd->setIndexBuffer(&ib);
        cmd->drawIndexedInstanced(ib.size / 2, 1, 0, 0, 0);
    };
    auto draw = [&](int surface, const Phoenix::Part *part, const S &texture, Mode mode,
                    Phoenix::Color tint, RenderVertexBufferView vb, RenderIndexBufferView ib) {
        if (surface == 0 && texture == "eff_spsonic_tail")
            surface = 4;
        if (surface == 0 && texture == "eff_com_thunder_00")
            surface = 5;
        if (surface == 0 && mode == Mode::Alpha && texture == "eff_com_flash00")
            surface = 6;
        surface = Phoenix::materialPass(surface, texture);
        params.shotCurve =
            XMVectorSetW(vectorOf(scene.lightOrigin),
                         surface >= 11 && surface <= 13 ? fight.eyeClosure() : fight.hitFlash * .037f);
        params.obj = surface == 1 ? tr(eye) : XMMatrixIdentity();
        params.tint = XMVectorSet(tint.r, tint.g, tint.b, tint.a);
        params.param = XMVectorSet(float(surface), mode == Mode::Cutout ? 1.f : 0.f, stageTick / 60.f,
                                   bank.texture(texture));
        params.shotTex = part ? XMVectorSet(bank.texture(part->lightmap), bank.texture(part->normal),
                                            bank.texture(part->emission), fire)
                              : v();
        if (surface == 20)
        {
            if (!bank.resolveCry())
                return;
            auto *image = bank.refraction;
            params.shotTex = XMVectorSet(float(image->descriptorIndex), 1.f / image->width,
                                        1.f / image->height, 0);
        }
        cmd->setPipeline(passes.get(mode));
        SetRootDescriptor(upload.allocate<false>(&params, sizeof(params), 256), 0);
        submit(vb, ib);
    };
    // Upload the animated geometry once. Both light views and the actual
    // scene see the same wing strokes, tower fragments and landing pose.
    bank.batches.resize(scene.count);
    for (size_t i = 0; i < scene.count; ++i)
    {
        auto &b = scene.commands[i];
        if (b.indices.empty())
            continue;
        auto vertexBytes = uint32_t(b.vertices.size() * sizeof(Vertex));
        auto indexBytes = uint32_t(b.indices.size() * 2);
        auto a = upload.allocate(vertexBytes, alignof(Vertex));
        auto *dst = reinterpret_cast<Vertex *>(a.memory);
        for (auto &src : b.vertices)
        {
            auto p = src.p, n = src.normal;
            auto c = src.color;
            *dst++ = {{p.x, p.y, p.z}, {n.x, n.y, n.z}, {src.u, src.v}, {}, {c.r, c.g, c.b, c.a}};
        }
        auto ix = upload.allocate<false>(b.indices.data(), indexBytes, 2);
        bank.batches[i] = {RenderVertexBufferView(a.buffer->at(a.offset), vertexBytes),
                           RenderIndexBufferView(ix.buffer->at(ix.offset), indexBytes, RenderFormat::R16_UINT)};
    }
    // Use the Perfect Dark Gaia silhouette mesh with the very same matrices
    // as the guest player. Do not modify the previous-pose trail buffers.
    bank.actor.clear();
    if (actor)
    {
        auto &rig = current->sonic;
        M bones[256];
        for (int i = 0; i < rig.N; ++i)
            bones[i] = rig.inv[i] * rig.world[i];
        for (size_t j = 0; j < current->playerShape.size(); ++j)
        {
            const auto &vertices = current->playerShape[j];
            const auto &indices = current->playerMask[j].ib;
            const auto bytes = uint32_t(vertices.size() * sizeof(Vertex));
            auto a = upload.allocate(bytes, alignof(Vertex));
            auto *dst = reinterpret_cast<Vertex *>(a.memory);
            for (auto &vtx : vertices)
            {
                const float ids[] = {vtx.ids.x, vtx.ids.y, vtx.ids.z, vtx.ids.w};
                const float weights[] = {vtx.w.x, vtx.w.y, vtx.w.z, vtx.w.w};
                V p = XMLoadFloat3(&vtx.p), point = v();
                for (int k = 0; k < 4; ++k)
                    if (weights[k] > 0 && unsigned(ids[k]) < unsigned(rig.N))
                        point += XMVector3TransformCoord(p, bones[int(ids[k])]) * weights[k];
                *dst = {};
                XMStoreFloat3(&dst->p, point);
                ++dst;
            }
            auto ix = upload.allocate<false>(indices.data(), indices.size() * 2, 2);
            bank.actor.push_back({RenderVertexBufferView(a.buffer->at(a.offset), bytes),
                                  RenderIndexBufferView(ix.buffer->at(ix.offset), indices.size() * 2,
                                                        RenderFormat::R16_UINT)});
        }
    }
    beginScene();
    bank.shadows.begin();
    // Both shadow views use world-space positions. Their caster shader
    // only needs a new constant buffer when the light or alpha mask changes.
    cmd->setPipeline(passes.caster.get());
    params.shotCurve = source;
    for (int light = 0; light < 2; ++light)
    {
        const S *lastMask = nullptr;
        bool bound = false;
        auto cast = [&](const S *mask, RenderVertexBufferView vb, RenderIndexBufferView ib) {
            if (!bound || lastMask != mask)
            {
                params.param = XMVectorSet(16.f + light, mask ? 1.f : 0.f, 0.f,
                                           mask ? bank.texture(*mask) : 0.f);
                SetRootDescriptor(upload.allocate<false>(&params, sizeof(params), 256), 0);
                lastMask = mask;
                bound = true;
            }
            submit(vb, ib);
        };
        const int size = ShadowAtlas::tile;
        cmd->setViewports(RenderViewport(light * size, 0, size, size));
        cmd->setScissors(RenderRect(light * size, 0, (light + 1) * size, size));
        for (auto &strip : bank.landscape.strips)
        {
            auto *part = strip.source;
            if (strip.sky || part->slot == 1 || !(light ? strip.inFlame(source) : strip.moonCaster))
                continue;
            cast(part->slot == 2 ? &part->texture : nullptr, strip.vertices, strip.indices);
        }
        for (size_t i = 0; i < scene.count; ++i)
        {
            const auto &b = scene.commands[i];
            // The Phoenix emits the local light. Its body would otherwise
            // block every ray from the fire sockets inside the mesh.
            if (b.indices.empty() || !b.source || (light && !b.terrain) ||
                b.mode == Mode::Alpha || b.mode == Mode::Glow)
                continue;
            const auto &mesh = bank.batches[i];
            cast(b.mode == Mode::Cutout ? &b.texture : nullptr, mesh.vb, mesh.ib);
        }
        for (auto &mesh : bank.actor)
            cast(nullptr, mesh.vb, mesh.ib);
    }
    bank.shadows.end();
    params.eye = XMVectorSetW(eye, (reverseDepth ? 1.f : -1.f) * float(bank.shadows.index + 1));
    for (int phase = 0; phase < 2; phase++)
    {
        for (auto &strip : bank.landscape.strips)
        {
            auto *part = strip.source;
            const auto mode = strip.sky || part->slot == 1 ? Mode::Alpha
                              : part->slot == 2            ? Mode::Cutout
                                                           : Mode::Solid;
            if ((!strip.sky && mode == Mode::Alpha) != bool(phase) || (!strip.sky && !strip.inView(planes)))
                continue;
            draw(strip.sky ? 1 : 2, part, part->texture, mode, {}, strip.vertices, strip.indices);
        }
        // Valley fog and waterfalls are transparent and do not write
        // depth. Resolve them before the echo planes so distant fog cannot
        // punch blue holes in Sonic's afterimages between bamboo stalks.
        if (phase && actor)
        {
            current->f.vp = params.vp;
            current->f.eye = eye;
            current->stageEffect = passes.boost.get();
            current->stageAlpha = passes.echo.get();
            if (results)
            {
                M plane = XMMatrixInverse(nullptr, r.camera);
                plane.r[3] = XMVectorSet(0, 0, 0, 1);
                drawAura(*current, 1.48f, stageTick, 0, eye, vectorOf(cam.forward), plane);
            }
            else
                drawMoves(*current, motion, fight, orientation, eye, vectorOf(cam.forward), r.camera);
            current->stageEffect = current->stageAlpha = nullptr;
        }
        for (size_t i = 0; i < scene.count; i++)
        {
            auto &b = scene.commands[i];
            if ((b.mode == Mode::Alpha || b.mode == Mode::Glow) != bool(phase) || b.indices.empty())
                continue;
            const auto &mesh = bank.batches[i];
            draw(b.refract  ? 20
                 : b.terrain  ? 2
                 : b.card   ? 7
                 : b.source ? 3
                            : 0,
                 b.source, b.texture, b.mode, b.tint, mesh.vb, mesh.ib);
        }
        if (!phase && actor)
        {
            drawPlayer();
            beginScene();
        }
    }
}
} // namespace PhoenixArcade

void BeginArcadeStage()
{
#if defined(_WIN32)
    if (PhoenixRoute::awaitingScene && !PhoenixArcade::active)
        PhoenixArcade::stageLoad();
#endif
    if (!PhoenixArcade::visible())
        return;
    PhoenixArcade::pendingWorld = composited = false;
    PhoenixArcade::prepareAssets();
}
void FinishArcadeStage()
{
    if (!PhoenixArcade::pendingWorld)
        return;
    PhoenixArcade::pendingWorld = false;
    if (!PhoenixArcade::visible() || composited || !PhoenixArcade::ready || PhoenixArcade::renderError ||
        !g_swapChainValid || !PhoenixArcade::stageTarget())
        return;
    try
    {
        PhoenixArcade::drawWorld();
        composited = true;
        PhoenixRoute::awaitingScene = false;
    }
    catch (const exception &e)
    {
        LOGFN("Phoenix scene error: {}", e.what());
        PhoenixArcade::renderError = true;
    }
    current->stageEffect = current->stageAlpha = nullptr;
    g_dirtyStates = DirtyStates(true);
}
