#pragma once
#include "../sound/SoundBank.h"

// The ecosystem: three species of up to sixteen agents. Species 0 hunts 1, 1 hunts 2, 2 hunts 0, and everyone eats sounds.
// Time is in world seconds; one tick is 1/100 s. No JUCE, no allocation after construction.
namespace auspex
{
struct Agent
{
    enum Gene { speed, cohesion, separation, alignment, hunting, fleeing, foraging, pitch, calling, grainSize, grainRate,
                listensTo, feelsPitch, feelsPosition, feelsOnsets, feelsLevel, numGenes };
    enum Relation { nearest, kin, prey, predator, numRelations };

    bool alive = false;
    int species = 0;
    std::array<float, numGenes> dna {}; // 0..1 each, passed on with small mutations
    Vec3 position, velocity;
    float health = 0, age = 0, lifespan = 1;
    float phase = 0;                    // firefly clock: the agent calls each time it wraps
    float crowd = 0;                    // 0 alone, 1 surrounded by its own kind

    // Its voice: born with `sound`; the last meal is mixed in by `digestion` until it takes over.
    int sound = 0, meal = 0;
    float digestion = 0;

    // Where it has learned to sing, in octaves away from its species' own range, and how clear its last calls were (1: nobody in the way).
    float tune = 0, clarity = 1;

    // The closest agent of each relation (-1: none in sight), and how near: 0 at the edge of sight, 1 touching.
    std::array<int, numRelations> closest { -1, -1, -1, -1 };
    std::array<float, numRelations> closeness {};
};

struct WorldParams
{
    float food = 1.0f;        // how fast eaten sounds grow back
    float hunger = 1.0f;      // how fast health drains
    float predation = 1.0f;
    float flocking = 1.0f;
    float sync = 1.0f;        // how strongly neighbours pull each other's calls together
    float digestion = 0.35f;  // how much of an agent's voice one meal replaces
    float niche = 0.0f;       // how much being heard clearly matters for having young
    bool speciesReturn = true; // an extinct species comes back after 30 days
};

// Everything that makes one moment of a world: copy it and you can come back to that moment.
struct WorldState
{
    static constexpr int numSpecies = 3, perSpecies = 16, numAgents = numSpecies * perSpecies;
    struct Counters { int births = 0, starved = 0, hunted = 0, oldAge = 0, meals = 0, conversions = 0, extinctions = 0; };

    std::array<Agent, numAgents> agents;
    std::array<float, numAgents> callAt {};              // when in this tick (0..1) an agent called, or -1
    std::array<bool, SoundBank::maxUnits> ripe {};
    Counters counters;
    int64_t ticks = 0;
    Random rng;
    int ripeNow = 0;
    std::array<float, numSpecies> extinctFor {};
    std::array<int, numAgents> foodTarget {};
};

class World : public WorldState
{
public:
    static constexpr float tickSeconds = 0.01f, daysPerYear = 360.0f, fullHealth = 100.0f;

    explicit World (const SoundBank& b, uint32_t seed = 1) : bank (b) { restart (seed); }

    void restart (uint32_t seed)
    {
        rng = Random (seed);
        agents = {};
        counters = {};
        extinctFor = {};
        ticks = 0;
        // However many sounds there are, about the same number lie ripe at once: the ecology is balanced for that.
        ripe.fill (false);
        ripeNow = 0;
        for (int i = 0; i < numUnits(); ++i)
            if (numUnits() <= mostRipe || rng.next() * (float) (numUnits() - i) < (float) (mostRipe - ripeNow)) { ripe[(size_t) i] = true; ++ripeNow; }
        foodTarget.fill (-1);
        for (int s = 0; s < numSpecies; ++s) seedSpecies (s, 6);
    }

