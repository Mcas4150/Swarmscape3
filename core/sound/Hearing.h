#pragma once
#include "../Maths.h"

// The ear of the ecosystem: how much sound there is in each half octave right now.
// On the desktop it hears the mix of all agents; on a speaker node it would hear the microphone.
namespace swarmscape
{
class Hearing
{
public:
    static constexpr int numBands = 16;
    static constexpr float lowest = 90.0f, bandsPerOctave = 2.0f;

    void prepare (float sampleRate)
    {
        for (int b = 0; b < numBands; ++b)
        {
            const float hz = std::min (centre (b), 0.45f * sampleRate), w = 6.2831853f * hz / sampleRate;
            const float alpha = std::sin (w) / (2.0f * 2.9f), scale = 1.0f / (1.0f + alpha); // half an octave wide
            filters[(size_t) b] = { alpha * scale, -2.0f * std::cos (w) * scale, (1.0f - alpha) * scale };
        }
        follow = 1.0f - std::exp (-1.0f / (0.04f * sampleRate));
    }

    void hear (float x)
    {
        for (size_t b = 0; b < (size_t) numBands; ++b)
        {
            auto& f = filters[b];
            const float y = f.b0 * (x - f.x2) - f.a1 * f.y1 - f.a2 * f.y2;
            f.x2 = f.x1; f.x1 = x; f.y2 = f.y1; f.y1 = y;
            power[b] += follow * (y * y - power[b]);
        }
    }

    // Work out the shares once per tick; the agents then read them.
    void listen()
    {
        float total = 1.0e-7f;
        for (float p : power) total += p;
        for (size_t b = 0; b < share.size(); ++b) share[b] = power[b] / total;
        silence = total < 1.0e-6f;
    }

    static float centre (int band)         { return lowest * std::exp2 ((float) band / bandsPerOctave); }
    static float bandOf (float octave)     { return std::clamp ((octave - 6.4918531f) * bandsPerOctave, 0.0f, (float) (numBands - 1)); } // 6.49 = log2 (90)

    // 0 empty, 1 crowded: an even spread over all bands would give each 1/16, and four times that counts as crowded.
    float crowding (float band) const
    {
        if (silence) return 0.0f;
        band = std::clamp (band, 0.0f, (float) (numBands - 1));
        const int i = std::min ((int) band, numBands - 2);
        const float f = band - (float) i;
        return std::min (1.0f, 0.25f * (float) numBands * (share[(size_t) i] * (1.0f - f) + share[(size_t) i + 1] * f));
    }

    std::array<float, numBands> share {};

private:
    struct Filter { float b0 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
    std::array<Filter, numBands> filters;
    std::array<float, numBands> power {};
    float follow = 0.001f;
    bool silence = true;
};
}
