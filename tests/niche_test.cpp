// Do agents really make room for each other? Do the wiring and saved moments do what they say?
#include "../core/WorldEngine.h"
#include <cstdio>
using namespace swarmscape;
static int failures = 0;
static void check (bool ok, const char* name, double value = 0)
{
    std::printf ("%s  %-64s %g\n", ok ? "ok  " : "FAIL", name, value);
    if (! ok) ++failures;
}

struct Heard { double overlap = 0, evenness = 0, tune = 0, atOnce = 0, rms = 0; };

// Runs a world and measures how crowded the sound is. overlap: chance that two agents share a band. evenness: spread of energy over bands, 0..1.
static Heard run (const SoundBank& bank, uint32_t seed, const WorldEngineParams& p, int seconds)
{
    WorldEngine e (bank, seed); e.prepare (48000);
    Heard h; int looks = 0; std::array<double, Hearing::numBands> total {};
    for (int i = 0; i < 48000 * seconds; ++i)
    {
        float l, r; e.processSample (p, l, r); h.rms += l * l + r * r;
        if (i < 48000 * seconds / 3 || i % 4800 != 0) continue;
        int pairs = 0, same = 0, calling = 0, clash = 0; double away = 0; int living = 0;
        for (int a = 0; a < World::numAgents; ++a)
        {
            if (! e.getWorld().agents[(size_t) a].alive) continue;
            ++living; away += std::abs (e.getWorld().agents[(size_t) a].tune);
            for (int b = 0; b < a; ++b)
                if (e.getWorld().agents[(size_t) b].alive)
                {
                    const bool share = std::abs (e.bandOf (a) - e.bandOf (b)) < 0.5f, both = e.loudness (a) > 0.2f && e.loudness (b) > 0.2f;
                    ++pairs; same += share; calling += share; clash += share && both;
                }
        }
        if (pairs == 0) continue;
        ++looks; h.overlap += (double) same / pairs; h.tune += away / living; h.atOnce += calling > 0 ? (double) clash / calling : 0;
        for (size_t b = 0; b < total.size(); ++b) total[b] += e.getHearing().share[b];
    }
    h.overlap /= looks; h.tune /= looks; h.atOnce /= looks; h.rms = std::sqrt (h.rms / (96000.0 * seconds));
    double sum = 0; for (double t : total) sum += t;
    for (double t : total) if (t > 0) h.evenness -= t / sum * std::log (t / sum) / std::log ((double) total.size());
    return h;
}

static Heard average (const SoundBank& bank, const WorldEngineParams& p)
{
    Heard m;
    for (uint32_t seed = 1; seed <= 4; ++seed)
    {
        const auto h = run (bank, seed, p, 15);
        m.overlap += h.overlap / 4; m.evenness += h.evenness / 4; m.tune += h.tune / 4; m.atOnce += h.atOnce / 4; m.rms += h.rms / 4;
    }
    return m;
}

int main()
{
    const auto bank = SoundBank::builtIn();
    WorldEngineParams off; off.findGap = off.giveWay = 0; off.timeSpeed = 4;
    auto gap = off; gap.findGap = 1;
    auto polite = off; polite.giveWay = 1;
    const auto a = average (bank, off), b = average (bank, gap), c = average (bank, polite);
    std::printf ("               share a band   even spread   octaves moved   same band at once   rms\n");
    for (auto& [n, h] : { std::pair { "off      ", a }, std::pair { "find gap ", b }, std::pair { "give way ", c } })
        std::printf ("    %s      %.3f         %.3f          %.2f             %.3f          %.3f\n", n, h.overlap, h.evenness, h.tune, h.atOnce, h.rms);
    check (b.overlap < 0.8 * a.overlap, "finding gaps: fewer agents share a band", b.overlap / a.overlap);
    check (b.evenness > a.evenness, "finding gaps: energy spreads over more bands", b.evenness - a.evenness);
    check (b.tune > 0.1 && b.tune < 1.4, "agents move, but not all to the limit, octaves", b.tune);
    check (c.atOnce < 0.85 * a.atOnce, "giving way: fewer calls on top of each other", c.atOnce / a.atOnce);
    check (c.rms > 0.4 * a.rms, "giving way does not silence the world", c.rms / a.rms);

    { // Wiring: each agent must be linked to the relation it was told to use.
      for (int relation = 0; relation < Agent::numRelations; ++relation)
      {
          WorldEngine e (bank, 5); e.prepare (48000); auto p = off; p.listenTo = relation; p.timeSpeed = 20;
          int right = 0, links = 0;
          for (int i = 0; i < 48000 * 5; ++i)
          {
              float l, r; e.processSample (p, l, r);
              if (i % 4800 != 0) continue;
              for (int k = 0; k < World::numAgents; ++k)
                  if (const int other = e.listeningTo (k); other >= 0 && e.linkDepth (k) > 0.05f)
                  {
                      const int s = k / World::perSpecies, o = other / World::perSpecies; ++links;
                      right += relation == 0 || (relation == 1 && o == s) || (relation == 2 && o == (s + 1) % 3) || (relation == 3 && o == (s + 2) % 3);
                  }
          }
          static const char* const names[] { "listens to nearest", "listens to kin", "listens to prey", "listens to predator" };
          check (links > 20 && right == links, names[relation], links);
      } }

    { // Going back to a saved moment must replay the same future.
      World w (bank, 9); for (int t = 0; t < 4000; ++t) w.tick ({});
      const WorldState saved = w; World other (bank, 1); other.restore (saved);
      for (int t = 0; t < 4000; ++t) { w.tick ({}); other.tick ({}); }
      bool same = w.counters.births == other.counters.births; for (size_t i = 0; i < w.agents.size(); ++i) same &= std::abs (w.agents[i].position.x - other.agents[i].position.x) < 1e-9f;
      check (same, "a saved moment continues the same way"); }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
