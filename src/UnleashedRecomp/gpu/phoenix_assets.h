#pragma once
#include "phoenix_battle.h"
#include "titan_mix.h"
#include "titan_voice.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace Phoenix
{
using Key = std::string;
template <class T> using Library = std::map<Key, T, std::less<>>;
struct SkinVertex
{
    Vec position, normal;
    float u, v, lightU, lightV;
    uint8_t joints[4], weights[4];
};
struct SkinMatrix
{
    float row[3][4];
    Vec transform(Vec p) const
    {
        auto r = [&](int i) {
            auto a = row[i];
            return a[0] * p.x + a[1] * p.y + a[2] * p.z + a[3];
        };
        return {r(0), r(1), r(2)};
    }
};
static_assert(sizeof(SkinVertex) == 48 && sizeof(SkinMatrix) == 48);
struct Image
{
    uint32_t w, h;
    std::vector<uint32_t> pixels;
};
struct Part
{
    Key texture, normal, emission, lightmap;
    uint32_t slot;
    std::vector<SkinVertex> vertices;
    std::vector<uint16_t> indices;
};
// Indexed, pre-sampled casts of ui_boss_name/name_ev, motion 01_Anim.
struct CardVertex
{
    float x, y, u, v;
    uint32_t rgba;
};
struct CardQuad
{
    uint32_t sheet;
    CardVertex corner[4];
};
static_assert(sizeof(CardQuad) == 84);
// Position and influences only. Sonic renders through the guest strips.
struct SupportPoint
{
    Vec position;
    uint8_t joints[4], weights[4];
};
static_assert(sizeof(SupportPoint) == 20);
struct Data
{
    std::array<std::vector<CardQuad>, Fight::NameTime> nameCard;
    Library<Image> textures;
    Library<std::vector<Part>> meshes;
    ArenaCollision arena;
    std::vector<SupportPoint> support;
    struct Tower
    {
        Key whole;
        struct Piece
        {
            Key key;
            Vec pivot;
        };
        std::array<Piece, 15> pieces;
    };
    std::array<Tower, ArenaCollision::TowerCount> towers;
    std::vector<Vec> torches;
    std::streampos rigOffset;
    TitanMix::Bank audio;
    struct File : std::ifstream
    {
        explicit File(const std::filesystem::path &path) : std::ifstream(path, std::ios::binary)
        {
            exceptions(std::ios::badbit | std::ios::failbit);
        }
        unsigned number(unsigned limit)
        {
            uint32_t i;
            read(reinterpret_cast<char *>(&i), 4);
            if (i > limit)
                throw std::runtime_error("Invalid Phoenix asset count");
            return i;
        }
        Key name()
        {
            Key key(number(160), 0);
            read(key.data(), key.size());
            return key;
        }
        template <class T> void readArray(std::vector<T> &dst, size_t n)
        {
            if (!n || n * sizeof(T) > 64000000)
                throw std::runtime_error("Invalid Phoenix asset size");
            dst.resize(n);
            read(reinterpret_cast<char *>(dst.data()), sizeof(T) * n);
        }
    };
    explicit Data(const std::filesystem::path &source)
    {
        File f(source);
        if (f.number(~0u) != 0x38584850u)
            throw std::runtime_error("Expected PHX8");
        f.seekg(f.number(11347), std::ios::cur); // SceneEffect is loaded with the resident archive.
        for (unsigned i = f.number(512); i--;)
        {
            auto &tex = textures[f.name()];
            tex.w = f.number(4096);
            tex.h = f.number(4096);
            f.readArray(tex.pixels, tex.w * tex.h);
        }
        for (unsigned i = f.number(1024); i--;)
        {
            auto &p = meshes[f.name()].emplace_back();
            p.texture = f.name();
            p.normal = f.name();
            p.emission = f.name();
            p.lightmap = f.name();
            p.slot = f.number(2);
            for (auto key : {&p.texture, &p.normal, &p.emission, &p.lightmap})
                if (!key->empty() && !textures.contains(*key))
                    throw std::runtime_error("Unbound Phoenix texture");
            unsigned v = f.number(65535), n = f.number(2000000);
            f.readArray(p.vertices, v);
            f.readArray(p.indices, n);
            if (n % 3 || *std::max_element(p.indices.begin(), p.indices.end()) >= v)
                throw std::runtime_error("Invalid triangle range");
        }
        for (unsigned i = f.number(128); i--;)
        {
            auto key = f.name();
            auto n = f.number(30500000);
            if (n % 2)
                throw std::runtime_error("Expected stereo clip");
            f.readArray(audio[key], n);
        }
        f.readArray(torches, f.number(128));
        f.readArray(support, f.number(65535));
        for (auto &p : support)
            for (auto joint : p.joints)
                if (joint >= 111)
                    throw std::runtime_error("Invalid player contact joint");
        if (f.number(Fight::NameTime) != Fight::NameTime || !textures.contains("mat_boss_en_001") ||
            !textures.contains("mat_result_comon_001"))
            throw std::runtime_error("Missing Phoenix name scene");
        for (auto &frame : nameCard)
        {
            if (auto count = f.number(102))
                f.readArray(frame, count);
            for (const auto &quad : frame)
                if (quad.sheet > 1)
                    throw std::runtime_error("Invalid Phoenix name layer");
        }
        auto indexSolid = [&](const Key &key) {
            for (auto &part : meshes.at(key))
                if (part.slot == 0)
                    for (size_t k = 0; k < part.indices.size(); k += 3)
                        arena.add(part.vertices[part.indices[k]].position,
                                  part.vertices[part.indices[k + 1]].position,
                                  part.vertices[part.indices[k + 2]].position);
        };
        indexSolid("arena");
        arena.beginTowers();
        auto center = [&](const Key &key) {
            Vec lo{1.e6f, 1.e6f, 1.e6f}, hi = -lo;
            for (auto &part : meshes.at(key))
                for (auto &vertex : part.vertices)
                {
                    auto p = vertex.position;
                    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                }
            return (lo + hi) * .5f;
        };
        for (size_t i = 0; i < towers.size(); ++i)
        {
            auto &tower = towers[i];
            tower.whole = "tower" + std::to_string(i);
            indexSolid(tower.whole);
            arena.towers[i] = center(tower.whole);
            for (size_t j = 0; j < tower.pieces.size(); ++j)
            {
                Key key = tower.whole + "/" + std::to_string(j);
                tower.pieces[j] = {key, center(key)};
            }
        }
        if (support.empty() || !audio.contains("bird/towerbreak"))
            throw std::runtime_error("Missing Phoenix impact assets");
        if (!meshes.contains("feather") || !meshes.contains("flat_feather"))
            throw std::runtime_error("Missing Phoenix projectile model");
        rigOffset = f.tellg();
        if (f.number(256) != 218 || audio.at("night/loop").empty() || audio.at("night/intro").empty())
            throw std::runtime_error("Missing Phoenix motion or music");
    }
};

// The intro plays once. The callback wraps only the authored ADX loop, even on a long pause.
class Audio
{
    const TitanMix::Bank &bank;
    TitanMix::Bus bus;
    const std::vector<short> &intro, &loop;
    size_t cursor = 0;
    std::atomic<bool> rewind{false};
    // Only the mixer thread advances these, including across the switch
    // from the Phoenix track to the game's Results bus.
    float gainAtTail = 1.f;
    unsigned resultFrames = 0;
    // Keep the Phoenix's own high call and reinforce its onset with the
    // attack shriek and a lower register of the same cry. Prepare once at
    // stage load. All three layers stop before the cut to the chase camera.
    static std::vector<short> openingCall(const TitanMix::Bank &bank)
    {
        const auto &call = bank.at("bird/start"), &attack = bank.at("bird/attack");
        std::vector<short> pcm(call.size());
        const int frames = int(pcm.size() / 2);
        constexpr int onset = Fight::RoarLead * (48000 / 60);
        for (int i = 0; i < frames; ++i)
        {
            const float t = i / 48000.f;
            const float fade = 1 - ease((t - 1.58f) / .84f);
            for (int channel = 0; channel < 2; ++channel)
            {
                auto sample = [&](const auto &clip, float offset) {
                    if (offset < 0 || offset + 1 >= clip.size() / 2)
                        return 0.f;
                    const int pos = int(offset) * 2 + channel;
                    return clip[pos] + (clip[pos + 2] - clip[pos]) * (offset - int(offset));
                };
                const float throat = sample(call, (i - 720) * .662f);
                const float strike = sample(attack, (i - onset) * .802f);
                const float cry = sample(call, i * .94f);
                float s = (1.14f * cry + 1.01f * throat + .79f * strike) / 32768.f;
                // Soft knee ahead of the shared stereo bus limiter.
                pcm[2 * i + channel] = short(32760 * fade * s / std::sqrt(1 + s * s));
            }
        }
        return pcm;
    }
    const std::vector<short> roar;

  public:
    std::atomic<bool> suspended{false};
    std::atomic<float> musicGain{.64f}, effectsGain{.92f};
    std::atomic<float> whiteout{0.f};
    explicit Audio(const Data &data)
        : bank(data.audio), intro(bank.at("night/intro")), loop(bank.at("night/loop")),
          roar(openingCall(bank))
    {
    }
    void reset()
    {
        bus.clear();
        whiteout = 0.f;
        rewind = true;
    }
    void play(Sound s, bool japanese)
    {
        if (s.name == "bird/roar")
        {
            bus.trigger(roar, s.level, 0.f, true);
            return;
        }
        // Previous PHX8 packs have only the first localized take.
        if (s.name == "triangle_growl" && !bank.contains(s.name))
            s.name = "triangle";
        auto cue = TitanMix::selectCue(bank, s.name, japanese);
        if (cue.samples)
            bus.trigger(*cue.samples, s.level, 0.f, cue.voice);
    }
    void mix(float *out, size_t frames, unsigned channels)
    {
        std::fill_n(out, frames * channels, 0.f);
        if (suspended || channels < 2)
            return;
        if (rewind.exchange(false))
        {
            cursor = 0;
            gainAtTail = 1.f;
            resultFrames = 0;
        }
        const float gain = musicGain.load() / 32768.f;
        for (size_t i = 0; i < frames; i++)
        {
            const bool first = cursor < intro.size();
            const auto &pcm = first ? intro : loop;
            size_t n = first ? cursor : cursor - intro.size();
            out[i * channels] = pcm[n] * gain;
            out[i * channels + 1] = pcm[n + 1] * gain;
            cursor += 2;
            if (cursor == intro.size() + loop.size())
                cursor = intro.size();
        }
        bus.mix(out, frames, channels, effectsGain.load());
        // Fade after the limiter so its release cannot lift the music back
        // up under the white screen. Interpolate at sample rate, including
        // the last block before silence. The slam and its tail play first.
        const float target = 1.f - whiteout.load();
        if (frames && (target != 1.f || gainAtTail != 1.f))
        {
            const float step = (target - gainAtTail) / float(frames);
            for (size_t i = 0; i < frames; ++i)
            {
                const float weight = gainAtTail + step * float(i + 1);
                out[i * channels] *= weight;
                out[i * channels + 1] *= weight;
            }
            gainAtTail = target;
        }
    }
    void fadeInResults(float *out, size_t frames, unsigned channels)
    {
        // The game supplies the new mix. Bring all its channels in together
        // over 150 ms, starting at zero even if the last video tick was late.
        constexpr unsigned duration = 48000 * 150 / 1000;
        for (size_t i = 0; i < frames && resultFrames < duration; ++i, ++resultFrames)
        {
            const float weight = ease(float(resultFrames) / duration);
            for (unsigned c = 0; c < channels; ++c)
                out[i * channels + c] *= weight;
        }
    }
};
} // namespace Phoenix
