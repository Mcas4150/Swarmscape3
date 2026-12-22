#pragma once
#include "agents/World.h"
#include <atomic>
#include <cstring>
#include "sound/Body.h"
#include "sound/GrainVoice.h"
#include "sound/Hearing.h"
#include "sound/Place.h"

// Runs the world from the audio clock and gives every agent a grain stream.
// Every sample, each agent hears the latest sample of one other agent and is modulated by it: who that is (nearest, kin, prey, predator, or
// whatever its genes say) and how strongly it feels it make the patch, so the wiring is the ecology and it evolves.
// Agents also hear the whole mix, and move their calls to where and when there is room (the acoustic niche hypothesis).
namespace auspex
{
struct WorldEngineParams
{
    WorldParams world;
    float timeSpeed = 1.0f;       // world seconds per real second. Above about 50 the calls themselves run at audio rate.
    float level = 0.5f;

    float grainMs = 25.0f;
    float grainHz = 40.0f;        // grains per second in each stream; above about 30 a steady stream is heard as a pitch
    float irregular = 0.25f;      // 0 steady pulse, 1 random onsets
    float shape = 0.4f;           // where the grain peaks: 0 percussive, 1 reversed

    float findGap = 0.5f;         // how fast agents shift their pitch towards quieter bands (also: clear callers have more young)
    float giveWay = 0.3f;         // how readily they hold a call back while their band is busy

    float body = 0.5f;            // how much of each voice comes through its body's resonances
    float space = 0.3f;           // how much of the place is heard around the agents
    float decay = 2.0f;           // seconds until it falls silent

    // Modulation between agents, all at audio rate.
    int listenTo = Agent::nearest;    // an Agent::Relation, or byGenes
    float genes = 0.0f;               // 0: every agent feels the same; 1: its genes scale each depth from 0 to double
    float neighbourToPitch = 0.6f;    // octaves
    float neighbourToPosition = 0.0f; // milliseconds of read head movement
    float neighbourToOnsets = 0.0f;   // octaves of grain rate
    float neighbourToLevel = 0.0f;    // 0..1, amplitude modulation

    static constexpr int byGenes = Agent::numRelations;
};

class WorldEngine
{
public:
    explicit WorldEngine (const SoundBank& b, uint32_t seed = 1) : bank (b), world (b, seed), rng (seed + 99) {}

    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        hearing.prepare (sampleRate);
        place.prepare (sampleRate);
        for (auto& v : voices) { v.steps = {}; v.bodySize = -1; }
    }

    static constexpr float maxTimeSpeed = 400.0f, maxGrainHz = 8000.0f;

    void processSample (const WorldEngineParams& p, float& left, float& right)
    {
        const float ticksPerSample = std::min (1.0f, p.timeSpeed / (World::tickSeconds * sampleRate));
        clock += ticksPerSample;
        if (clock >= 1.0f)
        {
            clock -= 1.0f;
            tick (p, 1.0f / ticksPerSample, clock / ticksPerSample);
        }

        float l = 0, r = 0;
        farL = farR = 0;
        chorus.fill (0.0f);
        for (size_t i = 0; i < voices.size(); ++i) heard[i] = voices[i].out; // so every agent hears the same previous sample
        for (int i = 0; i < World::numAgents; ++i) render (i, p, l, r);
        float aroundL, aroundR;
        place.process (farL, farR, aroundL, aroundR);
        l += aroundL;
        r += aroundR;
        hearing.hear (l + r); // the agents hear the place too

        level += 0.001f * (p.level - level);
        left = std::tanh (level * l);
        right = std::tanh (level * r);
    }

    void restart (uint32_t seed)
    {
        world.restart (seed);
        rng = Random (seed + 99);
    }

    World& getWorld() { return world; }

    // Any thread: hands over a newly caught sound, which must outlive its use. False if the last one hasn't been picked up yet.
    bool offer (const SoundUnit* unit) { const SoundUnit* none = nullptr; return offered.compare_exchange_strong (none, unit); }
    const SoundUnit* waitingOffer() const { return offered.load(); }

