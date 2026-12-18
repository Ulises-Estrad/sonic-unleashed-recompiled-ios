#include <chrono>
#include <DirectXMath.h>
#include <DirectXPackedVector.h>
#include <patches/camera_patches.h>
#include <patches/arcade_music.h>
#include <user/paths.h>
extern bool TitanOnResults();
#include "titan_mix.h"
#include "titan_voice.h"
#include "titan_flight.h"
#include "phoenix_scene.h"
#include "phoenix_label.h"
#include "dragoon_fight.h"
#include "dragoon_label.h"
#include <fstream>
#include <future>
#include <map>
namespace TitanNative
{
static inline std::uint64_t titanMillis()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
#ifdef UNLEASHED_RECOMP_D3D12
#include "titan_vs.h"
#include "titan_ps.h"
#include "titan_crosswind_vs.h"
#include "titan_crosswind_ps.h"
#endif
#include "titan_shaders.inl"
using namespace DirectX;
using namespace std;

using M = XMMATRIX;
using V = XMVECTOR;
using S = string;

float sat(float x)
{
    return clamp(x, 0.f, 1.f);
}
float ease(float x)
{
    x = sat(x);
    return x * x * (3 - 2 * x);
}
V v(float x = 0, float y = 0, float z = 0)
{
    return XMVectorSet(x, y, z, 0);
}
V mix(V a, V b, float t)
{
    return XMVectorLerp(a, b, sat(t));
}
M tr(V x)
{
    return XMMatrixTranslationFromVector(x);
}
M scale(float s)
{
    return XMMatrixScaling(s, s, s);
}
M rot(float x, float y, float z)
{
    return XMMatrixRotationRollPitchYaw(x, y, z);
}
M aim(V a, V b, float w)
{
    V axis = XMVector3Cross(a, b);
    if (XMVectorGetX(XMVector3LengthSq(axis)) < 1e-9f)
        return XMMatrixIdentity();
    return XMMatrixRotationAxis(axis, XMVectorGetX(XMVector3AngleBetweenVectors(a, b)) * sat(w));
}
struct File : ifstream
{
    File(const char *p) : ifstream(GetGamePath() / p, ios::binary)
    {
        exceptions(ios::badbit | ios::failbit);
    }
    int n()
    {
        int i;
        read((char *)&i, 4);
        if (i < 0 || i > 100000000)
            throw runtime_error("Asset invalid");
        return i;
    }
    S text()
    {
        S x(n(), 0);
        read(x.data(), x.size());
        return x;
    }
    template <class T> vector<T> many(int n)
    {
        vector<T> x(n);
        read((char *)x.data(), sizeof(T) * n);
        return x;
    }
};
struct Audio : TitanMix::Bus
{
    TitanMix::Bank snd;
    atomic<float> level{0.f};
    atomic<bool> suspended{false};
    // A scene handoff or retry retires clips, not the shared output gain.
    void clear() { TitanMix::Bus::clear(false); }
    void open(float effects)
    {
        suspended = false;
        level = effects;
        if (!snd.empty()) return;
        File f("SoloGaia/Audio.bin");
        if (f.n() != 48000) throw runtime_error("Expected 48 kHz Titan effects");
        for (int n = f.n(); n--;)
        {
            auto k = f.text();
            snd[k] = f.many<short>(f.n());
        }
    }
    void play(S k, float g = .5f, float balance = 0.f)
    {
        const auto cue = TitanMix::selectCue(snd, k, Config::VoiceLanguage.Value == EVoiceLanguage::Japanese);
        if (!cue.samples) return;
        if (k == "boost" && snd.contains("boostLoop") && snd.contains("boostJet"))
            beginBoost(*cue.samples,snd.at("boostLoop"),snd.at("boostJet"),g);
        else
            trigger(*cue.samples, g, balance, cue.voice);
    }
};
static Audio stageAudio;
struct Pose
{
    XMFLOAT3 p;
    XMFLOAT4 q;
    XMFLOAT3 s;
};
struct Vertex
{
    XMFLOAT3 p, n;
    XMFLOAT2 uv;
    XMFLOAT4 ids, w;
};
struct Part
{
    S tex;
    int size = 0, lit = 0;
    vector<Vertex> vb;
    vector<unsigned short> ib;
    RenderVertexBufferView vertex{};
    RenderIndexBufferView index{};
    unsigned last = 0;
    bool resident = false;
};
using Mesh = vector<Part>;
static void loadTerrain(File &, Mesh &);
struct Rig
{
    int N;
    vector<S> name;
    vector<int> parent;
    vector<M> inv, world;
#include "titan_studio.inl"
    map<S, vector<Pose>> clips;
    map<S, int> id;
    vector<Pose> pose;
    void read(File &f)
    {
        N = f.n();
        if (N > 256)
            throw runtime_error("Joint limit");
        pose.resize(N);
        world.resize(N);
        for (int i = 0; i < N; i++)
        {
            name.push_back(f.text());
            id[name[i]] = i;
            parent.push_back(f.n() - 1);
        }
        inv = f.many<M>(N);
        for (auto &m : inv)
            m = XMMatrixTranspose(m);
    }
    void readClips(File &f)
    {
        for (int i = f.n(); i--;)
        {
            S k = f.text();
            clips[k] = f.many<Pose>(f.n() * N);
        }
    }
    void layer(S k, float t, float w = 1, bool loop = false)
    {
        if (w <= 0)
            return;
        auto &c = clips.at(k);
        int end = int(c.size()) / N - 1;
        float x = loop ? fmodf(t * 30, end) : clamp(t * 30, 0.f, float(end));
        int a = int(x), b = min(a + 1, end);
        float u = x - a;
        for (int i = 0; i < N; i++)
        {
            Pose &l = c[a * N + i], &r = c[b * N + i], &d = pose[i];
            V p = mix(XMLoadFloat3(&l.p), XMLoadFloat3(&r.p), u),
              s = mix(XMLoadFloat3(&l.s), XMLoadFloat3(&r.s), u);
            V q = XMQuaternionSlerp(XMQuaternionNormalize(XMLoadFloat4(&l.q)),
                                    XMQuaternionNormalize(XMLoadFloat4(&r.q)), u);
            if (w < 1)
            {
                p = mix(XMLoadFloat3(&d.p), p, w);
                s = mix(XMLoadFloat3(&d.s), s, w);
                q = XMQuaternionSlerp(XMLoadFloat4(&d.q), q, w);
            }
            XMStoreFloat3(&d.p, p);
            XMStoreFloat3(&d.s, s);
            XMStoreFloat4(&d.q, q);
        }
    }
    bool child(int i, int j)
    {
        for (; i >= 0; i = parent[i])
            if (i == j)
                return true;
        return false;
    }
    V pos(S k)
    {
        return XMVectorSetW(world[id.at(k)].r[3], 0);
    }
    void place(S joint, V target, float size, M rotation)
    {
        for (int i = 0; i < N; i++)
        {
            Pose &d = pose[i];
            M mat = XMMatrixScalingFromVector(XMLoadFloat3(&d.s)) *
                    XMMatrixRotationQuaternion(XMLoadFloat4(&d.q)) * tr(XMLoadFloat3(&d.p));
            world[i] = parent[i] < 0 ? mat : mat * world[parent[i]];
        }
        M group = (joint.empty() ? XMMatrixIdentity() : tr(-pos(joint))) * scale(size) * rotation * tr(target);
        for (auto &m : world)
            m = m * group;
    }
    void bend(S joint, S end, V target, float blend, float stretch = 1)
    {
        if (blend <= 0)
            return;
        V center = pos(joint), axis = pos(end) - center;
        M r = tr(-center) * aim(axis, target - center, blend);
        if (stretch > 1)
        {
            V n = XMVector3Normalize(target - center);
            // Extend joint positions along the strike without scaling normals or fingers.
            r = r * tr(n * (XMVectorGetX(XMVector3Length(axis)) * (stretch - 1) * .36f));
        }
        r = r * tr(center);
        int j = id.at(joint);
        for (int i = 0; i < N; i++)
            if (child(i, j))
            {
                world[i] = world[i] * r;
                if (stretch > 1 && i != j)
                    world[i].r[3] += XMVector3Normalize(target - center) *
                                     (XMVectorGetX(XMVector3Length(axis)) * (stretch - 1) * .64f);
            }
    }
};

struct Frame
{
    M vp, obj;
    V eye, param, tint, shotTex, shotCurve;
};
struct View
{
    int width = 1280, height = 720;
    float aspect = 16.f / 9;
    std::unique_ptr<RenderPipeline> opaque, alpha, additive, mask, rockMask, rockSolid;
    std::unique_ptr<RenderTexture> depth;
    #include "dragoon_materials.inl"
    #include "dragoon_view.inl"
    std::map<RenderTexture *, std::unique_ptr<RenderFramebuffer>> targets;
    std::map<S, std::unique_ptr<RenderTexture>> textures;
    std::map<S, unsigned> images;
    map<S, unique_ptr<GuestTexture>> hudImages;
    vector<unsigned> sonicGaugeLabel;
    Rig boss, sonic;
    struct EventCamera { XMFLOAT3 eye, target; float roll, fov; };
    EventCamera finishCamera[2]{};
    vector<short> endingSound;
    bool hasEnding = false;
    void loadEnding()
    {
        // An older SoloGaia folder must still be able to reach its results.
        try
        {
            File f("SoloGaia/Finale.bin");
            if (f.n()!=8111 || f.n()!=255) throw runtime_error("Incorrect final event");
            f.read(reinterpret_cast<char*>(finishCamera),sizeof(finishCamera));
            for(auto *rig:{&boss,&sonic})
            {
                if(f.n()!=rig->N) throw runtime_error("M8_11_1 joint count");
                for(const auto &name:rig->name)
                    if(f.text()!=name) throw runtime_error("M8_11_1 joint order");
                rig->clips["m8_11_1"]=f.many<Pose>(255*rig->N);
            }
            if(f.n()!=254*1600*2) throw runtime_error("M8_11_1 audio length");
            endingSound=f.many<short>(254*1600*2);
            hasEnding=true;
        }
        catch(const exception &e)
        {
            LOGFN("SoloGaia/Finale.bin unavailable, using direct results: {}",e.what());
        }
    }
    Mesh orb, rock, laser, cone, ring, fragment, glove, shoe;
    Mesh boostLayers[4], boostRing, boostFlash;
    struct BoostCurve { float size,from,to,r0,r1,z0,z1,alpha; };
    vector<BoostCurve> boostCurve;
    Mesh thunder, flare, halo, circle, rays, spark, fog;
    Mesh finishRing, finishSoft, finishWave, finishLight, finishDust, finishCells[4];
    Mesh snake, iris, mane, missile, boltTail, splash, eyeBeam;
    Mesh bossMask, playerMask, obstacleMask, streaks;
    vector<vector<Vertex>> bindShape, playerShape;
    float jaw = 0;
    Frame f{};
    RenderPipeline *stageEffect=nullptr, *stageAlpha=nullptr;
    float flash = 0, shotTime = 0;
    bool ready = false;
    void part(Mesh &m, S key, vector<Vertex> &a, vector<unsigned short> &b, int lit = 0)
    {
        m.push_back({key, int(b.size()), lit, std::move(a), std::move(b)});
    }
    void load(File &file, Mesh &m)
    {
        for (int i = file.n(); i--;)
        {
            S key = file.text();
            int n = file.n(), z = file.n(), l = file.n();
            auto a = file.many<Vertex>(n);
            auto b = file.many<unsigned short>(z);
            // Early Titan packs store the common ring's original vertex layout
            // in these float slots. Decode its signed 11/11/10 normal and half2
            // UVs before interpolation. Already expanded meshes pass through.
            if (&m == &ring)
                for (auto &vert : a)
                {
                    if (std::bit_cast<uint32_t>(vert.n.x) != 0x00ffffffu ||
                        std::bit_cast<uint32_t>(vert.n.y) != 0xff000000u)
                        continue;
                    auto packed = std::bit_cast<uint32_t>(vert.n.z);
                    vert.n = {float(int32_t(packed << 21) >> 21) / 1023.f,
                              float(int32_t(packed << 10) >> 21) / 1023.f,
                              float(int32_t(packed) >> 22) / 511.f};
                    auto uv = std::bit_cast<PackedVector::XMHALF2>(vert.uv.x);
                    XMStoreFloat2(&vert.uv, PackedVector::XMLoadHalf2(&uv));
                }
            part(m, key, a, b, l);
        }
    }
    void bill(Mesh &mesh, const char *name)
    {
        vector<Vertex> quad = {
            {{-1,-1,0},{0,0,1},{0,1}}, {{1,-1,0},{0,0,1},{1,1}},
            {{1,1,0},{0,0,1},{1,0}}, {{-1,1,0},{0,0,1},{0,0}}
        };
        vector<unsigned short> ids{0,1,2,0,2,3};
        part(mesh, name, quad, ids);
    }
    #include "titan_crosswind_view.inl"
    void uploadTexture(const S &,int,int,const vector<unsigned> &);
    void loadTextures(File &, const char *label, const char *title);
    void uploadRGBA(const S &key, int w, int h, const vector<unsigned> &pixels)
    {
        uploadTexture(key, w, h, pixels);
    }
    void createPipelines()
    {
        auto vs = make_titan_vs();
        auto ps = make_titan_ps();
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
        desc.inputElementsCount = 5;
        desc.inputSlots = &slot;
        desc.inputSlotsCount = 1;
        desc.renderTargetFormat[0] = BACKBUFFER_FORMAT;
        desc.renderTargetCount = 1;
        desc.depthTargetFormat = RenderFormat::D32_FLOAT;
        desc.depthFunction = RenderComparisonFunction::LESS_EQUAL;
        desc.depthEnabled = true;
        desc.depthWriteEnabled = true;
        desc.depthClipEnabled = true;
        desc.cullMode = RenderCullMode::NONE;
        opaque = g_device->createGraphicsPipeline(desc);
        initCrosswindPipeline(desc);
        // Like the native shield draw, the meteor mesh has clockwise outer
        // faces. Its interior must never hide the laser as the camera crosses
        // the shell during knockback or the immunity period immediately after.
        desc.cullMode = RenderCullMode::BACK;
        rockSolid = g_device->createGraphicsPipeline(desc);
        desc.renderTargetBlend[0] = RenderBlendDesc::AlphaBlend();
        rockMask = g_device->createGraphicsPipeline(desc);
        desc.cullMode = RenderCullMode::NONE;
        mask = g_device->createGraphicsPipeline(desc);
        desc.depthWriteEnabled = false;
        alpha = g_device->createGraphicsPipeline(desc);
        desc.renderTargetBlend[0].dstBlend = RenderBlend::ONE;
        additive = g_device->createGraphicsPipeline(desc);
        if (!opaque || !alpha || !additive || !mask || !rockMask || !rockSolid)
            throw runtime_error("Titan pipeline creation failed");
    }
    void init()
    {
        createPipelines();
        File file("SoloGaia/Titan.bin");
        if (file.n() != 108)
            throw runtime_error("Asset version mismatch");
        loadTextures(file, "mat_titan_name", "PERFECT DARK GAIA");
        for (auto p : {&boss, &sonic})
        {
            p->read(file);
            p->readClips(file);
        }
        File studio("SoloGaia/Studio.bin");
        sonic.readStudio(studio);
        loadEnding();
        if (images.contains("supersonic_forceaura01") && images.contains("evrt_whitegrade"))
        {
            bill(finishRing, "eff_boss_afr_circle1");
            bill(finishSoft, "eff_comon_circle01");
            bill(finishLight, "evrt_whitegrade");
            bill(finishWave, "eff_boss_chn_shockwave");
            bill(finishDust, "eff_common_dot1");
            for (unsigned i=0; i<4; ++i)
            {
                bill(finishCells[i], "supersonic_forceaura01");
                for (auto &vertex : finishCells[i][0].vb)
                {
                    vertex.uv.x = .5f*(i&1) + (.5f + 127.f*vertex.uv.x)/256.f;
                    vertex.uv.y = .5f*(i>>1) + (.5f + 127.f*vertex.uv.y)/256.f;
                }
            }
        }
        for (auto mesh : {&rock, &laser, &orb, &cone, &ring, &fragment})
            load(file, *mesh);
        // Some archived rings have packed values in the normal stream
        // (including non-finite floats). Recover the torus normals once,
        // before either stage lights the common damage rings.
        for (auto &part:ring)
        {
            float inner=FLT_MAX, outer=0;
            for (const auto &vert:part.vb)
            {
                const float radius=hypotf(vert.p.x,vert.p.y);
                inner=min(inner,radius);
                outer=max(outer,radius);
            }
            for (auto &vert:part.vb)
            {
                const auto &n=vert.n;
                if (max({fabsf(n.x),fabsf(n.y),fabsf(n.z)})<=1.01f &&
                    fabsf(n.x*n.x+n.y*n.y+n.z*n.z-1.f)<.05f) continue;
                V point=XMLoadFloat3(&vert.p);
                V center=XMVector3Normalize(XMVectorSetZ(point,0))*(.5f*(inner+outer));
                XMStoreFloat3(&vert.n,XMVector3Normalize(point-center));
            }
        }
        // The fractured shield rock is authored around its parent rock's pivot.
        // Give each tumbling chip a local pivot and a known bounding radius.
        {
            V lo = XMVectorReplicate(FLT_MAX), hi = XMVectorReplicate(-FLT_MAX);
            for (const auto &part : fragment)
                for (const auto &vert : part.vb)
                {
                    V p = XMLoadFloat3(&vert.p);
                    lo = XMVectorMin(lo,p);
                    hi = XMVectorMax(hi,p);
                }
            V pivot = (lo + hi) * .5f;
            float extent = .0001f;
            for (const auto &part : fragment)
                for (const auto &vert : part.vb)
                    extent = max(extent, XMVectorGetX(XMVector3Length(XMLoadFloat3(&vert.p) - pivot)));
            for (auto &part : fragment)
                for (auto &vert : part.vb)
                    XMStoreFloat3(&vert.p, (XMLoadFloat3(&vert.p) - pivot) / extent);
        }
        load(file, glove);
        load(file, shoe);
        if (images.contains("eff_com_thunder_00"))
        {
            load(file, thunder);
            load(file, flare);
            bill(halo, "eff_common_ray00");
            bill(circle, "eff_common_circle_dark00");
            bill(rays, "eff_com_ray_ring03");
            bill(spark, "eff_com_flash00");
            bill(fog, "eff_boss_dg_laserfog00_00");
        }
        bill(eyeBeam, "eff_boss_dg_laser00_00");
        if (images.contains("em_boss_las2_snake_dif"))
        {
            load(file, snake);
            load(file, iris);
            load(file, mane);
            load(file, bossMask);
            for (auto &part : bossMask)
                bindShape.push_back(part.vb);
            load(file, splash);
            load(file, playerMask);
            initCrosswindMesh();
            for (auto &part : playerMask)
                playerShape.push_back(part.vb);
            loadTerrain(file,obstacleMask);
            // The same BossHydra model and four night-material maps as the approach.
            load(file, missile);
            load(file, boltTail);
            for (auto &layer : boostLayers) load(file,layer);
            boostCurve=file.many<BoostCurve>(4);
            bill(boostRing,"eff_com_ray_ring05");
            bill(boostFlash,"eff_common_cross_ray00");
            f.shotTex = XMVectorSet(float(images.at("fnl_etc_km_tentacle02_env")),
                                    float(images.at("fnl_etc_km_tentacle02_mask")),
                                    float(images.at("em_dark01_noise")),0);
        }
        ready = true;
    }
    void prepareEffectDepth()
    {
        auto &cmd = g_commandLists[g_frame];
        if (!depth || width != int(g_backBuffer->width) || height != int(g_backBuffer->height))
        {
            width = int(g_backBuffer->width);
            height = int(g_backBuffer->height);
            aspect = width / float(height);
            targets.clear();
            depth = g_device->createTexture(RenderTextureDesc::Texture2D(
                width, height, 1, RenderFormat::D32_FLOAT, RenderTextureFlag::DEPTH_TARGET));
            cmd->barriers(RenderBarrierStage::GRAPHICS,
                          RenderTextureBarrier(depth.get(), RenderTextureLayout::DEPTH_WRITE));
        }
    }
    void begin(V eye, V target, float fov,V up)
    {
        auto &cmd = g_commandLists[g_frame];
        prepareEffectDepth();
        f.eye = eye;
        f.vp = XMMatrixLookAtRH(eye, target, up) *
               XMMatrixPerspectiveFovRH(XMConvertToRadians(fov), aspect, .0049f, 800);
        auto &targetFb = targets[g_backBuffer->texture];
        if (!targetFb)
        {
            RenderFramebufferDesc fb;
            fb.colorAttachments = const_cast<const RenderTexture **>(&g_backBuffer->texture);
            fb.colorAttachmentsCount = 1;
            fb.depthAttachment = depth.get();
            targetFb = g_device->createFramebuffer(fb);
        }
        cmd->setGraphicsPipelineLayout(g_pipelineLayout.get());
        for (unsigned i = 0; i < 3; i++)
            cmd->setGraphicsDescriptorSet(g_textureDescriptorSet.get(), i);
        cmd->setGraphicsDescriptorSet(g_samplerDescriptorSet.get(), 3);
        cmd->setFramebuffer(targetFb.get());
        g_framebuffer = targetFb.get();
        cmd->setViewports(RenderViewport(0, 0, width, height));
        cmd->setScissors(RenderRect(0, 0, width, height));
        cmd->clearDepth(true, 1.f);
    }
    void bindPart(Part &p)
    {
        auto &cmd = g_commandLists[g_frame];
        if (!p.resident && p.last != serial)
        {
            auto &upload = g_uploadAllocators[g_frame];
            auto a = upload.allocate<false>(p.vb.data(), p.vb.size() * sizeof(Vertex), alignof(Vertex));
            auto b = upload.allocate<false>(p.ib.data(), p.ib.size() * 2, 2);
            p.vertex = RenderVertexBufferView(a.buffer->at(a.offset), p.vb.size() * sizeof(Vertex));
            p.index = RenderIndexBufferView(b.buffer->at(b.offset), p.ib.size() * 2, RenderFormat::R16_UINT);
            p.last = serial;
        }
        RenderInputSlot slot(0, sizeof(Vertex));
        cmd->setVertexBuffers(0, &p.vertex, 1, &slot);
        cmd->setIndexBuffer(&p.index);
    }
    void draw(Mesh &mesh, M mat, int mode = 0, V color = XMVectorSplatOne(), bool solid = false)
    {
        auto &cmd = g_commandLists[g_frame];
        f.obj = mat;
        f.tint = color;
        const V curve = f.shotCurve;
        cmd->setPipeline(stagePass ? stagePass->get(mode, solid) :
                         stageEffect ? ((mode==7 || mode==16 || mode==17) ? stageEffect : stageAlpha) :
                         mode == 19 ? opaque.get() :
                         &mesh == &rock ? (mode == 12 ? rockMask.get() : rockSolid.get()) :
                         (mode == 12 || mode == 14) ? mask.get() : (mode == 7 || mode == 15 || mode == 16 || mode == 17) ? additive.get() :
                         (mode == 3 || mode == 4 || mode >= 8) ? alpha.get() : opaque.get());
        for (auto &p : mesh)
        {
            setMaterial(mode,p);
            auto &upload = g_uploadAllocators[g_frame];
            SetRootDescriptor(upload.allocate<false>(&f, sizeof(f), 256), 0);
            bindPart(p);
            cmd->drawIndexedInstanced(p.size, 1, 0, 0, 0);
        }
        f.shotCurve = curve;
    }
    // Reconstruct depth after post processing from the exact animated
    // silhouettes. The mask writes depth and leaves every colour untouched.
    void cover(Rig &boss, Mesh &bossMask, const vector<vector<Vertex>> &bindShape,
               const M *prior = nullptr, M place = XMMatrixIdentity())
    {
        M palette[256], history[256];
        for (int i=0;i<boss.N;++i)
        {
            palette[i]=boss.inv[i]*boss.world[i];
            if (prior) history[i]=boss.inv[i]*prior[i]*place;
        }
        for (size_t j=0;j<bossMask.size();++j)
        {
            auto &part=bossMask[j];
            for (size_t i=0;i<part.vb.size();++i)
            {
                auto &orig=bindShape[j][i];
                V p=XMLoadFloat3(&orig.p), q=v(), older=v();
                const float ids[]={orig.ids.x,orig.ids.y,orig.ids.z,orig.ids.w};
                const float weights[]={orig.w.x,orig.w.y,orig.w.z,orig.w.w};
                for (int k=0;k<4;k++)
                    if (weights[k] > 0 && unsigned(ids[k]) < unsigned(boss.N))
                    {
                        q+=XMVector3TransformCoord(p,palette[int(ids[k])])*weights[k];
                        if (prior)
                        {
                            const int joint=int(ids[k]);
                            older+=XMVector3TransformCoord(p,history[joint])*weights[k];
                        }
                    }
                XMStoreFloat3(&part.vb[i].p,q);
                // Pass 19 compares both skinned poses in the current camera.
                if (prior)
                {
                    XMStoreFloat3(&part.vb[i].n,older);
                }
            }
        }
        draw(bossMask, XMMatrixIdentity(), 12);
    }
    unsigned serial = 0;
    void energy(V at, M screen, float t, float charge, float fade, float shot)
    {
        if (thunder.empty() || fade <= 0)
            return;
        // Use the sign and energyball materials from the shield laser. The rays
        // contract a few times as charge accumulates in front of the pupil.
        float r = (.32f + 1.24f * charge) * (.97f + .03f * sinf(21 * t));
        M frame = screen * tr(at);
        auto spin = [&](Mesh &mesh, float size, float roll, V color) {
            draw(mesh, scale(size * r) * rot(0, 0, roll) * frame, 7, color);
        };
        spin(halo, 3.25f, -t, XMVectorSet(1,.028f,.45f,.96f * fade));
        for (int i = 0; i < 3; i++)
        {
            float f = fmodf(1.08f * t + i / 3.f, 1.f);
            float glow = sinf(f * XM_PI) * fade;
            spin(rays, 3.5f - 2.72f * f, 1.4f * t + i, XMVectorSet(1,.16f,.73f,.25f * glow));
            draw(thunder, scale(r * (.11f + .09f * f)) * rot(1.7f * t, 2.1f * i, 2.3f * t + i * 2.094f)
                    * frame, 7, XMVectorSet(1,.61f,.97f,.82f * glow));
        }
        spin(flare, .094f, -1.65f * t, XMVectorSet(1,.17f,.8f,.34f * fade));
        spin(circle, 1.18f, t, XMVectorSet(1,.018f,.44f,.79f * fade));
        spin(halo, 1.25f, -t, XMVectorSet(1,.41f,.75f,fade));
        spin(spark, 2.94f, 2 * t, XMVectorSet(1,.86f,.98f,fade));
        if (shot > .001f)
            spin(fog, 3.6f, -1.5f * t, XMVectorSet(1,.41f,.89f,shot * .92f));
    }
    void beam(V from, V to, float r, V color, int mode = 4)
    {
        V dir = to - from;
        float len = XMVectorGetX(XMVector3Length(dir));
        if (len < .01)
            return;
        draw(laser, XMMatrixScaling(r / 200, r / 200, len / 2000) * aim(v(0, 0, 1), dir, 1) * tr(from), mode,
             color);
    }
    void echo(bool kick, M obj, float alpha)
    {
        draw(kick ? shoe : glove, obj, 3, XMVectorSet(1, .65f, .06f, alpha));
    }
    void box(float x, float y, float w, float h, int col, float a = 1)
    {
        auto screen = ImGui::GetIO().DisplaySize;
        ImGui::GetForegroundDrawList()->AddRectFilled({screen.x * x / 1280, screen.y * y / 720},
                                                      {screen.x * (x + w) / 1280, screen.y * (y + h) / 720},
                                                      rgba(col, a));
    }
    unsigned rgba(int c, float a)
    {
        return IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, int(255 * sat(a)));
    }
#include "titan_hud.inl"
};