    void tick (const WorldParams& p)
    {
        callAt.fill (-1.0f);
        ++ticks;
        growFood (p);
        for (int i = 0; i < numAgents; ++i)
            if (agents[(size_t) i].alive) live (i, p);

        for (int s = 0; s < numSpecies; ++s)
        {
            if (population (s) > 0) { extinctFor[(size_t) s] = 0; continue; }
            if (extinctFor[(size_t) s] <= 0) ++counters.extinctions;
            extinctFor[(size_t) s] += tickSeconds;
            if (p.speciesReturn && extinctFor[(size_t) s] > 30.0f) seedSpecies (s, 4);
        }
    }

    int population (int species) const
    {
        int n = 0;
        for (int i = 0; i < perSpecies; ++i) n += agents[(size_t) (species * perSpecies + i)].alive;
        return n;
    }

    double day() const { return (double) ticks * (double) tickSeconds; }
    float yearPhase() const { return (float) (std::fmod (day(), (double) daysPerYear) / (double) daysPerYear); } // 0 spring, 0.25 summer, 0.5 autumn, 0.75 winter
    static const char* seasonName (float yearPhase)
    {
        static const char* const names[] { "Spring", "Summer", "Autumn", "Winter" };
        return names[std::clamp ((int) (yearPhase * 4.0f), 0, 3)];
    }

    // Goes back to a saved moment. Anything that doesn't fit this set of sounds is put right.
    void restore (const WorldState& saved)
    {
        static_cast<WorldState&> (*this) = saved;
        ripeNow = 0;
        for (int i = 0; i < SoundBank::maxUnits; ++i)
        {
            ripe[(size_t) i] = ripe[(size_t) i] && i < numUnits();
            ripeNow += ripe[(size_t) i];
        }
        for (int i = 0; i < numAgents; ++i)
        {
            auto& a = agents[(size_t) i];
            a.species = i / perSpecies;
            if (a.sound < 0 || a.sound >= numUnits()) a.sound = randomSoundFrom (a.species);
            if (a.meal < 0 || a.meal >= numUnits()) { a.meal = a.sound; a.digestion = 0; }
            if (foodTarget[(size_t) i] >= numUnits()) foodTarget[(size_t) i] = -1;
        }
    }

private:
    static constexpr float sight = 0.4f, touch = 0.07f, mealEnergy = 14.0f, adultAge = 10.0f;
    static constexpr int mostRipe = 96;

    // Close to sin (2 pi x) for x in -1..1, and much cheaper: this runs for every pair of neighbours.
    static float phasePull (float x)
    {
        x -= std::round (x);
        return 16.0f * x * (0.5f - std::abs (x));
    }

    // Swarmscape's seasons: food floods in during spring and nearly stops in winter.
    float bloomPerDay() const
    {
        static constexpr float rates[] { 3.2f, 2.2f, 1.3f, 0.7f };
        const float at = yearPhase() * 4.0f;
        const int s = std::min (3, (int) at);
        const float into = at - (float) s;
        return rates[s] + (rates[(s + 1) % 4] - rates[s]) * into;
    }

    void growFood (const WorldParams& p)
    {
        if (ripeNow < mostRipe && rng.next() < bloomPerDay() * p.food * tickSeconds)
            for (int tries = 0; tries < 8; ++tries)
            {
                const auto unit = (size_t) rng.below (numUnits());
                if (! ripe[unit]) { ripe[unit] = true; ++ripeNow; break; }
            }
    }

    int numUnits() const { return (int) bank.units.size(); }

    int randomSoundFrom (int species)
    {
        const auto& pool = bank.pools[(size_t) species];
        return pool.empty() ? rng.below (numUnits()) : pool[(size_t) rng.below ((int) pool.size())];
    }

    void seedSpecies (int species, int count)
    {
        extinctFor[(size_t) species] = 0;
        for (int i = 0; i < count; ++i) birth (species, nullptr);
    }

