#pragma once
#include "../sound/SoundBank.h"
#include "../sound/Hearing.h"
#include "Ground.h"
#include "Weather.h"

// The ecosystem: three species of up to 48 agents. Species 0 hunts 1, 1 hunts 2, 2 hunts 0, and everyone eats sounds.
// Time is in world seconds; one tick is 1/100 s. No JUCE, no allocation after construction.
namespace swarmscape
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
                tasteX, tasteY, tasteZ, pickiness, bodySize, bodyShape, bodyRing, ear, earWidth, stretch, fold, shatter, throat, pulse, tension, second, youth, numGenes }; // only ever add at the end: presets store them in this order
    enum Doing { wandering, flocking, hunting_, searching, fleeing_, foraging_ }; // its strongest urge
    enum Fate { living, starved, hunted, oldAge };
    enum Stage { larva, cocoon, adult };
    enum Relation { nearest, kin, prey, predator, numRelations };

    bool alive = false;
    int id = 0, parent = 0;             // 0: no parent, one of the first of its line
    int generation = 0, children = 0, meals = 0, kills = 0;
    int bornWith = 0;                   // the sound it had at birth
    Doing doing = wandering;
    Fate fate = living;
    float band = 8;                     // where it sings, in bands of hearing
    int feedingOn = -1;                 // whose voice it is feeding on right now
    float sipped = 0;                   // energy taken since its last mouthful of sound
    float bitten = 0, bittenBand = 8;   // how much of its voice is being eaten, and where
    Sky sky;                            // the weather where it is
    bool you = false;                   // played by a person: it moves and sings as they do, but eats and is eaten like the rest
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

    // Growing up. A larva only clicks. In its cocoon it hums one frozen moment, while its voice dissolves into what it ate last.
    Stage stage = adult;
    float within = 1;      // how far through that stage, 0..1
    bool grown = false;    // it has left its cocoon, or never needed one

    // Two that sing in turns. One leads; the other answers when it has finished.
    int mate = -1, mateId = 0, otherParent = 0; // a place, and two numbers
    bool leads = false;
    float cue = -1;        // seconds until it begins, or -1: it waits for the other
    float widowed = 0;     // days it will still leave room for one that has died
    float gap = 0;         // how long the other's last phrase took

    // The flock it is fused with: the lowest place in it (-1: none), how many they are, how firmly, and how far from the common pulse it sings, in periods.
    int flock = -1, flockSize = 0;
    float fused = 0, lag = 0;

    bool single() const { return mate < 0 && widowed <= 0; }

    float noise = 0;       // how loud it is right now, to a hunter's ear
    float courtship = 0;   // how much its kin have heard of it lately
    Vec3 heardAt;          // where a hunter last heard or saw prey, and how many more seconds it will search there
    float trail = 0;

    Vec3 taste() const { return { 2 * dna[tasteX] - 1, 2 * dna[tasteY] - 1, 2 * dna[tasteZ] - 1 }; } // the timbre it likes best, as a place on the map

    float earBand() const { return dna[ear] * (float) (Hearing::numBands - 1); } // the band it feeds in
    // How well another's voice fits its ear. A narrow ear gets more out of what it hears.
    float fit (const Agent& singer) const
    {
        const float width = dna[earWidth], off = (earBand() - singer.band) / (1.2f + 3.0f * width);
        return (1.25f - 0.5f * width) * std::exp (-off * off);
    }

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
    float diet = 0.0f;        // 0: they eat the recordings, and prey is killed by touch. 1: they live on each other's voices, and recordings only seed the world
    float weather = 0.0f;     // how strongly the weather is felt. 0: none
    float change = 0.5f;      // how quickly it moves and how often it comes
    float memory = 180.0f;    // days until the ground has forgotten most of what it heard
    int you = -1;             // the species you play in, or -1
    float youX = 0, youY = 0; // where you want to be
    float youEar = 0.5f;      // where you feed: 0 low, 1 high
    float throat = 0.0f;      // how much of their voices agents make themselves. Costs those who do energy
    float duets = 0.0f;       // how readily agents pair up, sing in turns, and mix their genes
    float stages = 0.0f;      // how long agents are larvae and cocoons. 0: they are born grown
    float fuse = 0.0f;        // how readily tight flocks sing with one common pulse
    float song = 0.0f;        // 0: single calls. 1: whole phrases
    bool speciesReturn = true; // an extinct species comes back after 30 days
};

// Everything that makes one moment of a world: copy it and you can come back to that moment.
struct WorldState
{
    static constexpr int numSpecies = 3, perSpecies = 48, numAgents = numSpecies * perSpecies;
    struct Counters { int births = 0, starved = 0, hunted = 0, oldAge = 0, meals = 0, conversions = 0, extinctions = 0, remains = 0; };

    std::array<Agent, numAgents> agents;
    std::array<float, numAgents> callAt {};              // when in this tick (0..1) an agent called, or -1
    std::array<bool, SoundSet::maxEdible> ripe {};
    std::array<int, numAgents> bite {};                  // whose voice an agent took a mouthful of in this tick, or -1
    Counters counters;
    int64_t ticks = 0;
    Random rng;
    int ripeNow = 0;
    std::array<float, numSpecies> extinctFor {};
    std::array<int, numAgents> foodTarget {};
    int room = 32;
    int nextId = 0;
    Weather weather;
    Ground ground;
    int you = -1;             // your place among the agents, or -1
    float youReturnIn = 0;    // days until you come back after dying
};

