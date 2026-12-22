#pragma once
#include "../Maths.h"
#include <string>
#include <vector>

// The sounds of the world. Each unit is a short recording with a place in space: similar sounds sit near each other.
// Every unit is also a piece of food. The built-in units are synthesised; Corpus.h makes them from a folder of recordings.
namespace swarmscape
{
// How a sound moves, without what it sounds like: its loudness and its brightness over time, in 48 steps. A throat borrows it.
struct Gesture
{
    static constexpr int size = 48;
    struct Point { float level = 1, pitch = 0; }; // 0..1, and octaves from its middle, at most 1
    std::array<Point, size> points {};
    float seconds = 0.7f;

    Point at (float along) const // 0..1, and round again
    {
        const float x = (along - std::floor (along)) * (float) size, f = x - std::floor (x);
        const auto &a = points[(size_t) x % (size_t) size], &b = points[((size_t) x + 1) % (size_t) size];
        return { a.level + f * (b.level - a.level), a.pitch + f * (b.pitch - a.pitch) };
    }

    void take (const std::vector<float>& x, float sampleRate)
    {
        const size_t n = x.size() / (size_t) size;
        if (n < 8) return;
        seconds = (float) x.size() / sampleRate;
        std::array<float, size> level {}, pitch {};
        float loudest = 1.0e-6f, middle = 0, weight = 1.0e-9f;
        for (size_t k = 0; k < (size_t) size; ++k)
        {
            float energy = 0;
            int crossings = 1;
            for (size_t i = k * n; i < (k + 1) * n; ++i) { energy += x[i] * x[i]; crossings += i > 0 && (x[i] < 0) != (x[i - 1] < 0); }
            level[k] = std::sqrt (energy / (float) n);
            pitch[k] = std::log2 ((float) crossings);
            loudest = std::max (loudest, level[k]);
            middle += energy * pitch[k];
            weight += energy;
        }
        middle /= weight;
        const auto bend = [&] (size_t k) { return std::clamp (pitch[k] - middle, -1.0f, 1.0f) * std::min (1.0f, 4.0f * level[k] / loudest); }; // silence has no pitch
        for (size_t k = 0; k < (size_t) size; ++k)
        {
            const size_t before = k > 0 ? k - 1 : k, after = std::min (k + 1, (size_t) size - 1);
            points[k] = { level[k] / loudest, 0.25f * bend (before) + 0.5f * bend (k) + 0.25f * bend (after) };
        }
    }
};

struct SoundUnit
{
    std::vector<float> samples;
    float hz = 440;  // rough centre frequency, used to transpose the unit into a species' octave
    int pool = 0;    // which species' gene pool it belongs to
    Vec3 position;   // inside the unit sphere
    std::string name; // the recording it came from
    int generation = 0;    // 0: a recording. More: left by an agent when it died, which had sung a sound of the generation before
    int uid = 0;           // its place in the family tree the app keeps, or 0
    int eater = 0;         // the number of the agent it was taken by, or 0
    bool fromRoom = false; // it holds something the microphone heard, however long ago: never to be written to disk by itself

    // The same sound an octave, two octaves... down in sample rate, without the frequencies that would not fit. Grains that play a sound much
    // faster than it was recorded read these, so nothing folds back as digital harshness.
    std::vector<std::vector<float>> halves;
    Gesture gesture; // worked out along with them

    void makeHalves()
    {
        gesture.take (samples, 48000.0f);
        constexpr int reach = 23; // a windowed sinc that keeps up to 0.45 of the new sample rate
        std::array<float, 2 * reach + 1> tap {};
        float sum = 0;
        for (int k = -reach; k <= reach; ++k)
        {
            const float x = 3.14159265f * 0.455f * (float) k, window = 0.42f + 0.5f * std::cos (3.14159265f * (float) k / (float) (reach + 1)) + 0.08f * std::cos (6.2831853f * (float) k / (float) (reach + 1));
            sum += tap[(size_t) (k + reach)] = (k == 0 ? 1.0f : std::sin (x) / x) * window;
        }
        halves.clear();
        for (int level = 0; level < 5; ++level)
        {
            const auto& from = level == 0 ? samples : halves.back();
            const int n = (int) from.size();
            if (n < 64) break;
            std::vector<float> half ((size_t) (n / 2));
            for (int i = 0; i < (int) half.size(); ++i)
            {
                float y = 0;
                for (int k = std::max (-reach, -2 * i); k <= std::min (reach, n - 1 - 2 * i); ++k) y += tap[(size_t) (k + reach)] * from[(size_t) (2 * i + k)];
                half[(size_t) i] = y / sum;
            }
            halves.push_back (std::move (half));
        }
    }
};

struct SoundBank
{
    static constexpr int maxUnits = 256;
    static constexpr float sampleRate = 48000.0f;
    std::vector<SoundUnit> units;
    std::array<std::vector<int>, 3> pools; // which units each species can be born with