    void birth (int species, Agent* parent)
    {
        for (int i = 0; i < perSpecies; ++i)
        {
            auto& a = agents[(size_t) (species * perSpecies + i)];
            if (a.alive) continue;

            a = {};
            a.alive = true;
            a.species = species;
            a.phase = rng.next();
            a.lifespan = rng.range (90.0f, 240.0f);
            a.velocity = rng.inSphere() * 0.1f;

            if (parent != nullptr)
            {
                for (size_t g = 0; g < a.dna.size(); ++g)
                    a.dna[g] = std::clamp (parent->dna[g] + rng.range (-0.1f, 0.1f), 0.0f, 1.0f);
                a.position = parent->position + rng.inSphere() * 0.04f;
                parent->health *= 0.5f;
                a.health = parent->health;
                // Learned sounds are inherited; one child in five draws a fresh one from the species' pool.
                const int learned = rng.next() < parent->digestion ? parent->meal : parent->sound;
                a.tune = parent->tune; // a dialect: where the parent learned to sing
                a.sound = rng.next() < 0.2f ? randomSoundFrom (species) : learned;
            }
            else
            {
                for (auto& g : a.dna) g = rng.next();
                a.sound = randomSoundFrom (species);
                a.position = bank.units[(size_t) a.sound].position;
                a.health = rng.range (50.0f, 90.0f);
            }
            a.meal = a.sound;
            ++counters.births;
            return;
        }
    }

    void eat (Agent& a, int sound, float amount)
    {
        ++counters.meals;
        if (sound == a.sound) { a.digestion = std::max (0.0f, a.digestion - amount); return; }
        if (sound != a.meal)
        {
            // A half-digested voice is kept or lost by chance, in proportion to how far it had got.
            if (rng.next() < a.digestion) a.sound = a.meal;
            a.meal = sound;
            a.digestion = 0;
        }
        a.digestion += amount;
        if (a.digestion >= 1.0f) { a.sound = a.meal; a.digestion = 0; ++counters.conversions; }
    }