class World : public WorldState
{
public:
    static constexpr float tickSeconds = 0.01f, daysPerYear = 360.0f, fullHealth = 100.0f;

    explicit World (const SoundBank& b, uint32_t seed = 1) : sounds (b)
    {
        for (int i = 0; i < SoundSet::maxEdible; ++i) foodAt.set ((size_t) i, sounds.exists (i) ? sounds[i].position : nowhere);
        restart (seed);
    }

    void restart (uint32_t seed)
    {
        rng = Random (seed);
        agents = {};
        counters = {};
        extinctFor = {};
        ticks = 0;
        nextId = 0;
        weather = {};
        ground = {};
        you = -1;
        youReturnIn = 0;
        // However many sounds there are, about the same number lie ripe at once: the ecology is balanced for that.
        ripe.fill (false);
        ripeNow = 0;
        for (int i = 0; i < numUnits(); ++i)
            if (numUnits() <= mostRipe || rng.next() * (float) (numUnits() - i) < (float) (mostRipe - ripeNow)) { ripe[(size_t) i] = true; ++ripeNow; }
        for (int i = SoundBank::maxUnits; i < SoundSet::firstRemains; ++i) // the remains belonged to the old world
            if (sounds.exists (i)) { ripe[(size_t) i] = true; ++ripeNow; }
        foodTarget.fill (-1);
        for (int s = 0; s < numSpecies; ++s) seedSpecies (s, std::max (2, 6 * room / 16));
    }