    // For the display.
    float loudness (int agent) const { return voices[(size_t) agent].envelope; }
    int listeningTo (int agent) const { return voices[(size_t) agent].link; }
    float linkDepth (int agent) const { return voices[(size_t) agent].linkDepth; }
    float bandOf (int agent) const { return Hearing::bandOf (voices[(size_t) agent].octave + world.agents[(size_t) agent].tune); }
    const Hearing& getHearing() const { return hearing; }
    const std::array<float, World::numSpecies>& getChorus() const { return chorus; } // the latest sample of each species, before the output level

    // Brings a sound into a species' own octave.
    static float nicheRate (float nicheHz, float pitchGene, float soundHz)
    {
        const float wanted = nicheHz * std::exp2 (pitchGene - 0.5f);
        return std::exp2 (std::clamp (std::round (std::log2 (wanted / soundHz)), -5.0f, 5.0f)) * std::exp2 (0.25f * (pitchGene - 0.5f));
    }

private:
    static constexpr float farthestTune = 1.5f, patience = 0.8f; // octaves, world seconds

    struct Voice
    {
        GrainVoice grains;
        bool alive = false;
        float callIn = -1;                     // samples until a scheduled call, -1 for none
        float waiting = 0;                     // world seconds it will still hold back a call
        float envelope = 0, decay = 0.999f;    // read by each grain as it starts, so a call can begin at any instant without a click
        float gain = 0, wantGain = 0, panL = 0.7f, panR = 0.7f, wantL = 0.7f, wantR = 0.7f, moveSpeed = 0.0005f;
        int link = -1, wantLink = -1;          // who it is listening to
        float linkDepth = 0, wantDepth = 0;
        float feelsPitch = 1, feelsPosition = 1, feelsOnsets = 1, feelsLevel = 1, onsetGene = 1; // worked out from its genes each tick
        float out = 0;
        float balance = 0.6f;
        int onsetFor = -1;
        Song::Note note, nextNote;             // the one sounding, and the one about to
        Body body;
        float bodySize = -1, bodyShape = 0, bodyRing = 0;
        int ringing = -1, idle = 0;            // samples the body may still ring; ticks since it last looked after itself
        float dull = 0, air = 1, farness = 0.3f;
        float octave = 9;                      // log2 of the frequency its own sound is heard at, before tuning

        struct Step { const SoundUnit* sound = nullptr; float gene = -1, value = 1; };
        std::array<Step, 2> steps;             // reading speeds already worked out for its sound and its meal
    };

    void tick (const WorldEngineParams& p, float samplesPerTick, float late)
    {
        auto w = p.world;
        w.niche = std::min (1.0f, p.findGap);
        w.attention = p.timeSpeed > 100.0f ? 8 : 4;
        if (offered.load (std::memory_order_relaxed) != nullptr) world.addLive (offered.exchange (nullptr));
        world.tick (w);

        // Dense clouds share a fixed number of grains: a few overlapping grains fewer per agent can't be heard among many agents, but cost as much.
        int living = 0;
        for (const auto& a : world.agents) living += a.alive;
        overlap = std::clamp (100.0f / (float) std::max (1, living), 1.6f, GrainVoice::maxOverlap);

        hearing.listen();
        place.setDecay (p.decay);
        for (int i = 0; i < World::numAgents; ++i) follow (i, p, samplesPerTick, late);
    }

