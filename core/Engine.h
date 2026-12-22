#pragma once
#include "dynamics/MayLeonard.h"

// Two ecosystems listening to each other: a climate (usually slow) and a voice (usually at audio rate).
// Both are the same equation and both run every sample, so either can be a season, an LFO or an oscillator.
namespace swarmscape
{
struct Shape
{
    float hz = 110.0f, competition = 1.1f, cycle = 0.5f, floor = 1.0e-3f;
};

struct Params
{
    Shape voice;
    Shape climate { 0.15f, 1.1f, 0.5f, 1.0e-3f };
    float climateToGrowth = 0.0f; // each climate species feeds its matching voice species
    float climateToPitch = 0.0f;  // octaves
    float voiceToClimate = 0.0f;  // the feedback path
    float level = 0.25f;
};

class Engine
{
public:
    using Vec = MayLeonard::Vec;
    static constexpr float maxHz = 8000.0f;

    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        dcCoeff = 1.0f - 6.2831853f * 8.0f / sampleRate;
        glide = 1.0f - std::exp (-1.0f / (0.02f * sampleRate));
        dcIn = {};
        dcOut = {};
        sinceCrossing = 0;
    }

    void setParams (const Params& p)
    {
        params = p;
        voice.setShape (p.voice.competition, p.voice.cycle, p.voice.floor);
        climate.setShape (p.climate.competition, p.climate.cycle, p.climate.floor);
    }

    // Knock the voice off balance. In the settling regime this rings it like a bell.
    void kick()
    {
        kickIndex = (kickIndex + 1) % 3;
        Vec p { 0.05f, 0.05f, 0.05f };
        p[(size_t) kickIndex] = 0.9f;
        voice.setPopulations (p);
    }

    void processSample (float& left, float& right)
    {
        voiceHz += glide * (params.voice.hz - voiceHz);
        climateHz += glide * (params.climate.hz - climateHz);
        level += glide * (params.level - level);
        toGrowth += glide * (params.climateToGrowth - toGrowth);
        toPitch += glide * (params.climateToPitch - toPitch);
        toClimate += glide * (params.voiceToClimate - toClimate);

        const auto& v = voice.populations();
        for (int i = 0; i < 3; ++i)
            climate.setGrowth (i, 1.0f + toClimate * (v[(size_t) i] - third));
        climateOut = climate.advance (climateHz / sampleRate);

        for (int i = 0; i < 3; ++i)
            voice.setGrowth (i, 1.0f + toGrowth * (climateOut[(size_t) i] - third));
        const float bend = std::exp2 (toPitch * (climateOut[0] - climateOut[1]));
        voiceOut = voice.advance (std::min (voiceHz * bend, maxHz) / sampleRate);

        measure();

        Vec s;
        for (size_t i = 0; i < 3; ++i)
        {
            dcOut[i] = voiceOut[i] - dcIn[i] + dcCoeff * dcOut[i];
            dcIn[i] = voiceOut[i];
            s[i] = dcOut[i];
        }

        // Species A left, B centre, C right. tanh keeps any setting inside +/-1.
        left  = std::tanh (level * 2.0f * (s[0] + 0.6f * s[1]));
        right = std::tanh (level * 2.0f * (s[2] + 0.6f * s[1]));
    }

    const Vec& voicePopulations() const { return voiceOut; }
    const Vec& climatePopulations() const { return climateOut; }

    // Full A-B-C cycles per second as they really happen; 0 when the voice has stopped cycling.
    float measuredHz() const { return measured; }

private:
    void measure()
    {
        const float d = voiceOut[0] - voiceOut[1];
        ++sinceCrossing;
        if (d < -0.005f)
            armed = true;
        else if (armed && d > 0.005f)
        {
            armed = false;
            measured = sampleRate / (float) sinceCrossing;
            sinceCrossing = 0;
        }
        else if ((float) sinceCrossing > 20.0f * sampleRate / std::max (voiceHz, 0.01f))
            measured = 0.0f;
    }

    static constexpr float third = 1.0f / 3.0f;

    Params params;
    MayLeonard voice, climate;
    Vec voiceOut {}, climateOut {}, dcIn {}, dcOut {};
    float sampleRate = 48000.0f, dcCoeff = 0.999f, glide = 0.001f;
    float voiceHz = 110.0f, climateHz = 0.15f, level = 0.0f, toGrowth = 0.0f, toPitch = 0.0f, toClimate = 0.0f;
    float measured = 0.0f;
    int sinceCrossing = 0, kickIndex = 0;
    bool armed = false;
};
}
