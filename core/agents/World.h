#pragma once
#include "../sound/SoundBank.h"

// The ecosystem: three species of up to 48 agents. Species 0 hunts 1, 1 hunts 2, 2 hunts 0, and everyone eats sounds.
// Time is in world seconds; one tick is 1/100 s. No JUCE, no allocation after construction.
namespace auspex
{
// A phrase: when the notes come, and how each differs from the agent's own pitch. Inherited, learned from neighbours, never copied exactly.
struct Song
{
    static constexpr int maxNotes = 6;
    struct Note { float gap = 1, pitch = 0, bend = 0, length = 1, loud = 1; }; // beats to the next note, octaves, octaves, share of a full call, 0..1
    std::array<Note, maxNotes> notes {};
    int count = 0;
    float beat = 0.15f; // seconds

    // 0: the same phrase. About 1: nothing in common.
    float distanceTo (const Song& o) const
    {
        float d = std::abs (std::log2 (beat / o.beat)) + 0.5f * (float) std::abs (count - o.count);
        for (size_t i = 0; i < notes.size(); ++i)
            d += (std::abs (notes[i].pitch - o.notes[i].pitch) + 0.5f * std::abs (std::log2 (notes[i].gap / o.notes[i].gap)) + 0.5f * std::abs (notes[i].bend - o.notes[i].bend)) / 3.0f;
        return d / 3.0f;
    }
};

struct Agent
{
    enum Gene { speed, cohesion, separation, alignment, hunting, fleeing, foraging, pitch, calling, grainSize, grainRate,
                listensTo, feelsPitch, feelsPosition, feelsOnsets, feelsLevel,
                tasteX, tasteY, tasteZ, pickiness, bodySize, bodyShape, bodyRing, numGenes }; // only ever add at the end: presets store them in this order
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

    Song song;
    int note = -1, sung = 0;   // the note it is holding while in a phrase (-1: silent), and the last one it began
    float noteIn = 0;          // seconds until the next
    bool hold = false;         // waiting for room before it begins

    float eagerness = 1;   // how fast its genes make it call
    Vec3 goal;             // the velocity it wants, decided each time it looks around

    float noise = 0;       // how loud it is right now, to a hunter's ear
    float courtship = 0;   // how much its kin have heard of it lately
    Vec3 heardAt;          // where a hunter last heard or saw prey, and how many more seconds it will search there
    float trail = 0;

    Vec3 taste() const { return { 2 * dna[tasteX] - 1, 2 * dna[tasteY] - 1, 2 * dna[tasteZ] - 1 }; } // the timbre it likes best, as a place on the map

    // The closest agent of each relation (-1: none in sight), and how near: 0 at the edge of sight, 1 touching.
    std::array<int, numRelations> closest { -1, -1, -1, -1 };
    std::array<float, numRelations> closeness {};

    // What it last saw of the others. Each agent looks around every fourth tick or so, in turn: comparing everyone with everyone is the most costly
    // part of the world, and 0.04 s is quicker than any animal reacts.
    struct Surroundings { Vec3 centre, heading, apart, flee; float pull = 0; int kin = 0; } seen;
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
    float taste = 0.7f;       // 0: all sounds feed alike. More: picky agents seek, and thrive on, the timbres they like
    float huntByEar = 0.5f;   // 0: hunters see. 1: they find mostly callers, but silent agents hardly breed
    int room = 32;            // the most agents a species can have. Food grows with it, and eyesight shrinks to fit the density
    int attention = 4;        // agents look around every so many ticks; very fast worlds use 8 to save work
    float song = 0.0f;        // 0: single calls. 1: whole phrases
    bool speciesReturn = true; // an extinct species comes back after 30 days
};

// Everything that makes one moment of a world: copy it and you can come back to that moment.
struct WorldState
{
    static constexpr int numSpecies = 3, perSpecies = 48, numAgents = numSpecies * perSpecies;
    struct Counters { int births = 0, starved = 0, hunted = 0, oldAge = 0, meals = 0, conversions = 0, extinctions = 0; };

