// The throat: what it sounds like, how exact it is, and what it does to a world.
#include "../core/WorldEngine.h"
#include "../core/sound/Corpus.h"
#include <cstdio>
#include <ctime>
#include <memory>
#include <thread>
using namespace swarmscape;

int failures = 0;
void check (bool ok, const char* what, double value = 0) { std::printf ("%s  %-60s %g\n", ok ? "ok  " : "FAIL", what, value); failures += ! ok; }
double level (const std::vector<float>& x, double hz) { double a = 0, b = 0; for (size_t i = 0; i < x.size(); ++i) { const double w = 0.5 - 0.5 * std::cos (6.2831853 * (double) i / (double) x.size()), t = 6.283185307 * hz * (double) i / 48000; a += w * x[i] * std::cos (t); b += w * x[i] * std::sin (t); } return 4 * std::sqrt (a * a + b * b) / (double) x.size(); }

struct Sung { std::vector<float> sound, opened; };
Sung sing (float hz, float pulse, float tension, float second, const Gesture& g = {}, float in = 0, float seconds = 1)
{
    Throat t; Random rng (1); Sung s; t.shape (pulse, tension, second, 48000); t.begin (in, g, true);
    for (int i = 0; i < (int) (48000 * seconds); ++i) { s.sound.push_back (t.next (hz / 48000, 1, 1.0f / (g.seconds * 48000), 0, 1, 0, rng)); s.opened.push_back (t.opened()); }
    return s;
}

struct World3 { double alive = 0, gene = 0, first = 0, cpu = 0, rms = 0; int copies = 0; bool sound = true; };
World3 live (const SoundBank& bank, float throat, uint32_t seed)
{
    World3 o; auto e = std::make_unique<WorldEngine> (bank, seed); e->prepare (48000); WorldEngineParams p; p.timeSpeed = 20; p.world.diet = 1; p.world.song = 0.8f; p.transform = 0.6f; p.world.throat = throat;
    std::vector<std::unique_ptr<SoundUnit>> kept; const timbre::Map map (bank); auto& w = e->getWorld(); int looks = 0;
    const auto gene = [&] { double sum = 0; int n = 0; for (const auto& a : w.agents) if (a.alive) { sum += a.dna[Agent::throat]; ++n; } return sum / std::max (1, n); };
    constexpr int length = 48000 * 25;
    for (int i = 0; i < length; ++i)
    {
        float l, r; e->processSample (p, l, r); o.sound &= std::isfinite (l) && std::isfinite (r); o.rms += l * l;
        if (i == 4800) o.first = gene();
        if (i % 4800 == 0) { ++looks; for (int s = 0; s < 3; ++s) o.alive += w.population (s) / 3.0; }
        if (i % 240 != 0 || e->waitingOffer() != nullptr) continue;
        const auto* relic = e->waitingRelic(); if (relic == nullptr) continue;
        auto u = std::make_unique<SoundUnit>(); u->samples.assign (relic->samples.begin(), relic->samples.begin() + relic->length);
        if (relic->eater > 0) Ear::taste (u->samples, relic->earHz, 48000);
        relic->stomach.digest (u->samples, 48000, relic->seed); tidy (u->samples); map.place (*u); u->makeHalves(); u->position = relic->position; u->generation = relic->generation; u->eater = relic->eater;
        e->relicTaken(); if (e->offer (u.get())) { kept.push_back (std::move (u)); ++o.copies; }
    }
    o.alive /= looks; o.gene = gene(); o.rms = std::sqrt (o.rms / length);
    return o;
}

