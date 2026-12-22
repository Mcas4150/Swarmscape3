// Headless checks of the core. No JUCE. Prints a table and returns non-zero if anything fails.
#include "../core/Engine.h"
#include <chrono>
#include <cstdio>

using namespace swarmscape;
static int failures = 0;
static void check (bool ok, const char* name, double value = 0)
{
    std::printf ("%s  %-52s %g\n", ok ? "ok  " : "FAIL", name, value);
    if (! ok) ++failures;
}

static double cyclesPerNominal (float competition, float cycle, float stepCycles, float nominalCycles, double* spread = nullptr)
{
    MayLeonard m;
    m.setShape (competition, cycle, 1.0e-3f);
    m.setPopulations ({ 0.34f, 0.33f, 0.32f });
    int crossings = 0; double first = 0, last = 0; bool armed = false; float hi = 0, lo = 9;
    for (double t = 0; t < nominalCycles; t += stepCycles)
    {
        const auto x = m.advance (stepCycles);
        const float d = x[0] - x[1];
        if (d < -1e-4f) armed = true;
        else if (armed && d > 1e-4f && t > nominalCycles / 2) { armed = false; if (crossings++ == 0) first = t; last = t; }
        if (t > nominalCycles * 0.8) { hi = std::max (hi, x[0]); lo = std::min (lo, x[0]); }
    }
    if (spread) *spread = hi - lo;
    return crossings > 1 ? (crossings - 1) / (last - first) : 0;
}

int main()
{
    double spread;
    // competition exactly 1: neutral orbits, so small oscillations must run at the frequency asked for.
    const double tuned = cyclesPerNominal (1.0f, 0.5f, 0.01f, 60);
    check (std::abs (tuned - 1) < 0.03, "neutral orbit runs at the nominal frequency", tuned);

    cyclesPerNominal (0.7f, 0.5f, 0.01f, 200, &spread);
    check (spread < 1e-3, "competition < 1 settles", spread);
    const double slow = cyclesPerNominal (1.1f, 0.5f, 0.001f, 200, &spread);
    check (slow > 0 && spread > 0.8, "competition > 1 keeps cycling, swing", spread);
    const double fast = cyclesPerNominal (1.1f, 0.5f, 0.05f, 200);
    check (std::abs (fast / slow - 1) < 0.03, "same behaviour at LFO and audio step sizes, ratio", fast / slow);
    cyclesPerNominal (1.6f, 0.2f, 0.01f, 200, &spread);
    check (spread < 1e-3, "weak cycle: one species wins and stays", spread);

    // Corners of every knob, including full two-way feedback: must stay finite and inside +/-1.
    bool finite = true; int runs = 0; float peak = 0;
    for (float hz : { 0.02f, 440.0f, 4000.0f }) for (float chz : { 0.01f, 1000.0f }) for (float s : { 0.5f, 1.1f, 2.0f })
        for (float k : { 0.1f, 0.5f, 1.5f }) for (float fl : { 1e-9f, 1e-2f }) for (float mod : { 0.0f, 3.0f })
        {
            Engine e; e.prepare (48000);
            Params p; p.voice = { hz, s, k, fl }; p.climate = { chz, s, k, fl };
            p.climateToGrowth = p.climateToPitch = p.voiceToClimate = mod; p.level = 1;
            e.setParams (p); ++runs;
            for (int n = 0; n < 6000; ++n)
            {
                if (n % 2000 == 0) e.kick();
                float l, r; e.processSample (l, r);
                if (! std::isfinite (l + r)) finite = false;
                peak = std::max ({ peak, std::abs (l), std::abs (r) });
            }
        }
    check (finite, "all knob corners stay finite, settings tried", runs);
    check (peak <= 1.0f, "output peak", peak);

    auto cost = [] (Params p)
    {
        Engine e; e.prepare (48000); e.setParams (p);
        float sum = 0; const auto t0 = std::chrono::steady_clock::now();
        for (int n = 0; n < 96000; ++n) { float l, r; e.processSample (l, r); sum += l + r; }
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        return std::isfinite (sum) ? 100.0 * s / 2.0 : 1e9;
    };
    Params worst; worst.voice = { 4000, 2, 0.1f, 1e-3f }; worst.climate = { 1000, 2, 0.1f, 1e-3f }; worst.climateToPitch = 3;
    check (cost ({}) < 20, "CPU, default patch, % of one core", cost ({}));
    check (cost (worst) < 60, "CPU, worst patch, % of one core", cost (worst));
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