    void render (int index, const WorldEngineParams& p, float& l, float& r)
    {
        auto& v = voices[(size_t) index];
        const auto& a = world.agents[(size_t) index];

        // Change partners without a click: let go of the old one first, then take hold of the new one.
        const bool sameLink = v.link == v.wantLink;
        v.linkDepth += 0.004f * ((sameLink && v.link >= 0 ? v.wantDepth : 0.0f) - v.linkDepth);
        if (! sameLink && v.linkDepth < 0.01f) v.link = v.wantLink;

        const float baseOnsets = p.grainHz * v.onsetGene / sampleRate;
        if (v.callIn >= 0.0f)
        {
            if (v.callIn < 1.0f)
            {
                v.envelope = v.nextNote.loud;
                v.note = v.nextNote;
                v.grains.align (v.callIn, baseOnsets);
                v.callIn = -1.0f;
            }
            else v.callIn -= 1.0f;
        }

        const bool calling = v.alive && v.envelope > 0.003f;
        const bool sounding = calling || v.grains.sounding();
        if (sounding) v.ringing = (int) (0.25f * sampleRate);
        else if (--v.ringing <= 0) { if (v.ringing == 0) v.body.rest(); v.ringing = -1; v.out = 0; return; } // the body has rung out
        v.envelope *= v.decay;

        const float m = v.link >= 0 ? v.linkDepth * heard[(size_t) v.link] : 0.0f;
        const float onsets = calling ? std::min (baseOnsets * octaves (p.neighbourToOnsets * v.feelsOnsets * m), maxGrainHz / sampleRate) : 0.0f;
        const GrainModulation mod { octaves (p.neighbourToPitch * v.feelsPitch * m),
                                    p.neighbourToPosition * v.feelsPosition * 0.001f * SoundBank::sampleRate * m };

        float s = v.grains.process (onsets, p.irregular, mod, rng, [&] { return makeGrain (a, v, p, onsets); });
        s *= std::max (0.0f, 1.0f + 2.0f * p.neighbourToLevel * v.feelsLevel * m);
        if (p.body > 0.0f) s = v.body.sing (s, p.body, sounding);
        v.dull += v.air * (s - v.dull); // the air between us and far agents takes the top
        v.out = std::clamp (v.dull, -1.5f, 1.5f);

        v.gain += 0.001f * (v.wantGain - v.gain);
        v.panL += v.moveSpeed * (v.wantL - v.panL);
        v.panR += v.moveSpeed * (v.wantR - v.panR);
        const float left = v.out * v.gain * v.panL, right = v.out * v.gain * v.panR, send = p.space * v.farness;
        l += left;
        r += right;
        farL += left * send;
        farR += right * send;
        chorus[(size_t) a.species] += v.out * v.gain;
    }

    // 2 to the power x, within 0.02% (a third of a cent): this runs twice per agent per sample.
    static float octaves (float x)
    {
        const float whole = std::floor (x), f = x - whole;
        const float curve = 1.0f + f * (0.6951786f + f * (0.2261698f + f * 0.0786516f));
        const int32_t bits = ((int32_t) std::clamp (whole, -100.0f, 100.0f) + 127) << 23;
        float power;
        std::memcpy (&power, &bits, sizeof (power));
        return curve * power;
    }

    // The reading speed that brings an agent's sound (or its meal) into its species' range.
    float stepFor (const Agent& a, Voice& v, bool meal)
    {
        const int id = meal ? a.meal : a.sound;
        const auto& unit = world.sounds[id];
        auto& step = v.steps[meal ? 1 : 0];
        const float gene = a.dna[Agent::pitch];
        if (step.sound != &unit || step.gene < gene || step.gene > gene)
        {
            // Its own family sounds natural; a foreign sound is brought into its range by whole octaves.
            const float rate = unit.pool == a.species ? std::exp2 (0.25f * (gene - 0.5f)) : nicheRate (bank.niche[(size_t) a.species], gene, unit.hz);
            step = { &unit, gene, rate * SoundBank::sampleRate / sampleRate };
            if (! meal) v.octave = std::log2 (unit.hz * rate);
        }
        return step.value;
    }

