// Living together: pairs that sing in turns, flocks that sing as one, and growing up.
#include "../core/WorldEngine.h"
#include <cstdio>
#include <memory>
using namespace swarmscape;

int failures = 0;
void check (bool ok, const char* what, double value = 0) { std::printf ("%s  %-60s %g\n", ok ? "ok  " : "FAIL", what, value); failures += ! ok; }

// How alike a sound is to itself a given (fractional) number of samples later: 1 for a perfect tone.
double repeats (const std::vector<float>& x, double lag)
{
    double xy = 0, xx = 0, yy = 0; const size_t whole = (size_t) lag; const double f = lag - (double) whole;
    for (size_t i = 0; i + whole + 1 < x.size(); ++i) { const double y = (1 - f) * x[i + whole] + f * x[i + whole + 1]; xy += x[i] * y; xx += x[i] * x[i]; yy += y * y; }
    return xy / std::sqrt (xx * yy + 1e-20);
}

// A world with only n agents of one species, close together, who live for ever.
void only (World& w, int species, int n, float apart)
{
    for (int i = 0; i < World::numAgents; ++i) w.agents[(size_t) i].alive = false;
    w.ripe.fill (false); w.ripeNow = 0; // nothing to eat
    for (int i = 0; i < n; ++i)
    {
        auto& a = w.agents[(size_t) (species * World::perSpecies + i)]; a = {}; a.alive = a.grown = true; a.species = species; a.id = i + 1; a.age = 20; a.lifespan = 1e6f; a.health = 90; a.dna.fill (0.5f);
        a.position = Vec3 { std::cos (2.4f * (float) i), std::sin (2.4f * (float) i), 0 } * (apart * std::sqrt ((float) i)); a.sound = a.meal = w.sounds.bank.pools[(size_t) species][0];
        a.song.count = 3; a.song.beat = 0.2f; for (auto& note : a.song.notes) note = { 1, 0, 0, 0.6f, 1 };
    }
}

