#pragma once
#include "../agents/Weather.h"
#include "Body.h"
#include "Hearing.h"
#include "Ring.h"

// Rain and wind you can hear, made from nothing but arithmetic. Rain is drops, each a tiny ringing that starts between two samples and sounds
// from where it falls. Wind is gusts of filtered noise that cross the map the way the wind blows. It has its own random numbers, so a world
// without it goes exactly as before.
namespace swarmscape
{
// A body hit by drops: its three resonances ring freely. A hit adds to what still rings, at any moment between two samples.
class Struck
{
public:
    // late: how far into the ringing the next sample already is, 0 to 1.
    void hit (const std::array<float, 3>& hz, float ring, float loud, float late, float sampleRate)
    {
        static constexpr float weight[] { 1.0f, 0.7f, 0.5f };
        const float q = 8.0f * std::exp2 (2.3f * ring);
        for (size_t i = 0; i < modes.size(); ++i)
        {
            auto& m = modes[i];
            const float w = 6.2831853f * std::clamp (hz[i], 40.0f, 0.42f * sampleRate) / sampleRate, fade = std::exp (-0.5f * w / q);
            m.c = fade * std::cos (w);
            m.s = fade * std::sin (w);
            const float now = loud * weight[i] * std::exp (-0.5f * w / q * late);
            m.x += now * std::cos (w * late);
            m.y += now * std::sin (w * late);
        }
        level = 1;
    }
    float next()
    {
        if (level <= 0) return 0;
        float out = 0, left = 0;
        for (auto& m : modes)
        {
            out += m.y;
            const float x = m.c * m.x - m.s * m.y;
            m.y = m.s * m.x + m.c * m.y;
            m.x = x;
            left += m.x * m.x + m.y * m.y;
        }
        if (left < 1.0e-10f) rest();
        return out;
    }
    bool sounding() const { return level > 0; }
    void rest() { level = 0; for (auto& m : modes) m.x = m.y = 0; }

private:
    struct Mode { float c = 0, s = 0, x = 0, y = 0; };
    std::array<Mode, 3> modes;
    float level = 0;
};

class Elements
{
public:
    static constexpr int maxDrops = 96, maxGusts = 4, block = 32;
    struct Gust { float x = 0, y = 0, dx = 0, dy = 0, along = 1, step = 0, height = 0, power = 0, tone = 0; int front = -1; };
    struct Splash { float x = 0, y = 0; int64_t at = -1000000; };

    void prepare (float newSampleRate)
    {
        sampleRate = newSampleRate;
        drops = {};
        numDrops = 0;
        air = {};
        wet.fill (0);
        blowing.fill (0);
    }

    // Drops per second for rain this strong, 0 to 1: single ticks at first, a hiss at the end.
    static float perSecond (float rain) { return 2500.0f * std::pow (std::clamp (rain, 0.0f, 1.0f), 1.7f); }

    bool active() const { return awake; }
    const std::array<Gust, maxGusts>& getGusts() const { return gusts; }
    const std::array<Splash, 24>& getSplashes() const { return splashes; }
    int64_t now() const { return time; }

    // How hard a gust blows at a place, 0 to 1.
    float gustAt (Vec3 where) const
    {
        float most = 0;
        for (const auto& g : gusts)
            if (g.power > 0.001f) { const float dx = where.x - g.x, dy = where.y - g.y; most = std::max (most, g.power * std::exp (-(dx * dx + dy * dy) / 0.25f)); }
        return std::min (1.0f, most);
    }

