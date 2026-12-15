#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

namespace TitanMix
{
// The shield stays resident underneath Titan. Its effects have their own
// native gain, separate from music and the overlay combat bus.
struct StageEffects
{
    float gain = 1.f, menuTail = 0.f;
    float update(float delta, bool fighting, bool menu)
    {
        const float dt = std::clamp(delta, 0.f, .05f);
        if (menu)
        {
            menuTail = .33f;
            gain = 1.f; // Pass the first menu click and the confirm/cancel tail.
        }
        else
        {
            menuTail = std::max(0.f, menuTail - dt);
            const bool quieter = fighting && menuTail <= 0.f;
            gain = std::clamp(gain + (quieter ? -dt / .46f : dt / .32f), 0.f, 1.f);
        }
        return gain * gain * (3.f - 2.f * gain);
    }
};

// All clips are stereo and prepared at the guest's 48 kHz output rate.
// The audio callback owns the cursors. Clip memory stays alive across attempts.
class Bus
{
    struct Sound
    {
        const short *data;
        size_t remaining;
        float l, r;
        bool voice;
    };
    std::array<Sound, 48> active{};
    unsigned count = 0;
    // A held boost owns one stereo start/loop pair. These buffers live
    // in the immutable stage bank and use the same clock as the dry mix.
    struct BoostVoice
    {
        const short *cursor{}, *loop{};
        size_t remaining{}, repeat{};
        float gain{};
        int remainingFade{}, release{};
    } boost{}, jet{}, tail{}, jetTail{};
    // Shield cue 74 has release times of 460 ms and 630 ms at 48 kHz.
    static void fade(BoostVoice &v)
    {
        if (v.remaining && !v.remainingFade) v.remainingFade=v.release;
    }
    static void sampleBoost(BoostVoice &v, float &left, float &right)
    {
        if (!v.remaining) return;
        float w = v.gain;
        if (v.remainingFade > 0) w *= float(v.remainingFade) / v.release;
        left += v.cursor[0]*w;
        right += v.cursor[1]*w;
        v.cursor += 2;
        if (!--v.remaining)
        {
            v.cursor=v.loop;
            v.remaining=v.repeat;
        }
        if (v.remainingFade > 0 && --v.remainingFade == 0) v={};
    }
    std::mutex guard;
    float limiter = 1.f, duck = 1.f;
    static constexpr int ReleaseSamples = 48000 * 3 / 10;
    int releaseLeft = -1;

    // Link all channels and reserve 1 dB of sample headroom. Run the
    // same detector on both sides of the last shield hit, even before
    // there are any Titan voices to add.
    void limit(float *out, unsigned channels)
    {
        float peak=0;
        for (unsigned c=0; c<channels; ++c) peak=std::max(peak,std::abs(out[c]));
        limiter+=(1.f-limiter)*.00052f;
        if (peak*limiter>.89125f) limiter=.89125f/peak;
        for (unsigned c=0; c<channels; ++c) out[c]*=limiter;
    }

public:
    // Start once, while the scene is still mixing, before the checkpoint
    // or Results clears the clip bank. Short clips still end on their own.
    void fadeOut()
    {
        std::lock_guard lock(guard);
        if (releaseLeft < 0) releaseLeft = ReleaseSamples;
    }
    void clear(bool resetOutput = true)
    {
        std::lock_guard lock(guard);
        count = 0;
        releaseLeft = -1;
        boost=jet=tail=jetTail={};
        duck = 1.f;
        if (resetOutput) limiter = 1.f;
    }
    void beginBoost(const std::vector<short> &start, const std::vector<short> &loop,
                    const std::vector<short> &oneShot, float gain)
    {
        std::lock_guard lock(guard);
        // Retrigger without accumulating copies of the engine noise.
        tail=boost; jetTail=jet;
        fade(tail); fade(jetTail);
        boost={start.data(),loop.data(),start.size()/2,loop.size()/2,gain/32768.f,0,22080};
        jet={oneShot.data(),nullptr,oneShot.size()/2,0,gain/32768.f,0,30240};
    }
    void endBoost()
    {
        std::lock_guard lock(guard);
        fade(boost); fade(jet);
    }
    void trigger(const std::vector<short> &clip, float gain, float balance, bool voice)
    {
        if (clip.size() < 2) return;
        std::lock_guard lock(guard);
        if (voice)
        {
            for (unsigned i=0; i<count;)
            {
                if (active[i].voice)
                    active[i] = active[--count];
                else
                    ++i;
            }
        }
        if (count == active.size()) return;
        float pan = std::clamp(balance, -1.f, 1.f);
        gain /= 32768.f;
        active[count++] = {clip.data(), clip.size()/2, gain*(1.f-std::max(0.f,pan)),
                           gain*(1.f+std::min(0.f,pan)), voice};
    }
    void mix(float *out, size_t frames, unsigned channels, float effects, bool playClips = true)
    {
        // Never allocate, read files or wait behind a gameplay thread here.
        std::unique_lock lock(guard, std::try_to_lock);
        if (!lock || channels < 2) return;
        if (!playClips)
        {
            for (size_t f=0; f<frames; ++f, out+=channels) limit(out,channels);
            return;
        }
        for (size_t f=0; f<frames; ++f, out+=channels)
        {
            float left=0, right=0, voiceL=0, voiceR=0;
            sampleBoost(boost,left,right);
            sampleBoost(jet,left,right);
            sampleBoost(tail,left,right);
            sampleBoost(jetTail,left,right);
            bool voiced=false;
            for (unsigned i=0; i<count;)
            {
                auto &s=active[i];
                if (s.voice)
                {
                    voiced=true;
                    voiceL+=s.data[0]*s.l;
                    voiceR+=s.data[1]*s.r;
                }
                else
                {
                    left+=s.data[0]*s.l;
                    right+=s.data[1]*s.r;
                }
                s.data+=2;
                if (!--s.remaining)
                    active[i]=active[--count];
                else
                    ++i;
            }
            // Release only the added voices and effects. Restore the dry
            // music underneath them even if a boost or voice was active.
            float weight = 1.f;
            if (releaseLeft >= 0)
            {
                const float a = float(releaseLeft) / ReleaseSamples;
                weight = a*a*(3.f-2.f*a);
                if (releaseLeft) --releaseLeft;
            }
            // Gentle 8 ms attack, 140 ms release, no ducking with SFX muted.
            float target = voiced ? 1.f - .18f*std::clamp(effects,0.f,1.f) : 1.f;
            duck += (target-duck) * (target<duck ? .0026f : .000149f);
            const float dry = 1.f + (duck - 1.f)*weight;
            for (unsigned c=0; c<channels; ++c) out[c] *= dry;
            out[0] += (voiceL + left*duck) * effects * weight;
            out[1] += (voiceR + right*duck) * effects * weight;
            limit(out,channels);
        }
    }
};
}
