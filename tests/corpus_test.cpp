// Does the corpus builder find the calls in a recording, and put them in sensible places?
#include "../core/WorldEngine.h"
#include "../core/sound/Corpus.h"
#include <cstdio>
using namespace auspex;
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

    const auto bank = buildCorpus ({ r });
    bool placed = bank.units.size() == 9;
    for (auto& u : bank.units)
    {
        const int want = u.hz < 400 ? 0 : u.hz < 2500 ? 1 : 2;
        placed &= u.pool == want && u.position.length() <= 0.93f;
    }
    check (placed, "low, middle and high calls go to the right species");
    check (buildCorpus ({ { "silence", std::vector<float> (96000) } }).units.empty(), "silence gives an empty bank");

    // A tiny and an oversized corpus must both make a working world.
    std::vector<Recording> many (40, r);
    const auto big = buildCorpus (many);
    check (big.units.size() == (size_t) SoundBank::maxUnits, "a big folder is thinned to the limit", (double) big.units.size());
    for (const auto* b : { &bank, &big })
    {
        WorldEngine e (*b, 1); e.prepare (48000);
        WorldEngineParams p; p.timeSpeed = 100; float peak = 0; bool finite = true;
        for (int i = 0; i < 48000 * 3; ++i) { float l, r2; e.processSample (p, l, r2); finite &= std::isfinite (l + r2); peak = std::max (peak, std::abs (l)); }
        check (finite && peak > 0.02f, "a world runs on it, peak", peak);
    }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