    GrainStart makeGrain (const Agent& a, Voice& v, const WorldEngineParams& p, float onsets)
    {
        // The meal is heard in proportion to how far it is digested.
        const bool meal = rng.next() < a.digestion;
        const auto& unit = world.sounds[meal ? a.meal : a.sound];
        const float size = (float) unit.samples.size();

        // Healthy agents use short, steady grains; weak ones long and wandering. Age moves the reading point through the sound.
        const float vigour = std::clamp (a.health / World::fullHealth, 0.0f, 1.0f);
        GrainStart g;
        g.unit = &unit;
        g.step = stepFor (a, v, meal) * octaves (a.tune + v.note.pitch + v.note.bend * (1.0f - std::min (1.0f, v.envelope / v.note.loud)));
        g.length = p.grainMs * 0.001f * sampleRate * octaves (a.dna[Agent::grainSize] - vigour);
        g.length = std::min ({ g.length, overlap / std::max (1.0e-6f, onsets), 0.9f * size / g.step });
        g.length = std::max (g.length, GrainVoice::minLength);
        const float along = 0.85f * std::min (1.0f, a.age / a.lifespan) + 0.12f * (1.3f - vigour) * rng.next();
        g.first = std::clamp (along * size, 1.0f, std::max (1.0f, size - g.length * g.step - 3.0f));
        g.peak = p.shape;
        g.amp = v.envelope / std::sqrt (std::max (1.0f, onsets * g.length)); // overlap must not add loudness
        return g;
    }