int main()
{
    const auto bank = SoundBank::builtIn(); WorldParams still; still.hunger = 0; still.predation = 0; still.speciesReturn = false; still.food = 0; still.song = 1; still.diet = 1; still.flocking = 0;

    { // Two alone must pair up, sing in turns, and one left behind must go on leaving gaps.
      World w (bank, 1); only (w, 1, 2, 0.05f); auto p = still; p.duets = 1; auto &a = w.agents[World::perSpecies], &b = w.agents[World::perSpecies + 1]; int t = 0; while (a.mate < 0 && t < 5000) { w.tick (p); ++t; }
      check (a.mate == World::perSpecies + 1 && b.mate == World::perSpecies && a.leads != b.leads, "two neighbours pair up, after days", 0.01 * t);
      int both = 0, one = 0, turns = 0, last = -1; for (t = 0; t < 12000; ++t) { w.tick (p); a.health = b.health = 90; const bool x = a.note >= 0, y = b.note >= 0; both += x && y; one += x != y; if (x != y) { const int who = x ? 0 : 1; turns += who != last; last = who; } }
      check (both == 0 && one > 1000, "they never sing at the same time", both); check (turns > 20, "and take turns", turns);
      b.alive = false; double most = 0, since = 0; int phrases = 0; bool was = false; for (t = 0; t < 2000; ++t) { w.tick (p); a.health = 90; const bool x = a.note >= 0; if (x && ! was) { ++phrases; if (phrases > 1) most = std::max (most, since); since = 0; } if (! x) since += 0.01; was = x; }
      check (a.widowed > 0 && phrases > 2 && most >= a.gap && a.gap > 0.3f, "the one left still leaves room for the other", a.gap); for (t = 0; t < 1000; ++t) w.tick (p); check (a.single(), "but not for ever"); }

    { // Children of two: whole blocks from either, and energy is shared, not made.
      World w (bank, 2); only (w, 1, 2, 0.05f); auto p = still; p.duets = 1; auto &a = w.agents[World::perSpecies], &b = w.agents[World::perSpecies + 1]; a.dna.fill (0.1f); b.dna.fill (0.9f); a.dna[Agent::cohesion] = 0.1f; int mixed = 0, broken = 0, born = 0; float before = 0; double made = 0;
      for (int t = 0; t < 60000 && born < 40; ++t) { a.health = b.health = 110; before = 220; const int births = w.counters.births; w.tick (p); if (w.counters.births == births || a.mate < 0) continue;
          for (int k = 2; k < World::perSpecies; ++k) if (auto& c = w.agents[(size_t) (World::perSpecies + k)]; c.alive) { ++born; made = std::max (made, (double) (a.health + b.health + c.health - before)); const auto high = [&] (int g) { return c.dna[(size_t) g] > 0.5f; }; bool same = true; for (int g : { (int) Agent::pulse, (int) Agent::tension, (int) Agent::second }) same &= high (g) == high (Agent::throat); broken += ! same; bool all = true; for (int g : { (int) Agent::pitch, (int) Agent::bodySize, (int) Agent::stretch, (int) Agent::throat }) all &= high (g) == high (0); mixed += ! all; c.alive = false; } }
      check (born >= 20 && mixed > born / 2 && broken == 0, "children mix both, in whole blocks", (double) mixed / std::max (1, born)); check (made < 0.1, "and cost what they are given", made); }

    { // Growing up.
      World w (bank, 3); only (w, 1, 1, 0); auto p = still; p.stages = 1; auto& a = w.agents[World::perSpecies]; a.grown = false; a.age = 0; const int meal = w.sounds.bank.pools[2][0]; int seen[3] {}, wrong = 0, last = 0; bool sang = false; float moved = 0; Vec3 at;
      for (int t = 0; t < 4000; ++t) { w.tick (p); if (t == 500) { a.meal = meal; a.digestion = 0.2f; } ++seen[a.stage]; wrong += a.stage < last; if (a.stage == Agent::cocoon && last == Agent::larva) at = a.position; if (a.stage == Agent::cocoon) { moved = std::max (moved, (a.position - at).length()); sang |= w.callAt[World::perSpecies] >= 0; } last = a.stage; }
      check (wrong == 0 && std::abs (seen[0] - 1600) < 5 && std::abs (seen[1] - 700) < 5 && a.grown, "larva, cocoon, adult: 16 and 7 days with middling genes", 0.01 * seen[0]); check (! sang && moved < 0.06f, "a cocoon keeps still and does not call", moved); check (a.sound == meal && a.digestion <= 0, "it comes out with the voice it ate"); }
    { const auto hear = [&] (float age) { auto e = std::make_unique<WorldEngine> (bank, 3); e->prepare (48000); auto& w = e->getWorld(); only (w, 1, 1, 0); auto& a = w.agents[World::perSpecies]; a.grown = age < 0; a.age = std::abs (age); WorldEngineParams p; p.world = still; p.world.stages = 1; p.space = 0; p.body = 0; p.giveWay = 0; p.neighbourToPitch = 0; p.timeSpeed = 0.5f; int loud = 0; float top = 0; std::vector<float> x; for (int i = 0; i < 48000 * 8; ++i) { float l, r; e->processSample (p, l, r); x.push_back (l); top = std::max (top, std::abs (l)); } double level = 0; for (size_t i = 48000; i < x.size(); ++i) { level = std::max ((double) std::abs (x[i]), level * 0.9998); loud += level > 0.1 * top; } return (double) loud / (double) (x.size() - 48000); };
      const double larva = hear (1), cocoon = hear (17), adult = hear (-20); std::printf ("      sounding: larva %.2f, cocoon %.2f, adult %.2f of the time\n", larva, cocoon, adult); check (cocoon > 0.9 && larva < 0.6 * adult, "larvae click, cocoons hum, adults sing", cocoon); }

    { // A tight flock becomes one tone; loose or with Fuse at 0 it does not.
      const auto hear = [&] (float fuse, float apart, int n, double& hz, std::vector<float>& x) { auto e = std::make_unique<WorldEngine> (bank, 4); e->prepare (48000); auto& w = e->getWorld(); only (w, 1, n, apart); for (auto& a : w.agents) a.age = 0.3f * a.lifespan; WorldEngineParams p; p.world = still; p.world.fuse = fuse; p.world.song = 0; p.space = 0; p.findGap = 0; p.giveWay = 0; p.neighbourToPitch = 0; p.timeSpeed = 2; float l, r, fused = 0;
          const auto pin = [&] { for (int i = 0; i < n; ++i) { auto& a = w.agents[(size_t) (World::perSpecies + i)]; a.position = Vec3 { std::cos (2.4f * (float) i), std::sin (2.4f * (float) i), 0 } * (apart * std::sqrt ((float) i)); fused += a.fused / (float) n; } };
          for (int i = 0; i < 48000 * 6; ++i) { if (i % 240 == 0) pin(); e->processSample (p, l, r); } fused = 0; pin(); const float firm = fused; x.clear(); for (int i = 0; i < 24000; ++i) { if (i % 240 == 0) pin(); e->processSample (p, l, r); x.push_back (l); } hz = e->flockHz (World::perSpecies); return firm; };
      double hz = 0, none = 0; std::vector<float> x, y, z; const float firm = hear (1, 0.01f, 10, hz, x), loose = hear (1, 0.2f, 10, none, y); hear (0, 0.01f, 10, none, z);
      check (firm > 0.9f && loose < 0.05f, "ten close together fuse, ten far apart don't", firm); check (hz > 60 && hz < 200, "into a pitch", hz);
      const double tone = repeats (x, 48000 / hz); check (tone > 0.8 && tone > 1.5 * repeats (z, 48000 / hz), "that repeats exactly, period after period", tone); std::printf ("      without fusing: %.2f\n", repeats (z, 48000 / hz)); 
      std::vector<float> wide; hear (1, 0.02f, 10, none, wide); double rx = 0, d = 0; double sx = 0, sy = 0; for (size_t i = 0; i < x.size(); ++i) { sx += x[i] * x[i]; sy += wide[i] * wide[i]; } (void) rx; d = std::abs (10 * std::log10 (sx / sy)); check (repeats (wide, 48000 / hz) > 0.6 && d < 12, "a wider flock still sings one pitch, dB apart", d); }

    { // The same moment twice.
      World a (bank, 9); WorldParams p; p.duets = p.stages = p.fuse = 0.7f; p.song = 1; p.diet = 1; for (int t = 0; t < 30000; ++t) a.tick (p); World b (bank, 1); b.restore (a); for (int t = 0; t < 5000; ++t) { a.tick (p); b.tick (p); } bool same = true; int pairs = 0; for (size_t i = 0; i < a.agents.size(); ++i) { same &= a.agents[i].alive == b.agents[i].alive && (! a.agents[i].alive || (a.agents[i].mate == b.agents[i].mate && std::abs (a.agents[i].position.x - b.agents[i].position.x) <= 0)); pairs += a.agents[i].alive && a.agents[i].mate >= 0; } check (same && pairs > 0, "a saved world of pairs goes on the same", pairs);
      for (auto& c : a.agents) if (c.alive) { c.mate = 7; break; } b.restore (a); b.tick (p); bool sound = true; for (int i = 0; i < World::numAgents; ++i) if (const auto& c = b.agents[(size_t) i]; c.alive && c.mate >= 0) sound &= b.agents[(size_t) c.mate].mate == i; check (sound, "a broken file makes no broken pairs"); }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