    std::array<Agent, numAgents> agents;
    std::array<float, numAgents> callAt {};              // when in this tick (0..1) an agent called, or -1
    std::array<bool, SoundSet::maxSounds> ripe {};
    Counters counters;
    int64_t ticks = 0;
    Random rng;
    int ripeNow = 0;
    std::array<float, numSpecies> extinctFor {};
    std::array<int, numAgents> foodTarget {};
    int room = 32;
};

class World : public WorldState
{
public:
    static constexpr float tickSeconds = 0.01f, daysPerYear = 360.0f, fullHealth = 100.0f;

    explicit World (const SoundBank& b, uint32_t seed = 1) : sounds (b)
    {
        for (int i = 0; i < SoundSet::maxSounds; ++i) foodAt.set ((size_t) i, sounds.exists (i) ? sounds[i].position : nowhere);
        restart (seed);
    }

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
        for (int i = SoundBank::maxUnits; i < SoundSet::maxSounds; ++i)
            if (sounds.exists (i)) { ripe[(size_t) i] = true; ++ripeNow; }
        foodTarget.fill (-1);
        for (int s = 0; s < numSpecies; ++s) seedSpecies (s, std::max (2, 6 * room / 16));
    }

    void tick (const WorldParams& p)
    {
        callAt.fill (-1.0f);
        ++ticks;
        room = std::clamp (p.room, 1, perSpecies);
        sight = usualSight * std::cbrt (16.0f / (float) room);
        growFood (p);
        for (size_t i = 0; i < agents.size(); ++i) agentsAt.set (i, agents[i].alive ? agents[i].position : nowhere);
        for (int i = 0; i < numAgents; ++i)
            if (agents[(size_t) i].alive) live (i, p);

        for (int s = 0; s < numSpecies; ++s)
        {
            if (population (s) > 0) { extinctFor[(size_t) s] = 0; continue; }
            if (extinctFor[(size_t) s] <= 0) ++counters.extinctions;
            extinctFor[(size_t) s] += tickSeconds;
            if (p.speciesReturn && extinctFor[(size_t) s] > 30.0f) seedSpecies (s, std::max (2, 4 * room / 16));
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
        for (int i = 0; i < SoundSet::maxSounds; ++i)
        {
            ripe[(size_t) i] = ripe[(size_t) i] && sounds.exists (i);
            ripeNow += ripe[(size_t) i];
        }
        for (int i = 0; i < numAgents; ++i)
        {
            auto& a = agents[(size_t) i];
            a.species = i / perSpecies;
            if (! sounds.exists (a.sound)) a.sound = randomSoundFrom (a.species);
            if (a.alive && a.song.count < 1) a.song = newSong (a.species);
            if (! sounds.exists (a.meal)) { a.meal = a.sound; a.digestion = 0; }
            if (! sounds.exists (foodTarget[(size_t) i])) foodTarget[(size_t) i] = -1;
        }
    }

    // A sound caught just now becomes fresh food. It takes a free live place, or that of the oldest one nobody is singing or digesting.
    bool addLive (const SoundUnit* unit)
    {
        int place = -1;
        for (int i = 0; i < SoundSet::maxLive; ++i)
        {
            const int id = SoundBank::maxUnits + i;
            bool used = false;
            for (const auto& a : agents) used |= a.alive && (a.sound == id || a.meal == id);
            if (! used && (place < 0 || liveSince[(size_t) i] < liveSince[(size_t) place])) place = i;
        }
        if (place < 0) return false;
        sounds.live[(size_t) place] = unit;
        liveSince[(size_t) place] = ++liveCount;
        foodAt.set ((size_t) (SoundBank::maxUnits + place), unit->position);
        auto& r = ripe[(size_t) (SoundBank::maxUnits + place)];
        ripeNow += ! r;
        r = true;
        return true;
    }

    SoundSet sounds;

private:
    static constexpr float usualSight = 0.4f, touch = 0.07f, mealEnergy = 14.0f, adultAge = 10.0f;
    static constexpr int mostRipe = 96;
    float sight = usualSight;

    // Positions side by side in memory, so the processor can measure many distances at once. Whoever isn't there is far away.
    static constexpr Vec3 nowhere { 1.0e6f, 1.0e6f, 1.0e6f };
    template <size_t n> struct Places
    {
        std::array<float, n> x {}, y {}, z {};
        void set (size_t i, Vec3 v) { x[i] = v.x; y[i] = v.y; z[i] = v.z; }
        void squaredFrom (Vec3 v, std::array<float, n>& out) const
        {
            for (size_t i = 0; i < n; ++i) out[i] = (x[i] - v.x) * (x[i] - v.x) + (y[i] - v.y) * (y[i] - v.y) + (z[i] - v.z) * (z[i] - v.z);
        }
    };
    Places<numAgents> agentsAt;            // as the tick began
    Places<SoundSet::maxSounds> foodAt;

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
        if (ripeNow < std::max (mostRipe, 6 * room) && rng.next() < bloomPerDay() * p.food * tickSeconds * (float) room / 16.0f)
            for (int tries = 0; tries < 8; ++tries)
            {
                // Live sounds grow back too, in proportion to their number.
                int id = rng.below (numUnits() + SoundSet::maxLive);
                if (id >= numUnits()) id += SoundBank::maxUnits - numUnits();
                const auto unit = (size_t) id;
                if (sounds.exists (id) && ! ripe[unit]) { ripe[unit] = true; ++ripeNow; break; }
            }
    }