    void tick (const WorldParams& p)
    {
        callAt.fill (-1.0f);
        bite.fill (-1);
        ++ticks;
        room = std::clamp (p.room, 1, perSpecies);
        sight = usualSight * std::cbrt (16.0f / (float) room);
        growFood (p);
        if (ticks % 64 == 0) fadeRemains();
        if (ticks % 100 == 0) ground.age (p.memory);
        comeOrGo (p);
        if (p.weather > 0.0f) weather.tick (tickSeconds, p.change, yearPhase(), rng);
        for (size_t i = 0; i < agents.size(); ++i) agentsAt.set (i, agents[i].alive ? agents[i].position : nowhere);
        for (int s = 0; s < numSpecies; ++s) crowdOf[(size_t) s] = population (s);
        if (ticks % 16 == 0) gather (p.fuse);
        for (int i = 0; i < numAgents; ++i)
            if (agents[(size_t) i].alive) live (i, p);

        for (int s = 0; s < numSpecies; ++s)
        {
            if (population (s) > (you >= 0 && agents[(size_t) you].species == s ? 1 : 0)) { extinctFor[(size_t) s] = 0; continue; }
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
        for (int i = 0; i < SoundSet::maxEdible; ++i)
        {
            ripe[(size_t) i] = ripe[(size_t) i] && sounds.exists (i);
            ripeNow += ripe[(size_t) i];
        }
        ripeSince.fill (ticks);
        you = -1; // you come back by yourself, not out of a file
        youReturnIn = 0;
        for (int i = 0; i < numAgents; ++i)
        {
            auto& a = agents[(size_t) i];
            if (a.you) a = {};
            a.species = i / perSpecies;
            if (! sounds.exists (a.sound)) a.sound = randomSoundFrom (a.species);
            if (a.alive && a.song.count < 1) a.song = newSong (a.species);
            if (! sounds.exists (a.meal)) { a.meal = a.sound; a.digestion = 0; }
            if (! sounds.exists (foodTarget[(size_t) i])) foodTarget[(size_t) i] = -1;
            if (a.flock >= 0 && a.flock / perSpecies != a.species) { a.flock = -1; a.fused = 0; }
        }
        for (int i = 0; i < numAgents; ++i) // a pair must be a pair from both sides. One whose mate has just died finds out by itself
            if (auto& a = agents[(size_t) i]; a.mate >= 0 && (a.mate >= numAgents || (isMate (a, a.mate) && agents[(size_t) a.mate].mate != i))) { a.mate = -1; a.cue = -1; }
    }

    // Puts a saved live sound back in its own place. Only for a world that isn't running yet, before restore().
    void putBack (int id, const SoundUnit* unit)
    {
        sounds.live[(size_t) (id - SoundBank::maxUnits)] = unit;
        if (id < SoundSet::maxEdible) foodAt.set ((size_t) id, unit->position);
    }

    // A sound caught just now, or left by the dead, becomes fresh food. It takes a free live place, or that of the oldest one nobody is singing or digesting.
    bool addLive (const SoundUnit* unit)
    {
        int place = -1;
        const bool left = unit->generation > 0; // by the dead
        for (int i = left ? SoundSet::maxCaught : 0; i < (left ? SoundSet::maxCaught + SoundSet::maxRemains : SoundSet::maxCaught); ++i)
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
        ripeSince[(size_t) place] = ticks;
        counters.remains += left;
        return true;
    }

    // A mouthful of somebody's voice reaches the agent that took it, and begins to replace its own.
    bool addVoice (const SoundUnit* unit, float digestion)
    {
        Agent* eater = nullptr;
        std::array<bool, SoundSet::maxSounds> used {};
        for (auto& a : agents)
            if (a.alive)
            {
                used[(size_t) a.sound] = used[(size_t) a.meal] = true;
                if (a.id == unit->eater) eater = &a;
            }
        if (eater == nullptr) return false;
        int place = -1;
        for (int i = SoundSet::maxCaught + SoundSet::maxRemains; i < SoundSet::maxLive; ++i)
            if (! used[(size_t) (SoundBank::maxUnits + i)] && (place < 0 || liveSince[(size_t) i] < liveSince[(size_t) place])) place = i;
        if (place < 0) return false;
        sounds.live[(size_t) place] = unit;
        liveSince[(size_t) place] = ++liveCount;
        if (eater->you && eater->meals == 0) eater->sound = eater->meal = SoundBank::maxUnits + place; // you were born with no sound but your own
        eat (*eater, SoundBank::maxUnits + place, digestion);
        return true;
    }

    // What came in from you since the last tick.
    struct FromYou { float loud = 0, band = 8; bool began = false; } fromYou;

    SoundSet sounds;

private:
    static constexpr float usualSight = 0.4f, touch = 0.07f, mealEnergy = 14.0f, adultAge = 10.0f, remainsLast = 120.0f, mouthful = 4.0f;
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
    Places<SoundSet::maxEdible> foodAt;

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
                int id = rng.below (numUnits() + SoundSet::maxCaught); // what the dead leave comes only once
                if (id >= numUnits()) id += SoundBank::maxUnits - numUnits();
                const auto unit = (size_t) id;
                if (id < SoundBank::maxUnits && rng.next() < p.diet) continue; // recordings only seed a world that lives on itself
                if (sounds.exists (id) && ! ripe[unit]) { ripe[unit] = true; ++ripeNow; break; }
            }
    }

    // What nobody eats fades away.
    void fadeRemains()
    {
        for (int i = SoundSet::maxCaught; i < SoundSet::maxCaught + SoundSet::maxRemains; ++i)
            if (auto& r = ripe[(size_t) (SoundBank::maxUnits + i)]; r && (float) (ticks - ripeSince[(size_t) i]) * tickSeconds > remainsLast) { r = false; --ripeNow; }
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

    bool isMate (const Agent& a, int other) const { const auto& b = agents[(size_t) other]; return b.alive && b.id == a.mateId && b.species == a.species; }

    // Which agents of a kind are close enough to each other to sing as one, directly or through others.
    void gather (float fuse)
    {
        for (auto& a : agents) { a.flock = -1; a.flockSize = 0; }
        if (fuse <= 0.0f) return;
        const float near = (0.16f + 0.4f * fuse) * sight;
        for (int s = 0; s < numSpecies; ++s)
        {
            std::array<int, perSpecies> waiting;
            const int start = s * perSpecies;
            for (int i = start; i < start + perSpecies; ++i)
            {
                const auto free = [] (const Agent& a) { return a.alive && ! a.you && a.stage == Agent::adult && a.flock < 0; };
                if (! free (agents[(size_t) i])) continue;
                int count = 0;
                Vec3 centre;
                waiting[(size_t) count++] = i;
                agents[(size_t) i].flock = i;
                for (int k = 0; k < count; ++k)
                {
                    const auto here = agents[(size_t) waiting[(size_t) k]].position;
                    centre += here;
                    for (int j = i + 1; j < start + perSpecies; ++j)
                        if (auto& b = agents[(size_t) j]; free (b))
                            if (const auto d = b.position - here; d.x * d.x + d.y * d.y + d.z * d.z < near * near) { b.flock = i; waiting[(size_t) count++] = j; }
                }
                centre = centre * (1.0f / (float) count);
                for (int k = 0; k < count; ++k)
                {
                    auto& a = agents[(size_t) waiting[(size_t) k]];
                    const auto off = a.position - centre;
                    a.flockSize = count;
                    a.lag = std::clamp (0.3f * (off.x + 0.6f * off.y + 0.3f * off.z) / sight, -0.2f, 0.2f);
                    if (count < 4) a.flock = -1;
                }
            }
        }
    }

    // Larva, cocoon, adult.
    void grow (Agent& a, float stages)
    {
        const auto before = a.stage;
        a.stage = Agent::adult;
        a.within = 1;
        if (stages <= 0.0f || a.grown) return;
        const float asLarva = stages * (8.0f + 16.0f * a.dna[Agent::youth]), asCocoon = stages * (4.0f + 6.0f * a.dna[Agent::youth]);
        if (a.age < asLarva) { a.stage = Agent::larva; a.within = a.age / asLarva; }
        else if (a.age < asLarva + asCocoon)
        {
            a.stage = Agent::cocoon;
            a.within = (a.age - asLarva) / asCocoon;
            a.note = -1;
            a.hold = false;
            a.phase = 0;
            if (a.meal != a.sound) a.digestion = std::max (a.digestion, 0.999f * a.within);
        }
        else
        {
            a.grown = true;
            if (before != Agent::cocoon) return;
            if (a.meal != a.sound) { a.sound = a.meal; ++counters.conversions; }
            a.digestion = 0;
            a.phase = 1; // its first full call
        }
    }

    // A block of genes comes from one parent or the other: a whole throat, a whole stomach.
    static bool newBlock (size_t g) { return g == Agent::speed || g == Agent::pitch || g == Agent::listensTo || g == Agent::tasteX || g == Agent::bodySize || g == Agent::ear || g == Agent::stretch || g == Agent::throat || g == Agent::youth; }

    void birth (int species, Agent* parent, float fresh = 0.2f, Agent* other = nullptr)
    {
        if (population (species) >= room) return;
        for (int i = 0; i < perSpecies; ++i)
        {
            auto& a = agents[(size_t) (species * perSpecies + i)];
            if (a.alive) continue;

            a = {};
            a.alive = true;
            a.id = ++nextId;
            a.species = species;
            a.phase = rng.next();
            a.lifespan = rng.range (90.0f, 240.0f);
            a.velocity = rng.inSphere() * 0.1f;

            if (parent != nullptr)
            {
                const Agent* from = parent;
                for (size_t g = 0; g < a.dna.size(); ++g)
                {
                    if (other != nullptr && newBlock (g)) from = rng.next() < 0.5f ? parent : other;
                    a.dna[g] = std::clamp (from->dna[g] + rng.range (-0.1f, 0.1f), 0.0f, 1.0f);
                }
                a.position = parent->position + rng.inSphere() * 0.04f;
                const float given = other == nullptr ? 0.5f * parent->health : 0.35f * parent->health + 0.15f * other->health;
                parent->health *= other == nullptr ? 0.5f : 0.65f;
                if (other != nullptr) { other->health *= 0.85f; a.otherParent = other->id; ++other->children; }
                a.parent = parent->id;
                a.generation = parent->generation + 1;
                ++parent->children;
                a.health = given;
                // Learned sounds are inherited; now and then a child draws a fresh one from the species' pool.
                const int learned = rng.next() < parent->digestion ? parent->meal : parent->sound;
                a.song = parent->song;
                if (other != nullptr) for (size_t n = 1; n < a.song.notes.size(); n += 2) a.song.notes[n] = other->song.notes[n];
                learn (a.song, parent->song, 0.0f); // so the child's differs a little
                a.tune = parent->tune; // a dialect: where the parent learned to sing
                a.sound = rng.next() < fresh ? randomSoundFrom (species) : learned;
            }
            else
            {
                a.grown = true; // newcomers arrive as adults
                for (auto& g : a.dna) g = rng.next();
                a.song = newSong (species);
                a.sound = randomSoundFrom (species);
                a.dna[Agent::ear] = std::clamp (Hearing::bandOf (std::log2 (sounds.bank.niche[(size_t) ((species + 1) % numSpecies)])) / (float) (Hearing::numBands - 1) + rng.range (-0.15f, 0.15f), 0.0f, 1.0f); // about where its prey sings
                a.position = sounds[a.sound].position;
                a.dna[Agent::tasteX] = 0.5f + 0.5f * a.position.x; // the first of a line likes what it sounds like itself
                a.dna[Agent::tasteY] = 0.5f + 0.5f * a.position.y;
                a.dna[Agent::tasteZ] = 0.5f + 0.5f * a.position.z;
                a.health = rng.range (50.0f, 90.0f);
            }
            a.meal = a.bornWith = a.sound;
            ++counters.births;
            return;
        }
    }

    void eat (Agent& a, int sound, float amount)
    {
        ++counters.meals;
        ++a.meals;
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

    void lookAround (int index, int preySpecies, int predatorSpecies, float huntByEar, float diet)
    {
        auto& a = agents[(size_t) index];
        auto& [centre, heading, apart, flee, pull, kin] = a.seen = {};
        const float seen = sight * (1.0f - 0.5f * a.sky.fog); // fog shortens sight and hearing
        std::array<float, Agent::numRelations> distance { seen, seen, 2.0f, seen };
        a.closest.fill (-1);
        const auto notice = [&] (Agent::Relation r, int who, float d) { if (d < distance[r]) { distance[r] = d; a.closest[r] = who; } };

        std::array<float, numAgents> away;
        agentsAt.squaredFrom (a.position, away);
        const float farthest = seen * std::max (1.0f, 3.0f * huntByEar);
        for (int j = 0; j < numAgents; ++j)
        {
            const float squared = away[(size_t) j];
            if (squared > farthest * farthest || j == index) continue;
            const auto& b = agents[(size_t) j];
            if (! b.alive) continue;
            const auto to = b.position - a.position;
            // Prey is seen up close and heard from much further away while it calls. Everything else is seen.
            const float reach = b.species == preySpecies ? seen * std::max (1.0f - 0.6f * huntByEar, 3.0f * huntByEar * b.noise) : seen;
            if (squared > reach * reach) continue;
            const float d = std::sqrt (squared);
            if (d < seen) notice (Agent::nearest, j, d);

            if (b.species == a.species)
            {
                ++kin;
                notice (Agent::kin, j, d);
                centre += b.position;
                heading += b.velocity;
                if (d < 0.35f * seen) apart += to * (-1.0f / (d * d + 0.001f));
                pull += phasePull (b.phase - a.phase);
            }
            else if (b.species == preySpecies) notice (Agent::prey, j, d * (1.0f + diet * (1.0f - std::min (1.0f, a.fit (b))))); // the voice that suits its ear seems nearer
            else if (b.species == predatorSpecies) { notice (Agent::predator, j, d); flee += to * (-1.0f / (d * d + 0.001f)); }
        }
        for (size_t r = 0; r < distance.size(); ++r) a.closeness[r] = a.closest[r] < 0 ? 0.0f : std::max (0.0f, 1.0f - (agents[(size_t) a.closest[r]].position - a.position).length() / seen);
    }

    // Feeding on a voice: only while it sounds, only as much as it fits the ear, and better from close by.
    void feed (int index, int prey, float nearestPrey, float eagerly)
    {
        auto& a = agents[(size_t) index];
        const float reach = 0.6f * sight;
        if (prey >= 0 && nearestPrey < reach && a.health < 1.3f * fullHealth)
        {
            auto& b = agents[(size_t) prey];
            const float strength = b.noise * a.fit (b) * (1.0f - nearestPrey / reach), sip = std::min (b.health, 40.0f * eagerly * strength * tickSeconds);
            if (strength > 0.03f)
            {
                a.feedingOn = prey;
                b.health -= sip;
                a.health += 2.5f * sip;
                a.sipped += sip;
                b.bitten = std::min (1.0f, b.bitten + 6.0f * strength * tickSeconds);
                b.bittenBand = a.earBand();
                ground.add (b.position, a.earBand(), 3.0f * strength * tickSeconds);
                if (! b.you) b.tune = std::clamp (b.tune + 0.25f * strength * tickSeconds * (b.band < a.earBand() ? -1.0f : 1.0f), -1.5f, 1.5f); // it tries to sing out of reach
                const bool killed = b.health <= 0;
                if (a.sipped > mouthful || killed) { a.sipped = 0; bite[(size_t) index] = prey; }
                if (killed) { b.alive = false; b.fate = Agent::hunted; ++a.kills; ++counters.hunted; }
            }
        }
    }

    // You join, leave, die and return.
    void comeOrGo (const WorldParams& p)
    {
        if (you >= 0 && ! agents[(size_t) you].alive) { you = -1; youReturnIn = 10.0f; }
        if (you >= 0 && agents[(size_t) you].species != p.you) { agents[(size_t) you].alive = false; you = -1; }
        youReturnIn = p.you < 0 ? 0.0f : std::max (0.0f, youReturnIn - tickSeconds);
        if (p.you < 0 || you >= 0 || youReturnIn > 0.0f) return;
        for (int i = (p.you + 1) * perSpecies - 1; i >= p.you * perSpecies; --i)
        {
            auto& a = agents[(size_t) i];
            if (a.alive) continue; // if every place is taken, you wait for one
            a = {};
            a.alive = a.you = true;
            a.id = ++nextId;
            a.species = p.you;
            a.dna.fill (0.5f);
            a.position = Vec3 { p.youX, p.youY, 0 }.limited (0.9f);
            a.health = fullHealth;
            a.lifespan = 1.0e9f; // age won't take you, but hunger and hunters will
            a.sound = a.meal = a.bornWith = randomSoundFrom (p.you);
            a.song = draft = newSong (p.you);
            draft.count = 0;
            sinceNote = 0;
            you = i;
            return;
        }
    }

    // One tick of you.
    void play (int index, int prey, float nearestPrey, const WorldParams& p)
    {
        auto& a = agents[(size_t) index];
        a.dna[Agent::ear] = std::clamp (p.youEar, 0.0f, 1.0f);
        a.velocity = ((Vec3 { p.youX, p.youY, 0 }.limited (0.9f) - a.position) * 3.0f).limited (0.35f);
        a.position += a.velocity * tickSeconds;
        a.age += tickSeconds;
        a.bitten -= a.bitten * tickSeconds / 1.5f;
        a.courtship -= a.courtship * tickSeconds / 8.0f;
        a.feedingOn = -1;
        feed (index, prey, nearestPrey, std::max (0.5f, p.predation)); // whatever the others live on, you live on voices

        a.band = fromYou.band;
        a.noise = fromYou.loud * (0.4f + 0.6f * std::min (1.0f, a.health / fullHealth)); // the hungry are hard to hear
        a.note = fromYou.loud > 0.05f ? 0 : -1;
        if (a.noise > 0.05f) ground.add (a.position, a.band, 2.0f * a.noise * tickSeconds);

        // Your notes become a phrase that your kin can learn. A pause ends it.
        sinceNote += tickSeconds;
        a.phase = std::min (0.99f, a.phase + tickSeconds / usualGap);
        if (sinceNote > 1.2f && draft.count > 0)
        {
            if (draft.count > 1)
            {
                float middle = 0;
                for (int i = 0; i < draft.count; ++i) middle += draft.notes[(size_t) i].pitch / (float) draft.count;
                for (int i = 0; i < Song::maxNotes; ++i)
                {
                    a.song.notes[(size_t) i] = draft.notes[(size_t) (i % draft.count)];
                    auto& pitch = a.song.notes[(size_t) i].pitch;
                    pitch = std::clamp (pitch - middle, -0.8f, 0.8f);
                }
                a.song.count = draft.count;
                a.song.beat = draft.beat;
            }
            draft.count = 0;
        }
        if (fromYou.began)
        {
            callAt[(size_t) index] = 0;
            a.phase = 0;
            a.courtship += 0.2f;
            if (draft.count == 0) draft.beat = 0.2f;
            else
            {
                draft.notes[(size_t) draft.count - 1].gap = std::clamp (sinceNote / draft.beat, 0.4f, 4.0f);
                usualGap += 0.3f * (std::clamp (sinceNote, 0.1f, 4.0f) - usualGap);
            }
            if (draft.count < Song::maxNotes) draft.notes[(size_t) draft.count++] = { 2.0f, a.band / Hearing::bandsPerOctave, 0, 0.6f, std::max (0.5f, fromYou.loud) };
            sinceNote = 0;
        }
        else if (draft.count > 0 && fromYou.loud > 0.2f && sinceNote < 0.4f)
            draft.notes[(size_t) draft.count - 1].pitch += 0.1f * (a.band / Hearing::bandsPerOctave - draft.notes[(size_t) draft.count - 1].pitch); // its pitch becomes clear only after its beginning

        a.health -= tickSeconds * p.hunger;
        if (a.health <= 0) { a.alive = false; a.fate = Agent::starved; ++counters.starved; }
    }

    Song draft;               // the phrase you are in
    float sinceNote = 0, usualGap = 1;

    void live (int index, const WorldParams& p)
    {
        auto& a = agents[(size_t) index];
        const auto gene = [&a] (Agent::Gene g) { return 0.5f + a.dna[g]; }; // 0.5..1.5
        const int preySpecies = (a.species + 1) % numSpecies, predatorSpecies = (a.species + 2) % numSpecies;

        const bool looking = (ticks + index) % p.attention == 0;
        if (looking && p.weather > 0.0f) a.sky = weather.at (a.position, std::min (1.0f, p.weather));
        else if (p.weather <= 0.0f) a.sky = {};
        if (looking) lookAround (index, preySpecies, predatorSpecies, a.you ? 0.0f : p.huntByEar, a.you ? 1.0f : p.diet);
        const auto& [centre, heading, apart, flee, pull, kin] = a.seen;
        grow (a, p.stages);

        int prey = a.closest[Agent::prey];
        if (prey >= 0 && ! agents[(size_t) prey].alive) prey = a.closest[Agent::prey] = -1;
        const float nearestPrey = prey >= 0 ? (agents[(size_t) prey].position - a.position).length() : 2.0f;

        if (a.you) { play (index, prey, nearestPrey, p); return; }

        // ---- Its mate ----
        if (a.mate >= 0 && p.duets <= 0.0f) { a.mate = -1; a.cue = -1; }
        if (a.mate >= 0 && ! isMate (a, a.mate)) { a.mate = -1; a.leads = true; a.cue = -1; a.widowed = 25.0f; } // it goes on leaving room for the other
        if (a.mate < 0) a.widowed = p.duets <= 0.0f ? 0.0f : std::max (0.0f, a.widowed - tickSeconds);
        if (looking && p.duets > 0.0f && a.stage == Agent::adult && a.single())
            if (const int j = a.closest[Agent::kin]; j >= 0)
                if (auto& b = agents[(size_t) j]; b.alive && ! b.you && b.stage == Agent::adult && b.single()
                                                  && rng.next() < 0.6f * p.duets * (float) p.attention * tickSeconds * std::max (0.05f, 1.0f - a.song.distanceTo (b.song)))
                {
                    a.mate = j;           b.mate = index;
                    a.mateId = b.id;      b.mateId = a.id;
                    a.leads = true;       b.leads = false;
                    a.cue = b.cue = -1;
                }

        // Agents take turns looking for food (every sixteenth tick each, or when theirs is gone): it is the longest search in the world.
        int& nearestFood = foodTarget[(size_t) index];
        if ((ticks + index) % 16 == 0 || nearestFood < 0 || ! ripe[(size_t) nearestFood])
        {
            nearestFood = -1;
            float best = 100.0f;
            const auto liked = a.taste();
            const float fussy = 0.8f * p.taste * a.dna[Agent::pickiness];
            std::array<float, SoundSet::maxEdible> away, off;
            foodAt.squaredFrom (a.position, away);
            foodAt.squaredFrom (liked, off);
            for (size_t f = 0; f < away.size(); ++f)
                if (const float d = away[f] + fussy * off[f]; d < best && ripe[f]) { best = d; nearestFood = (int) f; }
        }
        const float foodDistance = nearestFood >= 0 ? (sounds[nearestFood].position - a.position).length() : 2.0f;

        // ---- Steering: each urge asks for a direction, the genes and knobs weigh them. ----
        if (looking)
        {
            const float topSpeed = 0.16f * gene (Agent::speed) * (0.6f + 0.4f * std::min (1.0f, a.health / fullHealth)) * (1.0f - 0.5f * a.sky.cold) * (a.stage == Agent::larva ? 0.6f : 1.0f);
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

            if (a.mate >= 0) // near enough to answer, far enough to be two voices
            {
                const auto to = agents[(size_t) a.mate].position - a.position;
                const float d = to.length();
                if (d > 0.8f * sight) urge += to.unit() * 1.2f; else if (d < 0.4f * sight) urge += to.unit() * -0.5f;
            }

            const float out = a.position.length();
            if (out > 0.9f) urge += a.position * (-(out - 0.9f) * 40.0f);
            a.goal = urge.unit() * topSpeed + Vec3 { a.sky.windX, a.sky.windY, 0 } * 0.1f;

            // For the inspector: which of these weighed most.
            const float hunt = 1.4f * p.predation * appetite * gene (Agent::hunting);
            const std::array<float, 6> weights { 0.8f, kin > 0 ? 0.8f * p.flocking * gene (Agent::cohesion) : 0.0f, prey >= 0 ? hunt : 0.0f, prey < 0 && a.trail > 0 ? hunt / 1.4f : 0.0f,
                                                 a.closest[Agent::predator] >= 0 ? 1.2f * p.predation * gene (Agent::fleeing) : 0.0f, nearestFood >= 0 ? 1.6f * appetite * gene (Agent::foraging) : 0.0f };
            a.doing = (Agent::Doing) (std::max_element (weights.begin(), weights.end()) - weights.begin());
            const auto& voice = sounds[a.sound];
            a.band = Hearing::bandOf (std::log2 (voice.pool == a.species && voice.generation == 0 ? voice.hz : sounds.bank.niche[(size_t) a.species]) + a.tune);
            a.eagerness = std::exp2 (2.0f * a.dna[Agent::calling] - 1.0f);
        }
        if (a.stage == Agent::cocoon) a.goal = {};
        a.velocity += (a.goal - a.velocity) * (3.0f * tickSeconds);
        a.position += a.velocity * tickSeconds;

        // ---- Eating ----
        const bool eats = a.stage != Agent::cocoon;
        if (eats && nearestFood >= 0 && foodDistance < touch && a.health < 1.3f * fullHealth)
        {
            ripe[(size_t) nearestFood] = false;
            --ripeNow;
            // Picky agents get more from what they like and less from the rest; easy eaters get the same from everything.
            const float match = 1.0f - std::min (1.0f, (sounds[nearestFood].position - a.taste()).length() / 0.8f);
            a.health += mealEnergy * std::max (0.2f, 1.0f + p.taste * a.dna[Agent::pickiness] * (1.4f * match - 0.7f));
            eat (a, nearestFood, p.digestion);
        }
        a.bitten -= a.bitten * tickSeconds / 1.5f;
        a.feedingOn = -1;
        if (p.diet > 0.0f)
        {
            // Light is the only thing that comes from outside. It is shared, and keeps an agent alive but not strong enough to have young.
            if (a.health < 90.0f)
            {
                const float light = 0.5f * (float) room / (float) std::max (1, crowdOf[(size_t) a.species]) * bloomPerDay() / 1.85f;
                a.health += p.diet * p.food * std::min (1.6f, light) * tickSeconds;
            }
            if (eats) feed (index, prey, nearestPrey, p.diet * p.predation);
        }
        if (eats && p.diet < 1.0f && prey >= 0 && agents[(size_t) prey].alive && nearestPrey < touch && a.health < 1.3f * fullHealth)
        {
            auto& b = agents[(size_t) prey];
            const float bite = std::min (b.health, 30.0f * (1.0f - p.diet) * p.predation * tickSeconds);
            b.health -= bite;
            a.health += 0.5f * bite;
            if (b.health <= 0)
            {
                b.alive = false;
                b.fate = Agent::hunted;
                ++a.kills;
                ++counters.hunted;
                eat (a, b.sound, 2.0f * p.digestion); // it takes on the voice of what it killed
            }
        }

        // ---- Calling: a crowd calls faster, and closer together in time. ----
        a.crowd += (std::min (1.0f, (float) kin / 8.0f) - a.crowd) * tickSeconds;
        const float rate = (0.35f + 2.2f * a.crowd) * a.eagerness * (1.0f - 0.5f * a.sky.cold);
        const float advance = tickSeconds * (rate + (kin > 0 ? 0.9f * p.sync * pull / (float) kin : 0.0f));
        a.noise -= a.noise * 2.5f * tickSeconds;
        a.courtship -= a.courtship * tickSeconds / 8.0f;
        const auto sing = [&] (int note, float when) // when: 0..1, the exact moment inside the tick
        {
            a.sung = note;
            callAt[(size_t) index] = std::clamp (when, 0.0f, 1.0f);
            a.noise = std::max (a.noise, (p.song > 0 ? a.song.notes[(size_t) note].loud : 1.0f) * (a.stage == Agent::larva ? 0.5f : 1.0f));
            ground.add (a.position, a.band + Hearing::bandsPerOctave * std::min (1.0f, p.song) * a.song.notes[(size_t) note].pitch, a.noise);
        };
        const int notes = a.stage == Agent::larva ? 1 : 1 + (int) std::lround (std::min (1.0f, p.song) * (float) (a.song.count - 1));
        const bool paired = a.stage == Agent::adult && ! a.single();
        const auto pause = [&] { return rng.range (0.5f, 1.5f) / std::max (0.2f, rate); };
        const auto ended = [&] (float after) // one of a pair has sung its phrase
        {
            float took = 0;
            for (int n = 0; n < notes; ++n) took += a.song.beat * a.song.notes[(size_t) n].gap;
            if (a.mate < 0) { a.cue = after + a.gap + pause(); return; }
            auto& b = agents[(size_t) a.mate];
            b.gap = took;
            if (b.note < 0) b.cue = after + (a.leads ? a.song.beat : pause());
        };
        float begins = -1; // 0..1: a phrase begins in this tick
        if (a.note >= 0) // in the middle of a phrase the clock stands still
        {
            if (! a.hold) a.noteIn -= tickSeconds / (1.0f + a.sky.cold); // cold slows the song
            if (a.noteIn <= 0.0f && ! a.hold)
            {
                if (a.note + 1 >= notes) { a.note = -1; if (paired) ended (std::max (0.0f, a.noteIn)); }
                else
                {
                    sing (++a.note, 1.0f + a.noteIn / tickSeconds);
                    a.noteIn += a.song.beat * a.song.notes[(size_t) a.note].gap;
                }
            }
        }
        else if (a.stage == Agent::cocoon) a.phase = 0;
        else if (paired)
        {
            if (a.cue >= 0.0f)
            {
                a.cue -= tickSeconds / (1.0f + a.sky.cold);
                if (a.cue < 0.0f) { begins = std::clamp (1.0f + a.cue / tickSeconds, 0.0f, 1.0f); a.cue = -1; }
            }
            else if (a.leads && (a.mate < 0 || (agents[(size_t) a.mate].note < 0 && agents[(size_t) a.mate].cue < 0.0f))) a.cue = pause(); // somebody has to begin
        }
        else if ((a.phase += advance) >= 1.0f) { a.phase -= 1.0f; begins = 1.0f - a.phase / std::max (1.0e-6f, advance); }
        if (begins >= 0.0f)
        {
            const float when = std::clamp (begins, 0.0f, 1.0f);
            sing (0, when);
            if (notes > 1) { a.note = 0; a.noteIn = a.song.beat * a.song.notes[0].gap - (1.0f - when) * tickSeconds; }
            else if (paired) ended (0.25f);
            if (kin > 0) a.courtship += (paired ? 0.35f : 0.2f) * a.clarity;
            // It picks up what the nearest of its kind sings.
            if (const int teacher = a.mate >= 0 ? a.mate : a.closest[Agent::kin]; notes > 1 && teacher >= 0 && agents[(size_t) teacher].alive && rng.next() < 0.4f)
                learn (a.song, agents[(size_t) teacher].song, 0.5f);
        }
        a.phase = std::max (0.0f, a.phase);

        // ---- Singing as one, and humming in a cocoon: hunters hear that too. ----
        const float firm = a.flock < 0 ? 0.0f : std::min (1.0f, 2.0f * p.fuse) * std::min (1.0f, (float) (a.flockSize - 3) / 4.0f);
        a.fused += (firm - a.fused) * tickSeconds / 1.2f;
        a.noise = std::max (a.noise, a.stage == Agent::cocoon ? 0.06f : 0.15f * a.fused);

        // ---- Ageing, death and birth ----
        a.age += tickSeconds;
        a.health -= tickSeconds * p.hunger * (a.stage == Agent::cocoon ? 0.15f : 1.0f) * (0.7f + 0.5f * a.dna[Agent::speed] + 0.25f * std::min (1.0f, p.throat) * std::max (0.0f, (a.dna[Agent::throat] - 0.25f) / 0.75f));
        if (a.health <= 0)            { a.alive = false; a.fate = Agent::starved; ++counters.starved; }
        else if (a.age > a.lifespan)  { a.alive = false; a.fate = Agent::oldAge; ++counters.oldAge; }
        else if (const float drawn = a.mate >= 0 ? 1.0f + 0.5f * p.duets : 1.0f - 0.5f * p.duets; a.stage == Agent::adult && a.age > adultAge && a.health > fullHealth && rng.next() < 0.25f * drawn * tickSeconds * (1.0f - 0.7f * p.niche * (1.0f - a.clarity)) * (1.0f - p.huntByEar + p.huntByEar * std::min (1.0f, 1.5f * a.courtship))) birth (a.species, &a, 0.2f - 0.18f * p.diet, a.mate >= 0 ? &agents[(size_t) a.mate] : nullptr);
    }

    std::array<int, SoundSet::maxLive> liveSince {};
    int liveCount = 0;
    std::array<int, numSpecies> crowdOf {};
    std::array<int64_t, SoundSet::maxLive> ripeSince {};
};
}