int main()
{
    check (Throat::share (0.2f, 1) <= 0 && Throat::share (1, 1) >= 1 && Throat::share (1, 0) <= 0, "gene and knob set the share");
    double worst = 0; for (int i = 0; i < 1000; ++i) worst = std::max (worst, std::abs (Throat::sine ((float) i / 500) - std::sin (6.283185307 * i / 500))); check (worst < 0.0005, "the fast sine is a sine", worst);

    { const auto frog = sing (800, 0.3f, 0, 0), bird = sing (800, 0.3f, 1, 0); const double hz = Throat::pulseHz (0.3f);
      const auto swing = [] (const Sung& s) { double low = 9, high = 0; for (size_t i = 9600; i < 43200; ++i) { low = std::min (low, (double) s.opened[i]); high = std::max (high, (double) s.opened[i]); } return low / high; };
      check (swing (frog) < 0.1 && swing (bird) > 0.9, "a loose throat beats in loudness, a tight one does not", swing (frog));
      int beats = 0; for (size_t i = 1; i < 48000; ++i) beats += frog.opened[i - 1] < 0.5f && frog.opened[i] >= 0.5f; check (std::abs (beats - hz) <= 1.5, "at the rate its gene says", beats);
      const auto still = sing (800, 1, 0, 0); check (level (still.sound, 1600) > 0.1 * level (still.sound, 800), "and is rich in overtones", level (still.sound, 1600) / level (still.sound, 800)); }
    { const auto high = sing (9000, 0, 0, 0); double wrong = 0; for (double f : { 3000.0, 6000.0, 12000.0, 15000.0, 21000.0 }) wrong = std::max (wrong, level (high.sound, f)); check (wrong < 0.01 * level (high.sound, 9000), "no aliasing at the top", wrong / level (high.sound, 9000)); }
    { const auto a = sing (800, 0.9f, 0, 0, {}, 0, 0.1f), b = sing (800, 0.9f, 0, 0, {}, 1, 0.1f), half = sing (800, 0.9f, 0, 0, {}, 0.5f, 0.1f); double off = 0, moved = 0; for (size_t i = 0; i < a.opened.size(); ++i) { off = std::max (off, std::abs (half.opened[i] - 0.5 * (a.opened[i] + b.opened[i]))); moved = std::max (moved, (double) std::abs (a.opened[i] - b.opened[i])); } check (off < 0.05 * moved, "notes begin between samples", off / moved); }
    { SoundUnit raven; raven.samples.resize (48000); for (size_t i = 0; i < 48000; ++i) { const double t = (double) i / 48000; raven.samples[i] = (float) ((std::fmod (t, 0.5) < 0.2 ? 0.8 : 0.0) * std::sin (6.283185307 * (t < 0.5 ? 500 : 1000) * t)); } raven.makeHalves();
      const auto s = sing (800, 0.5f, 1, 0, raven.gesture); double call = 0, pause = 0; for (size_t i = 0; i < 48000; ++i) (std::fmod ((double) i / 48000, 0.5) < 0.18 ? call : pause) += s.opened[i]; check (call / 0.36 > 1.8 * pause / 0.64, "it takes the rhythm of what it ate", (call / 0.36) / (pause / 0.64));
      check (raven.gesture.at (0.6f).pitch > raven.gesture.at (0.1f).pitch + 0.5f, "and how it rises and falls", raven.gesture.at (0.6f).pitch - raven.gesture.at (0.1f).pitch); }
    { const auto two = sing (1000, 0, 0, 1); check (level (two.sound, 1000 * std::exp2 (Throat::secondOctaves (1))) > 0.02 && Throat::secondShare (0.2f) <= 0, "and may have a second voice", level (two.sound, 1000 * std::exp2 (Throat::secondOctaves (1)))); }

    const auto bank = SoundBank::builtIn();
    { double cpu[2] {}; for (int on = 0; on < 2; ++on) { auto e = std::make_unique<WorldEngine> (bank, 4); e->prepare (48000); WorldEngineParams p; p.world.room = 48; p.world.diet = 1; p.world.song = 0.8f; p.world.throat = (float) on; float l, r; for (int i = 0; i < 48000; ++i) e->processSample (p, l, r); const clock_t t = clock(); for (int i = 0; i < 48000 * 6; ++i) e->processSample (p, l, r); cpu[on] = 100.0 * (double) (clock() - t) / CLOCKS_PER_SEC / 6; }
      std::printf ("      CPU with 144 agents: %.1f%% of a core without throats, %.1f%% with\n", cpu[0], cpu[1]); check (cpu[1] < 40, "it is cheap enough", cpu[1]); }

    // The same six worlds without throats and with them.
    constexpr int seeds = 6; std::array<World3, 2 * seeds> all; 
    for (size_t from = 0; from < all.size(); from += 4) { std::vector<std::thread> at; for (size_t i = from; i < std::min (from + 4, all.size()); ++i) at.emplace_back ([&, i] { all[i] = live (bank, i < seeds ? 0.0f : 1.0f, (uint32_t) (i % seeds) + 1); }); for (auto& t : at) t.join(); }
    World3 off, on; for (size_t i = 0; i < all.size(); ++i) { auto& o = i < seeds ? off : on; o.alive += all[i].alive / seeds; o.gene += all[i].gene / seeds; o.first += all[i].first / seeds; o.rms += all[i].rms / seeds; o.copies += all[i].copies; o.sound &= all[i].sound; }
    std::printf ("      alive per species %.1f without, %.1f with. Throat gene %.2f to %.2f without, %.2f to %.2f with. Loudness %.3f and %.3f\n", off.alive, on.alive, off.first, off.gene, on.first, on.gene, off.rms, on.rms);
    check (on.sound && on.alive > 6, "worlds with throats live", on.alive);
    check (on.rms > 0.5 * off.rms && on.rms < 2 * off.rms, "and are about as loud", on.rms / off.rms);
    check (on.copies > 60, "and their voices are eaten", on.copies);
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
