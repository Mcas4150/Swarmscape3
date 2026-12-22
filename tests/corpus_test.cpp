// Does the corpus builder find the calls in a recording, and put them in sensible places?
#include "../core/WorldEngine.h"
#include "../core/sound/CallCatcher.h"
#include "../core/sound/Corpus.h"
#include <chrono>
#include <cstdio>
using namespace swarmscape;
static int failures = 0;
static void check (bool ok, const char* name, double value = 0)
{
    std::printf ("%s  %-60s %g\n", ok ? "ok  " : "FAIL", name, value);
    if (! ok) ++failures;
}

int main()
{
    // Nine calls with silence between them, over faint hiss: three tones each at three pitches.
    Random rng (3);
    Recording r { "test", std::vector<float> (48000 * 6) };
    for (auto& v : r.samples) v = 0.0005f * rng.range (-1, 1);
    const float pitch[] { 200, 1000, 5000 };
    for (int c = 0; c < 9; ++c)
        for (int i = 0; i < 14400; ++i)
            r.samples[(size_t) (9600 + c * 28800 + i)] += 0.3f * std::sin (6.2831853f * pitch[c % 3] * (float) i / 48000.0f) * std::min (1.0f, (float) (14400 - i) / 2000.0f);

    const auto slices = corpus::cut (corpus::analyse (r.samples));
    check (slices.size() == 9, "finds nine separate calls", (double) slices.size());
    float worst = 0;
    for (size_t i = 0; i < std::min<size_t> (9, slices.size()); ++i)
        worst = std::max (worst, std::abs ((float) (slices[i].from * corpus::hop) - (float) (9600 + (int) i * 28800)) / 48.0f);
    check (worst < 25, "calls start where they should, worst error in ms", worst);

    // One unbroken sound whose pitch jumps: there is no silence, so only the change can show the cut.
    Recording j { "jump", std::vector<float> (48000) };
    for (int i = 0; i < 48000; ++i) j.samples[(size_t) i] = 0.3f * std::sin (6.2831853f * (i < 24000 ? 400.0f : 2500.0f) * (float) i / 48000.0f);
    const auto jump = corpus::cut (corpus::analyse (j.samples));
    check (jump.size() == 2 && std::abs (jump[1].from * corpus::hop - 24000) < 1200, "cuts a continuous sound where it changes", (double) jump.size());

    // Three kinds of sound, all over the same range of pitches: only timbre can tell them apart.
    const auto family = [&rng] (int kind, float hz, int n)
    {
        std::vector<float> x ((size_t) n); float phase = 0, low = 0, band = 0;
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / 48000.0f; phase += hz / 48000.0f; phase -= std::floor (phase);
            float v = 0;
            if (kind == 0) v = std::sin (6.2831853f * phase);                                                     // whistle
            if (kind == 1) for (int h = 1; h < 12; ++h) v += std::sin (6.2831853f * phase * (float) h) / 5.0f * (0.6f + 0.4f * std::sin (190.0f * t)); // rasp
            if (kind == 2) { const float f = 6.2831853f * hz / 48000.0f; low += f * band; band += f * (rng.range (-1, 1) - low - 0.7f * band); v = band; } // hiss
            x[(size_t) i] = 0.3f * v * std::min (1.0f, (float) std::min (i, n - i) / 1000.0f);
        }
        return x;
    };
    std::vector<Recording> three (3);
    for (int kind = 0; kind < 3; ++kind)
    {
        three[(size_t) kind].name = std::string (1, (char) ('0' + kind));
        for (int c = 0; c < 24; ++c)
        {
            const auto call = family (kind, 500.0f * std::exp2 (2.0f * rng.next()), 12000 + rng.below (9000));
            auto& x = three[(size_t) kind].samples; x.insert (x.end(), 9600, 0.0f); x.insert (x.end(), call.begin(), call.end());
        }
        three[(size_t) kind].samples.insert (three[(size_t) kind].samples.end(), 9600, 0.0f);
    }
    const auto t0 = std::chrono::steady_clock::now();
    const auto bank = buildCorpus (three);
    std::printf ("      built in %.2f s\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    int table[3][3] {}, pure = 0; bool inside = true;
    for (auto& u : bank.units) { ++table[u.name[0] - '0'][u.pool]; inside &= u.position.length() <= 0.93f; }
    for (auto& row : table) pure += std::max ({ row[0], row[1], row[2] });
    for (auto& row : table) std::printf ("      kind: %d %d %d\n", row[0], row[1], row[2]);
    check (bank.units.size() > 60 && inside, "sounds found and placed inside the world", (double) bank.units.size());
// What a split by pitch alone would achieve on the same sounds.
    std::vector<std::pair<float, int>> byPitch; int plain[3][3] {}, plainPure = 0;
    for (auto& u : bank.units) byPitch.push_back ({ u.hz, u.name[0] - '0' });
    std::sort (byPitch.begin(), byPitch.end());
    for (size_t k = 0; k < byPitch.size(); ++k) ++plain[byPitch[k].second][3 * k / byPitch.size()];
    for (auto& row : plain) plainPure += std::max ({ row[0], row[1], row[2] });
    std::printf ("      share sorted by kind: families %.2f, pitch alone %.2f\n", (double) pure / (double) bank.units.size(), (double) plainPure / (double) bank.units.size());
    check (pure > 1.15 * plainPure && pure > 0.9 * (double) bank.units.size(), "families follow kind of sound better than pitch does", (double) pure / plainPure);
    int hissFamily = 0; for (int s = 1; s < 3; ++s) if (table[2][s] > table[2][hissFamily]) hissFamily = s;
    check (table[2][hissFamily] > 0.9 * (table[2][0] + table[2][1] + table[2][2]) && table[0][hissFamily] + table[1][hissFamily] < 5, "noise and tone never share a family", table[0][hissFamily] + table[1][hissFamily]);
    check (std::min ({ bank.pools[0].size(), bank.pools[1].size(), bank.pools[2].size() }) > 9, "every species has sounds to be born with");

    { // Neighbours on the map should be the same kind of sound.
      int same = 0;
      for (auto& u : bank.units) { const SoundUnit* near = nullptr; float best = 9; for (auto& o : bank.units) if (const float d = (o.position - u.position).length(); &o != &u && d < best) { best = d; near = &o; } same += near->name == u.name; }
      check (same > 0.85 * (double) bank.units.size(), "nearest neighbour on the map is the same kind", (double) same / (double) bank.units.size()); }

    { // One long recording among short ones must not take over.
      std::vector<Recording> uneven; for (int i = 0; i < 9; ++i) uneven.push_back ({ i == 0 ? "big" : "small" + std::to_string (i), {} });
      for (int i = 0; i < 9; ++i) for (int c = 0; c < (i == 0 ? 60 : 5); ++c)
      { const auto call = family (c % 3, 400.0f + 40.0f * (float) (c + i), 12000); auto& x = uneven[(size_t) i].samples; x.insert (x.end(), 9600, 0.0f); x.insert (x.end(), call.begin(), call.end()); }
      const auto fair = buildCorpus (uneven); int big = 0; for (auto& u : fair.units) big += u.name == "big";
      check (big > 5 && (double) big / (double) fair.units.size() < 0.27, "one recording's share is capped", (double) big / (double) fair.units.size()); }

    { // A sound caught live: three calls in a noisy room, then placed among its own kind.
      const timbre::Map map (bank); std::vector<float> room (48000 * 5); for (auto& v : room) v = 0.002f * rng.range (-1, 1);
      for (int kind = 0; kind < 3; ++kind) { const auto call = family (kind, 900, 14400); for (size_t i = 0; i < call.size(); ++i) room[(size_t) (48000 * (kind + 1)) + i] += 0.5f * call[i]; }
      CallCatcher ears (48000); std::vector<std::vector<float>> calls;
      for (size_t i = 0; i + 480 <= room.size(); i += 480) ears.hear (room.data() + i, 480, [&] (std::vector<float>&& c) { calls.push_back (std::move (c)); });
      check (calls.size() == 3, "the microphone hears three calls", (double) calls.size());
      int right = 0;
      for (size_t kind = 0; kind < std::min<size_t> (3, calls.size()); ++kind)
      { SoundUnit u; u.samples = calls[kind]; tidy (u.samples); map.place (u); const SoundUnit* near = nullptr; float best = 9; for (auto& o : bank.units) if (const float d = (o.position - u.position).length(); d < best) { best = d; near = &o; } right += near->name == std::to_string (kind); }
      check (right == 3, "each is placed among its own kind", right); }

    check (buildCorpus ({ { "silence", std::vector<float> (96000) } }).units.empty(), "silence gives an empty bank");

    // A tiny and an oversized corpus must both make a working world.
    std::vector<Recording> many (40, r);
    const auto tiny = buildCorpus ({ r });
    const auto big = buildCorpus (many);
    check (big.units.size() <= (size_t) SoundBank::maxUnits && big.units.size() > 200, "a big folder is thinned to the limit", (double) big.units.size());
    for (const auto* b : { &tiny, &big })
    {
        WorldEngine e (*b, 1); e.prepare (48000);
        WorldEngineParams p; p.timeSpeed = 100; float peak = 0; bool finite = true;
        for (int i = 0; i < 48000 * 3; ++i) { float l, r2; e.processSample (p, l, r2); finite &= std::isfinite (l + r2); peak = std::max (peak, std::abs (l)); }
        check (finite && peak > 0.02f, "a world runs on it, peak", peak);
    }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
