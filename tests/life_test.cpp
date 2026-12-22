// Weather, what the dead leave, hearing one agent alone, and family records.
#include "../core/WorldEngine.h"
#include "../core/sound/Corpus.h"
#include <cstdio>
#include <memory>
#include <numeric>
#include <thread>
using namespace swarmscape;
static int failures = 0;
static void check (bool ok, const char* name, double value = 0)
{
    std::printf ("%s  %-64s %g\n", ok ? "ok  " : "FAIL", name, value);
    if (! ok) ++failures;
}

int main()
{
    const auto bank = SoundBank::builtIn();

    { // The seasons bring their own weather, and life goes on in it.
      std::array<std::array<int, 4>, 4> seen {}; double none = 0, alive = 0; long looks = 0; bool valid = true;
      for (uint32_t seed = 1; seed <= 4; ++seed)
      {
          World w (bank, seed); WorldParams p; p.weather = 1; p.change = 0.5f; std::array<int, 4> before { -1, -1, -1, -1 };
          for (int t = 0; t < 72000; ++t)
          {
              w.tick (p);
              for (size_t f = 0; f < 4; ++f) { const int k = w.weather.fronts[f].kind; if (k >= 0 && before[f] < 0) ++seen[(size_t) (w.yearPhase() * 4)][(size_t) k]; before[f] = k; }
              if (t % 50 == 0) for (int s = 0; s < 3; ++s) { alive += w.population (s); none += w.population (s) == 0; ++looks; }
              if (t % 50 == 0) for (auto& a : w.agents) if (a.alive) valid &= std::isfinite (a.position.length()) && a.position.length() < 1.4f;
          }
      }
      for (size_t s = 0; s < 4; ++s) std::printf ("      %-7s wind %2d  rain %2d  cold %2d  fog %2d\n", World::seasonName ((float) s * 0.25f + 0.01f), seen[s][0], seen[s][1], seen[s][2], seen[s][3]);
      check (seen[0][1] > seen[3][1] && seen[3][2] > seen[1][2], "spring is wetter and winter colder");
      check (valid && none / looks < 0.35 && alive / looks > 6, "the ecology holds in full weather, mean per species", alive / looks); }

    { // Rain: agents standing in it leave the band it fills, if they look for gaps.
      const auto inBand = [&] (float findGap)
      {
          std::array<long, 12> in {}, all {}; // twelve worlds, four at a time: fewer differ too much by chance
          const auto live = [&] (uint32_t seed)
          {
              auto e = std::make_unique<WorldEngine> (bank, seed); e->prepare (48000); WorldEngineParams p; p.timeSpeed = 15; p.world.weather = 1; p.world.change = 0.3f; p.findGap = findGap; p.giveWay = 0; p.remains = 0;
              for (int i = 0; i < 48000 * 14; ++i)
              {
                  float l, r; e->processSample (p, l, r); if (i % 2400 != 0) continue;
                  for (int k = 0; k < World::numAgents; ++k) if (const auto& a = e->getWorld().agents[(size_t) k]; a.alive && a.sky.rain > 0.5f) { ++all[seed - 1]; in[seed - 1] += std::abs (e->bandOf (k) - a.sky.rainBand) < 1.5f; }
              }
          };
          for (uint32_t from = 1; from <= 12; from += 4) { std::vector<std::thread> at; for (uint32_t seed = from; seed < from + 4; ++seed) at.emplace_back (live, seed); for (auto& t : at) t.join(); }
          const long inside = std::accumulate (in.begin(), in.end(), 0L), looks = std::accumulate (all.begin(), all.end(), 0L);
          std::printf ("      in the rain's band, find a gap %.0f: %.3f of %ld looks\n", (double) findGap, (double) inside / (double) looks, looks);
          return (double) inside / (double) looks;
      };
      const double stay = inBand (0), leave = inBand (1);
      check (leave < 0.8 * stay, "agents sing around the rain", leave / stay); }

    { // The dead: a stand-in for the app's collecting thread. Remains must be eaten and sung, never be copied too often, and fade.
      // One world proves little, so this judges the average of four.
      double mostSum = 0; int oldest = 0, fewest = 1000, unfaded = 0; double quietest = 1; bool sound = true; const timbre::Map map (bank);
      for (uint32_t seed = 3; seed < 7; ++seed) {
      WorldEngine e (bank, seed); e.prepare (48000); WorldEngineParams p; p.timeSpeed = 20; p.remains = 1; p.world.song = 1; p.world.digestion = 0.6f;
      std::vector<std::unique_ptr<SoundUnit>> kept; int eldest = 0, most = 0;
      for (int i = 0; i < 48000 * 25; ++i)
      {
          float l, r; e.processSample (p, l, r); sound &= std::isfinite (l);
          if (const auto* relic = i % 480 == 0 && e.waitingOffer() == nullptr ? e.waitingRelic() : nullptr)
          {
              auto u = std::make_unique<SoundUnit>(); u->samples.assign (relic->samples.begin(), relic->samples.begin() + relic->length);
              double energy = 0; for (float v : u->samples) energy += v * v; quietest = std::min (quietest, std::sqrt (energy / relic->length));
              tidy (u->samples); map.place (*u); u->makeHalves(); u->position = relic->position; u->generation = relic->generation; eldest = std::max (eldest, u->generation);
              e.relicTaken(); if (e.offer (u.get())) kept.push_back (std::move (u));
          }
          if (i % 4800 == 0) { int now = 0; for (auto& a : e.getWorld().agents) now += a.alive && e.getWorld().sounds[a.sound].generation > 0; most = std::max (most, now); }
      }
      std::printf ("      %d remains, oldest generation %d, at most %d agents singing them at once, quietest rms %.4f\n", (int) kept.size(), eldest, most, quietest);
      mostSum += most; oldest = std::max (oldest, eldest); fewest = std::min (fewest, (int) kept.size());
      WorldParams wp; wp.food = 0; wp.speciesReturn = false; auto& w = e.getWorld(); for (int t = 0; t < 13000 + 64; ++t) w.tick (wp);
      int left = 0; for (int id = SoundSet::firstRemains; id < SoundSet::maxEdible; ++id) left += w.ripe[(size_t) id];
      unfaded += left; }
      check (sound && fewest > 10 && mostSum / 4 > 3, "the dead are eaten and sung again", mostSum / 4);
      check (oldest >= 2, "copies of copies", oldest);
      check (quietest > 1e-4, "no remains are silent", quietest);
      check (unfaded == 0, "what nobody eats fades", unfaded); }

    { // Living on each other: the ecology must hold, voices must pass round and change, and ears must find where their prey sings.
      const timbre::Map map (bank); double alive = 0, none = 0; long looks = 0; int bites = 0, eldest = 0, foreign = 0, singers = 0, unheard = 0, lost = 0, fromBank = 0; bool timely = true; double fits = 0, chance = 0; long pairs = 0; 
      for (uint32_t seed = 1; seed <= 4; ++seed)
      {
          auto e = std::make_unique<WorldEngine> (bank, seed); e->prepare (48000); WorldEngineParams p; p.timeSpeed = 20; p.world.diet = 1; p.world.song = 1; p.world.huntByEar = 0.5f; std::vector<std::unique_ptr<SoundUnit>> kept; auto& w = e->getWorld(); std::vector<int> parents { 0 }; double lastDay = 0;
          for (int i = 0; i < 48000 * 25; ++i)
          {
              float l, r; e->processSample (p, l, r);
              if (const auto* relic = i % 240 == 0 && e->waitingOffer() == nullptr ? e->waitingRelic() : nullptr)
              {
                  auto u = std::make_unique<SoundUnit>(); u->samples.assign (relic->samples.begin(), relic->samples.begin() + relic->length);
                  if (relic->eater > 0) { Ear::taste (u->samples, relic->earHz, 48000); ++bites; }
                  tidy (u->samples); map.place (*u); u->makeHalves(); u->position = relic->position; u->generation = relic->generation; u->eater = relic->eater; eldest = std::max (eldest, u->generation);
                  u->uid = (int) parents.size(); parents.push_back (relic->parent); lost += relic->parent == 0 || relic->parent >= u->uid || -relic->parent > (int) bank.units.size(); fromBank += relic->parent < 0; timely &= relic->day >= lastDay; lastDay = relic->day;
                  e->relicTaken(); if (e->offer (u.get())) kept.push_back (std::move (u));
              }
              if (i % 2400 != 0) continue;
              for (int s = 0; s < 3; ++s) { alive += w.population (s); none += w.population (s) == 0; ++looks; }
              if (i < 48000 * 10) continue;
              for (int k = 0; k < World::numAgents; ++k) unheard += w.agents[(size_t) k].alive && (e->singingAt (k) > std::log2 (16000.0f) || e->singingAt (k) < std::log2 (40.0f));
              for (auto& a : w.agents) if (a.alive)
              {
                  ++singers; foreign += w.sounds[a.sound].generation > 0;
                  for (auto& b : w.agents) if (b.alive && b.species == (a.species + 1) % 3) { fits += a.fit (b); Agent other = a; other.dna[Agent::ear] = (float) (pairs % 16) / 15.0f; chance += other.fit (b); ++pairs; }
              }
          }
          const auto& c = w.counters; std::printf ("      seed %u: %d/%d/%d alive, born %d, eaten %d, starved %d, old %d\n", seed, w.population (0), w.population (1), w.population (2), c.births, c.hunted, c.starved, c.oldAge);
      }
      std::printf ("      mean %.1f per species, extinct %.1f%%, %d mouthfuls, generation %d, %.0f%% sing something bitten from another. fit %.2f, by chance %.2f\n", alive / looks, 100 * none / looks, bites, eldest, 100.0 * foreign / singers, fits / pairs, chance / pairs);
      check (alive / looks > 6 && alive / looks < 28 && none / looks < 0.3, "a world that lives on its own voices holds together", alive / looks);
      check (foreign > singers / 3 && eldest > 4, "voices pass round the ring and change", eldest);
      check (lost == 0 && timely && fromBank > 0 && fromBank < bites, "every piece knows the older sound it came from", lost);
      check (unheard < singers / 50, "voices stay where they can be heard, share that don't", (double) unheard / singers);
      check (fits > 1.3 * chance, "ears are where the prey sings", fits / chance); }

    { // Alone: only the chosen agent is heard, and the world does not notice.
      WorldEngine all (bank, 4), one (bank, 4); all.prepare (48000); one.prepare (48000); WorldEngineParams p, q; p.space = q.space = 0; p.level = q.level = 0.01f; int who = 0; double off = 0, sum = 0;
      for (int i = 0; i < 48000 * 6; ++i)
      {
          if (i % 480 == 0 && ! one.getWorld().agents[(size_t) who].alive) for (who = 0; ! one.getWorld().agents[(size_t) who].alive; ) ++who;
          q.solo = who; float l, r, l1, r1; all.processSample (p, l, r); one.processSample (q, l1, r1); off += std::abs (l - l1); sum += std::abs (l1);
      }
      bool same = true; for (size_t i = 0; i < all.getWorld().agents.size(); ++i) same &= std::abs (all.getWorld().agents[i].position.x - one.getWorld().agents[i].position.x) < 1e-7f;
      check (sum > 0 && off > sum, "one agent alone is heard alone", sum / off);
      check (same, "listening to one agent changes nothing in the world"); }

    { // Records, and going back to a stormy moment.
      World w (bank, 6); WorldParams p; p.weather = 1; for (int t = 0; t < 20000; ++t) w.tick (p);
      bool ok = true; int children = 0; for (auto& a : w.agents) if (a.alive) { ok &= a.id > 0 && a.id <= w.nextId && a.parent < a.id && (a.generation == 0) == (a.parent == 0); children += a.children; }
      check (ok && children > 0 && w.nextId == w.counters.births, "family records are consistent", children);
      const WorldState saved = w; World other (bank, 1); other.restore (saved); for (int t = 0; t < 4000; ++t) { w.tick (p); other.tick (p); }
      bool same = true; for (size_t i = 0; i < w.agents.size(); ++i) same &= std::abs (w.agents[i].position.x - other.agents[i].position.x) < 1e-9f;
      check (same, "a saved stormy moment continues the same way"); }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