    void follow (int index, const WorldEngineParams& p, float samplesPerTick, float late)
    {
        auto& a = world.agents[(size_t) index];
        auto& v = voices[(size_t) index];
        v.alive = a.alive;
        if (! a.alive) { v.callIn = -1; v.envelope = v.waiting = 0; v.wantLink = -1; return; } // grains already sounding finish on their own

        // Unless something is happening, every fourth tick (every sixteenth in a very fast world) is enough for all of this.
        const float at = world.callAt[(size_t) index];
        if (at < 0.0f && v.waiting <= 0.0f && v.idle < (p.timeSpeed > 100.0f ? 15 : 3) && v.bodySize >= 0.0f) { ++v.idle; return; }
        const float since = World::tickSeconds * (float) (v.idle + 1);
        v.idle = 0;

        if (const float size = a.dna[Agent::bodySize], shape = a.dna[Agent::bodyShape], ring = a.dna[Agent::bodyRing];
            std::abs (size - v.bodySize) + std::abs (shape - v.bodyShape) + std::abs (ring - v.bodyRing) > 0.0f)
        {
            v.bodySize = size;
            v.bodyShape = shape;
            v.bodyRing = ring;
            v.body.grow (0.8f * bank.niche[(size_t) a.species] * std::exp2 (1.6f * (0.5f - size)), shape, ring, sampleRate); // a big body is a low one
        }

        // ---- Who it is wired to, and how much it feels. ----
        const int relation = p.listenTo < Agent::numRelations ? p.listenTo : std::min (3, (int) (4.0f * a.dna[Agent::listensTo]));
        v.wantLink = a.closest[(size_t) relation];
        v.wantDepth = a.closeness[(size_t) relation];
        const auto feels = [&] (Agent::Gene g) { return 1.0f + p.genes * (2.0f * a.dna[g] - 1.0f); };
        v.feelsPitch = feels (Agent::feelsPitch);
        v.feelsPosition = feels (Agent::feelsPosition);
        v.feelsOnsets = feels (Agent::feelsOnsets);
        v.feelsLevel = feels (Agent::feelsLevel);
        if (v.onsetFor != a.sound || world.callAt[(size_t) index] >= 0.0f)
        {
            v.onsetFor = a.sound;
            v.onsetGene = (a.species == 0 ? 0.5f : a.species == 1 ? 1.0f : 2.0f) * std::exp2 (a.dna[Agent::grainRate] - 0.5f);
            v.balance = std::clamp (std::exp2 (-0.29f * (v.octave + a.tune - 7.3f)), 0.3f, 1.1f); // higher sounds seem louder: rough equal loudness
        }

        // ---- Listening. An agent hears the others only while it is silent itself; then it leans towards the quieter side. ----
        stepFor (a, v, false);
        const float band = Hearing::bandOf (v.octave + a.tune);
        const float crowded = hearing.crowding (band);
        if (v.envelope < 0.05f)
        {
            a.clarity += 0.5f * since * (1.0f - crowded - a.clarity);
            if (p.findGap > 0.0f)
            {
                const float above = hearing.crowding (band + 1.0f), below = hearing.crowding (band - 1.0f);
                const float lean = std::clamp (3.0f * (below - above) + 0.6f * (rng.next() - 0.5f), -1.0f, 1.0f);
                a.tune += since * p.findGap * (0.5f * crowded * lean - 0.01f * a.tune);
                a.tune = std::clamp (a.tune, -farthestTune, farthestTune);
            }
        }
        if (p.findGap <= 0.0f) a.tune *= 0.999f; // back home

        const float angle = 0.7853982f * (1.0f + std::clamp (a.position.x, -1.0f, 1.0f));
        v.wantL = std::cos (angle);
        v.wantR = std::sin (angle);
        v.moveSpeed = std::min (0.3f, 0.0005f * std::max (1.0f, p.timeSpeed)); // fast worlds pan at audio rate too
        const float far = 0.5f - 0.5f * std::clamp (a.position.z, -1.0f, 1.0f); // 0 close, 1 far
        v.farness = 0.25f + 1.25f * far;
        v.air = 1.0f - std::exp (-6.2831853f * std::min (0.45f * sampleRate, 20000.0f * std::exp2 (-3.0f * far * std::min (1.0f, 2.0f * p.space))) / sampleRate);
        const float distance = 0.65f + 0.35f * std::clamp (a.position.z, -1.0f, 1.0f);
        const float busy = 1.6f / std::sqrt (std::sqrt (std::max (1.0f, p.timeSpeed))); // fast life calls without pause: keep the loudness level
        const float many = std::sqrt (16.0f / (float) std::clamp (p.world.room, 1, World::perSpecies)); // a fuller world must not be a louder one
        v.wantGain = many * busy * v.balance * distance * (1.0f - 0.7f * std::min (1.0f, a.age / a.lifespan));

        // ---- Calling, or giving way until its band is free (but never for long). ----
        const bool blocked = p.giveWay > 0.0f && a.sung == 0 && crowded > 1.0f - 0.9f * p.giveWay && v.envelope < 0.05f;
        float callIn = -1.0f;
        if (at >= 0.0f)
        {
            if (blocked) { v.waiting = patience; a.noise = 0; a.hold = true; }
            else         callIn = std::max (0.0f, at * samplesPerTick - late); // one tick later than it happened, at the exact sub-sample moment
        }
        else if (v.waiting > 0.0f)
        {
            v.waiting -= World::tickSeconds;
            if (! blocked || v.waiting <= 0.0f) { callIn = rng.next() * samplesPerTick; v.waiting = 0; a.noise = 1; a.hold = false; }
        }
        if (callIn >= 0.0f)
        {
            const float melody = std::min (1.0f, p.world.song);
            const auto& n = a.song.notes[(size_t) a.sung];
            v.nextNote = { 1.0f, melody * n.pitch, melody * n.bend, 1.0f + melody * (n.length - 1.0f), 1.0f + melody * (n.loud - 1.0f) };
            const float seconds = v.nextNote.length * (0.10f + 0.35f * (1.0f - a.crowd)) / std::max (1.0f, p.timeSpeed);
            v.decay = std::exp (-1.0f / (std::max (0.0005f, seconds) * sampleRate));
            v.callIn = callIn;
        }
    }

    const SoundBank& bank;
    World world;
    Random rng;
    Hearing hearing;
    Place place;
    float farL = 0, farR = 0;
    std::atomic<const SoundUnit*> offered { nullptr };
    std::array<Voice, World::numAgents> voices;
    std::array<float, World::numAgents> heard {};
    std::array<float, World::numSpecies> chorus {};
    float sampleRate = 48000.0f, clock = 0, level = 0, overlap = GrainVoice::maxOverlap;
};
}
