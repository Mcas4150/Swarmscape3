#pragma once
#include "../Maths.h"

// The place the world sounds in: eight delay lines that feed each other, losing a little more of the top on every round. No allocation.
namespace swarmscape
{
class Place
{
public:
    void prepare (float newRate)
    {
        rate = newRate;
        static constexpr float ms[] { 29.7f, 37.1f, 41.3f, 47.9f, 53.3f, 61.7f, 71.9f, 83.3f }, smearMs[] { 4.7f, 7.9f, 12.1f };
        for (size_t i = 0; i < lines.size(); ++i) length[i] = std::min (lineSize - 1, (int) (ms[i] * 0.001f * rate) | 1);
        for (size_t i = 0; i < 3; ++i) smearLength[i] = std::min (smearSize - 1, (int) (smearMs[i] * 0.001f * rate) | 1);
        for (auto& l : lines) l.fill (0.0f);
        for (auto& side : smear) for (auto& s : side) s.fill (0.0f);
        dull.fill (0.0f);
        seconds = -1;
    }

    // How long the sound takes to die away by 60 dB.
    void setDecay (float newSeconds)
    {
        if (std::abs (newSeconds - seconds) < 0.001f) return;
        seconds = newSeconds;
        for (size_t i = 0; i < lines.size(); ++i) keep[i] = std::pow (10.0f, -3.0f * (float) length[i] / (rate * std::max (0.1f, seconds)));
        damping = 1.0f - std::exp (-6.2831853f * 6500.0f / rate);
    }

    void process (float inL, float inR, float& outL, float& outR)
    {
        inL = spread (inL, 0);
        inR = spread (inR, 1);
        float sum = 0;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const float x = lines[i][(size_t) ((now - length[i]) & (lineSize - 1))];
            dull[i] += damping * (x - dull[i]);
            sum += heard[i] = dull[i] * keep[i];
        }
        sum *= 0.25f; // a Householder reflection: mixes all lines without adding or losing energy
        for (size_t i = 0; i < lines.size(); ++i) lines[i][(size_t) now] = heard[i] - sum + (i % 2 == 0 ? inL : inR);
        now = (now + 1) & (lineSize - 1);
        outL = 0.5f * (heard[0] - heard[2] + heard[4] - heard[6]);
        outR = 0.5f * (heard[1] - heard[3] + heard[5] - heard[7]);
    }

    // The same moment for a ring of speakers: each gets its own delay lines, so the place is all around, as loud as in stereo.
    float speaker (int i, int count) const { return 0.5f * (count == 4 ? heard[(size_t) i] - heard[(size_t) i + 4] : heard[(size_t) i]); }

private:
    static constexpr int lineSize = 8192, smearSize = 2048;

    float spread (float x, size_t side) // softens the first reflections
    {
        for (size_t i = 0; i < 3; ++i)
        {
            auto& s = smear[side][i];
            const float old = s[(size_t) ((now - smearLength[i]) & (smearSize - 1))], in = x + 0.6f * old;
            s[(size_t) (now & (smearSize - 1))] = in;
            x = old - 0.6f * in;
        }
        return x;
    }

    std::array<std::array<float, lineSize>, 8> lines {};
    std::array<std::array<std::array<float, smearSize>, 3>, 2> smear {};
    std::array<int, 8> length {};
    std::array<int, 3> smearLength {};
    std::array<float, 8> keep {}, dull {}, heard {};
    float rate = 48000, damping = 0.5f, seconds = -1;
    int now = 0;
};
}
