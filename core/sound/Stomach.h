#pragma once
#include "../Maths.h"
#include <vector>

// What an eater does to a mouthful before it sings it. How much of each is in its genes, so no species and no part of the spectrum is tied to one
// way of digesting. Not for the audio thread: it allocates, and takes a few milliseconds.
namespace swarmscape
{
struct Stomach
{
    float stretch = 0, fold = 0, shatter = 0; // 0..1 each

    bool idle() const { return stretch < 0.01f && fold < 0.01f && shatter < 0.01f; }

    // A gene below a quarter does nothing, so that a lineage can lose an ability altogether.
    static float dose (float gene, float amount) { return std::clamp (amount, 0.0f, 1.0f) * std::clamp ((gene - 0.25f) / 0.75f, 0.0f, 1.0f); }

    void digest (std::vector<float>& x, float sampleRate, uint32_t seed) const
    {
        if (x.size() < 64 || idle()) return;
        Random rng (seed);
        if (stretch >= 0.01f) slow (x, sampleRate, rng);
        if (fold >= 0.01f) bend (x);
        if (shatter >= 0.01f) smash (x, sampleRate, rng);
    }

private:
    static float peakOf (const std::vector<float>& x) { float top = 1.0e-6f; for (float v : x) top = std::max (top, std::abs (v)); return top; }
    static float read (const std::vector<float>& x, float at)
    {
        const int i = (int) at;
        if (i < 0 || i + 1 >= (int) x.size()) return 0;
        const float f = at - (float) i;
        return x[(size_t) i] + f * (x[(size_t) i + 1] - x[(size_t) i]);
    }
    static float hann (float t) { return 0.5f - 0.5f * std::cos (6.2831853f * t); }

    // Up to three times as long, at the same pitch. Every moment becomes a cloud of its surroundings, so attacks smear into textures.
    void slow (std::vector<float>& x, float sampleRate, Random& rng) const
    {
        const float factor = 1.0f + 2.0f * stretch;
        const int grain = (int) ((0.04f + 0.06f * stretch) * sampleRate), hop = grain / 4;
        std::vector<float> out ((size_t) ((float) x.size() * factor) + (size_t) grain);
        std::vector<float> window ((size_t) grain);
        for (int i = 0; i < grain; ++i) window[(size_t) i] = 0.5f * hann ((float) i / (float) grain);
        for (int start = 0; start + grain < (int) out.size(); start += hop)
        {
            const float from = (float) start / factor + stretch * 0.05f * sampleRate * rng.range (-1, 1);
            const float at = std::clamp (from, 0.0f, std::max (0.0f, (float) x.size() - (float) grain - 2.0f));
            for (int i = 0; i < grain; ++i) out[(size_t) (start + i)] += window[(size_t) i] * read (x, at + (float) i);
        }
        x.swap (out);
    }

    // The loud parts fold back on themselves and grow overtones. Worked out at four times the rate, so that what lands above hearing doesn't come back
    // down as noise.
    void bend (std::vector<float>& x) const
    {
        constexpr int over = 4, reach = 10 * over;
        static const std::array<float, 2 * reach + 1> tap = []
        {
            std::array<float, 2 * reach + 1> t {};
            float sum = 0;
            for (int k = -reach; k <= reach; ++k)
            {
                const float p = 3.14159265f * 0.85f * (float) k / (float) over;
                sum += t[(size_t) (k + reach)] = (k == 0 ? 1.0f : std::sin (p) / p) * (0.5f + 0.5f * std::cos (3.14159265f * (float) k / (float) (reach + 1)));
            }
            for (auto& v : t) v /= sum;
            return t;
        }();
        const int n = (int) x.size();
        const float top = peakOf (x), drive = (1.0f + 6.0f * fold) / top;
        std::vector<float> fine ((size_t) (n * over));
        for (int i = 0; i < n * over; ++i)
        {
            float v = 0;
            for (int j = std::max (0, (i - reach + over - 1) / over); j <= std::min (n - 1, (i + reach) / over); ++j) v += x[(size_t) j] * tap[(size_t) (i - j * over + reach)];
            fine[(size_t) i] = std::sin (1.5707963f * drive * (float) over * v);
        }
        for (int i = 0; i < n; ++i)
        {
            float v = 0;
            for (int k = std::max (-reach, -i * over); k <= std::min (reach, n * over - 1 - i * over); ++k) v += fine[(size_t) (i * over + k)] * tap[(size_t) (k + reach)];
            x[(size_t) i] = (1.0f - fold) * x[(size_t) i] + fold * top * v;
        }
    }

    // Broken into splinters of 2 to 25 ms, thrown about near where they were, some an octave or a fifth away.
    void smash (std::vector<float>& x, float sampleRate, Random& rng) const
    {
        static constexpr float rates[] { 0.5f, 1, 1, 1.5f, 2, 3 };
        const int n = (int) x.size();
        std::vector<float> out ((size_t) n);
        for (float at = 0; at < (float) n;)
        {
            const float length = sampleRate * (0.002f + 0.023f * (1.0f - shatter * rng.next()) * rng.next());
            const float rate = rng.next() < shatter ? rates[rng.below (6)] : 1.0f, loud = 1.0f - shatter * 0.8f * rng.next();
            const float from = std::clamp (at + shatter * 0.12f * sampleRate * rng.range (-1, 1), 0.0f, std::max (0.0f, (float) n - length * rate - 2.0f));
            for (int i = 0; i < (int) length && (int) at + i < n; ++i) out[(size_t) at + (size_t) i] += 1.4f * loud * hann (((float) i + 0.5f) / length) * read (x, from + rate * (float) i);
            at += length * (0.5f + shatter * 0.7f * rng.next()); // more and more gaps
        }
        for (int i = 0; i < n; ++i) x[(size_t) i] = (1.0f - shatter) * x[(size_t) i] + shatter * out[(size_t) i];
    }
};
}
