#pragma once
#include "../Maths.h"

// Weather crosses the map in fronts, so one side can be in rain while the other is clear. It makes no sound itself: it changes how agents
// move, hear and sing. The seasons set the odds of each kind.
namespace swarmscape
{
// What one agent feels where it is, 0..1 each.
struct Sky
{
    float wind = 0, rain = 0, cold = 0, fog = 0;
    float windX = 0, windY = 0; // where the wind blows
    float rainBand = 8;         // the band of hearing the rain fills
};

struct Weather
{
    enum Kind { wind, rain, cold, fog, numKinds };
    static constexpr int maxFronts = 4;
    struct Front
    {
        int kind = -1; // -1: none
        float x = 0, y = 0, vx = 0, vy = 0, radius = 0.6f, strength = 1, band = 8, age = 0, life = 1;
        float power() const { return kind < 0 ? 0.0f : strength * std::sin (3.14159265f * std::clamp (age / life, 0.0f, 1.0f)); } // comes up and dies down
    };
    std::array<Front, maxFronts> fronts;

    static const char* name (int kind) { static const char* const names[] { "wind", "rain", "cold", "fog" }; return names[std::clamp (kind, 0, 3)]; }

    // change: 0 slow, rare fronts; 1 quick, frequent ones.
    void tick (float seconds, float change, float yearPhase, Random& rng)
    {
        Front* free = nullptr;
        for (auto& f : fronts)
        {
            if (f.kind < 0) { free = &f; continue; }
            f.age += seconds;
            f.x += f.vx * seconds;
            f.y += f.vy * seconds;
            if (f.age >= f.life) f.kind = -1;
        }
        if (free == nullptr || rng.next() >= (0.015f + 0.1f * change) * seconds) return;

        static constexpr float odds[4][numKinds] { { 2, 4, 0.5f, 1 }, { 1.5f, 2, 0, 1 }, { 3, 2, 1, 3 }, { 2, 0.5f, 4, 2 } }; // spring, summer, autumn, winter
        const auto& row = odds[std::clamp ((int) (yearPhase * 4.0f), 0, 3)];
        float pick = rng.next() * (row[0] + row[1] + row[2] + row[3]);
        int kind = 0;
        while (kind < numKinds - 1 && (pick -= row[kind]) >= 0) ++kind;

        // It enters from one side and crosses near the middle.
        const float from = rng.range (0, 6.2831853f), speed = (0.02f + 0.1f * change) * rng.range (0.7f, 1.3f);
        auto& f = *free;
        f = {};
        f.kind = kind;
        f.x = 1.2f * std::cos (from);
        f.y = 1.2f * std::sin (from);
        const float toX = rng.range (-0.5f, 0.5f) - f.x, toY = rng.range (-0.5f, 0.5f) - f.y, length = std::sqrt (toX * toX + toY * toY);
        f.vx = speed * toX / length;
        f.vy = speed * toY / length;
        f.radius = rng.range (0.5f, 0.9f);
        f.strength = rng.range (0.6f, 1.0f);
        f.band = rng.range (3.0f, 12.0f);
        f.life = 2.4f / speed;
    }

    Sky at (Vec3 where, float amount) const
    {
        Sky sky;
        float wettest = 0;
        for (const auto& f : fronts)
        {
            if (f.kind < 0) continue;
            const float dx = where.x - f.x, dy = where.y - f.y, near = 1.0f - std::sqrt (dx * dx + dy * dy) / f.radius;
            if (near <= 0) continue;
            const float felt = amount * f.power() * std::min (1.0f, 2.0f * near);
            if (f.kind == wind)
            {
                const float speed = std::sqrt (f.vx * f.vx + f.vy * f.vy) + 1.0e-6f;
                sky.wind = std::min (1.0f, sky.wind + felt);
                sky.windX += felt * f.vx / speed;
                sky.windY += felt * f.vy / speed;
            }
            else if (f.kind == rain) { sky.rain = std::min (1.0f, sky.rain + felt); if (felt > wettest) { wettest = felt; sky.rainBand = f.band; } }
            else if (f.kind == cold) sky.cold = std::min (1.0f, sky.cold + felt);
            else                     sky.fog = std::min (1.0f, sky.fog + felt);
        }
        return sky;
    }
};
}
