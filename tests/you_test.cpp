// The ground's memory, and you as a creature.
#include "../core/WorldEngine.h"
#include <cstdio>
#include <memory>
using namespace swarmscape;

int failures = 0;
void check (bool ok, const char* what, double value = 0) { std::printf ("%s  %-60s %g\n", ok ? "ok  " : "FAIL", what, value); failures += ! ok; }
float centreHz (float band) { return Hearing::lowest * std::exp2 (band / 2); }

int main()
{
    const auto bank = SoundBank::builtIn();

    { // One place, one band: remembered there, not elsewhere, and forgotten in time.
      Ground g; for (int day = 0; day < 60; ++day) { g.add ({ 0.4f, 0.3f, 0 }, 6.4f, 2); g.age (180); }
      const auto here = g.at ({ 0.4f, 0.3f, 0 }), away = g.at ({ -0.6f, -0.5f, 0 });
      check (std::abs (std::log2 (here.hz[0] / centreHz (6.4f))) < 0.25f, "a place remembers the pitch sung in it, Hz", here.hz[0]);
      check (here.strength > 0.3f && away.strength < 0.01f, "only that place", here.strength);
      for (int day = 0; day < 100; ++day) g.age (180);
      const float later = g.at ({ 0.4f, 0.3f, 0 }).strength; check (later > 0.05f && later < here.strength, "100 silent days later it is weaker, but there", later);
      for (int day = 0; day < 1500; ++day) g.age (180);
      check (g.at ({ 0.4f, 0.3f, 0 }).strength < 0.01f, "in the end it forgets", g.at ({ 0.4f, 0.3f, 0 }).strength); }

    { // A living world marks its ground, differently in different places, and the mark outlives everyone.
      World w (bank, 3); WorldParams p; p.diet = 1; p.song = 0.8f; for (int t = 0; t < 36000; ++t) w.tick (p);
      int marked = 0; float low = 1e9f, high = 0; const auto look = [&] { marked = 0; for (int y = -3; y <= 3; ++y) for (int x = -3; x <= 3; ++x) if (const auto r = w.ground.at ({ 0.2f * (float) x, 0.2f * (float) y, 0 }); r.strength > 0.1f) { ++marked; low = std::min (low, r.hz[0]); high = std::max (high, r.hz[0]); } };
      look(); std::printf ("      after a year: %d of 49 places have a character, from %.0f to %.0f Hz\n", marked, low, high);
      check (marked > 8 && high > 2 * low, "territories sound different from each other", high / low);
      for (auto& a : w.agents) a.alive = false; p.speciesReturn = false; for (int t = 0; t < 3000; ++t) w.tick (p);
      look(); check (marked > 4, "the ground outlives the agents", marked);
      const WorldState saved = w; World other (bank, 9); other.restore (saved); check (std::abs (other.ground.at ({}).strength - w.ground.at ({}).strength) < 1e-9f, "it is part of a moment"); }

    { // The colour is heard, and doesn't make the world louder.
      double energy[2] {}, inBand[2] {}; for (int on = 0; on < 2; ++on)
      {
          auto e = std::make_unique<WorldEngine> (bank, 5); e->prepare (48000); WorldEngineParams p; p.space = 0; p.level = 0.1f; p.ground = (float) on; p.findGap = 0; p.giveWay = 0; Ear ear; ear.tune (centreHz (9.5f), 48000, 6);
          for (auto& c : e->getWorld().ground.cells) c[9] = c[10] = 400;
          for (int i = 0; i < 48000 * 8; ++i) { float l, r; e->processSample (p, l, r); const float x = l + r, y = ear.next (x); if (i > 48000) { energy[on] += x * x; inBand[on] += y * y; } }
      }
      const double change = 10 * std::log10 (energy[1] / energy[0]), more = 10 * std::log10 (inBand[1] / inBand[0]);
      check (more > 3, "the ground's resonance is heard, dB in its band", more); check (std::abs (change) < 3, "about as loud as before, dB", change); }

    // ---- You ----
    const auto note = [] (double t, double hz, double every, double length) { const double in = std::fmod (t, every); return (float) (0.0005 * std::sin (t * 700) + (in < length ? 0.1 * std::sin (6.2831853 * hz * t) * std::sin (3.14159265 * in / length) : 0.0)); };
    {
      YourVoice v; v.prepare (48000); int begun = 0; double loudest = 0, quiet = 0; float band = 0;
      for (int i = 0; i < 48000 * 6; ++i) { const double t = i / 48000.0, in = std::fmod (t, 0.5); const float y = v.next (note (t, 1200, 0.5, 0.2)); if (i < 48000) continue; loudest = std::max (loudest, (double) std::abs (y)); if (in > 0.42) quiet = std::max (quiet, (double) std::abs (y)); if (i % 480 == 0) { begun += v.hasBegun(); if (v.loudness() > 0.5f) band = v.band(); } }
      check (begun >= 10 && begun <= 11, "ten notes in five seconds are ten notes", begun);
      check (std::abs (centreHz (band) - 1200) < 120, "at the pitch they were played, Hz", centreHz (band));
      check (loudest > 0.3 && loudest < 0.6 && quiet < 0.02, "at an even level, and silent in between", loudest); }

    { // Standing in the middle and singing: hunters come and take pieces, which are marked as yours and from the room.
      int bites = 0, wrong = 0; bool died = false, back = false;
      for (uint32_t seed = 1; seed <= 3; ++seed)
      {
          auto e = std::make_unique<WorldEngine> (bank, seed); e->prepare (48000); WorldEngineParams p; p.world.diet = 1; p.world.song = 1; p.world.you = 1; p.world.speciesReturn = true; p.timeSpeed = 4; auto& w = e->getWorld(); int id = 0;
          for (int i = 0; i < 48000 * 40; ++i)
          {
              float l, r; e->processSample (p, l, r, note (i / 48000.0, 1100, 0.7, 0.25));
              if (i % 240 != 0) continue;
              if (const auto* relic = e->waitingRelic()) { if (relic->you) { ++bites; wrong += ! relic->fromRoom; } e->relicTaken(); }
              if (w.you >= 0) { back |= died; id = w.agents[(size_t) w.you].id; } else if (id > 0) died = true;
          }
      }
      check (bites > 3, "others bite pieces out of you", bites); check (wrong == 0, "and what is yours is never saved to disk by itself", wrong);
      check (died && back, "you can die, and you come back");
      }

    { // Fed or hungry: the same place among prey, with an ear for their voices or not.
      float left[2] {}; for (int fits = 0; fits < 2; ++fits) for (uint32_t seed = 1; seed <= 6; ++seed)
      {
          World w (bank, seed); WorldParams p; p.diet = 1; p.song = 1; p.you = 0; p.predation = 1; float sum = 0; int n = 0;
          for (int t = 0; t < 6000; ++t)
          {
              // Follow the nearest prey, as a person would.
              if (w.you >= 0) { const auto& me = w.agents[(size_t) w.you]; float best = 9; for (auto& b : w.agents) if (b.alive && b.species == 1) if (const float d = (b.position - me.position).length(); d < best) { best = d; p.youX = b.position.x; p.youY = b.position.y; p.youEar = fits ? b.band / 15 : (b.band > 7 ? 0.0f : 1.0f); } }
              w.tick (p); if (w.you >= 0) sum += w.agents[(size_t) w.you].health; ++n;
          }
          left[fits] += sum / (float) n / 6;
      }
      std::printf ("      mean health with a fitting ear %.0f, with the wrong one %.0f\n", left[1], left[0]);
      check (left[1] > left[0] + 10, "you go hungry if nobody sings in your band", left[1] - left[0]); }

    { // Your kin pick up your phrase.
      const auto away = [&] (bool sing) { double d = 0; int n = 0; for (uint32_t seed = 1; seed <= 6; ++seed) { World w (bank, seed); WorldParams p; p.diet = 0; p.song = 1; p.hunger = 0; p.predation = 0; p.you = 2; Song mine; mine.count = 3; mine.beat = 0.2f; for (size_t i = 0; i < 6; ++i) mine.notes[i] = { i % 3 == 2 ? 2.0f : 1.5f, i % 3 == 0 ? -0.5f : i % 3 == 1 ? 0.0f : 0.5f, 0, 0.6f, 1.0f };
          for (int t = 0; t < 12000; ++t) { const int in = t % 250; const int k = in / 30; w.fromYou = { sing && k < 3 && in % 30 < 15 ? 1.0f : 0.0f, 7.0f + (float) std::min (k, 2), sing && k < 3 && in % 30 == 0 }; if (w.you >= 0) for (auto& b : w.agents) if (b.alive && ! b.you && b.species == 2) { p.youX = b.position.x; p.youY = b.position.y; break; } w.tick (p); }
          for (auto& b : w.agents) if (b.alive && ! b.you && b.species == 2) { d += b.song.distanceTo (mine); ++n; } } return d / n; };
      const double with = away (true), without = away (false); check (with < 0.85 * without, "your kin learn your phrase, distance with and without", with / without); }

    { // Your voice stays out of the speakers unless you ask, and leaving leaves no trace of you in a moment.
      double out[2] {}; for (int hear = 0; hear < 2; ++hear) { WorldEngine e (bank, 1); e.prepare (48000); for (auto& a : e.getWorld().agents) a.alive = false; WorldEngineParams p; p.world.speciesReturn = false; p.world.you = 0; p.hearYou = (float) hear; for (int i = 0; i < 48000 * 3; ++i) { float l, r; e.processSample (p, l, r, note (i / 48000.0, 500, 0.5, 0.3)); out[hear] += l * l; }
        if (hear == 1) { const WorldState saved = e.getWorld(); World w (bank, 2); w.restore (saved); check (w.you < 0 && w.population (0) == 0, "you are not stored in a moment"); } }
      check (out[0] < 1e-9 && out[1] > 1, "you hear yourself only if you ask", out[1]); }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
