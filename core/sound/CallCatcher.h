#pragma once
#include "../Maths.h"
#include <vector>

// Listens to a microphone and cuts out the calls: anything that rises clearly above the background, up to its next silence.
// Light enough for a speaker node. It allocates, so run it beside the audio thread, not on it.
namespace swarmscape
{
class CallCatcher
{
public:
    explicit CallCatcher (float rate) : sampleRate (rate), step ((int) (rate * 0.005f)) {}

    // Calls found (std::vector<float>&&) with each finished call, at the microphone's own sample rate.
    template <typename Found> void hear (const float* x, int n, Found&& found)
    {
        for (int i = 0; i < n; ++i)
        {
            recent.push_back (x[i]);
            energy += x[i] * x[i];
            if (++counted < step) continue;
            const float db = 10.0f * std::log10 (energy / (float) step + 1.0e-10f);
            energy = 0;
            counted = 0;
            judge (db, found);
        }
    }

    bool isCatching() const { return catching; }
    float backgroundDb() const { return background; }

private:
    template <typename Found> void judge (float db, Found& found)
    {
        const float tick = 0.005f;
        heardFor += tick;
        if (heardFor < 0.3f) { background = heardFor <= 2 * tick ? db : std::max (background, db); trim(); return; } // get to know the room first

        if (! catching)
        {
            // The background follows quiet quickly and loud slowly, so a call doesn't become the background.
            background += (db < background ? 0.05f : 0.004f) * (db - background);
            if (db > background + 12.0f && db > -55.0f) { catching = true; quiet = 0; }
            else trim();
            return;
        }
        quiet = db < background + 7.0f ? quiet + tick : 0.0f;
        const float seconds = (float) recent.size() / sampleRate;
        if (quiet < 0.12f && seconds < 1.8f) return;

        if (seconds - quiet > 0.12f)
        {
            recent.resize (recent.size() - (size_t) (std::max (0.0f, quiet - 0.03f) * sampleRate));
            found (std::move (recent));
        }
        if (quiet < 0.12f) background += 0.25f * (db - background); // still loud after the longest call: it may be the new background
        recent.clear();
        catching = false;
    }

    void trim() // keep 25 ms, so the start of a call isn't lost
    {
        const auto keep = (size_t) (0.025f * sampleRate);
        if (recent.size() > keep) recent.erase (recent.begin(), recent.end() - (long) keep);
    }

    const float sampleRate;
    const int step;
    std::vector<float> recent;
    float energy = 0, background = -60, quiet = 0, heardFor = 0;
    int counted = 0;
    bool catching = false;
};
}