void View::uploadTexture(const S &k,int w,int h,const vector<unsigned> &pix)
{
    auto &cmd = g_commandLists[g_frame];
    auto &texture = textures[k];
    texture =
        g_device->createTexture(RenderTextureDesc::Texture2D(w, h, 1, RenderFormat::R8G8B8A8_UNORM));
    unsigned pitch = (w * 4 + 255) & ~255u;
    auto alloc = g_uploadAllocators[g_frame].allocate(pitch * h, PLACEMENT_ALIGNMENT);
    for (int j = 0; j < h; j++)
        memcpy((char *)alloc.memory + j * pitch, pix.data() + j * w, w * 4);
    cmd->barriers(RenderBarrierStage::COPY,
                  RenderTextureBarrier(texture.get(), RenderTextureLayout::COPY_DEST));
    cmd->copyTextureRegion(RenderTextureCopyLocation::Subresource(texture.get(), 0),
                           RenderTextureCopyLocation::PlacedFootprint(alloc.buffer,
                                                                      RenderFormat::R8G8B8A8_UNORM, w,
                                                                      h, 1, pitch / 4, alloc.offset));
    cmd->barriers(RenderBarrierStage::GRAPHICS,
                  RenderTextureBarrier(texture.get(), RenderTextureLayout::SHADER_READ));
    unsigned iTex = g_textureDescriptorAllocator.allocate();
    images[k] = iTex;
    if (k.starts_with("mat_"))
    {
        auto sprite = std::make_unique<GuestTexture>(ResourceType::Texture);
        sprite->descriptorIndex = iTex;
        sprite->texture = texture.get();
        sprite->width = w;
        sprite->height = h;
        sprite->layout = RenderTextureLayout::SHADER_READ;
        hudImages[k] = std::move(sprite);
    }
    g_textureDescriptorSet->setTexture(iTex, texture.get(), RenderTextureLayout::SHADER_READ);
}

