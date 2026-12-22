// Headless checks of the ecosystem: rules and long-term survival.
#include "../core/agents/World.h"
#include <cstdio>
using namespace auspex;
static int failures = 0;
static void check (bool ok, const char* name, double value = 0)
{
    std::printf ("%s  %-56s %g\n", ok ? "ok  " : "FAIL", name, value);
    if (! ok) ++failures;
}

int main()
{
    const auto bank = SoundBank::builtIn();
    bool valid = true; double total = 0, full = 0, empty = 0; long ticks = 0; int foreign = 0, living = 0;
    World::Counters sum;
    std::printf ("seed: living (0/1/2) at the end of each season for two years\n");
    for (uint32_t seed = 1; seed <= 6; ++seed)
    {
        World w (bank, seed);
        std::printf ("%4u:", seed);
        for (int t = 0; t < 72000; ++t, ++ticks)
        {
            w.tick ({});
            if (t % 50 == 0)
                for (const auto& a : w.agents)
                {
                    if (! a.alive) continue;
                    if (! std::isfinite (a.position.length()) || a.position.length() > 1.3f || a.health > 160 || a.digestion < 0 || a.digestion >= 1
                        || a.phase < 0 || a.phase > 1 || a.sound < 0 || a.sound >= (int) bank.units.size()) valid = false;
                    ++living;
                    foreign += bank.units[(size_t) a.sound].pool != a.species;
                }
            for (int s = 0; s < 3; ++s) { const int n = w.population (s); total += n; full += n == 16; empty += n == 0; }
            if (t % 9000 == 8999) std::printf (" %2d/%2d/%2d", w.population (0), w.population (1), w.population (2));
        }
        std::printf ("\n");
        const auto& c = w.counters;
        sum.births += c.births; sum.starved += c.starved; sum.hunted += c.hunted; sum.oldAge += c.oldAge;
        sum.meals += c.meals; sum.conversions += c.conversions; sum.extinctions += c.extinctions;
    }
    std::printf ("births %d  starved %d  hunted %d  old age %d  meals %d  voices replaced %d  extinctions %d\n",
                 sum.births, sum.starved, sum.hunted, sum.oldAge, sum.meals, sum.conversions, sum.extinctions);
    const double mean = total / (double) ticks / 3;
    check (valid, "agents stay in bounds with valid state");
    check (mean > 3 && mean < 14, "mean population per species", mean);
    check (full / ticks / 3 < 0.35, "share of time a species is at its limit", full / ticks / 3);
    check (empty / ticks / 3 < 0.25, "share of time a species is extinct", empty / ticks / 3);
    check (sum.starved > 0 && sum.hunted > 0 && sum.oldAge > 0, "agents die in all three ways");
    check (foreign > living / 10, "share of agents singing a sound from another pool", (double) foreign / living);

    { World a (bank, 5), b (bank, 5); for (int t = 0; t < 5000; ++t) { a.tick ({}); b.tick ({}); }
      bool same = true; for (size_t i = 0; i < a.agents.size(); ++i) same &= a.agents[i].position.x == b.agents[i].position.x && a.agents[i].sound == b.agents[i].sound;
      check (same, "same seed, same world"); }

    { World w (bank, 3); WorldParams p; p.food = 0; p.speciesReturn = false;
      for (int t = 0; t < 60000; ++t) w.tick (p);
      check (w.population (0) + w.population (1) + w.population (2) == 0, "no food and no return: the world dies out"); }

    { WorldParams p; p.digestion = 0; World w (bank, 4); int f = 0;
      for (int t = 0; t < 20000; ++t) w.tick (p);
      for (auto& a : w.agents) f += a.alive && bank.units[(size_t) a.sound].pool != a.species;
      check (f == 0, "digestion 0: every agent keeps its species' sounds", f); }

    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