    // The middle of each pool. A species plays its own sounds at their natural pitch, and brings foreign ones to within half an octave of this.
    std::array<float, 3> niche { 160.0f, 900.0f, 3800.0f };

    void sortPools()
    {
        for (auto& u : units) if (u.halves.empty()) u.makeHalves();
        for (auto& p : pools) p.clear();
        for (size_t i = 0; i < units.size(); ++i) pools[(size_t) units[i].pool].push_back ((int) i);

        std::array<float, 3> octave {};
        for (size_t s = 0; s < 3; ++s)
        {
            if (pools[s].empty()) return;
            for (int i : pools[s]) octave[s] += std::log2 (units[(size_t) i].hz) / (float) pools[s].size();
        }
        for (size_t s = 0; s < 3; ++s) niche[s] = std::exp2 (octave[s]);
    }

    // Pool 0: low croaks. Pool 1: whistled songs. Pool 2: high insect rasps.
    static SoundBank builtIn (uint32_t seed = 7)
    {
        SoundBank bank;
        Random rng (seed);
        for (int i = 0; i < 96; ++i)
        {
            SoundUnit u;
            u.pool = i / 32;
            const float bright = rng.next(), rough = rng.next(), wobble = rng.range (2.0f, 9.0f), bend = rng.range (-0.6f, 0.6f);
            u.hz = (u.pool == 0 ? 110.0f : u.pool == 1 ? 700.0f : 3000.0f) * std::exp2 (bright * 1.5f);
            const int n = (int) (sampleRate * rng.range (0.45f, 0.9f));
            u.samples.resize ((size_t) n);

            float phase = 0, noise = 0, peak = 1.0e-6f;
            const float pulses = u.pool == 0 ? rng.range (18.0f, 45.0f) : rng.range (30.0f, 90.0f);
            for (int k = 0; k < n; ++k)
            {
                const float t = (float) k / sampleRate, along = (float) k / (float) n;
                const float song = u.pool == 1 ? bend * std::sin (6.2831853f * wobble * t) + 0.5f * bend * along : 0.15f * bend * along;
                phase += u.hz * std::exp2 (song) / sampleRate;
                phase -= std::floor (phase);
                noise += 0.5f * (rng.range (-1, 1) - noise);

                const float w = 6.2831853f * phase;
                float s = std::sin (w);
                if (u.pool == 0) s = std::tanh (2.5f * (s + 0.6f * std::sin (2 * w) + 0.5f * std::sin (3 * w) + 0.3f * std::sin (5 * w)));
                if (u.pool == 1) s += 0.25f * std::sin (2 * w);
                s = s * (1.0f - 0.45f * rough) + noise * rough * 0.5f;

                const float pulse = 0.5f - 0.5f * std::cos (6.2831853f * pulses * t);
                if (u.pool != 1) s *= u.pool == 0 ? pulse * pulse : 0.2f + 0.8f * pulse;
                s *= std::min ({ 1.0f, 40.0f * along, 40.0f * (1.0f - along) });
                u.samples[(size_t) k] = s;
                peak = std::max (peak, std::abs (s));
            }
            for (auto& s : u.samples) s /= peak;

            // Height is brightness, so the three pools form layers. The other two axes are roughness and movement.
            u.position = { rough * 1.4f - 0.7f + rng.range (-0.1f, 0.1f),
                           ((float) u.pool - 1.0f) * 0.55f + (bright - 0.5f) * 0.4f,
                           bend + rng.range (-0.1f, 0.1f) };
            u.position = u.position.limited (0.95f);
            bank.units.push_back (std::move (u));
        }
        bank.sortPools();
        return bank;
    }
};

// The sounds a world lives on: a bank that never changes, plus a few places for sounds caught while it runs.
// Numbers below maxUnits are the bank's; the live ones follow. The audio thread reads and changes this; whoever offers a live sound keeps it
// alive for as long as it might be playing.
struct SoundSet
{
    static constexpr int maxCaught = 24, maxRemains = 40, maxVoices = 320, maxLive = maxCaught + maxRemains + maxVoices; // from the microphone, from the dead, and bitten out of the voices of others
    static constexpr int firstRemains = SoundBank::maxUnits + maxCaught, maxEdible = firstRemains + maxRemains, maxSounds = SoundBank::maxUnits + maxLive; // below maxEdible: sounds that lie on the map

    explicit SoundSet (const SoundBank& b) : bank (b) {}

    bool exists (int id) const { return id >= 0 && (id < (int) bank.units.size() || (id >= SoundBank::maxUnits && id < maxSounds && live[(size_t) (id - SoundBank::maxUnits)] != nullptr)); }
    const SoundUnit& operator[] (int id) const { return id < SoundBank::maxUnits ? bank.units[(size_t) id] : *live[(size_t) (id - SoundBank::maxUnits)]; }

    const SoundBank& bank;
    std::array<const SoundUnit*, maxLive> live {};
};
}