    // One sample. loud: the knob. landed (x, y, loudness, late) is told of every drop.
    template <typename Landed>
    void next (const Weather& weather, float amount, float loud, int ring, float& left, float& right, Ring::Gains& round, Landed&& landed)
    {
        if (countdown-- <= 0) { countdown = block - 1; plan (weather, amount, loud, ring); }
        left = right = 0;
        ++time;
        if (! awake) return;

        for (size_t f = 0; f < wet.size(); ++f)
        {
            wet[f] += 0.0002f * (wantWet[f] - wet[f]);
            if (rate[f] <= 0) continue;
            due[f] -= rate[f]; // the time between drops is random, and ends anywhere between two samples
            while (due[f] <= 0)
            {
                const float late = std::clamp (-due[f] / rate[f], 0.0f, 1.0f);
                fall (weather.fronts[f], late, ring, landed);
                due[f] += -std::log (1.0f - 0.999f * rng.next());
            }
        }

        for (int i = 0; i < numDrops;)
        {
            auto& d = drops[(size_t) i];
            const float out = d.y;
            left += out * d.l;
            right += out * d.r;
            for (int k = 0; k < ring; ++k) round[(size_t) k] += level * out * d.around[(size_t) k];
            const float x = d.c * d.x - d.s * d.y;
            d.y = d.s * d.x + d.c * d.y;
            d.x = x;
            const float c = d.c - d.bend * d.s; // a bubble's pitch rises as it closes
            d.s += d.bend * d.c;
            d.c = c;
            if (--d.left <= 0) d = drops[(size_t) --numDrops];
            else ++i;
        }

        // So many drops that nobody can tell them apart: the hiss behind the near ones.
        sheet += 0.0002f * (wantSheet - sheet);
        if (sheet > 1.0e-5f)
        {
            const float a = sheet * hissL.next (rng.next() - 0.5f), b = sheet * hissR.next (rng.next() - 0.5f);
            left += a * sheetL;
            right += b * sheetR;
            for (int k = 0; k < ring; ++k) round[(size_t) k] += level * 0.7071f * (k % 2 == 0 ? a + b : a - b) * sheetRound[(size_t) k];
        }

        for (size_t i = 0; i < gusts.size(); ++i)
        {
            auto& a = air[i];
            a.gain += 0.002f * (a.wantGain - a.gain);
            if (a.gain < 1.0e-5f) continue;
            const float white = rng.next() - 0.5f;
            a.brown += 0.02f * (white - a.brown);
            const float out = a.gain * (5.0f * a.low.next (a.brown) + 0.9f * a.high.next (white));
            a.l += 0.002f * (a.wantL - a.l);
            a.r += 0.002f * (a.wantR - a.r);
            left += out * a.l;
            right += out * a.r;
            for (int k = 0; k < ring; ++k)
            {
                a.around[(size_t) k] += 0.002f * (a.wantRound[(size_t) k] - a.around[(size_t) k]);
                round[(size_t) k] += level * out * a.around[(size_t) k];
            }
        }
        level += 0.001f * (loud - level);
        left *= level;
        right *= level;
    }

private:
    struct Drop { float x = 0, y = 0, c = 0, s = 0, bend = 0, l = 0, r = 0; int left = 0; Ring::Gains around {}; };
    struct Air { Ear low, high; float brown = 0, gain = 0, wantGain = 0, l = 0, r = 0, wantL = 0, wantR = 0; Ring::Gains around {}, wantRound {}; };
    struct Hiss // the top of white noise, without the harshest part
    {
        float low = 0, soft = 0;
        float next (float x) { low += 0.4f * (x - low); soft += 0.6f * (x - low - soft); return soft; }
    };

    static void toStereo (float x, float& l, float& r) { const float angle = 0.7853982f * (1.0f + std::clamp (x, -1.0f, 1.0f)); l = std::cos (angle); r = std::sin (angle); }

    // Every 32 samples: how much falls where, and where the gusts have got to.
    void plan (const Weather& weather, float amount, float loud, int ring)
    {
        float rain = 0, sheetX = 0, sheetY = 0, all = 0;
        for (size_t f = 0; f < wet.size(); ++f)
        {
            const auto& front = weather.fronts[f];
            const float power = loud > 0 ? amount * front.power() : 0.0f;
            wantWet[f] = front.kind == Weather::rain ? power : 0.0f;
            blowing[f] = front.kind == Weather::wind ? power : 0.0f;
            const float falling = front.kind == Weather::rain ? wet[f] : 0.0f;
            if (falling > 0.01f && rate[f] <= 0) due[f] = rng.next();
            rate[f] = falling > 0.01f ? perSecond (falling) / sampleRate : 0.0f;
            rain = std::max (rain, falling);
            all += falling + 1.0e-9f;
            sheetX += falling * front.x;
            sheetY += falling * front.y;
        }
        wantSheet = 1.1f * rain * rain * rain;
        toStereo (0.6f * sheetX / std::max (all, 1.0e-6f), sheetL, sheetR);
        if (ring > 0) sheetRound = Ring::at (0.6f * sheetX / std::max (all, 1.0e-6f), 0.6f * sheetY / std::max (all, 1.0e-6f), ring);

        float strongest = 0;
        size_t from = 0;
        for (size_t f = 0; f < blowing.size(); ++f) if (blowing[f] > strongest) { strongest = blowing[f]; from = f; }
        nextGust -= (float) block / sampleRate;
        if (strongest > 0.01f && nextGust <= 0)
            for (auto& g : gusts)
                if (g.along >= 1.0f)
                {
                    // It enters on the side the wind comes from and crosses the whole map. The harder it blows, the faster and the sooner the next.
                    const auto& front = weather.fronts[from];
                    const float speed = std::sqrt (front.vx * front.vx + front.vy * front.vy) + 1.0e-6f;
                    g = {};
                    g.front = (int) from;
                    g.dx = front.vx / speed;
                    g.dy = front.vy / speed;
                    g.along = 0;
                    g.step = (float) block / (sampleRate * rng.range (2.5f, 6.0f) * (1.3f - 0.6f * strongest));
                    g.height = rng.range (0.55f, 1.0f);
                    g.tone = rng.range (-0.5f, 0.5f);
                    aside[(size_t) (&g - gusts.data())] = rng.range (-0.5f, 0.5f);
                    nextGust = rng.range (0.6f, 3.0f) * (1.4f - strongest);
                    break;
                }

        bool any = false;
        for (size_t i = 0; i < gusts.size(); ++i)
        {
            auto& g = gusts[i];
            auto& a = air[i];
            if (g.along < 1.0f)
            {
                g.along += g.step;
                const float across = 2.6f * g.along - 1.3f, swell = std::sin (3.14159265f * std::min (1.0f, g.along));
                g.x = g.dx * across - g.dy * aside[i];
                g.y = g.dy * across + g.dx * aside[i];
                tremble[i] += 0.03f * (rng.range (-1, 1) - tremble[i]); // no gust is even
                strength[i] += 0.01f * (blowing[(size_t) g.front] - strength[i]);
                g.power = std::clamp (strength[i] * g.height * swell * swell * (1.0f + 3.0f * tremble[i]), 0.0f, 1.0f) ;
                // The harder it blows the higher it sounds, and the more it whistles.
                const float root = std::sqrt (g.power);
                a.low.tune (170.0f * std::exp2 (1.6f * root + g.tone), sampleRate, 0.8f);
                a.high.tune (520.0f * std::exp2 (1.9f * root + g.tone + tremble[i]), sampleRate, 2.5f + 5.0f * g.power);
                a.wantGain = 4.0f * root * g.power / (0.35f + g.power);
                toStereo (g.x, a.wantL, a.wantR);
                if (ring > 0) a.wantRound = Ring::at (g.x, g.y, ring);
            }
            else { g.power = 0; a.wantGain = 0; strength[i] = 0; }
            any = any || a.gain > 1.0e-5f || g.along < 1.0f;
        }
        for (float w : wet) any = any || w > 1.0e-4f;
        for (float w : wantWet) any = any || w > 0;
        awake = any || numDrops > 0 || sheet > 1.0e-5f || strongest > 0.01f;
    }