void View::loadTextures(File &file, const char *label, const char *title)
{
    for (int i = file.n(); i >= 0; --i)
    {
        int w = 0, h = 0;
        S k;
        vector<unsigned> pix;
        if (i)
        {
            k = file.text();
            w = file.n();
            h = file.n();
            pix = file.many<unsigned>(w * h);
            if (k == "mat_playscreen_en_005" && w == 256 && h == 16)
            {
                sonicGaugeLabel = pix;
                if (!images.contains("mat_phoenix_name"))
                {
                    auto name = Phoenix::gaugeName(pix, w, h);
                    uploadRGBA("mat_phoenix_name", name.w, name.h, name.pixels);
                }
            }
        }
        else
        {
            k = label;
            pix = k == "mat_dragoon_name" ? Dragoon::gaugeLabel(sonicGaugeLabel, w, h)
                                         : bossName(w, h, title);
        }
        uploadTexture(k,w,h,pix);
    }
}

#include "titan_battle.inl"
static void loadTerrain(File &file, Mesh &mask)
{
    arenaTerrain.load(file);
    for (auto &group : arenaTerrain.groups)
    {
        Part part{};
        part.tex="white";
        for (auto &face : group.faces)
            for (auto &point : face.p)
            {
                part.ib.push_back(static_cast<unsigned short>(part.vb.size()));
                part.vb.push_back({point});
            }
        part.size=int(part.ib.size());
        mask.push_back(std::move(part));
    }
}
#include "titan_pose.inl"
#include "titan_player.inl"
#include "titan_camera.inl"
#include "titan_crosswind.inl"
#include "titan_impacts.inl"
#include "titan_boost.inl"
#include "titan_player_effects.inl"
#include "dragoon_scene.inl"
static M stageView, stageProj;
static float actorProjection = 1.f;
struct StageRock
{
    M world;
    V center;
};
static vector<StageRock> rocksForFrame;
static size_t rockDraws = 0, attackingRocks = 0;
static void queueRocks(const Battle &b, float t)
{
    rockDraws = attackingRocks = 0;
    rocksForFrame.clear();
    auto rock = [&](V center, float r, float spin) {
        M world = scale(r / 2.64f) * rot(spin * .57f, spin, spin * .19f) * tr(center);
        rocksForFrame.push_back({world, center});
    };
    if (b.arriving && b.t < b.clearTicks())
        return;
    if (float staged = b.stagedRadius(); staged > .01f)
        for (int side = 0; side < 2; ++side)
            rock(b.throwOrigin(side), staged, t * 2.4f);
    for (auto &stone : b.stones)
        if (!stone.broken)
            rock(stone.pos, stone.radius, t * 2.4f + stone.age * .022f);
    attackingRocks = rocksForFrame.size();
    for (int i = 0; i < Battle::LooseCount; ++i)
    {
        if (b.shattered[i]) continue;
        V center = b.drift(i, b.t);
        float radius = b.driftRadius(i);
        float growth = b.fieldGrowth(i);
        if (b.arriving)
            growth *= ease((length3(center - b.pos) - radius - .5f) / (radius + 2.f));
        if (growth > .0001f)
            rock(center, radius * growth, t * .21f + i);
    }
}

