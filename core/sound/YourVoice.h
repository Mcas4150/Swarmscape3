#pragma once
#include "Hearing.h"

// Turns whatever comes in (a voice, an instrument) into the voice of an agent: an even level, silence when you are silent, how loud and how high
// you are, and when a note begins.
namespace swarmscape
{
class YourVoice
{
public:
    void prepare (float newSampleRate) { *this = {}; sampleRate = newSampleRate; ear.prepare (newSampleRate); }

    float next (float x)
    {
        if (! std::isfinite (x)) x = 0;
        x = std::clamp (x, -4.0f, 4.0f);
        ear.hear (x);
        const float size = std::abs (x);
        envelope += (size > envelope ? 1.0f / (0.002f * sampleRate) : 1.0f / (0.06f * sampleRate)) * (size - envelope);
        slow += 1.0f / (0.05f * sampleRate) * (envelope - slow);
        // The noise of the room: falls to it quickly, climbs very slowly.
        room += (envelope < room ? 1.0f / (0.05f * sampleRate) : 1.0f / (20.0f * sampleRate)) * (envelope - room);
        loudest = std::max (std::max (envelope, 0.02f), loudest * (1.0f - 1.0f / (8.0f * sampleRate)));
        const bool open = envelope > std::max (0.002f, 3.0f * room);
        gate += 1.0f / ((open ? 0.003f : 0.08f) * sampleRate) * ((open ? 1.0f : 0.0f) - gate);
        rested += 1.0f;
        if (envelope < 1.2f * slow) ready = true; // it has to stop rising before another note can begin
        if (open && ready && envelope > 1.6f * slow && rested > 0.09f * sampleRate) { began = true; ready = false; rested = 0; }
        return gate * x * 0.4f / loudest;
    }

    float loudness() const { return gate * std::min (1.0f, envelope / loudest); }

    // Since the last time it was asked.
    bool hasBegun() { const bool b = began; began = false; return b; }

    // The band it sings in: the middle of its strongest bands. Stays where it was while you are silent.
    float band()
    {
        if (gate < 0.5f) return heard;
        ear.listen();
        const int top = (int) (std::max_element (ear.share.begin(), ear.share.end()) - ear.share.begin());
        float sum = 0, middle = 0;
        for (int b = std::max (0, top - 1); b <= std::min (Hearing::numBands - 1, top + 1); ++b) { sum += ear.share[(size_t) b]; middle += (float) b * ear.share[(size_t) b]; }
        if (sum > 0) heard = middle / sum;
        return heard;
    }

private:
    Hearing ear;
    float sampleRate = 48000, envelope = 0, slow = 0, room = 0.001f, loudest = 0.1f, gate = 0, rested = 0, heard = 8;
    bool began = false, ready = true;
};
}