    template <typename Landed>
    void fall (const Weather::Front& front, float late, int ring, Landed&& landed)
    {
        const float turn = rng.range (0, 6.2831853f), out = front.radius * std::sqrt (rng.next());
        const float x = front.x + out * std::cos (turn), y = front.y + out * std::sin (turn);
        const float size = rng.next(), away = std::max (1.0f, x * x + y * y);
        const float loud = (0.10f + 0.5f * size * size * size) / away; // a few big ones among many small
        landed (x, y, loud, late);
        if (loud > 0.12f && time - splashes[(size_t) latest].at > (int64_t) (0.03f * sampleRate))
        {
            latest = (latest + 1) % (int) splashes.size();
            splashes[(size_t) latest] = { x, y, time };
        }
        if (numDrops >= maxDrops) return;

        // Most are ticks around the band the rain fills, some a splash higher up, and a few close over a bubble that rings and rises: plink.
        const float band = Hearing::centre (0) * std::exp2 (0.5f * front.band), kind = rng.next();
        const bool bubble = kind > 0.9f, splash = kind < 0.55f;
        const float hz = std::clamp (splash ? rng.range (3000.0f, 10500.0f) : band * std::exp2 (bubble ? rng.range (-0.3f, 0.9f) : rng.range (-0.7f, 1.2f) - 0.6f * size), 120.0f, std::min (13000.0f, 0.4f * sampleRate));
        const float seconds = bubble ? rng.range (0.008f, 0.022f) : rng.range (1.0f, 3.5f) / hz;
        const float w = 6.2831853f * hz / sampleRate, fade = std::exp (-1.0f / (seconds * sampleRate));
        auto& d = drops[(size_t) numDrops++];
        d.left = (int) (7.0f * seconds * sampleRate) + 1;
        d.c = fade * std::cos (w);
        d.s = fade * std::sin (w);
        d.bend = bubble ? 0.25f * w / (seconds * sampleRate) * rng.range (0.3f, 1.0f) : 0.0f;
        const float start = loud * (splash ? 2.2f : bubble ? 0.9f : 1.2f) * std::exp (-late / (seconds * sampleRate));
        d.x = start * std::cos (w * late);
        d.y = start * std::sin (w * late);
        toStereo (x, d.l, d.r);
        if (ring > 0) d.around = Ring::at (x, y, ring); else d.around = {};
    }

    Random rng { 4242 };
    float sampleRate = 48000, level = 0, sheet = 0, wantSheet = 0, sheetL = 0.7f, sheetR = 0.7f, nextGust = 0;
    Ring::Gains sheetRound {};
    int countdown = 0, numDrops = 0, latest = 0;
    int64_t time = 0;
    bool awake = false;
    std::array<float, Weather::maxFronts> wet {}, wantWet {}, blowing {}, rate {}, due {};
    std::array<Drop, maxDrops> drops;
    Hiss hissL, hissR;
    std::array<Gust, maxGusts> gusts;
    std::array<Air, maxGusts> air;
    std::array<float, maxGusts> aside {}, tremble {}, strength {};
    std::array<Splash, 24> splashes;
};
}