    int numUnits() const { return (int) sounds.bank.units.size(); }

    int randomSoundFrom (int species)
    {
        const auto& pool = sounds.bank.pools[(size_t) species];
        return pool.empty() ? rng.below (numUnits()) : pool[(size_t) rng.below ((int) pool.size())];
    }

    Song::Note newNote()
    {
        static constexpr float gaps[] { 0.5f, 1, 1, 1, 2, 3 };
        const float bent = rng.next() < 0.5f ? 0.0f : rng.range (-0.6f, 0.6f);
        return { gaps[(size_t) rng.below (6)], rng.range (-0.5f, 0.5f), bent, rng.range (0.25f, 1.0f), rng.range (0.5f, 1.0f) };
    }

    // The low species sings slowly, the high one quickly.
    Song newSong (int species)
    {
        Song s;
        s.count = 2 + rng.below (Song::maxNotes - 1);
        s.beat = (species == 0 ? 0.22f : species == 1 ? 0.14f : 0.08f) * std::exp2 (rng.range (-0.4f, 0.4f));
        for (auto& n : s.notes) n = newNote();
        s.notes[0].pitch *= 0.3f;
        return s;
    }

    // Moves one note of a song towards another singer's, with small mistakes. Now and then something new comes out.
    void learn (Song& s, const Song& other, float closely)
    {
        const auto k = (size_t) rng.below (Song::maxNotes);
        auto& n = s.notes[k];
        const auto& o = other.notes[k];
        const auto lean = [&] (float& mine, float theirs, float slip, float lo, float hi) { mine = std::clamp (mine + closely * (theirs - mine) + slip * rng.range (-1, 1), lo, hi); };
        lean (n.gap, o.gap, 0.04f, 0.4f, 4.0f);
        lean (n.pitch, o.pitch, 0.02f, -0.8f, 0.8f);
        lean (n.bend, o.bend, 0.02f, -0.8f, 0.8f);
        lean (n.length, o.length, 0.02f, 0.2f, 1.0f);
        lean (n.loud, o.loud, 0.02f, 0.4f, 1.0f);
        lean (s.beat, other.beat, 0.002f, 0.04f, 0.4f);
        if (s.count != other.count && rng.next() < 0.3f * closely) s.count += other.count > s.count ? 1 : -1;
        if (rng.next() < 0.01f) n = newNote();
    }

    void seedSpecies (int species, int count)
    {
        extinctFor[(size_t) species] = 0;
        for (int i = 0; i < count; ++i) birth (species, nullptr);
    }

