#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Three species in cyclic competition (May & Leonard 1975): a Lotka-Volterra system where A yields to B, B to C and C to A.
//
//     dx_i/dt = x_i * (growth_i - x_i - a * x_(i+1) - b * x_(i+2))        a = competition - cycle,  b = competition + cycle
//
// It is integrated as u = ln(x), so a population can never go negative:   du_i/dt = growth_i - x_i - a * x_(i+1) - b * x_(i+2)
//
// No JUCE, no allocation, float only: the same file is meant to run on the desktop and on an ESP32-S3.
namespace swarmscape
{
class MayLeonard
{
public:
    static constexpr int numSpecies = 3;
    using Vec = std::array<float, numSpecies>;

    enum class Regime { settles, cycles, oneWins };

    // competition: how hard species press on each other. Below 1 they learn to coexist, above 1 they can't.
    // cycle:       how lopsided the pressure is (rock-paper-scissors).
    // floor:       the smallest a population can get. Lower = longer waits between takeovers.
    void setShape (float competition, float cycle, float floor)
    {
        cycle = std::clamp (cycle, 0.1f, competition);
        a = competition - cycle;
        b = competition + cycle;
        logFloor = std::log (std::clamp (floor, 1.0e-9f, 0.1f));

        // Period of small oscillations around coexistence, from the eigenvalues of the linearised system.
        const float coexistence = 1.0f / (1.0f + a + b);
        nominalPeriod = 6.2831853f / (1.7320508f * cycle * coexistence);
    }

    void setGrowth (int species, float g) { growth[(size_t) species] = std::clamp (g, 0.05f, 3.0f); }

    void setPopulations (const Vec& p)
    {
        for (size_t i = 0; i < p.size(); ++i)
        {
            u[i] = std::clamp (std::log (std::max (p[i], 1.0e-9f)), logFloor, logCeiling);
            x[i] = std::exp (u[i]);
        }
    }

    // Moves time on by a number of nominal cycles, so (hz / sampleRate) per sample works at any rate from seasons to audio.
    // Returns the average over the step: at high rates that takes the edge off the aliasing.
    Vec advance (float cycles)
    {
        const float time = std::clamp (cycles * nominalPeriod, 0.0f, maxStep * (float) maxSubsteps);
        const int steps = std::max (1, (int) std::ceil (time / maxStep));
        const float h = time / (float) steps;

        Vec sum {};
        for (int s = 0; s < steps; ++s)
        {
            rk4 (h);
            for (size_t i = 0; i < x.size(); ++i)
                sum[i] += x[i];
        }

        for (auto& v : sum)
            v /= (float) steps;
        return sum;
    }

    const Vec& populations() const { return x; }

    // What the shape does when all three species grow equally.
    static Regime regime (float competition, float cycle)
    {
        if (competition <= 1.0f)        return Regime::settles;
        if (competition - cycle < 1.0f) return Regime::cycles;
        return Regime::oneWins;
    }

private:
    static constexpr float maxStep = 0.25f;
    static constexpr int maxSubsteps = 64;
    static constexpr float logCeiling = 2.0f;

    // ---- The equation. Edit here to grow a different ecosystem. ----
    Vec derivative (const Vec& logX) const
    {
        const float p = std::exp (logX[0]), q = std::exp (logX[1]), r = std::exp (logX[2]);
        return { growth[0] - p - a * q - b * r,
                 growth[1] - q - a * r - b * p,
                 growth[2] - r - a * p - b * q };
    }

    void rk4 (float h)
    {
        const auto k1 = derivative (u);
        const auto k2 = derivative (offset (k1, h * 0.5f));
        const auto k3 = derivative (offset (k2, h * 0.5f));
        const auto k4 = derivative (offset (k3, h));

        for (size_t i = 0; i < u.size(); ++i)
        {
            u[i] += h / 6.0f * (k1[i] + 2.0f * (k2[i] + k3[i]) + k4[i]);
            u[i] = std::clamp (u[i], logFloor, logCeiling);
            x[i] = std::exp (u[i]);
        }
    }

    Vec offset (const Vec& k, float h) const { return { u[0] + h * k[0], u[1] + h * k[1], u[2] + h * k[2] }; }

    float a = 0.6f, b = 1.6f, logFloor = -7.0f, nominalPeriod = 23.0f;
    Vec growth { 1.0f, 1.0f, 1.0f };
    Vec x { 0.40f, 0.30f, 0.20f };
    Vec u { -0.9162907f, -1.2039728f, -1.6094379f };
};
}
