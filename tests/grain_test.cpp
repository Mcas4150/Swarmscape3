// Is a grain really where it should be between samples? Compares the grain stream with the exact formula. Then sound level, limits and cost.
#include "../core/WorldEngine.h"
#include <ctime>
#include <cstdio>
using namespace swarmscape;
static int failures = 0;
static void check (bool ok, const char* name, double value = 0)
{
    std::printf ("%s  %-60s %g\n", ok ? "ok  " : "FAIL", name, value);
    if (! ok) ++failures;
}

// Processor time this thread really used, so other programs can't change the answer much.
static double cpuSeconds() { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec + 1e-9 * (double) t.tv_nsec; }

static constexpr double tau = 6.283185307179586;
static double window (double x, double peak)
{
    if (x < 0 || x >= 1) return 0;
    const double s = x < peak ? x / peak : (1 - x) / (1 - peak);
    return s * s * (3 - 2 * s);
}

int main()
{
    SoundUnit sine; sine.samples.resize (48000);
    for (size_t i = 0; i < sine.samples.size(); ++i) sine.samples[i] = (float) std::sin (tau * 1000.0 * (double) i / 48000.0);
    Random rng (1);

    double worst = 0;
    for (float late : { 0.0f, 0.13f, 0.5f, 0.97f }) for (float first : { 10.25f, 40000.6f })
    {
        GrainVoice v; v.start ({ &sine, first, 1.37f, 700.3f, 0.3f, 1.0f }, late);
        for (int n = 0; n < 720; ++n)
        {
            const double t = n + (double) late, want = window (t / (double) 700.3f, 0.3) * std::sin (tau * 1000 * ((double) first + t * (double) 1.37f) / 48000);
            worst = std::max (worst, std::abs (want - (double) v.process (0, 0, {}, rng, [] { return GrainStart {}; })));
        }
    }
    check (worst < 2e-3, "one grain at fractional times, worst error", worst);

    // A steady stream at 441.3 Hz: its period is 108.77 samples, so every onset falls between samples.
    const double hz = 441.3, period = 48000 / hz; worst = 0;
    { GrainVoice v; const GrainStart g { &sine, 100.5f, 0.8f, 250.7f, 0.2f, 1.0f };
      const float onsets = (float) (hz / 48000);
      v.align (0, onsets);
      const double firstOnset = -1; // counted from the sample before the first one
      float drift = 0;
      for (int n = 0; n < 9600; ++n)
      {
          const float got = v.process (onsets, 0, {}, rng, [&] { return g; });
          double want = 0;
          for (int k = std::max (0, (int) ((n - firstOnset - 260) / period)); firstOnset + k * period <= n; ++k)
          { const double t = n - firstOnset - k * period; want += window (t / (double) 250.7f, 0.2) * std::sin (tau * 1000 * (100.5 + t * (double) 0.8f) / 48000); }
          drift = std::max (drift, (float) std::abs (want - (double) got));
      }
      check (drift < 0.01f, "stream at 441.3 Hz stays on time for 88 grains, worst error", drift); }

    const auto bank = SoundBank::builtIn();
    struct Case { const char* name; WorldEngineParams p; };
    std::array<Case, 10> cases {};
    cases[0].name = "default";
    cases[1].name = "life at 60x";                  cases[1].p.timeSpeed = 60;
    cases[2].name = "life at 400x";                 cases[2].p.timeSpeed = 400;
    cases[3].name = "microsound: 1 ms at 1000 Hz";  cases[3].p.grainMs = 1; cases[3].p.grainHz = 1000; cases[3].p.irregular = 0;
    cases[4].name = "every modulation at maximum";
    { auto& p = cases[4].p; p.neighbourToPitch = 4; p.neighbourToPosition = 20; p.neighbourToOnsets = 4; p.neighbourToLevel = 1; }
    cases[5].name = "worst case: maximum, dense, 400x";
    cases[5].p = cases[4].p; cases[5].p.timeSpeed = 400; cases[5].p.grainMs = 200; cases[5].p.grainHz = 4000; cases[5].p.level = 1; cases[5].p.world.food = 4;

    cases[6].name = "144 agents";                   cases[6].p.world.room = 48;
    cases[7] = cases[5]; cases[7].name = "worst case with 144 agents"; cases[7].p.world.room = 48;
    cases[8].name = "feeding on voices, as in the app";
    { auto& p = cases[8].p; p.world.diet = 1; p.world.song = 0.8f; p.world.weather = 0.4f; p.world.taste = 0.7f; p.world.huntByEar = 0.5f; }
    cases[9] = cases[8]; cases[9].name = "the same, on coloured ground, with you in it"; cases[9].p.ground = 1; cases[9].p.world.you = 1; cases[9].p.hearYou = 1;

    for (auto& c : cases)
    {
        WorldEngine e (bank, 2); e.prepare (48000);
        double energy = 0; float peak = 0; bool finite = true;
        const int seconds = 6, n = 48000 * seconds;
        const double t0 = cpuSeconds();
        for (int i = 0; i < n; ++i)
        {
            float l, r; e.processSample (c.p, l, r);
            finite &= std::isfinite (l + r); energy += l * l + r * r; peak = std::max ({ peak, std::abs (l), std::abs (r) });
        }
        const double cost = 100 * (cpuSeconds() - t0) / seconds;
        std::printf ("      %-34s rms %.3f  peak %.3f  CPU %.1f%%  year %.1f\n", c.name, std::sqrt (energy / (2 * n)), peak, cost, e.getWorld().day() / 360);
        check (finite && peak > 0.03f && peak <= 1.0f && cost < 60, c.name, cost);
    }

    { // Neighbour modulation must really change the sound, and only through neighbours.
      WorldEngineParams off, on; off.neighbourToPitch = 0; on.neighbourToPitch = 2;
      WorldEngine a (bank, 2), b (bank, 2); double diff = 0;
      for (int i = 0; i < 96000; ++i) { float l1, r1, l2, r2; a.processSample (off, l1, r1); b.processSample (on, l2, r2); diff += (l1 - l2) * (l1 - l2); }
      check (diff > 1, "neighbour modulation is heard", diff); }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
