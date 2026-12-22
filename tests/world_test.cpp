// Headless checks of the ecosystem: rules and long-term survival.
#include "../core/agents/World.h"
#include <cstdio>
using namespace swarmscape;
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
                        || a.phase < 0 || a.phase > 1 || ! w.sounds.exists (a.sound)) valid = false;
                    ++living;
                    foreign += bank.units[(size_t) a.sound].pool != a.species;
                }
            for (int s = 0; s < 3; ++s) { const int n = w.population (s); total += n; full += n >= WorldParams().room; empty += n == 0; }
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
    check (mean > 0.2 * WorldParams().room && mean < 0.85 * WorldParams().room, "mean population per species", mean);
    check (full / ticks / 3 < 0.35, "share of time a species is at its limit", full / ticks / 3);
    check (empty / ticks / 3 < 0.25, "share of time a species is extinct", empty / ticks / 3);
    check (sum.starved > 0 && sum.hunted > 0 && sum.oldAge > 0, "agents die in all three ways");
    check (foreign > living / 10, "share of agents singing a sound from another pool", (double) foreign / living);

    // The ecology must hold together at every size.
    for (int room : { 8, 16, 48 })
    {
        double alive = 0, none = 0; long looks = 0;
        for (uint32_t seed = 1; seed <= 4; ++seed)
        {
            World w (bank, seed); WorldParams p; p.room = room;
            for (int t = 0; t < 72000; ++t) { w.tick (p); if (t % 50 == 0) for (int s = 0; s < 3; ++s) { const int n = w.population (s); alive += n; none += n == 0; ++looks; } }
        }
        std::printf ("      room for %2d: mean %.1f per species, extinct %.1f%% of the time\n", room, alive / looks, 100 * none / looks);
        check (alive / looks > 0.2 * room && alive / looks < 0.9 * room && none / looks < 0.35, "ecology holds at this size", room);
    }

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

    { // Taste: do agents end up eating what they like?
      const auto fuss = [&] (float taste)
      {
          double off = 0; int meals = 0;
          for (uint32_t seed = 1; seed <= 4; ++seed)
          {
              World w (bank, seed); WorldParams p; p.taste = taste;
              for (int t = 0; t < 30000; ++t)
              {
                  const auto before = w.agents; const auto ripe = w.ripe; w.tick (p);
                  if (t < 3000) continue;
                  for (size_t i = 0; i < before.size(); ++i)
                  {
                      const int f = w.foodTarget[i];
                      if (before[i].alive && w.agents[i].alive && f >= 0 && ripe[(size_t) f] && ! w.ripe[(size_t) f] && before[i].dna[Agent::pickiness] > 0.5f)
                      { off += (w.sounds[f].position - before[i].taste()).length(); ++meals; }
                  }
              }
          }
          return off / meals;
      };
      const double without = fuss (0), with = fuss (1);
      check (with < 0.85 * without, "taste: picky agents eat closer to what they like", with / without); }

    { // Hunting by ear: those caught should be louder than the prey around them, much more so than when hunters only see.
      const auto risk = [&] (float ear, double& empty)
      {
          double caught = 0, living = 0; long n = 0, looks = 0, checks = 0; empty = 0;
          for (uint32_t seed = 1; seed <= 8; ++seed)
          {
              World w (bank, seed); WorldParams p; p.huntByEar = ear;
              std::array<bool, World::numAgents> chased {};
              for (int t = 0; t < 40000; ++t)
              {
                  w.tick (p);
                  // How loud is an agent at the moment a hunter finds it, against how loud agents are in general?
                  std::array<bool, World::numAgents> now {};
                  for (auto& a : w.agents) if (a.alive && a.closest[Agent::prey] >= 0) now[(size_t) a.closest[Agent::prey]] = true;
                  for (size_t i = 0; i < now.size(); ++i) if (now[i] && ! chased[i]) { caught += w.agents[i].noise; ++n; }
                  chased = now;
                  if (t % 20 == 0) for (auto& a : w.agents) if (a.alive) { living += a.noise; ++looks; }
                  if (t % 100 == 0) for (int s = 0; s < 3; ++s) { empty += w.population (s) == 0; ++checks; }
              }
          }
          empty /= (double) checks;
          return (caught / (double) n) / (living / (double) looks);
      };
      double e0, e1; const double eye = risk (0, e0), ear = risk (1, e1);
      std::printf ("      noise of the found against everyone's: by eye %.2f, by ear %.2f\n", eye, ear);
      check (eye < 1.25 && ear > 1.3 * eye, "hunting by ear finds the loud", ear / eye);
      check (e1 < 0.3, "hunting by ear: share of time a species is extinct", e1); }

    { // Live sounds: fill every place, never replace one that is being sung.
      World w (bank, 2); std::vector<SoundUnit> heard (60, bank.units[40]); 
      for (auto& u : heard) { w.addLive (&u); for (int t = 0; t < 200; ++t) w.tick ({}); }
      int singing = 0; bool ok = true;
      for (auto& a : w.agents) if (a.alive) { ok &= w.sounds.exists (a.sound) && w.sounds.exists (a.meal); singing += a.sound >= SoundBank::maxUnits || a.meal >= SoundBank::maxUnits; }
      check (ok && singing > 0, "live sounds are eaten and sung, by agents", singing);
      const WorldState saved = w; World other (bank, 1); other.restore (saved); ok = true;
      for (auto& a : other.agents) if (a.alive) ok &= other.sounds.exists (a.sound) && other.sounds.exists (a.meal);
      for (int t = 0; t < 2000; ++t) other.tick ({});
      check (ok, "a moment with live sounds opens safely without them"); }

    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
