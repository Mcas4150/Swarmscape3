// Clean pitch shifting, songs and dialects, bodies, and the place.
#include "../core/WorldEngine.h"
#include <cstdio>
using namespace swarmscape;
static int failures = 0;
static void check (bool ok, const char* name, double value = 0)
{
    std::printf ("%s  %-64s %g\n", ok ? "ok  " : "FAIL", name, value);
    if (! ok) ++failures;
}
static constexpr double tau = 6.283185307179586;
static double levelAt (const std::vector<float>& x, double hz) // amplitude of one frequency
{
    double c = 0, s = 0, w = 0;
    for (size_t i = 0; i < x.size(); ++i) { const double g = 0.5 - 0.5 * std::cos (tau * (double) i / (double) x.size()); c += g * x[i] * std::cos (tau * hz * (double) i / 48000); s += g * x[i] * std::sin (tau * hz * (double) i / 48000); w += g; }
    return 2 * std::sqrt (c * c + s * s) / w;
}
static double rms (const std::vector<float>& x) { double e = 0; for (float v : x) e += v * v; return std::sqrt (e / (double) x.size()); }

int main()
{
    { // A sine played much faster: it must keep its level if it still fits, and vanish if it doesn't, instead of folding back.
      const auto play = [] (double hz, float step, bool halves)
      {
          SoundUnit u; u.samples.resize (96000); for (size_t i = 0; i < u.samples.size(); ++i) u.samples[i] = (float) std::sin (tau * hz * (double) i / 48000);
          if (halves) u.makeHalves();
          Random rng (1); GrainVoice v; v.start ({ &u, 100, step, 9000, 0.5f, 1 }, 0); std::vector<float> out;
          for (int i = 0; i < 9000; ++i) out.push_back (v.process (0, 0, {}, rng, [] { return GrainStart {}; }));
          return out;
      };
      const double before = rms (play (10000, 3, false)), after = rms (play (10000, 3, true));
      check (after < 0.01 * before, "too high to fit: folded-back sound removed, dB", 20 * std::log10 (after / before));
      const double kept = levelAt (play (2500, 3, true), 7500) / levelAt (play (2500, 1, true), 2500);
      check (std::abs (20 * std::log10 (kept)) < 1, "still fits: level kept, dB", 20 * std::log10 (kept)); }

    const auto bank = SoundBank::builtIn();
    { // Songs: several notes to a phrase, and those who live together sing more alike than strangers of the same species.
      double near = 0, far = 0; long nears = 0, fars = 0, calls = 0, begun = 0;
      for (uint32_t seed = 1; seed <= 6; ++seed)
      {
          World w (bank, seed); WorldParams p; p.song = 1;
          for (int t = 0; t < 30000; ++t)
          {
              w.tick (p);
              for (size_t i = 0; i < w.agents.size(); ++i) if (w.callAt[i] >= 0) { ++calls; begun += w.agents[i].sung == 0; }
              if (t < 10000 || t % 500 != 0) continue;
              for (size_t i = 0; i < w.agents.size(); ++i) for (size_t j = 0; j < i; ++j)
              {
                  const auto &a = w.agents[i], &b = w.agents[j]; if (! a.alive || ! b.alive || a.species != b.species) continue;
                  const float apart = (a.position - b.position).length(), d = a.song.distanceTo (b.song);
                  if (apart < 0.2f) { near += d; ++nears; } else if (apart > 0.6f) { far += d; ++fars; }
              }
          }
      }
      near /= (double) nears; far /= (double) fars;
      std::printf ("      %.1f notes to a phrase. difference between songs: neighbours %.3f, far apart %.3f\n", (double) calls / (double) begun, near, far);
      check ((double) calls / (double) begun > 2.5, "agents sing phrases");
      check (near < 0.8 * far, "dialects: neighbours sing more alike", near / far); }

    { // Bodies: the same noise through two bodies must differ in colour but hardly in loudness.
      Random rng (3); std::vector<float> noise (96000); for (auto& v : noise) v = 0.3f * rng.range (-1, 1);
      const auto through = [&] (float hz, float ring) { Body b; b.grow (hz, 0.5f, ring, 48000); std::vector<float> out; for (float x : noise) out.push_back (b.sing (x, 0.8f, true)); out.erase (out.begin(), out.begin() + 24000); return out; };
      const auto band = [] (const std::vector<float>& x, double hz) { double s = 0; for (int k = -10; k <= 10; ++k) s += std::pow (levelAt (x, hz * (1 + 0.004 * k)), 2); return s; };
      const auto low = through (400, 0.6f), high = through (1300, 0.6f);
      const double tilt = 10 * std::log10 (band (low, 400) * band (high, 1300) / (band (low, 1300) * band (high, 400)));
      check (tilt > 12, "two bodies colour the same sound differently, dB", tilt);
      double worst = 0; for (float ring : { 0.0f, 0.5f, 1.0f }) for (float hz : { 300.0f, 1000.0f, 4000.0f }) worst = std::max (worst, std::abs (20 * std::log10 (rms (through (hz, ring)) / rms (noise))));
      check (worst < 4, "a body hardly changes the loudness, dB", worst); }

    { // The place: dies away in about the time asked for, and never grows.
      for (float seconds : { 0.5f, 2.0f, 6.0f })
      {
          Place place; place.prepare (48000); place.setDecay (seconds); Random rng (4); double early = 0, late = 0; const int n = (int) (48000 * seconds * 0.4f);
          for (int i = 0; i < 24000 + 2 * n; ++i)
          {
              float l, r; const float x = i < 24000 ? 0.1f * rng.range (-1, 1) : 0.0f; place.process (x, x, l, r);
              if (i >= 24000 && i < 24000 + 4800) early += l * l + r * r;
              if (i >= 24000 + n && i < 24000 + n + 4800) late += l * l + r * r;
          }
          const double t60 = 60 * 0.4 * seconds / (10 * std::log10 (early / late));
          std::printf ("      asked for %.1f s, measured %.2f s\n", seconds, t60);
          check (t60 > 0.4 * seconds && t60 < 1.2 * seconds, "the place dies away when it should", t60 / seconds);
      } }

    { // Everything together, at slow and very fast life: finite, not silent, not clipping.
      for (float speed : { 1.0f, 60.0f, 400.0f })
      {
          WorldEngine e (bank, 3); e.prepare (48000); WorldEngineParams p; p.timeSpeed = speed; p.world.song = 1; p.body = 1; p.space = 1; p.decay = 8; float peak = 0; double sum = 0;
          for (int i = 0; i < 48000 * 6; ++i) { float l, r; e.processSample (p, l, r); peak = std::max (peak, std::abs (l)); sum += l * l; }
          check (std::isfinite (sum) && peak > 0.03f && peak < 1.0f, "songs, bodies and place together, peak", peak);
      } }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
