#pragma once
#include "../Maths.h"

// The body an agent sings through: three resonances, like a throat or a shell. Its genes set the size, the shape (how the resonances are spaced)
// and how long it rings, so a lineage keeps a recognisable voice whatever it eats.
namespace auspex
{
class Body
{
public:
    void grow (float hz, float shape, float ring, float sampleRate)
    {
        const std::array<float, 3> at { hz, hz * (1.5f + 1.7f * shape), hz * (2.7f + 2.6f * shape * shape) };
        const float q = 2.5f * std::exp2 (2.7f * ring); // 2.5 to 16
        for (size_t i = 0; i < modes.size(); ++i)
        {
            const float w = 6.2831853f * std::clamp (at[i], 40.0f, 0.42f * sampleRate) / sampleRate, alpha = std::sin (w) / (2.0f * q), scale = 1.0f / (1.0f + alpha);
            modes[i].b = alpha * scale;
            modes[i].a1 = -2.0f * std::cos (w) * scale;
            modes[i].a2 = (1.0f - alpha) * scale;
        }
        follow = 1.0f / (0.05f * sampleRate);
    }

    // amount 0: only the sound itself, 1: only the body. The loudness stays about the same.
    float sing (float x, float amount, bool excited)
    {
        static constexpr float weight[] { 1.0f, 0.7f, 0.5f };
        float y = 0;
        for (size_t i = 0; i < modes.size(); ++i) y += weight[i] * modes[i].next (x);
        if (excited)
        {
            dry += follow * (x * x - dry);
            wet += follow * (y * y - wet);
            const float wanted = std::clamp ((dry + 1.0e-7f) / (wet + 1.0e-7f), 0.06f, 400.0f);
            gain += follow * (wanted - gain); // squared
            root = 0.5f * (root + gain / root); // one step of Newton's square root per sample is plenty for something this slow
        }
        return x * (1.0f - amount) + y * root * amount;
    }

    void rest() { for (auto& m : modes) m.x1 = m.x2 = m.y1 = m.y2 = 0; }

private:
    struct Mode
    {
        float b = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float next (float x)
        {
            const float y = b * (x - x2) - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };
    std::array<Mode, 3> modes;
    float dry = 0, wet = 0, gain = 4, root = 2, follow = 0.0005f;
};
}