    void live (int index, const WorldParams& p)
    {
        auto& a = agents[(size_t) index];
        const auto gene = [&a] (Agent::Gene g) { return 0.5f + a.dna[g]; }; // 0.5..1.5
        const int preySpecies = (a.species + 1) % numSpecies, predatorSpecies = (a.species + 2) % numSpecies;

        Vec3 centre, heading, apart, flee;
        float pull = 0;
        int kin = 0;
        std::array<float, Agent::numRelations> distance { sight, sight, sight, sight };
        a.closest.fill (-1);
        const auto notice = [&] (Agent::Relation r, int who, float d) { if (d < distance[r]) { distance[r] = d; a.closest[r] = who; } };

        for (int j = 0; j < numAgents; ++j)
        {
            const auto& b = agents[(size_t) j];
            if (j == index || ! b.alive) continue;
            const auto to = b.position - a.position;
            const float squared = to.x * to.x + to.y * to.y + to.z * to.z;
            if (squared > sight * sight) continue;
            const float d = std::sqrt (squared);
            notice (Agent::nearest, j, d);

            if (b.species == a.species)
            {
                ++kin;
                notice (Agent::kin, j, d);
                centre += b.position;
                heading += b.velocity;
                if (d < 0.14f) apart += to * (-1.0f / (d * d + 0.001f));
                pull += phasePull (b.phase - a.phase);
            }
            else if (b.species == preySpecies) notice (Agent::prey, j, d);
            else if (b.species == predatorSpecies) { notice (Agent::predator, j, d); flee += to * (-1.0f / (d * d + 0.001f)); }
        }

        for (size_t r = 0; r < distance.size(); ++r) a.closeness[r] = 1.0f - distance[r] / sight;
        const int prey = a.closest[Agent::prey];
        const float nearestPrey = distance[Agent::prey];

        // ---- Steering: each urge asks for a direction, the genes and knobs weigh them. ----
        const float topSpeed = 0.16f * gene (Agent::speed) * (0.6f + 0.4f * std::min (1.0f, a.health / fullHealth));
        Vec3 urge = rng.inSphere() * 0.8f;
        if (kin > 0)
        {
            const float each = 1.0f / (float) kin;
            urge += (centre * each - a.position).unit() * (0.8f * p.flocking * gene (Agent::cohesion));
            urge += heading.unit() * (0.8f * p.flocking * gene (Agent::alignment));
            urge += apart.unit() * (1.1f * p.flocking * gene (Agent::separation));
        }
        const float appetite = std::clamp (1.4f - a.health / fullHealth, 0.1f, 1.4f);
        if (prey >= 0)
            urge += (agents[(size_t) prey].position - a.position).unit() * (1.4f * p.predation * appetite * gene (Agent::hunting));
        urge += flee.unit() * (1.2f * p.predation * gene (Agent::fleeing));

        // Agents take turns looking for food (every fourth tick each, or when theirs is gone): it is the longest search in the world.
        int& nearestFood = foodTarget[(size_t) index];
        if ((ticks + index) % 4 == 0 || nearestFood < 0 || ! ripe[(size_t) nearestFood])
        {
            nearestFood = -1;
            float best = 4.0f; // squared
            for (int f = 0; f < numUnits(); ++f)
                if (ripe[(size_t) f])
                {
                    const auto to = bank.units[(size_t) f].position - a.position;
                    const float d = to.x * to.x + to.y * to.y + to.z * to.z;
                    if (d < best) { best = d; nearestFood = f; }
                }
        }
        const float foodDistance = nearestFood >= 0 ? (bank.units[(size_t) nearestFood].position - a.position).length() : 2.0f;
        if (nearestFood >= 0)
            urge += (bank.units[(size_t) nearestFood].position - a.position).unit() * (1.6f * appetite * gene (Agent::foraging));

        const float out = a.position.length();
        if (out > 0.9f) urge += a.position * (-(out - 0.9f) * 40.0f);

        a.velocity += (urge.unit() * topSpeed - a.velocity) * (3.0f * tickSeconds);
        a.position += a.velocity * tickSeconds;

        // ---- Eating ----
        if (nearestFood >= 0 && foodDistance < touch && a.health < 1.3f * fullHealth)
        {
            ripe[(size_t) nearestFood] = false;
            --ripeNow;
            a.health += mealEnergy;
            eat (a, nearestFood, p.digestion);
        }
        if (prey >= 0 && nearestPrey < touch && a.health < 1.3f * fullHealth)
        {
            auto& b = agents[(size_t) prey];
            const float bite = std::min (b.health, 30.0f * p.predation * tickSeconds);
            b.health -= bite;
            a.health += 0.5f * bite;
            if (b.health <= 0)
            {
                b.alive = false;
                ++counters.hunted;
                eat (a, b.sound, 2.0f * p.digestion); // it takes on the voice of what it killed
            }
        }

        // ---- Calling: a crowd calls faster, and closer together in time. ----
        a.crowd += (std::min (1.0f, (float) kin / 8.0f) - a.crowd) * tickSeconds;
        const float rate = (0.35f + 2.2f * a.crowd) * gene (Agent::calling);
        const float advance = tickSeconds * (rate + (kin > 0 ? 0.9f * p.sync * pull / (float) kin : 0.0f));
        a.phase += advance;
        if (a.phase >= 1.0f)
        {
            a.phase -= 1.0f;
            callAt[(size_t) index] = std::clamp (1.0f - a.phase / advance, 0.0f, 1.0f); // the exact moment inside the tick
        }
        a.phase = std::max (0.0f, a.phase);

        // ---- Ageing, death and birth ----
        a.age += tickSeconds;
        a.health -= tickSeconds * p.hunger * (0.7f + 0.5f * a.dna[Agent::speed]);
        if (a.health <= 0)            { a.alive = false; ++counters.starved; }
        else if (a.age > a.lifespan)  { a.alive = false; ++counters.oldAge; }
        else if (a.age > adultAge && a.health > fullHealth && rng.next() < 0.25f * tickSeconds * (1.0f - 0.7f * p.niche * (1.0f - a.clarity))) birth (a.species, &a);
    }

    const SoundBank& bank;
};
}
