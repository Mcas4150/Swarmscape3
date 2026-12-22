#pragma once
#include "../Maths.h"

// Four or eight speakers in a circle around the listener, who sits in the middle of the map facing its top. Speakers are counted clockwise from the
// front left, so the first two are always the front pair.
namespace swarmscape
{
struct Ring
{
    static constexpr int most = 8;
    using Gains = std::array<float, most>;

    // Where a speaker stands, in turns clockwise from straight ahead.
    static float turn (int speaker, int count) { return ((float) speaker - 0.5f) / (float) count; }

    // Between the two nearest speakers, at constant power. Whoever comes close to the listener is heard from all around instead of jumping
    // from one side to the other as it passes.
    static Gains at (float x, float y, int count)
    {
        Gains g {};
        const float where = std::atan2 (x, y) / 6.2831853f * (float) count + 0.5f, whole = std::floor (where), between = 1.5707963f * (where - whole);
        const int first = (((int) whole % count) + count) % count;
        const float r = std::min (1.0f, std::sqrt (x * x + y * y) / 0.35f), aside = r * r * (3.0f - 2.0f * r), all = (1.0f - aside) / std::sqrt ((float) count);
        g[(size_t) first] = aside * std::cos (between);
        g[(size_t) ((first + 1) % count)] = aside * std::sin (between);
        float power = 0;
        for (int i = 0; i < count; ++i) { g[(size_t) i] += all; power += g[(size_t) i] * g[(size_t) i]; }
        for (auto& v : g) v /= std::sqrt (power);
        return g;
    }

    // Which output a speaker is on: numbered round the circle, or in left and right pairs from front to back.
    static int output (int speaker, int count, bool pairs)
    {
        static constexpr int four[] { 0, 1, 3, 2 }, eight[] { 0, 1, 3, 5, 7, 6, 4, 2 };
        return ! pairs || count < 4 ? speaker : count == 4 ? four[speaker] : eight[speaker];
    }
};
}