    void birth (int species, Agent* parent)
    {
        if (population (species) >= room) return;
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
                a.song = parent->song;
                learn (a.song, parent->song, 0.0f); // so the child's differs a little
                a.tune = parent->tune; // a dialect: where the parent learned to sing
                a.sound = rng.next() < 0.2f ? randomSoundFrom (species) : learned;
            }
            else
            {
                for (auto& g : a.dna) g = rng.next();
                a.song = newSong (species);
                a.sound = randomSoundFrom (species);
                a.position = sounds[a.sound].position;
                a.dna[Agent::tasteX] = 0.5f + 0.5f * a.position.x; // the first of a line likes what it sounds like itself
                a.dna[Agent::tasteY] = 0.5f + 0.5f * a.position.y;
                a.dna[Agent::tasteZ] = 0.5f + 0.5f * a.position.z;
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

    void lookAround (int index, int preySpecies, int predatorSpecies, float huntByEar)
    {
        auto& a = agents[(size_t) index];
        auto& [centre, heading, apart, flee, pull, kin] = a.seen = {};
        std::array<float, Agent::numRelations> distance { sight, sight, 2.0f, sight };
        a.closest.fill (-1);
        const auto notice = [&] (Agent::Relation r, int who, float d) { if (d < distance[r]) { distance[r] = d; a.closest[r] = who; } };

        std::array<float, numAgents> away;
        agentsAt.squaredFrom (a.position, away);
        const float farthest = sight * std::max (1.0f, 3.0f * huntByEar);
        for (int j = 0; j < numAgents; ++j)
        {
            const float squared = away[(size_t) j];
            if (squared > farthest * farthest || j == index) continue;
            const auto& b = agents[(size_t) j];
            if (! b.alive) continue;
            const auto to = b.position - a.position;
            // Prey is seen up close and heard from much further away while it calls. Everything else is seen.
            const float reach = b.species == preySpecies ? sight * std::max (1.0f - 0.6f * huntByEar, 3.0f * huntByEar * b.noise) : sight;
            if (squared > reach * reach) continue;
            const float d = std::sqrt (squared);
            if (d < sight) notice (Agent::nearest, j, d);

            if (b.species == a.species)
            {
                ++kin;
                notice (Agent::kin, j, d);
                centre += b.position;
                heading += b.velocity;
                if (d < 0.35f * sight) apart += to * (-1.0f / (d * d + 0.001f));
                pull += phasePull (b.phase - a.phase);
            }
            else if (b.species == preySpecies) notice (Agent::prey, j, d);
            else if (b.species == predatorSpecies) { notice (Agent::predator, j, d); flee += to * (-1.0f / (d * d + 0.001f)); }
        }
        for (size_t r = 0; r < distance.size(); ++r) a.closeness[r] = std::max (0.0f, 1.0f - distance[r] / sight);
    }

    void live (int index, const WorldParams& p)
    {
        auto& a = agents[(size_t) index];
        const auto gene = [&a] (Agent::Gene g) { return 0.5f + a.dna[g]; }; // 0.5..1.5
        const int preySpecies = (a.species + 1) % numSpecies, predatorSpecies = (a.species + 2) % numSpecies;

        const bool looking = (ticks + index) % p.attention == 0;
        if (looking) lookAround (index, preySpecies, predatorSpecies, p.huntByEar);
        const auto& [centre, heading, apart, flee, pull, kin] = a.seen;

        int prey = a.closest[Agent::prey];
        if (prey >= 0 && ! agents[(size_t) prey].alive) prey = a.closest[Agent::prey] = -1;
        const float nearestPrey = prey >= 0 ? (agents[(size_t) prey].position - a.position).length() : 2.0f;

        // Agents take turns looking for food (every sixteenth tick each, or when theirs is gone): it is the longest search in the world.
        int& nearestFood = foodTarget[(size_t) index];
        if ((ticks + index) % 16 == 0 || nearestFood < 0 || ! ripe[(size_t) nearestFood])
        {
            nearestFood = -1;
            float best = 100.0f;
            const auto liked = a.taste();
            const float fussy = 0.8f * p.taste * a.dna[Agent::pickiness];
            std::array<float, SoundSet::maxSounds> away, off;
            foodAt.squaredFrom (a.position, away);
            foodAt.squaredFrom (liked, off);
            for (size_t f = 0; f < away.size(); ++f)
                if (const float d = away[f] + fussy * off[f]; d < best && ripe[f]) { best = d; nearestFood = (int) f; }
        }
        const float foodDistance = nearestFood >= 0 ? (sounds[nearestFood].position - a.position).length() : 2.0f;

        // ---- Steering: each urge asks for a direction, the genes and knobs weigh them. ----
        if (looking)
        {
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
            if (prey >= 0) { a.heardAt = agents[(size_t) prey].position; a.trail = 2.5f; }
            else if (a.trail > 0)
            {
                a.trail -= (float) p.attention * tickSeconds;
                urge += (a.heardAt - a.position).unit() * (1.0f * p.predation * appetite * gene (Agent::hunting));
            }
            urge += flee.unit() * (1.2f * p.predation * gene (Agent::fleeing));

            if (nearestFood >= 0)
                urge += (sounds[nearestFood].position - a.position).unit() * (1.6f * appetite * gene (Agent::foraging));

            const float out = a.position.length();
            if (out > 0.9f) urge += a.position * (-(out - 0.9f) * 40.0f);
            a.goal = urge.unit() * topSpeed;
            a.eagerness = std::exp2 (2.0f * a.dna[Agent::calling] - 1.0f);
        }
        a.velocity += (a.goal - a.velocity) * (3.0f * tickSeconds);
        a.position += a.velocity * tickSeconds;

        // ---- Eating ----
        if (nearestFood >= 0 && foodDistance < touch && a.health < 1.3f * fullHealth)
        {
            ripe[(size_t) nearestFood] = false;
            --ripeNow;
            // Picky agents get more from what they like and less from the rest; easy eaters get the same from everything.
            const float match = 1.0f - std::min (1.0f, (sounds[nearestFood].position - a.taste()).length() / 0.8f);
            a.health += mealEnergy * std::max (0.2f, 1.0f + p.taste * a.dna[Agent::pickiness] * (1.4f * match - 0.7f));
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
        const float rate = (0.35f + 2.2f * a.crowd) * a.eagerness;
        const float advance = tickSeconds * (rate + (kin > 0 ? 0.9f * p.sync * pull / (float) kin : 0.0f));
        a.noise -= a.noise * 2.5f * tickSeconds;
        a.courtship -= a.courtship * tickSeconds / 8.0f;
        const auto sing = [&] (int note, float when) // when: 0..1, the exact moment inside the tick
        {
            a.sung = note;
            callAt[(size_t) index] = std::clamp (when, 0.0f, 1.0f);
            a.noise = std::max (a.noise, p.song > 0 ? a.song.notes[(size_t) note].loud : 1.0f);
        };
        const int notes = 1 + (int) std::lround (std::min (1.0f, p.song) * (float) (a.song.count - 1));
        if (a.note >= 0) // in the middle of a phrase the clock stands still
        {
            if (! a.hold) a.noteIn -= tickSeconds;
            if (a.noteIn <= 0.0f && ! a.hold)
            {
                if (a.note + 1 >= notes) a.note = -1;
                else
                {
                    sing (++a.note, 1.0f + a.noteIn / tickSeconds);
                    a.noteIn += a.song.beat * a.song.notes[(size_t) a.note].gap;
                }
            }
        }
        else a.phase += advance;
        if (a.phase >= 1.0f)
        {
            a.phase -= 1.0f;
            const float when = 1.0f - a.phase / advance;
            sing (0, when);
            if (notes > 1) { a.note = 0; a.noteIn = a.song.beat * a.song.notes[0].gap - (1.0f - when) * tickSeconds; }
            if (kin > 0) a.courtship += 0.2f * a.clarity;
            // It picks up what the nearest of its kind sings.
            if (const int teacher = a.closest[Agent::kin]; notes > 1 && teacher >= 0 && agents[(size_t) teacher].alive && rng.next() < 0.4f)
                learn (a.song, agents[(size_t) teacher].song, 0.5f);
        }
        a.phase = std::max (0.0f, a.phase);

        // ---- Ageing, death and birth ----
        a.age += tickSeconds;
        a.health -= tickSeconds * p.hunger * (0.7f + 0.5f * a.dna[Agent::speed]);
        if (a.health <= 0)            { a.alive = false; ++counters.starved; }
        else if (a.age > a.lifespan)  { a.alive = false; ++counters.oldAge; }
        else if (a.age > adultAge && a.health > fullHealth && rng.next() < 0.25f * tickSeconds * (1.0f - 0.7f * p.niche * (1.0f - a.clarity)) * (1.0f - p.huntByEar + p.huntByEar * std::min (1.0f, 1.5f * a.courtship))) birth (a.species, &a);
    }

    std::array<int, SoundSet::maxLive> liveSince {};
    int liveCount = 0;
};
}
