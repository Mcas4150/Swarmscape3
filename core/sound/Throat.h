#pragma once
#include "GrainVoice.h"

// A voice of an agent's own, made and not recorded: a membrane that is blown, pulses, and glides. One model covers frogs and birds, and everything
// between them. A loose membrane is rich in overtones and beats in loudness, like a frog. A tight one is pure and beats in pitch, like a bird.
// What the agent has eaten moves it: the rises, falls and pauses of that sound become its own. Everything is worked out sample by sample.
namespace swarmscape
{
class Throat
{
public:
    // How much of its voice an agent makes itself. A gene below a quarter is no throat at all, so a line can lose it, or grow one.
    static float share (float gene, float knob) { return std::clamp (knob, 0.0f, 1.0f) * std::clamp ((gene - 0.25f) / 0.75f, 0.0f, 1.0f); }
    static float pulseHz (float gene) { return 6.0f * std::exp2 (5.0f * gene); }              // 6 to 192 a second
    static float secondShare (float gene) { return std::clamp ((gene - 0.25f) / 0.75f, 0.0f, 1.0f); }
    static float secondOctaves (float gene) { return 0.01f + 0.75f * secondShare (gene) * secondShare (gene); } // from beating with the first to a sixth or more above it

    void shape (float pulse, float tension, float second, float sampleRate)
    {
        pulseStep = pulseHz (pulse) / sampleRate;
        loose = 1.0f - tension;
        rich = 0.7f * loose;
        other = secondShare (second);
        interval = power2 (secondOctaves (second));
        smooth = 1.0f - std::exp (-1.0f / (0.0007f * sampleRate));
    }

    // A note begins `in` samples from now (0..1). fresh: the first of a phrase, which starts the movement of the eaten sound again.
    void begin (float in, const Gesture& eaten, bool fresh)
    {
        gesture = eaten;
        if (fresh) along = 0;
        beat = -in * pulseStep;
        jitter = 1;
    }

    // step: cycles per sample. loud: 0..1. speed: how fast it goes through what it has eaten, in gestures per sample.
    // offset moves the membrane in time (samples), pace speeds the pulses up: both may change at audio rate.
    float next (float step, float loud, float speed, float offset, float pace, float irregular, Random& rng)
    {
        beat += pulseStep * pace * jitter;
        if (beat >= 1.0f) { beat -= std::floor (beat); jitter = power2 (irregular * (rng.next() - 0.5f)); }
        along += speed;
        along -= std::floor (along);

        const float open = opening (beat);
        const auto moved = gesture.at (along), late = gesture.at (along + 0.93f); // the second side follows a little behind
        amp += smooth * (loud * (1.0f - loose + 1.7f * loose * open) * (0.35f + 0.65f * moved.level) - amp);
        const float glide = (1.0f - loose) * 0.45f * (open - 0.4f), reach = 0.15f + 0.6f * (1.0f - loose);

        float y = membrane (first, step * power2 (glide + reach * moved.pitch), offset);
        if (other > 0.0f) y = (y + other * membrane (secondPhase, step * interval * power2 (reach * late.pitch - 0.5f * glide), offset)) / (1.0f + 0.6f * other);
        return 0.68f * amp * y;
    }

    bool sounding() const { return amp > 1.0e-4f; }
    float opened() const { return amp; }

    // A sine of x cycles, within 0.0002.
    static float sine (float x)
    {
        x -= std::floor (x + 0.5f);
        if (x > 0.25f) x = 0.5f - x; else if (x < -0.25f) x = -0.5f - x;
        const float u = 6.2831853f * x, q = u * u;
        return u * (1.0f + q * (-0.1666667f + q * (0.0083333f - 0.000195f * q)));
    }

private:
    // One beat: opens quickly, closes slowly, and is shut at both ends, so beats join without a click wherever they fall between samples.
    static float opening (float p)
    {
        if (p <= 0.0f) return 0;
        if (p < 0.15f) { const float x = p / 0.15f; return x * x * (3.0f - 2.0f * x); }
        const float x = (1.0f - p) / 0.85f;
        return x * x * x;
    }

    // Four partials, each left out before it reaches the top of what the sample rate can hold: no aliasing.
    float membrane (float& phase, float step, float offset) const
    {
        step = std::clamp (step, 0.0f, 0.45f);
        phase += step;
        phase -= std::floor (phase);
        const float x = phase + offset * step, s1 = sine (x), c = 2.0f * sine (x + 0.25f);
        const float s2 = c * s1, s3 = c * s2 - s1, s4 = c * s3 - s2;
        const auto room = [step] (float n) { return std::clamp ((0.46f - n * step) * 12.0f, 0.0f, 1.0f); };
        const float r2 = rich * rich;
        return (s1 + rich * room (2) * s2 + r2 * room (3) * s3 + r2 * rich * room (4) * s4) / (1.0f + 0.5f * r2);
    }

    Gesture gesture;
    float pulseStep = 0.001f, loose = 0.5f, rich = 0.3f, other = 0, interval = 1, smooth = 0.03f;
    float first = 0, secondPhase = 0.3f, beat = 0, jitter = 1, along = 0, amp = 0;
};
}