static M toStage()
{
    return scale(1 / .049f) * tr(v(0, 471, -940));
}
#include "titan_finale.inl"
void drawScene(View &g, Battle &b, bool prepare)
{
    if (Egg::active) return;
    if(b.win>=EventStart && g.hasEnding)
    {
        drawFinale(g,b,prepare);
        return;
    }
    auto &boss = g.boss;
    auto &so = g.sonic;
    float t = b.t / 60.f, elapsed = float(b.duration - b.left), weight = attackWeight(b);
    V eye = b.eye, pos = b.pos;
    int k = b.kind;
    auto [cam, forward, right, up, fov] = duelView(b);
    // Both passes must see the new viewport on the first frame after resize.
    // Keep the angular compensation in reference units throughout a burst.
    const float referenceFov = fov;
    if (g_aspectRatio > 0.f)
    {
        g.aspect = g_aspectRatio;
        if (g.aspect < WIDE_ASPECT_RATIO)
            fov = XMConvertToDegrees(AdjustFieldOfView(XMConvertToRadians(fov), g.aspect));
    }

    // Both the guest and combat passes must begin with the same frustum.
    fov=b.handoffFov(fov);
    V jitter=impactOffset(b,g.aspect);
    M shake=tr(jitter);
    V look=cam+forward*12;
    if (prepare)
    {
        stageView = XMMatrixLookAtRH(XMVector3TransformCoord(cam, toStage()),
                                     XMVector3TransformCoord(look, toStage()), up);
        stageProj = XMMatrixPerspectiveFovRH(XMConvertToRadians(fov), g.aspect, .1f, 16500)*shake;
    }
    else
    {
        g.begin(cam,look,fov,up);
        g.f.vp=g.f.vp*shake;
    }
    poseBoss(boss, b);
    if (prepare)
        queueRocks(b, t);
    g.flash = sat(b.flash / 6.f);
    M orientation = posePlayer(so, b);
    const float projected = screenSize(b, cam, forward, referenceFov);
    const float perspective = projected / (1.f + 17.f * b.burstPull());
    if (prepare)
        actorProjection = projected;
    if (perspective != 1.f)
    {
        M size = tr(-pos) * scale(perspective) * tr(pos);
        for (auto &joint : so.world)
            joint = joint * size;
    }
    if (prepare)
        return;

    const V actorCenter = playerCenter(b, perspective);
    const bool stroke = coverPlayer(g, b, perspective, orientation, actorCenter);
    g.cover(boss,g.bossMask,g.bindShape);
    g.draw(g.obstacleMask,XMMatrixIdentity(),12);
    // Also mask the native meteors before firing the volume through the field.
    // The last homing shots can outlive the raised heads. Keep every
    // native rock in the depth pass until the final shot and its tail end.
    if (rockDraws)
        for (size_t i=0; i<rockDraws; ++i)
            if (dot3(rocksForFrame[i].center-cam,forward)>-4.f)
                g.draw(g.rock,rocksForFrame[i].world,12);
    // Late shield cameras sometimes cull some or all of the native debris.
    // Only submit the missing instances through the cached copy of that mesh.
    for (size_t i = rockDraws; i < rocksForFrame.size(); i++)
    {
        auto &rock = rocksForFrame[i];
        if (dot3(rock.center - cam, forward) > -4.f)
            g.draw(g.rock, rock.world);
    }
    M cameraPlane(right, up, -forward, XMVectorSet(0,0,0,1));
    if (stroke)
        drawPlayerMotion(g, b.poseTick, actorCenter, cam, forward, perspective, fov);
    drawReadyGold(g, b, cam, forward, cameraPlane, perspective);
    if (k == Laser && weight > 0)
    {
        float charge = ease(elapsed / max(1, b.duration - 10));
        V source = b.beamStart();
        g.energy(source, cameraPlane, t, charge, weight, b.beamRadius() / LaserRadius * weight);
        if (b.left <= 2 && b.special < 14)
        {
            V axis = b.beamAxis();
            float release = 1 - ease(b.special / 14.f);
            float width = b.beamRadius() * release;
            float offAxis = length3(XMVector3Cross(cam - source, axis));
            float visibility = ease((offAxis / max(.01f,width) - .21f) / .91f);
            float impact = 1 - ease((-b.left - 2.f) / 9.f);
            float alpha = std::lerp(.28f + .56f * impact, 1.f, visibility) * release;
            g.shotTime = (2 - b.left) / 60.f;
            float dim = tanf(XMConvertToRadians(fov) * .5f);
            // The unused w components carry the same reach and radius as
            // the combat cylinder, including its spin-up and final fade.
            M rays(right * (dim * g.aspect), up * dim, XMVectorSetW(forward-right*(dim*g.aspect*XMVectorGetX(jitter))-up*(dim*XMVectorGetY(jitter)), BeamReach), XMVectorSetW(source, width));
            if (width > .01f)
                g.draw(g.eyeBeam, rays, 8, XMVectorSetW(axis,alpha));
        }
    }
    if (b.unfurl > .01f)
    {
        M facing = rot(0,b.facing,0);
        // The two skinned depth masks are already on the effect target.
        float fade = ease((b.unfurl-.29f)/.63f);
        for (int j=0;j<Battle::Heads;++j)
        {
            V center = b.hydra(j);
            V dir = unit(pos-center);
            V side = unit(XMVector3Cross(v(0,1,0),dir));
            if (length3(side)<.5f)
                side=right;
            V root = eye + XMVector3TransformNormal(v((j-3)*1.46f,.9f-.16f*abs(j-3),-3.55f),facing);
            V socket = XMVectorSetW(root,fade);
            M plane(side,XMVector3Cross(dir,side),dir,XMVectorSetW(center,1));
            float pulse = sinf(b.flare[j]*XM_PI/14.f);
            g.jaw = .14f+.10f*sinf(t*6+j)+.74f*pulse;
            g.draw(g.snake, plane, 9, socket);
            g.draw(g.iris, plane, 10, socket);
            g.draw(g.mane, plane, 11, socket);
            if (b.shots || b.flare[j])
            {
                V glow = center + dir*.56f;
                g.draw(g.halo, scale(1.28f + pulse*1.26f)*cameraPlane*tr(glow), 7,
                       XMVectorSet(.54f,.09f,1,fade*(.38f+.5f*pulse)));
                g.draw(g.boltTail, scale(.048f+.033f*pulse)*cameraPlane*tr(glow), 15,
                       XMVectorSet(float(b.t+j*5),0,0,fade*(.44f+.36f*pulse)));
            }
        }
    }
    // Keep simulation order stable while rendering the translucent cores
    // from far to near. Fade a near miss before it crosses the camera.
    static thread_local vector<const Seeker*> ordered;
    ordered.clear();
    for (auto &bolt : b.seekers)
        if (dot3(bolt.pos-cam,forward) > .05f)
            ordered.push_back(&bolt);
    std::sort(ordered.begin(), ordered.end(), [&](auto a,auto c){
        return dot3(a->pos-c->pos,forward)>0;
    });
    for (const Seeker *instance : ordered)
    {
        const Seeker &bolt = *instance;
        float depth = dot3(bolt.pos-cam,forward);
        float bright = ease(bolt.age/4.f)*ease((215-bolt.age)/12.f)*ease(depth/1.05f);
        // World-space head and taper. Preserve the stage mesh's actual length and radius.
        V dir=unit(bolt.speed);
        V ax=unit(XMVector3Cross(fabsf(XMVectorGetY(dir))>.95f?v(1,0,0):v(0,1,0),dir));
        V ay=XMVector3Cross(dir,ax);
        V incoming=bolt.pos-bolt.trail;
        if (length3(incoming) < .01f) incoming=dir;
        g.f.shotCurve=XMVectorSetW((dir-unit(incoming))*1.35f,0);
        M model(ax*.049f,ay*.049f,dir*.049f,XMVectorSetW(bolt.pos,1));
        g.draw(g.missile,model,14,XMVectorSet(b.t/60.f,float(g.width),float(g.height),bright));
        // Reapply the shield's violet corona in the composite pass, where the
        // original stage bloom no longer runs. Leave the actual head unobscured.
        g.draw(g.halo,scale(.32f)*cameraPlane*tr(bolt.pos),7,XMVectorSet(.76f,.22f,1.f,.94f*bright));
        g.draw(g.boltTail,scale(.058f)*cameraPlane*tr(bolt.pos),15,XMVectorSet(float(bolt.age),0,0,bright));
    }
    for (auto &stone : b.stones)
    {
        if (stone.broken)
        {
            float f = stone.broken / 22.f;
            float r = stone.radius;
            V center = stone.pos + stone.speed*(1.5f*f);
            // Native shield rock fragments travel in world space even as
            // the knockback camera turns. The pieces are never colliders.
            if (f < .42f && dot3(center-cam,forward) > 0)
                g.draw(g.spark, scale(r*(1.2f+f))*cameraPlane*tr(center), 7,
                       XMVectorSet(1,.52f,.15f, .80f*(1.f-ease(f/.42f))));
            for (int j = 0; j < 11; ++j)
            {
                float y = (j-5)*.175f, xz = sqrtf(1-y*y);
                V d = v(xz*cosf(j*2.4f),y,xz*sinf(j*2.4f));
                V p = center + d*(r*(.33f+2.16f*f)+1.45f*f) - v(0,3.6f*f*f,0);
                float depth = dot3(p-cam,forward);
                if (depth <= .38f)
                    continue;
                // Ease debris out near the lens so a shard never fills the view.
                float size = min(.10f*depth, r*(.17f+.06f*(j%4))*(1-ease(f))) * ease((depth-.38f)/.75f);
                g.draw(g.fragment, scale(size) * rot(j + f*4, j - f*3, f*(j%3)) * tr(p));
            }
        }
    }
    drawPlayerBoost(g,b,perspective,cam,forward,cameraPlane);
    drawDamageEffects(g,b,orientation,cameraPlane,perspective);
    g.renderCrosswind(planCrosswind(b), orientation, cameraPlane, actorCenter, cam, forward, perspective);
    drawImpacts(g,b,cam,forward,cameraPlane,perspective,orientation);
}
static bool prepared = false, composited = false;
static View *current = nullptr;
static Battle *live = nullptr;
static bool paused = false, failed = false;
static std::atomic<bool> menu{false}, leaving{false}, abandon{false}, fighting{false};
static std::atomic<float> gauge{-1.f};
static std::atomic<float> shieldGaugeBeforeEntry{100.f};
// A live Super Sonic CSD gauge is the signal for the shield HUD. Keep the
// boss meter independent from the player-gauge handoff and gameplay clock.
static atomic<bool> shieldUpdate{false};
static int shieldFrames = 0;
static float shieldSlide = 0.f;
static bool shieldWarmup = false;
static std::atomic<bool> retryRequested{false};
static std::atomic<bool> sharedGauge{false};
static atomic<bool> blockPause{false};
static atomic<bool> finishing{false};
static atomic<std::uint64_t> resultFadeStart{0};
static atomic<bool> dragoonAwaitingRank{false};
bool DragoonPacing()
{
    return DragoonRoute::selected && (fighting || dragoonAwaitingRank || TitanOnResults());
}

