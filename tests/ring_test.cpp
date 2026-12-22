// Four and eight speakers: every place on the map must sound from where it is, and the world must not notice.
#include "../core/WorldEngine.h"
#include <cstdio>
#include <ctime>
#include <memory>
using namespace swarmscape;

int failures = 0;
void check (bool ok, const char* what, double value = 0) { std::printf ("%s  %-60s %g\n", ok ? "ok  " : "FAIL", what, value); failures += ! ok; }

int main()
{
    const auto bank = SoundBank::builtIn();
    for (int count : { 4, 8 })
    {
        std::printf ("      %d speakers\n", count);
        double off = 0, jump = 0, alone = 1; Ring::Gains last {};
        for (int i = 0; i < 20000; ++i) // a spiral over the whole map, through the middle
        {
            const float r = std::abs (1.0f - (float) i / 10000.0f), a = (float) i * 0.004f; const auto g = Ring::at (r * std::sin (a), r * std::cos (a), count);
            double power = 0, change = 0; for (size_t k = 0; k < g.size(); ++k) { power += g[k] * g[k]; change = std::max (change, (double) std::abs (g[k] - last[k])); if ((int) k >= count) off = std::max (off, (double) std::abs (g[k])); }
            off = std::max (off, std::abs (power - 1)); if (i > 0) jump = std::max (jump, change); last = g;
        }
        check (off < 1e-4, "always equally loud, and only from the speakers there are", off);
        check (jump < 0.02, "no jumps, not even past the listener", jump);
        for (int k = 0; k < count; ++k) { const float t = 6.2831853f * Ring::turn (k, count); alone = std::min (alone, (double) Ring::at (0.8f * std::sin (t), 0.8f * std::cos (t), count)[(size_t) k]); }
        check (alone > 0.999, "an agent beside a speaker sounds from it alone", alone);
        int seen = 0; for (int k = 0; k < count; ++k) seen |= 1 << Ring::output (k, count, true); check (seen == (1 << count) - 1, "paired numbering uses every output once", seen);
        bool sides = true; for (int k = 0; k < count; ++k) sides &= (std::sin (6.2831853f * Ring::turn (k, count)) > 0) == (Ring::output (k, count, true) % 2 == 1); check (sides, "odd outputs left, even right (counted from one)");

        // The same world in stereo and in the round.
        auto a = std::make_unique<WorldEngine> (bank, 5), b = std::make_unique<WorldEngine> (bank, 5); a->prepare (48000); b->prepare (48000);
        WorldEngineParams p; p.timeSpeed = 4; p.world.diet = 1; p.world.song = 0.8f; p.world.throat = 0.6f; p.level = 0.1f; auto q = p; q.ring = count; double apart = 0, stereo = 0, around = 0;
        for (int i = 0; i < 48000 * 8; ++i) { float l, r, l2, r2; a->processSample (p, l, r); b->processSample (q, l2, r2); apart = std::max (apart, (double) std::abs (l - l2) + std::abs (r - r2)); stereo += l * l + r * r; for (int k = 0; k < count; ++k) around += b->speakers()[(size_t) k] * b->speakers()[(size_t) k]; }
        check (apart <= 0, "the world and its stereo mix are exactly the same", apart);
        check (std::abs (10 * std::log10 (around / stereo)) < 1.5, "as loud as in stereo, dB apart", 10 * std::log10 (around / stereo));

        // One agent alone must come from where it is.
        q.space = 0; int looks = 0, right = 0; std::array<double, 8> sum {}; int who = -1;
        for (int i = 0; i < 48000 * 20; ++i)
        {
            const auto& w = b->getWorld();
            if (i % 2400 == 0)
            {
                double all = 0; size_t top = 0; for (size_t k = 0; k < 8; ++k) { all += sum[k]; if (sum[k] > sum[top]) top = k; }
                if (who >= 0 && w.agents[(size_t) who].alive && all > 1e-3) { const auto at = w.agents[(size_t) who].position; const auto g = Ring::at (at.x, at.y, count); ++looks; right += g[top] > 0.8f * *std::max_element (g.begin(), g.end()); }
                if (i % 24000 == 0) { who = -1; for (int k = i / 24000 * 7, n = 0; n < World::numAgents && who < 0; ++n) if (w.agents[(size_t) ((k + n) % World::numAgents)].alive) who = (k + n) % World::numAgents; sum.fill (0); q.solo = who; }
                sum.fill (0);
            }
            float l, r; b->processSample (q, l, r); if (i % 24000 > 4800) for (size_t k = 0; k < 8; ++k) sum[k] += b->speakers()[k] * b->speakers()[k];
        }
        check (looks > 20 && right > 0.9 * looks, "a voice comes from where its singer is, share of looks", (double) right / std::max (1, looks));
    }
    double cpu[3] {}; const int layouts[] { 0, 4, 8 };
    for (int n = 0; n < 3; ++n) { auto e = std::make_unique<WorldEngine> (bank, 4); e->prepare (48000); WorldEngineParams p; p.world.room = 48; p.world.diet = 1; p.world.song = 0.8f; p.world.throat = 0.6f; p.ring = layouts[n]; float l, r; for (int i = 0; i < 48000; ++i) e->processSample (p, l, r); const clock_t t = clock(); for (int i = 0; i < 48000 * 6; ++i) e->processSample (p, l, r); cpu[n] = 100.0 * (double) (clock() - t) / CLOCKS_PER_SEC / 6; }
    std::printf ("      CPU with 144 agents: stereo %.1f%%, quad %.1f%%, octo %.1f%% of a core\n", cpu[0], cpu[1], cpu[2]); check (cpu[2] < 40, "eight speakers are cheap enough", cpu[2]);
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
