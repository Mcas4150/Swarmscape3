#pragma once
#include "../Maths.h"
#include "../sound/Hearing.h"

// The ground remembers. What is sung or eaten somewhere slowly gives that place a resonance of its own, which colours whoever sings there next.
// It fades over the days set by Memory, whether or not anyone who made it is still alive.
namespace swarmscape
{
struct Ground
{
    static constexpr int side = 16, numBands = Hearing::numBands;
    static constexpr float half = 30.0f; // this much singing makes half of the full effect
    std::array<std::array<float, numBands>, side * side> cells {};

    // The three bands a place remembers best, strongest first, and how much of a character it has: 0 none, 1 strong.
    struct Resonance { std::array<float, 3> hz { 440, 440, 440 }; float strength = 0; };

    void add (Vec3 where, float band, float amount)
    {
        band = std::clamp (band, 0.0f, (float) (numBands - 1));
        const int low = std::min ((int) band, numBands - 2);
        const float into = band - (float) low;
        spread (where, [&] (size_t cell, float share)
        {
            cells[cell][(size_t) low] += amount * share * (1.0f - into);
            cells[cell][(size_t) low + 1] += amount * share * into;
        });
    }

    // Once a day: it fades, and bleeds a little into the places around it.
    void age (float memoryDays)
    {
        const auto before = cells;
        const float keep = std::exp (-1.0f / std::max (1.0f, memoryDays));
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x)
                for (size_t b = 0; b < (size_t) numBands; ++b)
                {
                    const auto at = [&] (int i, int j) { return before[(size_t) (std::clamp (j, 0, side - 1) * side + std::clamp (i, 0, side - 1))][b]; };
                    cells[(size_t) (y * side + x)][b] = keep * (0.99f * at (x, y) + 0.0025f * (at (x - 1, y) + at (x + 1, y) + at (x, y - 1) + at (x, y + 1)));
                }
    }

    Resonance at (Vec3 where) const
    {
        std::array<float, numBands> here {};
        spread (where, [&] (size_t cell, float share) { for (size_t b = 0; b < here.size(); ++b) here[b] += share * cells[cell][b]; });
        return describe (here);
    }

    static Resonance describe (std::array<float, numBands> here)
    {
        Resonance r;
        float total = 0;
        for (float v : here) total += v;
        if (total < 0.01f) return r;
        for (size_t n = 0; n < r.hz.size(); ++n)
        {
            const int top = (int) (std::max_element (here.begin(), here.end()) - here.begin());
            const float peak = here[(size_t) top], below = top > 0 ? here[(size_t) top - 1] : 0.0f, above = top < numBands - 1 ? here[(size_t) top + 1] : 0.0f;
            if (n > 0 && peak < 0.02f * total) { r.hz[n] = r.hz[0]; continue; }
            r.hz[n] = Hearing::lowest * std::exp2 (((float) top + (above - below) / (peak + above + below)) / Hearing::bandsPerOctave);
            // An even mixture of everything is no character at all.
            if (n == 0) r.strength = total / (total + half) * std::clamp (3.0f * ((peak + std::max (below, above)) / total - 0.125f), 0.0f, 1.0f);
            for (int b = std::max (0, top - 1); b <= std::min (numBands - 1, top + 1); ++b) here[(size_t) b] = 0;
        }
        return r;
    }

private:
    template <typename Use> static void spread (Vec3 where, Use&& use) // over the four nearest cells
    {
        const auto along = [] (float v) { return std::clamp ((v + 1.0f) * 0.5f * (float) side - 0.5f, 0.0f, (float) side - 1.001f); };
        const float x = along (where.x), y = along (where.y);
        const int i = (int) x, j = (int) y;
        const float fx = x - (float) i, fy = y - (float) j;
        use ((size_t) (j * side + i), (1 - fx) * (1 - fy));
        use ((size_t) (j * side + i + 1), fx * (1 - fy));
        use ((size_t) ((j + 1) * side + i), (1 - fx) * fy);
        use ((size_t) ((j + 1) * side + i + 1), fx * fy);
    }
};
}
