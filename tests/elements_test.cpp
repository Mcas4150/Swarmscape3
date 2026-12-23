// Rain and wind: drops that start between samples, fall where it rains and ring the bodies they hit; gusts that cross the map and tear at voices.
#include "../core/WorldEngine.h"
#include <cstdio>
#include <ctime>
#include <memory>
using namespace swarmscape;

int failures = 0;
void check (bool ok, const char* what, double value = 0) { std::printf ("%s  %-60s %g\n", ok ? "ok  " : "FAIL", what, value); failures += ! ok; }

// One front, held at its height.
void hold (Weather& w, int kind, float x = 0, float y = 0, float radius = 0.8f) { for (auto& f : w.fronts) f = {}; if (kind < 0) return; auto& f = w.fronts[0]; f.kind = kind; f.x = x; f.y = y; f.radius = radius; f.strength = 1; f.age = 0.5f; f.life = 1; f.vx = 0.05f; f.band = 8; }

int main()
{
    { // The same hit, half a sample later, must be the same ringing half a sample later: compare with twice the sample rate.
      Struck a, b; a.hit ({ 700, 1500, 3100 }, 0.5f, 1, 0.5f, 48000); b.hit ({ 700, 1500, 3100 }, 0.5f, 1, 0, 96000); b.next(); double off = 0; for (int i = 0; i < 4000; ++i) { off = std::max (off, (double) std::abs (a.next() - b.next())); b.next(); } check (off < 1e-3, "a hit between two samples rings from there", off); }

    { // Drops: how many, how evenly spread between samples, and from drizzle to hiss.
      double crest[3] {}, loud[3] {}; int k = 0;
      for (float amount : { 0.05f, 0.3f, 1.0f })
      { Elements e; e.prepare (48000); Weather w; hold (w, Weather::rain); double n = 0, lates = 0, squares = 0, two = 0, four = 0; int parts[4] {}; Ring::Gains round {}; float l, r;
        for (int i = 0; i < 48000 * 12; ++i) { e.next (w, amount, 0.5f, 0, l, r, round, [&] (float, float, float, float late) { if (i > 96000) { ++n; lates += late; ++parts[std::min (3, (int) (4 * late))]; } }); if (i > 96000) { two += l * l; four += (double) l * l * l * l; } } (void) squares;
        const double wanted = Elements::perSecond (amount) * 10; check (std::abs (n - wanted) < 5 * std::sqrt (wanted) + 0.02 * wanted, "drops per second", n / 10); if (amount > 0.9f) { int least = parts[0], most = parts[0]; for (int q : parts) { least = std::min (least, q); most = std::max (most, q); } check (std::abs (lates / n - 0.5) < 0.02 && least > 0.9 * most, "spread evenly between samples", lates / n); }
        crest[k] = four * 480000 / (two * two); loud[k++] = std::sqrt (two / 480000); }
      check (crest[0] > 25 && crest[2] < 6, "a drizzle is ticks, a downpour a hiss (kurtosis)", crest[0]); check (loud[0] < loud[1] && loud[1] < loud[2] && loud[2] < 0.3, "and louder as it falls harder", loud[2]); }

    { // Where it falls is where it sounds.
      bool there = true; for (int s = 0; s < 8; ++s) { Elements e; e.prepare (48000); Weather w; const float t = 6.2831853f * Ring::turn (s, 8); hold (w, Weather::rain, 0.8f * std::sin (t), 0.8f * std::cos (t), 0.2f); Ring::Gains round; std::array<double, 8> sum {}; float l, r; for (int i = 0; i < 48000 * 3; ++i) { round.fill (0); e.next (w, 0.4f, 0.5f, 8, l, r, round, [] (float, float, float, float) {}); for (size_t c = 0; c < 8; ++c) sum[c] += round[c] * round[c]; } there &= std::max_element (sum.begin(), sum.end()) - sum.begin() == s; } check (there, "a small shower comes from the speaker it is at"); }

    { // A gust crosses from the side it blows from, and is heard to.
      Elements e; e.prepare (48000); Weather w; hold (w, Weather::wind); Ring::Gains round {}; int crossings = 0; float l, r; std::array<float, Elements::maxGusts> last {}; double loudest = 0, leftFirst = 0, leftLast = 0;
      for (int i = 0; i < 48000 * 40; ++i) { e.next (w, 1, 0.5f, 0, l, r, round, [] (float, float, float, float) {}); loudest = std::max (loudest, (double) std::abs (l) + std::abs (r)); double x = 0, p = 0; for (size_t g = 0; g < last.size(); ++g) { const auto& gust = e.getGusts()[g]; if (gust.power > 0.01f) { x += gust.power * gust.x; p += gust.power; } if (last[g] < 0 && gust.x >= 0 && gust.power > 0.01f) ++crossings; last[g] = gust.x; } if (p > 0.05) { x /= p; const double side = (double) (l * l - r * r); if (x < -0.4) leftFirst += side; if (x > 0.4) leftLast += side; } }
      check (crossings >= 5, "gusts blow across the map with the wind", crossings); check (leftFirst > 0 && leftLast < 0 && loudest > 0.05 && loudest < 2, "and are heard moving from left to right", loudest); }

    const auto bank = SoundBank::builtIn();
    { // A silent agent in the rain rings at its own resonances; one that is out of the rain doesn't.
      const auto hear = [&] (float size, float at) { auto e = std::make_unique<WorldEngine> (bank, 3); e->prepare (48000); auto& w = e->getWorld(); WorldEngineParams p; p.world.weather = 1; p.weatherSound = 0.5f; p.world.speciesReturn = false; p.world.hunger = 0; p.world.predation = 0; p.world.food = 0; p.space = 0; p.solo = World::perSpecies; float l, r; const float hz = WorldEngine::bodyHz (bank.niche[1], size); Ear on, off; on.tune (hz, 48000, 8); off.tune (0.7f * hz, 48000, 8); double in = 0, out = 0;
          for (int i = 0; i < 48000 * 5; ++i) { if (i % 64 == 0) { hold (w.weather, Weather::rain, at, 0, 0.3f); for (int k = 0; k < World::numAgents; ++k) w.agents[(size_t) k].alive = false; auto& a = w.agents[World::perSpecies]; a.alive = a.grown = true; a.species = 1; a.id = 1; a.age = 1; a.lifespan = 1e6f; a.health = 90; a.position = {}; a.phase = 0; a.dna.fill (0.5f); a.dna[Agent::bodySize] = size; } e->processSample (p, l, r); if (i > 48000) { const float x = on.next (l), y = off.next (l); in += x * x; out += y * y; } } return std::pair { in, out }; };
      const auto small = hear (0.2f, 0), big = hear (0.8f, 0), dry = hear (0.2f, 0.9f); check (small.first > 3 * small.second && big.first > 3 * big.second, "a drop rings the body it hits at its own pitch", small.first / small.second); check (dry.first < 0.001 * small.first, "and nobody who stands in the dry", dry.first / small.first); }

    { // A gust makes a steady voice waver.
      const auto waver = [&] (int kind, float sound) { auto e = std::make_unique<WorldEngine> (bank, 3); e->prepare (48000); auto& w = e->getWorld(); WorldEngineParams p; p.world.weather = 1; p.weatherSound = sound; p.world.stages = 1; p.world.speciesReturn = false; p.world.hunger = p.world.predation = p.world.food = 0; p.space = 0; p.solo = World::perSpecies; p.body = 0; float l, r; double sum = 0, sq = 0, n = 0, part = 0;
          for (int i = 0; i < 48000 * 30; ++i) { if (i % 64 == 0) { hold (w.weather, kind); for (int k = 0; k < World::numAgents; ++k) w.agents[(size_t) k].alive = k == World::perSpecies; auto& a = w.agents[World::perSpecies]; a.species = 1; a.id = 1; a.age = 17; a.lifespan = 1000; a.grown = false; a.health = 90; a.position = {}; a.dna.fill (0.5f); } e->processSample (p, l, r); part += l * l; if (i % 960 == 959) { if (i > 96000 && (sound <= 0 || kind < 0 || e->getElements().gustAt ({}) > 0.45f)) { const double x = std::sqrt (part / 960); sum += x; sq += x * x; ++n; } part = 0; } } const double mean = sum / n; return std::sqrt (std::max (0.0, sq / n - mean * mean)) / mean; };
      const double calm = waver (-1, 0.5f), torn = waver (Weather::wind, 0.5f), off = waver (Weather::wind, 0); std::printf ("      wavering of a hum: calm %.2f, in gusts %.2f, with the sound off %.2f\n", calm, torn, off); check (torn > 1.3 * calm && torn > 1.3 * off, "a gust tears at the voices it passes", torn / calm); }

    { // The world does not notice at 0, and never depends on the speakers.
      const auto run = [&] (float sound, int ring, bool weather) { auto e = std::make_unique<WorldEngine> (bank, 5); e->prepare (48000); WorldEngineParams p; p.timeSpeed = 4; p.world.diet = 1; p.world.weather = weather ? 1.0f : 0.0f; p.weatherSound = sound; p.ring = ring; std::vector<float> x; float l, r; for (int i = 0; i < 48000 * 10; ++i) { e->processSample (p, l, r); x.push_back (l); } return x; };
      check (run (0, 0, false) == run (1, 0, false), "without weather its sound changes nothing"); const auto stereo = run (0.7f, 0, true); check (stereo == run (0.7f, 8, true), "the same world and stereo mix with eight speakers"); check (stereo != run (0, 0, true), "and with weather it can be heard"); }

    { // Life goes on in it.
      double alive[2] {}, level[2] {}; int gone[2] {};
      for (int on = 0; on < 2; ++on) for (uint32_t seed = 1; seed <= 4; ++seed) { auto e = std::make_unique<WorldEngine> (bank, seed); e->prepare (24000); WorldEngineParams p; p.timeSpeed = 20; p.world.diet = 1; p.world.weather = 1; p.world.change = 1; p.world.song = 0.8f; p.weatherSound = on ? 1.0f : 0.0f; float l, r, top = 0; double sq = 0; for (int i = 0; i < 24000 * 30; ++i) { e->processSample (p, l, r); top = std::max (top, std::abs (l)); sq += l * l; if (i % 24000 == 0) for (int s = 0; s < 3; ++s) { alive[on] += e->getWorld().population (s) / 360.0; gone[on] += e->getWorld().population (s) == 0; } } level[on] += std::sqrt (sq / 720000) / 4; if (! (top < 1.0f)) check (false, "finite", top); }
      std::printf ("      alive %.1f / %.1f, seconds without a species %d / %d, level %.3f / %.3f (silent / loud weather)\n", alive[0], alive[1], gone[0], gone[1], level[0], level[1]); check (alive[1] > 0.6 * alive[0], "storms leave enough alive", alive[1]); }

    { double cpu[2] {}; for (int on = 0; on < 2; ++on) { auto e = std::make_unique<WorldEngine> (bank, 4); e->prepare (48000); WorldEngineParams p; p.world.room = 48; p.world.diet = 1; p.world.weather = 1; p.ring = 8; p.weatherSound = on ? 1.0f : 0.0f; float l, r; const clock_t t = clock(); for (int i = 0; i < 48000 * 6; ++i) { if (i % 256 == 0) hold (e->getWorld().weather, Weather::rain); e->processSample (p, l, r); } cpu[on] = 100.0 * (double) (clock() - t) / CLOCKS_PER_SEC / 6; } check (cpu[1] - cpu[0] < 8, "a downpour on eight speakers, % of a core more", cpu[1] - cpu[0]); }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