// Only the completed, fully white Dragoon frame hands off on the next
// update. Leave the director time for its synchronous Results setup.
bool DragoonHandoff()
{
    return fighting && Egg::active && Egg::fight.phase==Dragoon::Phase::Clear;
}
#include "dragoon_runtime.inl"
#include "phoenix_arcade.inl"
static void hud(View &g, Battle &b)
{
    if (Egg::active)
        return Egg::display(g,b);
    if(b.win>=EventStart && g.hasEnding)
    {
        const int n=b.win-EventStart;
        // The source fades last 15 event frames each. Use white on either
        // side and leave the native Results entrance to its own clock.
        const float white=1.f-ease(min(n,EventTicks-n)/30.f);
        g.box(0,0,1280,720,0xffffff,white);
        if(white<.005f)g.box(0,0,1,1,0,.005f);
        return;
    }
    if (b.stun && !b.repelled)
        g.box(0, 0, 1280, 720, 0xeb1040, .14f * ease((b.stun - 31) / 11.f));
    // A single flag transfers the player gauge from CSD once its textures are
    // ready. Both phases draw the same boss meter at the same position.
    if (sharedGauge)
    {
        float hp = gauge.load();
        g.shieldGauge(true, hp < .25f ? 0.f : hp, 100, "mat_playscreen_en_005");
    }
    g.shieldGauge(false, float(b.boss), MaxBoss, "mat_titan_name");
    if (b.dead || b.retryFrame)
        g.box(0, 0, 1280, 720, 0x000000, b.blackout());
    else if (!b.boss && (b.win || b.special >= 116))
    {
        float elapsed = b.win ? float(BurstTicks - 116 + b.win) : float(b.special - 116);
        g.box(0, 0, 1280, 720, 0xffffff, ease(elapsed / float(WinFade)));
    }
}
void Paint()
{
    shieldWarmup = false;
    if (PhoenixRoute::selected)
    {
        shieldUpdate = false;
        PhoenixArcade::paint();
        return;
    }
    const bool updated = shieldUpdate.exchange(false);
    const bool shieldStage = !live && !App::s_isLoading && ArcadeMusic::soloGaia.load() &&
        ArcadeMusic::superGaia.load() && !TitanOnResults() && !leaving && !resultFadeStart;
    if (!shieldStage)
        shieldFrames = 0;
    else if (updated)
        shieldFrames = 8;
    else if (shieldFrames)
        --shieldFrames;
    if (!shieldFrames)
        shieldSlide = 0.f;
    // Prepare the native gauge textures before the CSD starts animating.
    // Do not display anything during the opening flyover or stage wipe.
    if (shieldStage && !failed && !menu)
    {
        if (!current)
            current = new View;
        if (current->ready)
        {
            if (shieldFrames && !DragoonRoute::selected)
            {
                // Pair the entrance with the slide of the native player meter.
                shieldSlide = sat(shieldSlide + min(.05f, ImGui::GetIO().DeltaTime)*2.5f);
                const float edge = 1.f - shieldSlide;
                current->shieldGauge(false, MaxBoss, MaxBoss, "mat_titan_name", edge*edge*edge);
            }
        }
        else
        {
            shieldWarmup = true;
            current->box(0,0,1,1,0,.005f);
        }
        return;
    }
    if (!live)
    {
        // The guest takes control under white. Use elapsed time for the
        // reveal so it lasts just as long at 30, 60 and 120 Hz.
        if (auto start = resultFadeStart.load(); start && current)
        {
            // Hold white until SoloTitanState consumes Cleared. The director
            // starts the real rank screen on its own update, even at low FPS.
            if (dragoonAwaitingRank)
            {
                if (!TitanOnResults() && DragoonRoute::selected && !App::s_isLoading)
                {
                    current->box(0,0,1280,720,0xffffff);
                    return;
                }
                dragoonAwaitingRank = false;
                resultFadeStart = start = titanMillis();
            }
            float age = float(titanMillis() - start) * .001f;
            if (age < 1.25f)
                current->box(0,0,1280,720,0xffffff,1.f-ease((age-.42f)/.83f));
            else
                resultFadeStart = 0;
        }
        return;
    }
    if (menu)
    {
        // Keep the render callback alive even when both HUDs are hidden.
        current->box(0,0,1,1,0,.005f);
        return;
    }
    if (!current->ready)
    {
        // Schedule the normal rendering pass while the barrier is collapsing.
        current->box(0, 0, 1, 1, 0, .005f);
        return;
    }
    hud(*current, *live);
}
// Submit the frozen world, including beam, impacts and hydras, before the
// first CSD batch. Native pause tint and prompts then cover every entity.
void BeforeHUD()
{
    if (PhoenixRoute::selected)
    {
        PhoenixArcade::resolveStroke();
        return;
    }
    if (Egg::active)
    {
        if (!live || failed || !g_swapChainValid || !Egg::scene.effectsPending) return;
        try
        {
            AddBarrier(g_backBuffer, RenderTextureLayout::COLOR_WRITE);
            FlushBarriers();
            Egg::scene.finishPlayerEffects(*current,Egg::fight);
            g_dirtyStates=DirtyStates(true);
        }
        catch (const std::exception &e)
        {
            LOGFN("Egg Dragoon player effects error {}",e.what());
            failed=true;
        }
        return;
    }
    if (!live || failed || !prepared || composited || !g_swapChainValid)
        return;
    try
    {
        AddBarrier(g_backBuffer, RenderTextureLayout::COLOR_WRITE);
        FlushBarriers();
        ++current->serial;
        drawScene(*current,*live,false);
        composited=true;
        g_dirtyStates=DirtyStates(true);
    }
    catch(const std::exception &e)
    {
        LOGFN("Titan graphics error {}",e.what());
        failed=true;
    }
}
void Render()
{
    if (PhoenixRoute::selected)
    {
        PhoenixArcade::resolveStroke();
        return;
    }
    if ((!live && !shieldWarmup) || failed || !g_swapChainValid)
        return;
    try
    {
        if (!current->ready)
            current->init();
        if (!Egg::scene.ready && ((live && Egg::active) || (shieldWarmup && DragoonRoute::selected)))
            Egg::scene.open(*current);
        if (live && !Egg::active && !composited && !menu)
        {
            ++current->serial;
            drawScene(*current, *live, false);
        }
        if (live && Egg::active && Egg::scene.effectsPending)
            Egg::scene.finishPlayerEffects(*current,Egg::fight);
        Egg::pendingWorld = prepared = composited = false;
        g_dirtyStates.renderTargetAndDepthStencil = true;
    }
    catch (const std::exception &e)
    {
        LOGFN("Titan graphics error {}", e.what());
        failed = true;
    }
}
} // namespace TitanNative
using namespace std;
namespace TitanNative
{
static V nativeEmitterWorld = v();
static V renderedChest = v();
static bool chestValid = false;
static float handoffPose(const Battle &b)
{
    return b.arriving ? ease(b.t / 37.f) : 1.f;
}
static bool hasNativeEmitter = false;
static float emitterScale = 1;
static uint32_t saved[0x400];
static uint32_t savedPixelView[16], savedPixelEye[8];
static bool pixelViewChanged = false;
static bool changed = false;
static bool lowerShell = false;
static float lowerOffset = 0.f;
// The shield can submit as few as one rock when its original level camera
// looks away. Reuse that material and geometry for the entire field in this
// pass, before the game's depth-of-field, pause filter and menus.
bool NextStageRock()
{
    if (!changed || !live || !prepared || !rockDraws || rockDraws >= rocksForFrame.size())
        return false;
    M world=rocksForFrame[rockDraws++].world*toStage();
    uint32_t rows[16];
    memcpy(rows, &world, sizeof(rows));
    for (int slot : {8,20})
        for (int i=0;i<16;i++)
            g_vertexShaderConstants[4*slot+i] = ByteSwap32(rows[i]);
    g_dirtyStates.vertexShaderConstants=true;
    return true;
}
bool MirrorShell()
{
    if (!lowerShell || !changed) return false;
    // Reflect the local Y row of both world matrices. Cross the transparent
    // rims so that the texture doesn't leave a dark belt around the sphere.
    for (int slot : {8, 20})
    {
        for (int i = 0; i < 3; ++i)
            g_vertexShaderConstants[4 * (slot + 1) + i] ^= ByteSwap32(0x80000000u);
        auto &y = g_vertexShaderConstants[4 * slot + 13];
        y = ByteSwap32(std::bit_cast<uint32_t>(std::bit_cast<float>(ByteSwap32(y)) + lowerOffset));
    }
    g_dirtyStates.vertexShaderConstants = true;
    return true;
}

void Restore()
{
    lowerShell = false;
    if (pixelViewChanged)
    {
        memcpy(g_pixelShaderConstants + 8 * 4, savedPixelView, sizeof(savedPixelView));
        memcpy(g_pixelShaderConstants + 22 * 4, savedPixelEye, sizeof(savedPixelEye));
        g_dirtyStates.pixelShaderConstants = true;
        pixelViewChanged = false;
    }
    if (changed)
    {
        memcpy(g_vertexShaderConstants, saved, sizeof(saved));
        g_dirtyStates.vertexShaderConstants = true;
        changed = false;
    }
}
// Resolve the original skinned hip before either arena replaces the guest pose.
static void locateEmitter(Rig &rig, const auto &joints, V actor, M guestView, const auto &get)
{
    auto row = [&](int n) {
        return XMVectorSet(get(4*n),get(4*n+1),get(4*n+2),get(4*n+3));
    };
    M guestWorld(row(8),row(9),row(10),row(11));
    int k = 28;
    for (auto j : joints)
    {
        if (j == 2)
        {
            M posed = XMMatrixTranspose(M(row(k),row(k+1),row(k+2),XMVectorSet(0,0,0,1)));
            V local = (XMMatrixInverse(nullptr,rig.inv[j]) * posed).r[3];
            V pivot = XMVector3TransformNormal(local,guestWorld * guestView);
            float orbit = ease((-XMVectorGetZ(actor)-7.f)/6.f);
            emitterScale = 1.f/(1.f + orbit);
            V anchor = XMVectorSetW(actor,0) + pivot * (1.05f + .95f*orbit);
            nativeEmitterWorld = XMVector3TransformCoord(anchor, XMMatrixInverse(nullptr,guestView));
            hasNativeEmitter = true;
            break;
        }
        k += 3;
    }
}

static bool lavaCinders(const uint8_t *vertices, unsigned count)
{
    return count >= 192 && vertices[21] >= 120 && vertices[22] * 3 < vertices[21] &&
           vertices[22] * 7 > vertices[21] && vertices[23] * 3 < vertices[22] && vertices[23] > 0;
}

static M emitterView(M guestView, V center, V anchor, float spread, float glide, float t, float fovScale)
{
    float wobble = .033f * sinf(t * 7.f + fovScale);
    return guestView * tr(-center) * scale(spread) * rot(0, 0, glide * wobble) * tr(anchor);
}

static float emitterRadius(float t, float boost, int dead, float size)
{
    float radius = 1.f + .043f * sinf(t * 8.7f) + .07f * boost;
    radius *= size;
    if (dead)
    {
        radius *= 1.f - ease((dead - 1.f) / 16.f);
        if (radius < .11f)
            return 0;
    }
    return radius;
}

static float emitterRadius(const Battle &b, float projection)
{
    return emitterRadius(b.t/60.f,b.boost,0,projection*(1.f-.1667f*b.burstPull()));
}
bool Bind(unsigned count, const uint8_t *vertices, unsigned stride, unsigned verticesInBatch)
{
    // The guest also uses projected 28-byte immediate quads for text,
    // loading images and menu prompts. Scene particles are drawn into the
    // offscreen stage target. Never consume the final UI pass as particles.
    if (vertices && g_renderTarget == g_backBuffer)
        return false;
    const bool phoenix = PhoenixArcade::visible() && PhoenixArcade::ready && !PhoenixArcade::renderError;
    auto get = [](int j) { return std::bit_cast<float>(ByteSwap32(g_vertexShaderConstants[j])); };
    auto perspective = [&] {
        return fabsf(get(11) + 1) <= .001f && fabsf(get(15)) <= .001f && get(5) >= .5f && get(5) <= 5.f;
    };
    // The host archive can issue a perspective frame before step() has
    // finished loading the Phoenix bank. Leave loading and CSD draws alone.
    if (PhoenixRoute::selected && !phoenix)
        return PhoenixRoute::awaitingScene && ArcadeMusic::superGaia.load() && perspective();
    const bool ranking = !fighting && TitanOnResults();
    if ((!fighting && !ranking && !phoenix) || !current || !current->ready || failed || !perspective())
        return false;
    M guestView{};
    for (int i = 0; i < 4; i++)
        guestView.r[i] = XMVectorSet(get(16 + 4 * i), get(17 + 4 * i), get(18 + 4 * i), get(19 + 4 * i));
    const bool dragoon=fighting && Egg::active && !Egg::drawingPlayer;
    if (dragoon && (count || !vertices || stride!=28 || verticesInBatch<4 ||
                    !composited || !Egg::stageTarget()))
        return Egg::queueWorld();
    static std::uint64_t waitingUntil = 0;
    if (!ranking)
        waitingUntil = 0;
    auto put = [](int n, M m, int rows = 4) {
        uint32_t a[16];
        memcpy(a, &m, 64);
        for (int i = 0; i < rows * 4; i++)
            g_vertexShaderConstants[4 * n + i] = ByteSwap32(a[i]);
    };
    if (phoenix && !PhoenixArcade::drawingPlayer)
    {
        // Preserve just the original Super Sonic particles. These packets
        // follow the opaque pass and carry their own blend state and textures.
        auto &stage = *PhoenixArcade::runtime;
        if (!count && composited && stage.emitterSize > 0 && hasNativeEmitter &&
            vertices && stride == 28 && verticesInBatch >= 4 &&
            Phoenix::playerAuraBatch(verticesInBatch, vertices[21], vertices[22], vertices[23]) &&
            PhoenixArcade::stageTarget() && g_pipelineState.colorWriteEnable &&
            !lavaCinders(vertices, verticesInBatch))
        {
            auto point = [&](unsigned i) {
                auto component = [&](unsigned n) {
                    uint32_t bits;
                    memcpy(&bits, vertices + stride * i + 4 * n, sizeof(bits));
                    return std::bit_cast<float>(ByteSwap32(bits));
                };
                return v(component(0), component(1), component(2));
            };
            V relative = XMVector3TransformCoord(point(0), guestView);
            V anchor = XMVector3TransformCoord(nativeEmitterWorld, guestView);
            if (length3(relative - anchor) * emitterScale < 2.65f)
            {
                V center = v();
                for (unsigned i = 0; i < verticesInBatch; ++i)
                    center += point(i);
                center = XMVector3TransformCoord(center / float(verticesInBatch), guestView);
                M view = emitterView(guestView, center, stage.emitterChest, stage.emitterSize * emitterScale,
                                     1.f, stage.emitterTime, get(5));
                memcpy(saved, g_vertexShaderConstants, sizeof(saved));
                changed = true;
                put(0, stage.projection);
                put(4, view);
                put(16, view);
                g_dirtyStates.vertexShaderConstants = true;
                return false;
            }
        }
        if (!composited && PhoenixArcade::stageTarget() && g_pipelineState.zEnable &&
            g_pipelineState.colorWriteEnable)
            PhoenixArcade::pendingWorld = true;
        // MaintainPlayer has already retained the native pose and material
        // packets. Draw them once with the courtyard projection, including
        // on Results. The game's 2D rank and UI passes remain independent.
        return true;
    }
    if (count == 0 && (!vertices || stride != 28 || verticesInBatch < 4))
        return false;
    // Only cull the attack strips in the inner volume. Ambient storm columns
    // and high lava plumes can share their triangle counts with these strips.
    bool attackRemnant=count==584 || count==773 || count==460;
    if (count == 261 || count == 253 || count == 327)
    {
        V origin = v(get(44), get(45), get(46));
        attackRemnant = get(45)>215.f && hypotf(get(44),get(46)+1000.f)<1030.f &&
            (count!=327 || length3(XMVector3TransformCoord(origin,guestView))>95.f);
    }
    if (ranking && attackRemnant) return true;
    if (dragoon)
    {
        // The guest submits its world-space particles after the opaque
        // resolve. Only the local emitter belongs to the new stage.
        if (!hasNativeEmitter || Egg::fight.vanished() || Egg::fight.frozen() ||
            Egg::fight.whiteout()>=1.f) return true;
        // The local dot emitter submits 400–560 vertices at full density.
        // Keep the ambient batch limit for everything else.
        const bool dots=Egg::auraDots(vertices);
        if ((verticesInBatch>240 && !dots) || Egg::hasRetainedAura()) return true;
        auto pointAt=[&](unsigned i) {
            uint32_t words[3];
            memcpy(words,vertices+28*i,sizeof(words));
            return v(std::bit_cast<float>(ByteSwap32(words[0])),
                     std::bit_cast<float>(ByteSwap32(words[1])),
                     std::bit_cast<float>(ByteSwap32(words[2])));
        };
        if (int(vertices[23])>int(vertices[21])+28 ||
            length3(pointAt(0)-nativeEmitterWorld)*emitterScale>=2.65f) return true;
        const auto &scene=Egg::scene;
        const auto &hero=scene.hero;
        const auto &cam=scene.camera;
        const float projection=Egg::SceneScale*.049f;
        float radius=emitterRadius(hero,projection);
        if (hero.dead)
        {
            radius*=1.f-ease((hero.dead-1.f)/16.f);
            if (radius<.11f*projection) return true;
        }
        V center=v();
        for(unsigned i=0;i<verticesInBatch;++i) center+=pointAt(i);
        center=XMVector3TransformCoord(center/float(verticesInBatch),guestView);
        V torso=mix(current->sonic.pos("Hips"),current->sonic.pos("Spine1"),.73f);
        V anchor=XMVector3TransformCoord(torso,XMMatrixLookAtRH(cam.eye,cam.focus,cam.up));
        M view=emitterView(guestView,center,anchor,radius*emitterScale,1.f,hero.t/60.f,get(5));
        Egg::retainAura(vertices,verticesInBatch);
        memcpy(saved,g_vertexShaderConstants,sizeof(saved));
        changed=true;
        put(0,cam.projection);
        put(4,view);
        put(16,view);
        g_dirtyStates.vertexShaderConstants=true;
        return false;
    }
    // The skinned stage shaders also use eye position and direction in c178
    // and c179 for their rim lighting. Leaving the shield camera there makes
    // a rear approach light up the entire boss. Preserve the material flags.
    auto cameraLighting = [&](const M &camera) {
        V original = v(get(712),get(713),get(714));
        if (length3(XMVector3TransformCoord(original, guestView)) > .5f)
            return;
        M inverse = XMMatrixInverse(nullptr, camera);
        M pair(XMVectorSetW(inverse.r[3],get(715)),XMVectorSetW(-inverse.r[2],get(719)),v(),v());
        put(178,pair,2);
        // Only these matched skinned draws carry the same view and eye in the
        // pixel stage. Keep the old constant banks intact for the following draw.
        auto pixelView = g_pixelShaderConstants + 8 * 4;
        auto pixelEye = g_pixelShaderConstants + 22 * 4;
        if (!memcmp(pixelView,saved + 4 * 4,sizeof(savedPixelView)) &&
            !memcmp(pixelEye,saved + 178 * 4,sizeof(savedPixelEye)))
        {
            memcpy(savedPixelView,pixelView,sizeof(savedPixelView));
            memcpy(savedPixelEye,pixelEye,sizeof(savedPixelEye));
            uint32_t lighting[16];
            memcpy(lighting,&camera,64);
            for(size_t i=0;i<sizeof(savedPixelView)/4;i++) pixelView[i]=ByteSwap32(lighting[i]);
            memcpy(pixelEye,g_vertexShaderConstants + 178 * 4,sizeof(savedPixelEye));
            g_dirtyStates.pixelShaderConstants = true;
            pixelViewChanged = true;
        }
    };
    if (Egg::drawingPlayer)
    {
        // The translated Super Sonic vertex shader applies reverse Z.
        // The stage uses a reversed projection only for its own shaders.
        const auto &cam=Egg::scene.camera;
        const M view=XMMatrixLookAtRH(cam.eye,cam.focus,cam.up);
        const V root=current->sonic.pos("Hips");
        M basis=XMMatrixInverse(nullptr,view);
        basis.r[3]=XMVectorSet(0,0,0,1);
        memcpy(saved,g_vertexShaderConstants,sizeof(saved));
        changed=true;
        put(0,cam.projection);
        put(4,view);
        put(8,tr(root));
        put(12,basis);
        put(16,view);
        put(20,tr(root));
        auto bindPose=[&](Rig &rig, auto &joints, bool boss) {
            if (boss) return;
            int row=28;
            for (unsigned j : joints)
            {
                put(row,XMMatrixTranspose(rig.inv[j]*rig.world[j]*tr(-root)),3);
                row+=3;
            }
            if (row<=178) cameraLighting(view);
        };
        switch (count)
        {
#include "titan_parts.h"
        }
        g_dirtyStates.vertexShaderConstants=true;
        return false;
    }
    if (PhoenixArcade::drawingPlayer)
    {
        auto &stage=*PhoenixArcade::runtime;
        memcpy(saved,g_vertexShaderConstants,sizeof(saved));
        changed=true;
        if (count == 2824 && !PhoenixArcade::holdResults)
        {
            auto bindPose = [&](Rig &rig, auto &joints, bool boss) {
                if (!boss)
                    locateEmitter(rig, joints, XMVector3TransformCoord(v(get(44),get(45),get(46)),guestView),
                                  guestView, get);
            };
            switch (count)
            {
#include "titan_parts.h"
            }
        }
        M inv=XMMatrixInverse(nullptr,stage.camera);
        inv.r[3]=XMVectorSet(0,0,0,1);
        put(0,stage.projection);
        put(4,stage.camera);
        put(8,tr(stage.player));
        put(12,inv);
        put(16,stage.camera);
        put(20,tr(stage.player));
        auto bindPose=[&](Rig &rig,auto &joints,bool boss){
            if (boss) return;
            int row=28;
            for (unsigned joint : joints)
            {
                put(row,XMMatrixTranspose(rig.inv[joint]*rig.world[joint]*tr(-stage.player)),3);
                row+=3;
            }
            if (row<=178)cameraLighting(stage.camera);
        };
        switch (count)
        {
#include "titan_parts.h"
        }
        g_dirtyStates.vertexShaderConstants=true;
        return false;
    }
    if (ranking)
    {
        // Keep the host Results actor and CSD. The shield director's
        // terrain must not appear behind the player on the Dragoon route.
        const bool rankArena=DragoonRoute::selected && DragoonRoute::clearTicks>=0 &&
                             Egg::scene.ready && Egg::stageTarget();
        if (rankArena && g_pipelineState.zEnable && g_pipelineState.colorWriteEnable)
            Egg::pendingRank=true;
        switch (count)
        {
        case 0: case 8984: case 1456: case 315: case 934:
        case 1061: case 6946: case 553: case 1135: case 844: case 1291:
        case 584: case 773: case 460:
            return true;
        }
        bool hidden = false, player = false;
        auto bindPose = [&](Rig &, auto &, bool boss) {
            hidden = boss && fabsf(get(46) + 1000) <= 2;
            // Terrain shares the 327 strip. Only the nearby player has
            // all twelve skinned draws at the same actor origin.
            if (!boss && get(45) >= 0.f)
                player = length3(XMVector3TransformCoord(v(get(44),get(45),get(46)),guestView)) < 95.f;
        };
        switch (count)
        {
#include "titan_parts.h"
        }
        if (hidden || (rankArena && !player))
            return true;

        // A shield hit can leave the idle pose blinking under the white
        // fade. The first skin matrix of every strip travels with the
        // native Results entrance, which begins about 20 units away.
        // Release all strips together once it arrives. A skipped entrance
        // must still reveal the player on the rank screen.
        if (player)
        {
            const auto now = titanMillis();
            if (!waitingUntil)
                waitingUntil = now + 1700;
            if (now < waitingUntil)
            {
                if (length3(v(get(115),get(119),get(123))) < 4.f)
                    return true;
                waitingUntil = now;
            }
        }

        // The last head leaves the 70-degree shield orbit in control.
        // Use the practice Results camera, measured relative to the actor
        // root. Its animated entry, celebration and exit live in the skin
        // palette and must never drag the camera along with them.
        const float aspect = get(5) / get(0);
        if (!(aspect > 0.f && isfinite(aspect)))
            return false;
        const float fov = AdjustFieldOfView(XM_PIDIV4, aspect);
        static const M closeView = XMMatrixLookToRH(v(.3882f,.3713f,2.9246f),
            v(.1576f,.16535f,-.97357f), v(0,1,0));
        // Keep the backdrop fixed at the approach end of the arena, looking
        // out to the sky, even while the old orbit controller turns.
        static const M mark = XMMatrixRotationY(XM_PI) * tr(v(0,394,1475));
        static const M view = XMMatrixInverse(nullptr,mark) * closeView;
        memcpy(saved, g_vertexShaderConstants, sizeof(saved));
        changed = true;
        put(0, XMMatrixPerspectiveFovRH(fov,aspect,.1f,10000.f));
        put(4, view);
        put(16, view);
        static const M basis = XMMatrixTranspose(M(view.r[0],view.r[1],view.r[2],XMVectorSet(0,0,0,1)));
        put(12, basis);
        if (player)
        {
            put(8, mark);
            put(20, mark);
            cameraLighting(view);
        }
        g_dirtyStates.vertexShaderConstants = true;
        return false;
    }
    if (live->approach == 0)
    {
        live->enter(XMMatrixInverse(nullptr, guestView));
        live->shieldFov=XMConvertToDegrees(2.f*atanf(1.f/get(5)));
    }
    if (!prepared)
    {
        chestValid = false;
        drawScene(*current, *live, true);
        prepared = true;
    }
    // Shield, tethers, head meshes and the effects of any projectile still in flight.
    const int collapse = live->shellTicks();
    const bool event = live->win>=EventStart && current->hasEnding;
    // Discard the approach field and inactive native projectiles at handoff.
    const int clearTicks = live->clearTicks();
    const bool titanField = !live->arriving || live->t >= clearTicks;
    if (titanField &&
        (count == 1456 || count == 315 || (count == 934 && rockDraws >= rocksForFrame.size())))
        return true;
    if (count == 8984 && (!live->arriving || live->t >= collapse))
        return true;
    // Head strips, neck segments, root and attachments have different local
    // origins. Contract them as one assembly in the original sphere space.
    const bool hydra = count==1061 || count==6946 || count==553 || count==1135 ||
                       count==844 || count==1291;
    // A boost through the final head can leave rays, a blast and charge cards
    // on screen. The collision ends immediately. Retire their visual draws
    // over the first quarter second, independently of the background storm.
    const float remnant=live->arriving ? 1.f-ease(live->t/15.f) : 0.f;
    if(attackRemnant && remnant<.005f)return true;
    const float glide=live->arriving?ease(float(live->t)/max(1,live->approach)):1.f;
    const float phase=live->arriving?float(live->t)/max(1,collapse):1.f;
    const float liftShell=ease(phase/.54f);
    const float bodyScale=(1-.52f*liftShell-.48f*ease((phase-.16f)/.84f)) *
                          (1-ease((phase-.035f)/.59f));
    if(hydra && bodyScale<.003f) return true;
    auto retract = [&]() {
        return tr(v(0,0,1000))*scale(bodyScale)*tr(v(0,520*liftShell,-1000));
    };
    if (!count)
    {
        // Native stage particles are already batched in world space. Keep their texture,
        // colors, falloff, blend state and depth testing. Only realign the local emitter.
        auto attr = [&](int n) {
            uint32_t w;
            memcpy(&w, vertices + 4 * n, 4);
            return std::bit_cast<float>(ByteSwap32(w));
        };
        V pt = v(attr(0), attr(1), attr(2));
        V relative = XMVector3TransformCoord(pt, guestView);
        M view = stageView;
        // The shield camera keeps orbiting even when the actor is culled.
        // Reproject the hip into this particle batch's view, so a retained
        // player draw cannot leave the aura behind at the old camera depth.
        V nativeAnchor = hasNativeEmitter ? XMVector3TransformCoord(nativeEmitterWorld, guestView)
                                          : v(0, -.94f, -6);
        const bool closeEmitter=length3(relative-nativeAnchor)*emitterScale < 2.65f;
        if(event && closeEmitter) return true;
        // In the last homing hit the shield's blue speed burst and white
        // impact stars can be emitted at the very same point as the gold
        // aura. Compare RGB only for these local batches, never the scenery.
        const bool charge=closeEmitter && int(vertices[23])>int(vertices[21])+28;
        const bool dispersed=verticesInBatch>240 && !live->special;
        auto retireBatch=[&]() {
            V center=v();
            for(unsigned i=0;i<verticesInBatch;i++)
                center+=v(attr(7*i),attr(7*i+1),attr(7*i+2));
            center/=float(verticesInBatch);
            return tr(-center)*scale(remnant)*tr(center)*stageView;
        };
        // The airborne lava flecks are large moving orange quad streams.
        // Their first vertex can cross either the near-effect cutoff or the
        // barrier volume. Preserve the native motion in camera-relative space.
        const bool cinders = lavaCinders(vertices, verticesInBatch);
        if (cinders)
            view=guestView;
        else if (charge)
        {
            if(remnant<.005f)return true;
            view=retireBatch();
        }
        else if (closeEmitter && verticesInBatch>=4 && (!dispersed || glide<.99f))
        {
            // Use the centre of the live emitter batch, not the original
            // guest hip. The particle pivot drifts as the guest camera orbits.
            V center = v();
            for (unsigned i=0;i<verticesInBatch;i++)
                center += v(attr(7*i),attr(7*i+1),attr(7*i+2));
            center = XMVector3TransformCoord(center/float(verticesInBatch),guestView);
            V torso = mix(current->sonic.pos("Hips"), current->sonic.pos("Spine1"), .73f);
            V here = XMVector3TransformCoord(XMVector3TransformCoord(torso, toStage()), stageView);
            float t = live->t / 60.f;
            float radius = emitterRadius(t, live->boost, live->dead, actorProjection * (1.f - .1667f * live->burstPull()));
            if (!radius) return true;
            // On tick zero this is the unmodified guest matrix. The large
            // peripheral batches gather at the chest before retiring. Retain
            // actual depth and aim as well as the native particle distribution.
            float spread=std::lerp(1.f,radius*emitterScale,glide);
            if(dispersed) spread*=1-ease(glide);
            if(spread<.012f)return true;
            // Follow the rendered chest even while the shield camera is
            // still far from its destination. Only the *spread* follows the
            // long glide. Preserve the initial per-batch offset for continuity.
            const float pose = handoffPose(*live);
            V pivot = chestValid ? renderedChest : mix(nativeAnchor,here,pose);
            V anchor = pivot + (center-nativeAnchor)*(1.f-pose);
            view=emitterView(guestView,center,anchor,spread,glide,t,get(5));
        }
        else if (length3(relative) < 180.f)
        {
            if(remnant<.005f || closeEmitter)return true;
            view=retireBatch();
        }
        else
        {
            // Lightning is violet too. The wall storm is several thousand units
            // from the eye. Keep it (and the falling embers) out of the shield
            // emitter filter, using the extent of the entire batch.
            float radial=FLT_MAX,low=FLT_MAX,high=-FLT_MAX;
            for(unsigned i=0;i<verticesInBatch;++i)
            {
                float x=attr(7*i),y=attr(7*i+1),z=attr(7*i+2)+1000.f;
                radial=min(radial,x*x+z*z);
                low=min(low,y);high=max(high,y);
            }
            if(high>215.f && radial<1055.f*1055.f)
            {
                // Retain the attachment glows until their own neck retracts.
                if(high-low>400.f || radial<310.f*310.f)
                {
                    if(remnant<.005f)return true;
                    view=retireBatch();
                }
                else
                {
                    if(bodyScale<.003f)return true;
                    view=retract()*stageView;
                }
            }
        }
        memcpy(saved, g_vertexShaderConstants, sizeof(saved));
        changed = true;
        put(0, stageProj);
        put(4, view);
        put(16, view);
        g_dirtyStates.vertexShaderConstants = true;
        return false;
    }
    auto bindPose = [&](Rig &rig, auto &joints, bool boss) {
        if (boss && fabsf(get(46) + 1000) > 2)
            return;
        // The stage also has a 327-index lava mesh. Only bind the player's palette
        // to skinned meshes within the original follow camera's near field.
        if (!boss)
        {
            V actor = XMVector3TransformCoord(v(get(44), get(45), get(46)), guestView);
            if (length3(actor) > 95.f || get(45) < 0.f)
                return;
            // The approach and orbit have different effect sizes and local up
            // axes. Recover the actual emitter pivot from the source hip palette
            // before we replace it with the free-flight pose.
            if (count == 2824)
            {
                locateEmitter(rig, joints, actor, guestView, get);
            }
        }
        V origin = boss ? v(0, 0, -1000) : XMVector3TransformCoord(event ? current->sonic.pos("Hips") : live->pos, toStage());
        M offset = toStage() * tr(-origin);
        M lightingView = stageView;
        if (!boss && live->arriving)
        {
            // Match the outgoing shader on entry, then carry the light around
            // Sonic with the camera. Interpolate eye position relative to the
            // actor so a fast forward glide cannot send the light through him.
            M src=XMMatrixInverse(nullptr,guestView), dst=XMMatrixInverse(nullptr,stageView);
            V a=XMQuaternionNormalize(XMQuaternionRotationMatrix(src));
            V b=XMQuaternionNormalize(XMQuaternionRotationMatrix(dst));
            M camera=XMMatrixRotationQuaternion(XMQuaternionSlerp(a,b,glide));
            V pivot=v(get(44),get(45),get(46));
            camera.r[3]=XMVectorSetW(origin+mix(src.r[3]-pivot,dst.r[3]-origin,glide),1.f);
            lightingView=XMMatrixInverse(nullptr,camera);
        }
        if (boss && !event)
        {
            V focus = XMVector3TransformCoord(live->eye, toStage());
            M spin = tr(-focus) * rot(0, -live->facing, 0) * tr(focus);
            M camera = XMMatrixInverse(nullptr, spin) * stageView;
            lightingView = camera;
            offset = toStage() * spin * tr(-origin);
            put(4, camera);
            put(16, camera);
            M inv = XMMatrixInverse(nullptr, camera);
            inv.r[3] = XMVectorSet(0, 0, 0, 1);
            put(12, inv);
        }
        // Blend the actual pose from the shield camera in player space. Rotations are
        // interpolated as quaternions so that the hands and feet retain their size.
        float blend = boss ? 1.f : handoffPose(*live);
        auto readRow = [&](int row) {
            return XMVectorSet(get(4 * row), get(4 * row + 1), get(4 * row + 2), get(4 * row + 3));
        };
        M follow = XMMatrixIdentity();
        if (blend < 1)
        {
            follow = M(readRow(8), readRow(9), readRow(10), readRow(11)) * guestView;
            // Preserve the source camera-relative origin for the entire skin.
            // The new draw origin is the interpolated flight point.
            V offsetInView=XMVector3TransformCoord(origin,stageView);
            follow.r[3]=XMVectorSetW(follow.r[3]-offsetInView,1.f);
            M basis = XMMatrixInverse(nullptr, stageView);
            basis.r[3] = XMVectorSet(0, 0, 0, 1);
            follow = follow * basis;
        }
        put(8, tr(origin));
        put(20, tr(origin));
        // Each guest palette contains skin matrices about the bind origin.
        // Recover actual joint pivots before rotating. Blending the translation
        // of the skin matrix directly sends both gloves through the legs.
        constexpr int N = sizeof(joints) / sizeof(*joints);
        M source[N], goal[N], blended[N];
        int lane[256];
        if (blend < 1)
        {
            std::fill_n(lane,rig.N,-1);
            for (int k=0;k<N;++k)
            {
                const int i=28+k*3, j=joints[k];
                lane[j]=k;
                M oldSkin = XMMatrixTranspose(M(readRow(i),readRow(i+1),readRow(i+2),XMVectorSet(0,0,0,1)));
                source[k]=XMMatrixInverse(nullptr,rig.inv[j])*oldSkin*follow;
                goal[k]=rig.world[j]*offset;
            }
            auto interpolate = [&](const M &a, const M &b) {
                V s0,q0,p0,s1,q1,p1;
                if (!XMMatrixDecompose(&s0,&q0,&p0,a) || !XMMatrixDecompose(&s1,&q1,&p1,b))
                    return blend < .5f ? a : b;
                return XMMatrixScalingFromVector(mix(s0,s1,blend)) *
                       XMMatrixRotationQuaternion(XMQuaternionSlerp(XMQuaternionNormalize(q0),
                            XMQuaternionNormalize(q1),blend)) * tr(mix(p0,p1,blend));
            };
            // The two glove strips include their whole finger chains in
            // arbitrary order. Traverse the rig in parent order. A cuff follows
            // its forearm and each knuckle stays in its moving hand's frame.
            for (int j=0;j<rig.N;++j)
            {
                const int k=lane[j];
                if (k<0) continue;
                const int parent=rig.parent[j];
                const int p=parent>=0 && parent<j ? lane[parent] : -1;
                if (p>=0 && ((j>=50 && j<=66) || (j>=71 && j<=87)))
                    blended[k]=interpolate(source[k]*XMMatrixInverse(nullptr,source[p]),
                                          goal[k]*XMMatrixInverse(nullptr,goal[p]))*blended[p];
                else
                    blended[k]=interpolate(source[k],goal[k]);
            }
        }
        int i = 28;
        V hip = v(), spine = v();
        for (int k=0;k<N;++k)
        {
            const int j=joints[k];
            M joint=blend<1 ? blended[k] : rig.world[j]*offset;
            if (count==2824 && j==2) hip=joint.r[3];
            if (count==2824 && j==4) spine=joint.r[3];
            put(i,XMMatrixTranspose(rig.inv[j]*joint),3);
            i += 3;
        }
        if (count==2824)
        {
            renderedChest = XMVector3TransformCoord(mix(hip,spine,.73f)+origin,stageView);
            chestValid = true;
        }
        if (i <= 178)
            cameraLighting(lightingView);
    };
    memcpy(saved, g_vertexShaderConstants, sizeof(saved));
    changed = true;
    put(0, stageProj);
    put(4, stageView);
    put(16, stageView);
    M inv = XMMatrixInverse(nullptr, stageView);
    inv.r[3] = XMVectorSet(0, 0, 0, 1);
    put(12, inv);
    // Move the approach rocks to the sides as the shell retracts. The camera can
    // travel through the older rock field if the practice entry was early.
    if(attackRemnant)
    {
        M world;
        for(int j=0;j<4;++j){
            int k=32+4*j;
            world.r[j]=XMVectorSet(get(k),get(k+1),get(k+2),get(k+3));
        }
        world=scale(remnant)*world;
        put(8,world);
        put(20,world);
        g_dirtyStates.vertexShaderConstants = true;
        return false;
    }
    if(hydra)
    {
        M world;
        for(int j=0;j<4;++j){
            int k=32+4*j;
            world.r[j]=XMVectorSet(get(k),get(k+1),get(k+2),get(k+3));
        }
        world=world*retract();
        put(8,world);
        put(20,world);
    }
    if (titanField && count == 934)
    {
        M world = rocksForFrame[rockDraws++].world * toStage();
        put(8, world);
        put(20, world);
    }
    else if ((count == 934 || count == 1456 || count == 315) && live->arriving && live->approach > 0)
    {
        M rock;
        for (int j = 0; j < 4; j++)
            rock.r[j] = XMVectorSet(get(32 + 4 * j), get(33 + 4 * j), get(34 + 4 * j), get(35 + 4 * j));
        V start = XMVector3TransformCoord(live->from, toStage());
        V line = XMVector3TransformCoord(live->approachEnd, toStage()) - start;
        V path = rock.r[3] - start;
        V lateral = path - line * sat(dot3(path, line) / max(.0001f, dot3(line, line)));
        float radius = length3(rock.r[0]) * (count == 934 ? 3.6f : 7.f) + 36.f;
        float shift = max(0.f, radius - length3(lateral));
        if (shift > 0)
        {
            float time = ease(live->t / float(clamp(live->approach / 6, 6, 17)));
            V out = length3(lateral) < .01f ? v(1, 0, 0) : unit(lateral);
            rock.r[3] += XMVectorSetW(out, 0) * shift * time;
        }
        // Scale in local space to retain each rock's own pivot as it clears.
        rock = scale(1.f - ease(float(live->t) / clearTicks)) * rock;
        put(8, rock);
        put(20, rock);
    }
    if (count == 8984)
    {
        // Lift the equator off the lava while reducing the radius, then
        // close the complete sphere into the central eye. Its top never rises.
        float u = live->t / float(collapse);
        float lift = ease(u / .54f);
        float close = ease((u - .16f) / .84f);
        float size = 1.f - .52f * lift - .48f * close;
        // In the shield mesh, alpha ramps from 0 to .404 over the lowest
        // 49 of 1000 units and settles at .588. Cross-fade the outer rows
        // over 78 units while keeping the top and bottom at the same poles.
        float overlap = 39.f * ease(u / .14f);
        float r = max(.001f, size);
        lowerOffset = 2 * overlap * r;
        M shell = XMMatrixScaling(r, r * (1 + .001f * overlap), r)
                * tr(v(0, 520 * lift - .5f * lowerOffset, -1000));
        lowerShell = lift > 0;
        put(8, shell);
        put(20, shell);
    }
    switch (count)
    {
#include "titan_parts.h"
    }
    g_dirtyStates.vertexShaderConstants = true;
    return false;
}
#include "titan_actor.inl"
#include "dragoon_stage.inl"
#include "phoenix_stage.inl"
} // namespace TitanNative
bool TitanFadeActive() { return TitanNative::blockPause.load(); }
bool TitanFinishing() { return TitanNative::finishing.load(); }
bool TitanMenuActive()
{
    return TitanNative::menu.load();
}
bool TitanSharedGauge()
{
    return TitanNative::sharedGauge.load();
}
bool TitanAborted()
{
    return TitanNative::abandon.load();
}
void TitanMenuVisibility(bool show)
{
    TitanNative::menu = show || TitanNative::leaving.load();
}
void TitanAbandonStage()
{
    // Keep ownership through the native exit fade. The confirmation is
    // still painted over this stage until the loading transition.
    TitanNative::leaving = true;
    TitanNative::menu = true;
}
void TitanUpdateExit(bool loading, const void *scene)
{
    // Only compare identities here. The outgoing object can already be
    // destroyed by the time the loading thread presents the next document.
    static const void *outgoing = nullptr;
    static bool wiping = false;
    if (!TitanNative::leaving.load())
    {
        outgoing = scene;
        wiping = false;
        return;
    }
    wiping |= loading;
    if (wiping && (!loading || !scene || scene != outgoing))
    {
        TitanNative::abandon = true;
        TitanNative::leaving = false;
        wiping = false;
    }
}
void TitanRestartCheckpoint()
{
    TitanNative::retryRequested = true;
}
void TitanShieldHUD()
{
    TitanNative::shieldUpdate = true;
}
extern "C" void TitanShieldGauge(float fill)
{
    if (std::isfinite(fill) && fill >= 0.f && fill <= 100.f)
    {
        TitanNative::shieldGaugeBeforeEntry = fill;
        TitanNative::shieldUpdate = true;
    }
}
extern "C" float TitanGauge()
{
    return TitanNative::gauge.load();
}

