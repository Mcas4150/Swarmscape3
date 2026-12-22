// What digestion does to a sound, and what it does to a world.
#include "../core/WorldEngine.h"
#include "../core/sound/Corpus.h"
#include <cstdio>
#include <ctime>
#include <memory>
using namespace swarmscape;

int failures = 0;
void check (bool ok, const char* what, double value = 0) { std::printf ("%s  %-60s %g\n", ok ? "ok  " : "FAIL", what, value); failures += ! ok; }

double level (const std::vector<float>& x, double hz) { double a = 0, b = 0; for (size_t i = 0; i < x.size(); ++i) { const double w = 0.5 - 0.5 * std::cos (6.2831853 * (double) i / (double) x.size()), t = 6.283185307 * hz * (double) i / 48000; a += w * x[i] * std::cos (t); b += w * x[i] * std::sin (t); } return 4 * std::sqrt (a * a + b * b) / (double) x.size(); }

// How many bands of hearing a sound fills: 1 for a tone, 16 for noise.
double breadth (const std::vector<float>& x)
{
    Hearing ear; ear.prepare (48000); std::array<double, 16> sum {}; double total = 0, h = 0;
    for (size_t i = 0; i < x.size(); ++i) { ear.hear (x[i]); if (i % 480 != 479) continue; ear.listen(); for (size_t b = 0; b < 16; ++b) { sum[b] += ear.share[b]; total += ear.share[b]; } }
    for (double v : sum) if (v > 0) h -= v / total * std::log (v / total);
    return std::exp (h);
}

int main()
{
    std::vector<float> tone (33600); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * (float) std::sin (6.283185307 * 1000.0 * (double) i / 48000);
    { auto x = tone; Stomach {}.digest (x, 48000, 1); check (x == tone, "an idle stomach changes nothing");
      check (Stomach::dose (0.2f, 1) <= 0 && Stomach::dose (1, 1) >= 1 && Stomach::dose (1, 0) <= 0, "genes and knob set the dose"); }
    { auto x = tone; Stomach { 1, 0, 0 }.digest (x, 48000, 1); const double f = (double) x.size() / (double) tone.size(); check (f > 2.9 && f < 3.3, "stretching makes it three times as long", f); check (level (x, 1000) > 5 * level (x, 500) && level (x, 1000) > 5 * level (x, 1500), "at the same pitch", level (x, 1000)); }
    { auto x = tone; Stomach { 0, 1, 0 }.digest (x, 48000, 1); check (level (x, 3000) + level (x, 5000) > 0.1, "folding adds overtones", level (x, 3000) + level (x, 5000));
      std::vector<float> high (33600); for (size_t i = 0; i < high.size(); ++i) high[i] = 0.5f * (float) std::sin (6.283185307 * 7000.0 * (double) i / 48000); Stomach { 0, 1, 0 }.digest (high, 48000, 1);
      const double real = level (high, 7000) + level (high, 21000), false_ = level (high, 13000) + level (high, 1000) + level (high, 6000) + level (high, 8000); check (false_ < 0.02 * real, "and no false ones", false_ / real); }
    { auto x = tone; Stomach { 0, 0, 1 }.digest (x, 48000, 1); check (breadth (x) > 1.5 * breadth (tone) && x.size() == tone.size(), "shattering spreads it over the spectrum, bands", breadth (x)); }
    { auto a = tone, b = tone, c = tone; const Stomach s { 0.5f, 0.5f, 0.5f }; const clock_t t = clock(); for (int i = 0; i < 20; ++i) { c = tone; s.digest (c, 48000, 2); } const double ms = 50.0 * (double) (clock() - t) / CLOCKS_PER_SEC;
      s.digest (a, 48000, 7); s.digest (b, 48000, 7); bool finite = true; for (float v : a) finite &= std::isfinite (v) && std::abs (v) < 8; check (a == b && finite, "the same seed gives the same result"); check (ms < 40, "milliseconds to digest one mouthful", ms); }
    { std::vector<float> tiny (100, 0.1f), quiet (5000, 0.0f); for (auto* x : { &tiny, &quiet }) { Stomach { 1, 1, 1 }.digest (*x, 48000, 3); for (float v : *x) if (! std::isfinite (v)) check (false, "tiny and silent sounds survive"); } }

    // The same worlds with and without: do voices still thin out as they are passed on?
    const auto bank = SoundBank::builtIn(); const timbre::Map map (bank); double wide[2] {}, alive[2] {}; int counted[2] {}, deepest[2] {};
    for (int on = 0; on < 2; ++on) for (uint32_t seed = 1; seed <= 3; ++seed)
    {
        auto e = std::make_unique<WorldEngine> (bank, seed); e->prepare (48000); WorldEngineParams p; p.timeSpeed = 20; p.world.diet = 1; p.world.song = 0.8f; p.transform = (float) on; std::vector<std::unique_ptr<SoundUnit>> kept; auto& w = e->getWorld(); int looks = 0; double sum = 0;
        for (int i = 0; i < 48000 * 25; ++i)
        {
            float l, r; e->processSample (p, l, r);
            if (i % 4800 == 0) { ++looks; for (int s = 0; s < 3; ++s) sum += w.population (s) / 3.0; }
            if (i % 240 != 0 || e->waitingOffer() != nullptr) continue;
            const auto* relic = e->waitingRelic(); if (relic == nullptr) continue;
            auto u = std::make_unique<SoundUnit>(); u->samples.assign (relic->samples.begin(), relic->samples.begin() + relic->length);
            if (relic->eater > 0) Ear::taste (u->samples, relic->earHz, 48000);
            relic->stomach.digest (u->samples, 48000, relic->seed); tidy (u->samples);
            if (relic->generation >= 3 && relic->eater > 0) { wide[on] += breadth (u->samples); ++counted[on]; } deepest[on] = std::max (deepest[on], relic->generation);
            map.place (*u); u->makeHalves(); u->position = relic->position; u->generation = relic->generation; u->eater = relic->eater; e->relicTaken(); if (e->offer (u.get())) kept.push_back (std::move (u));
        }
        alive[on] += sum / looks / 3;
    }
    for (int on = 0; on < 2; ++on) wide[on] /= std::max (1, counted[on]);
    std::printf ("      after three bites or more, a voice fills %.1f bands when only filtered (%d pieces) and %.1f when digested (%d). Alive per species %.1f and %.1f, deepest %d and %d\n", wide[0], counted[0], wide[1], counted[1], alive[0], alive[1], deepest[0], deepest[1]);
    check (counted[1] > 30 && wide[1] > 1.2 * wide[0], "digestion keeps voices from thinning out", wide[1] / wide[0]);
    check (alive[1] > 6, "and the ecology holds", alive[1]);
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
