#pragma once
#include "SoundBank.h"

// One agent's grain stream, computed sample by sample so that anything, including another agent's output, can modulate it at audio rate.
// Timing follows InnerSpace's RealtimeGranulator: a grain starts at a fractional sample time, its window and read position start at the
// matching fractional offset, its length is not rounded, and the sound is read with Catmull-Rom interpolation.
namespace swarmscape
{
// What a grain is born with.
struct GrainStart
{
    const SoundUnit* unit = nullptr;
    float first = 0;      // where in the unit it starts reading, in samples of the unit
    float step = 1;       // unit samples per output sample
    float length = 1000;  // output samples, need not be whole
    float peak = 0.5f;    // where the window peaks: 0 percussive, 0.5 symmetrical, 1 reversed
    float amp = 1;
};

// What may change on every sample.
struct GrainModulation
{
    float speed = 1;      // multiplies the reading speed of every sounding grain
    float offset = 0;     // moves every read head, in samples of the unit
};

class GrainVoice
{
public:
    static constexpr int maxGrains = 6;
    static constexpr float maxOverlap = 5.0f, minLength = 4.0f;

    // onsets: grains per output sample at this instant (audio-rate modulation welcome).
    // irregular: 0 a steady pulse, whose rate is heard as a pitch; 1 random (Poisson) onsets.
    // makeGrain is asked for a GrainStart each time a grain is due.
    template <typename MakeGrain>
    float process (float onsets, float irregular, const GrainModulation& mod, Random& rng, MakeGrain&& makeGrain)
    {
        onsets = std::clamp (onsets, 0.0f, 0.5f);
        untilNext -= onsets;
        if (untilNext <= 0.0f && onsets > 0.0f)
        {
            // The onset fell between the previous sample and this one: `late` is how far into the grain this sample already is.
            const float late = std::min (1.0f, -untilNext / onsets);
            start (makeGrain(), late, mod.speed);
            const float random = irregular > 0.0f ? -std::log (1.0f - 0.9999f * rng.next()) : 1.0f;
            untilNext = std::max (0.0f, untilNext + (1.0f - irregular) + irregular * random);
        }

        float sum = 0;
        for (auto& g : grains)
            if (g.unit != nullptr) sum += g.next (mod);
        return sum;
    }

    // Restarts the pulse: the next onset comes `samples` from now.
    void align (float samples, float onsets) { untilNext = samples * onsets; }

    void start (const GrainStart& s, float late, float speed = 1.0f)
    {
        if (s.unit == nullptr || s.amp <= 0.0f) return;
        for (auto& g : grains)
            if (g.unit == nullptr) { g.begin (s, late, speed); return; }
    }

    bool sounding() const { for (auto& g : grains) if (g.unit != nullptr) return true; return false; }

private:
    struct Grain
    {
        const SoundUnit* unit = nullptr;
        const std::vector<float>* from = nullptr; // the sound itself, or one of its halves
        float scale = 1;      // samples of that per sample of the unit
        int whole = 0;        // the read head as whole + fraction: a single float would lose sub-sample precision late in the sound
        float fraction = 0, step = 1, along = 0, alongStep = 0, rise = 2, fall = 2, peak = 0.5f, amp = 1;

        void begin (const GrainStart& s, float late, float speed)
        {
            unit = s.unit;
            from = &unit->samples;
            scale = 1.0f;
            // Within half an octave of the original speed nothing audible folds back; from there on, read a slower copy.
            size_t level = 0;
            for (float fast = s.step * speed; fast > 1.4142f && level < unit->halves.size(); fast *= 0.5f, scale *= 0.5f) from = &unit->halves[level++];
            step = s.step * scale;
            amp = s.amp;
            alongStep = 1.0f / std::max (minLength, s.length);
            along = late * alongStep;
            peak = std::clamp (s.peak, 0.01f, 0.99f);
            rise = 1.0f / peak;
            fall = 1.0f / (1.0f - peak);
            const float first = s.first * scale;
            whole = (int) std::floor (first);
            fraction = first - (float) whole;
            move (late * step);
        }

        void move (float by)
        {
            fraction += by;
            const float carry = std::floor (fraction);
            whole += (int) carry;
            fraction -= carry;
        }

        float next (const GrainModulation& mod)
        {
            const float side = along < peak ? along * rise : (1.0f - along) * fall;
            const float window = side * side * (3.0f - 2.0f * side);
            const float out = amp * window * read (mod.offset * scale);
            move (step * mod.speed);
            along += alongStep;
            if (along >= 1.0f) unit = nullptr;
            return out;
        }

        float read (float offset) const
        {
            const float at = fraction + offset, floored = std::floor (at), f = at - floored;
            const int i = whole + (int) floored, size = (int) from->size();
            if (i < 1 || i + 2 >= size) return 0.0f;
            const float* y = from->data() + i;
            return y[0] + 0.5f * f * (y[1] - y[-1] + f * (2.0f * y[-1] - 5.0f * y[0] + 4.0f * y[1] - y[2] + f * (3.0f * (y[0] - y[1]) + y[2] - y[-1])));
        }
    };

    std::array<Grain, maxGrains> grains;
    float untilNext = 0;
};
}