bool StepBattle(bool start, unsigned (*poll)(float *, float *, float *, float *), float volume)
{
    using namespace TitanNative;
    static Battle b;
    Audio *audio = &stageAudio;
    static ofstream log;
    using Clock = chrono::steady_clock;
    static Clock::time_point last;
    static double acc = 0;
#ifdef _WIN32
    static bool firstDragoonFrame = false;
#endif
    static unsigned old = 0, taps = 0;
    if (!start && !fighting)
        return false;
    g_readyForCommands.wait(false);
    if (PhoenixRoute::selected || PhoenixArcade::active)
        return PhoenixArcade::step(start, poll, volume);
    if (start)
    {
        if (!current)
            current = new View;
        clearPlayerDraws();
        #ifdef UNLEASHED_RECOMP_IOS
        log.open(GetUserPath() / "last-combat.log", ios::trunc);
#else
        log.open("SoloGaia/last-combat.log", ios::trunc);
#endif
        log << titanMillis() << " live begin" << endl;
        audio->open(volume);
        b.pose = [](Battle &state) {
            if (current->ready)
                poseBoss(current->boss, state);
        };
        b.reset(*audio);
        Egg::active = DragoonRoute::selected;
#ifdef _WIN32
        firstDragoonFrame = Egg::active && Config::FPS == 60;
#endif
        if (Egg::active)
            Egg::start(b, *audio);
        else
            audio->play("collapse", .38f);
        last = Clock::now();
        old = taps = 0;
        acc = 0;
        menu = false;
        leaving = abandon = false;
        resultFadeStart = 0;
        dragoonAwaitingRank = false;
        blockPause = false;
        finishing = false;
        b.shieldHP = shieldGaugeBeforeEntry.exchange(100.f);
        gauge = Egg::active ? 100.f : b.shieldHP;
        retryRequested = false;
        log << "shield gauge " << b.shieldHP << endl;
        sharedGauge = false;
        hasNativeEmitter = chestValid = false;
        emitterScale = 1;
        Egg::pendingRank = false;
        Egg::rankEpoch = 0;
        Egg::rankTarget = nullptr;
        Egg::pendingWorld = paused = prepared = composited = failed = false;
        live = &b;
        fighting = true;
    }
    const int releaseAt = current->hasEnding ? WinRelease : EventStart;
    if (b.win > releaseAt || failed || abandon)
    {
        dragoonAwaitingRank = Egg::active && b.win && !failed && !abandon;
        resultFadeStart = b.win ? titanMillis() : 0;
        blockPause = false;
        finishing = false;
        leaving = false;
        abandon = failed || abandon.load();
        gauge = -1;
        sharedGauge = false;
        menu = false;
        live = nullptr;
        fighting = false;
        Egg::active = false;
        audio->clear();
        log << titanMillis() << " live end " << !failed << endl;
        log.close();
        return false;
    }
    float x = 0, y = 0, rx = 0, ry = 0;
    unsigned buttons = poll(&x, &y, &rx, &ry);
    taps |= buttons & ~old;
    old = buttons;
    bool suspended = menu || (buttons & 128) || (Egg::active && App::s_isLoading);
    if (!suspended && retryRequested.exchange(false))
    {
        b.requestRetry();
        taps = 0;
        acc = 0;
        last = Clock::now();
        log << titanMillis() << " restart Titan checkpoint" << endl;
    }
    if (suspended != paused)
    {
        paused = suspended;
        log << titanMillis() << " pause " << paused << endl;
    }
    if (paused)
        taps = 0;
    auto now = Clock::now();
    const double elapsed = min(.1, chrono::duration<double>(now - last).count());
    acc += elapsed;
    last = now;
    // Wait for the shield camera transform before consuming any combat inputs.
    if (paused || b.approach == 0 || (Egg::active && !Egg::scene.ready))
    {
        taps = 0;
        acc = 0;
    }
#ifdef _WIN32
    // The opening update includes setup and runs before the first swap.
    // Once the camera is ready, give the first visible pose its one period
    // at the 60 Hz cap. Subsequent updates use the elapsed clock unchanged.
    else if (firstDragoonFrame && !start)
    {
        firstDragoonFrame = false;
        acc = Dragoon::StepWindow::Tick;
    }
#endif
    // Retain ordered press edges across polls faster than the 60 Hz
    // simulation. Holding a button still produces just one strike.
    if (taps & 3)
    {
        if (Egg::active)
            Egg::fight.record(taps);
        else
            b.recordStrikes(buttons, taps);
        taps &= ~3u;
    }
    const Dragoon::StepWindow window(Egg::active ? elapsed : 0.);
    double due = window.first();
    while (acc >= due)
    {
        due = window.next();
        if (Egg::active)
            Egg::advance(b,*audio,{buttons,taps,x,y,rx,ry},releaseAt);
        else
            b.advance(*audio, buttons, taps, x, y, rx, ry);
        if (b.win==EventStart && current->hasEnding)
        {
            audio->trigger(current->endingSound,.72f,0.f,false);
            log << titanMillis() << " M8_11_1 begin" << endl;
        }
        if (b.win >= releaseAt - 26 || b.dead >= FallTicks - 26 ||
            (b.retryFrame && b.retryFrame < ResetOut))
            audio->fadeOut();
        taps = 0;
        if (!b.boosting || b.stun || b.dead || b.retryFrame || b.win || b.special)
            audio->endBoost();
        acc -= Dragoon::StepWindow::Tick;
        if (Egg::active && b.win)
        {
            // A late frame can contain more than one 60 Hz tick. Do not
            // tick a cleared stage or post the handoff again during catch-up.
            acc=0;
            break;
        }
        if (!Egg::active && b.t % 120 == 0 && !b.retryFrame && !b.dead && !b.freeze && !b.win)
            log << titanMillis() << " t " << b.t << " hp " << b.hp << " boss " << b.boss << " kind "
                << b.kind << " range " << b.z << " contact " << b.contacts << "/" << b.swings << endl;
    }
    b.eventSubtick = b.win >= EventStart ? sat(float(acc * 60.0)) : 0.f;
    finishing = !b.boss;
    blockPause = b.retryFrame || b.dead || !b.boss;
    if (!paused)
        gauge = b.retryFrame >= ResetOut ? 100.f : Egg::active ? float(Egg::fight.health) : b.healthDisplay(gauge.load());
    sharedGauge = current->ready && current->hudImages.contains("mat_playscreen_en_005");
    audio->level = volume;
    audio->suspended = paused;
    return true;
}

void MixTitanAudio(float *buffer, unsigned frames, unsigned channels)
{
    using namespace TitanNative;
    if (PhoenixArcade::active && !menu && !leaving)
    {
        PhoenixArcade::runtime->audio.mix(buffer, frames, channels);
        return;
    }
    const bool playClips = fighting.load() && !menu.load() && !stageAudio.suspended.load();
    if (playClips || ArcadeMusic::superGaia.load() || TitanOnResults())
        stageAudio.mix(buffer, frames, channels, stageAudio.level.load(), playClips);
    if (PhoenixArcade::holdResults)
        PhoenixArcade::runtime->audio.fadeInResults(buffer, frames, channels);
}

bool TitanLiveActive()
{
    return TitanNative::fighting.load();
}
