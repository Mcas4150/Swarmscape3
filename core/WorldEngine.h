#pragma once
#include "agents/World.h"
#include <atomic>
#include <cstring>
#include <vector>
#include "sound/Body.h"
#include "sound/Elements.h"
#include "sound/GrainVoice.h"
#include "sound/Hearing.h"
#include "sound/Place.h"
#include "sound/Ring.h"
#include "sound/Stomach.h"
#include "sound/Throat.h"
#include "sound/YourVoice.h"

// Runs the world from the audio clock and gives every agent a grain stream.
// Every sample, each agent hears the latest sample of one other agent and is modulated by it: who that is (nearest, kin, prey, predator, or
// whatever its genes say) and how strongly it feels it make the patch, so the wiring is the ecology and it evolves.
// Agents also hear the whole mix, and move their calls to where and when there is room (the acoustic niche hypothesis).
namespace swarmscape
{
struct WorldEngineParams
{
    WorldParams world;
    float timeSpeed = 1.0f;       // world seconds per real second. Above about 50 the calls themselves run at audio rate.
    float level = 0.5f;
    int ring = 0;                 // 4 or 8: also work out the sound for that many speakers around the listener. The world doesn't notice

    float grainMs = 25.0f;
    float grainHz = 40.0f;        // grains per second in each stream; above about 30 a steady stream is heard as a pitch
    float irregular = 0.25f;      // 0 steady pulse, 1 random onsets
    float shape = 0.4f;           // where the grain peaks: 0 percussive, 1 reversed

    float findGap = 0.5f;         // how fast agents shift their pitch towards quieter bands (also: clear callers have more young)
    float giveWay = 0.3f;         // how readily they hold a call back while their band is busy

    float transform = 0.0f;       // how strongly eaters change what they bite off, each as its genes say. 0: they only filter it
    float remains = 0.5f;         // how often an agent that dies leaves the last of its song as food
    int solo = -1;                // hear only this agent; the others live on as before
    float body = 0.5f;            // how much of each voice comes through its body's resonances
    float space = 0.3f;           // how much of the place is heard around the agents
    float ground = 0.0f;          // how strongly the memory of a place colours the voices in it
    float hearYou = 0.0f;         // how much of your own voice comes back out of the speakers
    float decay = 2.0f;           // seconds until it falls silent
    float weatherSound = 0.0f;    // how loud the rain and the wind are themselves, and how hard they hit and tear the voices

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
        yours.prepare (sampleRate);
        elements.prepare (sampleRate);
        flutterRate = 6.2831853f * 14.0f / sampleRate;
        for (auto& v : voices) { v.steps = {}; v.bodySize = -1; v.recorded = 0; }
        memory.assign ((size_t) (World::numAgents * memorySize), 0.0f);
    }

    static constexpr float maxTimeSpeed = 400.0f, maxGrainHz = 8000.0f;

    // input: your voice, if you play along.
    void processSample (const WorldEngineParams& p, float& left, float& right, float input = 0.0f)
    {
        yourSample = p.world.you >= 0 ? yours.next (input) : 0.0f;
        const float ticksPerSample = std::min (1.0f, p.timeSpeed / (World::tickSeconds * sampleRate));
        clock += ticksPerSample;
        if (clock >= 1.0f)
        {
            clock -= 1.0f;
            tick (p, 1.0f / ticksPerSample, clock / ticksPerSample);
        }

        float l = 0, r = 0;
        farL = farR = everyone = 0;
        if (p.ring > 0) round.fill (0.0f);
        if (sinceRelic < 1.0e9f) sinceRelic += 1.0f;
        chorus.fill (0.0f);
        for (size_t i = 0; i < voices.size(); ++i) heard[i] = voices[i].out; // so every agent hears the same previous sample
        for (int k = 0; k < numFlocks; ++k)
        {
            const auto f = (size_t) flocks[(size_t) k];
            float step = flockStep[f];
            if (const auto& v = voices[f]; p.neighbourToOnsets > 0.0f && v.link >= 0) step *= power2 (std::clamp (p.neighbourToOnsets * v.feelsOnsets * v.linkDepth * heard[(size_t) v.link], -2.0f, 2.0f));
            flockNow[f] = step;
            flockPhase[f] += step;
            flockPhase[f] -= std::floor (flockPhase[f]);
        }
        const float sky = p.world.weather > 0.0f ? p.weatherSound : 0.0f;
        const bool outside = sky > 0.0f || elements.active();
        float skyL = 0, skyR = 0;
        if (outside)
        {
            elements.next (world.weather, p.world.weather, sky, p.solo < 0 ? p.ring : 0, skyL, skyR, round, [&] (float x, float y, float loud, float late) { land (x, y, loud * std::min (1.0f, 2.0f * sky), late); });
            if (--gustsIn <= 0)
            {
                gustsIn = 64;
                for (size_t i = 0; i < voices.size(); ++i) voices[i].wantBlow = world.agents[i].alive ? std::min (1.0f, 2.0f * sky) * elements.gustAt (world.agents[i].position) : 0.0f;
            }
        }
        for (int i = 0; i < World::numAgents; ++i) render (i, p, l, r);
        if (outside)
        {
            unheard += 0.001f * ((p.solo < 0 ? 1.0f : 0.0f) - unheard); // not while one agent is heard alone
            everyone += skyL + skyR; // the agents have to sing around it
            l += unheard * skyL;
            r += unheard * skyR;
            farL += 0.6f * p.space * unheard * skyL;
            farR += 0.6f * p.space * unheard * skyR;
        }
        float aroundL, aroundR;
        place.process (farL, farR, aroundL, aroundR);
        l += aroundL;
        r += aroundR;
        hearing.hear (everyone + aroundL + aroundR); // the agents hear the place too

        level += 0.001f * (p.level - level);
        left = std::tanh (level * l);
        right = std::tanh (level * r);
        for (int i = 0; i < p.ring; ++i) round[(size_t) i] = std::tanh (level * (round[(size_t) i] + place.speaker (i, p.ring)));
    }

    const Elements& getElements() const { return elements; }
    float flockHz (int flock) const { return flock < 0 ? 0.0f : flockStep[(size_t) flock] * sampleRate; } // the pitch a fused flock sings
    const Ring::Gains& speakers() const { return round; } // the latest sample for each speaker of the ring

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
    float singingAt (int agent) const { const auto& v = voices[(size_t) agent]; return v.octave + world.agents[(size_t) agent].tune; } // log2 of Hz
    bool holdingBack (int agent) const { return voices[(size_t) agent].waiting > 0; }

    // What a dead agent leaves: the last of its own voice, just as it sounded. The audio thread fills it in, another thread collects it, makes a
    // SoundUnit of it and offers that back. Null if there is nothing to collect.
    // The same way, an agent gets the mouthful it took of another's voice.
    static constexpr int memorySize = 1 << 16; // samples
    struct Relic { std::vector<float> samples; int length = 0, id = 0, species = 0, generation = 1, eater = 0; float earHz = 0; bool fromRoom = false, you = false, eaterIsYou = false; int parent = 0; double day = 0; Stomach stomach; float throat = 0; uint32_t seed = 1; Vec3 position; float sampleRate = 48000; };
    const Relic* waitingRelic() const { return relicReady.load (std::memory_order_acquire) ? &relic : nullptr; }
    void relicTaken() { relicReady.store (false, std::memory_order_release); }
    float linkDepth (int agent) const { return voices[(size_t) agent].linkDepth; }
    float bandOf (int agent) const { return Hearing::bandOf (voices[(size_t) agent].octave + world.agents[(size_t) agent].tune); }
    const Hearing& getHearing() const { return hearing; }
    const std::array<float, World::numSpecies>& getChorus() const { return chorus; } // the latest sample of each species, before the output level

    // The lowest resonance of a body: a big body is a low one.
    static float bodyHz (float nicheHz, float size) { return 0.8f * nicheHz * std::exp2 (1.6f * (0.5f - size)); }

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
        Ring::Gains pan {}, wantPan {};        // the same for each speaker of a ring
        int link = -1, wantLink = -1;          // who it is listening to
        float linkDepth = 0, wantDepth = 0;
        float feelsPitch = 1, feelsPosition = 1, feelsOnsets = 1, feelsLevel = 1, onsetGene = 1; // worked out from its genes each tick
        float out = 0;
        float balance = 0.6f;
        int onsetFor = -1;
        Song::Note note, nextNote;             // the one sounding, and the one about to
        Body body;
        Body ground;                           // the resonances of the place it stands in
        std::array<float, 3> groundHz { 440, 440, 440 };
        float groundMix = 0, wantGround = 0;
        Ear eaten;                             // the band that is being bitten out of it
        float biteDepth = 0, wantBite = 0;
        Throat throat;
        float gestureStep = 0.00003f, throatShare = 0, wantThroat = 0; // how much of its voice it makes itself
        float bodySize = -1, bodyShape = 0, bodyRing = 0;
        int64_t recorded = 0;                  // samples written to its memory since birth
        float shown = 1;                       // 0 while another agent is heard alone
        int ringing = -1, idle = 0;            // samples the body may still ring; ticks since it last looked after itself
        float fused = 0, lag = 0, lastPulse = 0; // singing with its flock
        int flock = -1;
        Struck struck;                         // its body, hit by rain
        float blow = 0, wantBlow = 0, rough = 0, flutter = 0; // torn by a gust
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
        if (offered.load (std::memory_order_relaxed) != nullptr) { const auto* unit = offered.exchange (nullptr); unit->eater > 0 ? world.addVoice (unit, p.world.digestion) : world.addLive (unit); }
        if (w.you >= 0) world.fromYou = { yours.loudness(), yours.band(), yours.hasBegun() };
        world.tick (w);

        // Dense clouds share a fixed number of grains: a few overlapping grains fewer per agent can't be heard among many agents, but cost as much.
        int living = 0;
        for (const auto& a : world.agents) living += a.alive;
        overlap = std::clamp (100.0f / (float) std::max (1, living), 1.6f, GrainVoice::maxOverlap);

        hearing.listen();
        place.setDecay (p.decay);
        // Mouthfuls taken in this tick, one at a time and starting with a different agent each time; the energy is theirs either way.
        if (sinceRelic > 0.04f * sampleRate)
            for (int n = 0, first = rng.below (World::numAgents); n < World::numAgents; ++n)
                if (const int i = (first + n) % World::numAgents, prey = world.bite[(size_t) i]; prey >= 0)
                {
                    write (world.agents[(size_t) prey], voices[(size_t) prey], prey, 0.7f, &world.agents[(size_t) i], p.transform);
                    break;
                }
        for (int i = 0; i < World::numAgents; ++i) follow (i, p, samplesPerTick, late);
        tuneFlocks (p, samplesPerTick);
    }

    // Each fused flock has one pulse, and its rate is a pitch: low, middle or high like its species, lower for a bigger flock, and it sings the leader's melody.
    void tuneFlocks (const WorldEngineParams& p, float samplesPerTick)
    {
        if (p.world.fuse <= 0.0f && numFlocks == 0) return;
        numFlocks = 0;
        std::array<bool, World::numAgents> kept {};
        const float glide = 1.0f - std::exp (-samplesPerTick / (0.04f * sampleRate));
        for (int i = 0; i < World::numAgents; ++i)
        {
            const auto& a = world.agents[(size_t) i];
            auto& v = voices[(size_t) i];
            const int flock = a.alive ? a.flock : -1;
            if (flock != v.flock)
            {
                if (flock >= 0)
                {
                    // Whoever joins keeps singing: a new flock starts where the old one's pulse was.
                    if (flock == i && v.flock >= 0) { flockPhase[(size_t) i] = flockPhase[(size_t) v.flock]; flockStep[(size_t) i] = flockStep[(size_t) v.flock]; }
                    else if (flock == i) flockStep[(size_t) i] = 0;
                    v.flock = flock;
                    v.lastPulse = 1; // it comes in at the next beat
                }
                else if (a.fused < 0.02f || ! a.alive) v.flock = -1; // until it has let go it keeps the beat it had
            }
            if (v.flock >= 0) kept[(size_t) v.flock] = true;
        }
        for (int i = 0; i < World::numAgents; ++i)
        {
            if (! kept[(size_t) i]) { flockStep[(size_t) i] = 0; continue; }
            const auto& leader = world.agents[(size_t) i];
            const int species = i / World::perSpecies;
            const float low = species == 0 ? 45.0f : species == 1 ? 90.0f : 180.0f, niche = std::log2 (bank.niche[(size_t) species] / low);
            const float octave = std::log2 (low) + niche - std::floor (niche) + 0.5f * leader.tune - 0.4f * std::min (1.0f, (float) leader.flockSize / 32.0f)
                               + (voices[(size_t) i].envelope > 0.02f ? std::min (1.0f, p.world.song) * voices[(size_t) i].note.pitch : 0.0f);
            const float wanted = std::exp2 (octave) / sampleRate;
            auto& step = flockStep[(size_t) i];
            step = step <= 0.0f ? wanted : step + glide * (wanted - step);
            flocks[(size_t) numFlocks++] = i;
        }
    }

    // A drop has landed: the nearest agent within reach rings.
    void land (float x, float y, float loud, float late)
    {
        constexpr float reach = 0.07f;
        float nearest = reach * reach;
        int who = -1;
        for (int i = 0; i < World::numAgents; ++i)
            if (const auto& a = world.agents[(size_t) i]; a.alive && ! a.you)
                if (const float dx = a.position.x - x, dy = a.position.y - y, d = dx * dx + dy * dy; d < nearest) { nearest = d; who = i; }
        if (who < 0) return;
        const auto& a = world.agents[(size_t) who];
        auto& v = voices[(size_t) who];
        v.struck.hit (Body::resonances (bodyHz (bank.niche[(size_t) a.species], a.dna[Agent::bodySize]), a.dna[Agent::bodyShape]), a.dna[Agent::bodyRing], 0.7f * loud, late, sampleRate);
        v.ringing = std::max (v.ringing, (int) (0.4f * sampleRate));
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
        if (a.you && a.alive) { renderYou (index, p, baseOnsets, l, r); return; }
        if (v.callIn >= 0.0f)
        {
            if (v.callIn < 1.0f)
            {
                v.envelope = v.nextNote.loud;
                v.note = v.nextNote;
                if (rng.next() >= v.fused) v.grains.align (v.callIn, baseOnsets); // one that has fused stays on the common pulse
                if (v.wantThroat > 0.0f) v.throat.begin (v.callIn, world.sounds[rng.next() < a.digestion ? a.meal : a.sound].gesture, a.sung == 0);
                v.callIn = -1.0f;
            }
            else v.callIn -= 1.0f;
        }

        if (v.alive && a.stage == Agent::cocoon) { v.envelope += 0.0002f * (0.26f - v.envelope); v.note = {}; } // one long breath
        if (v.flock >= 0 || v.fused > 0.0001f) v.fused += 0.0003f * ((v.alive && v.flock >= 0 ? a.fused : 0.0f) - v.fused);
        else v.fused = 0;
        const bool together = v.flock >= 0 && v.fused > 0.01f && v.alive;
        const bool calling = v.alive && (v.envelope > 0.003f || together);
        const bool sounding = calling || v.grains.sounding() || (v.throatShare > 0.003f && v.throat.sounding());
        if (sounding) v.ringing = std::max (v.ringing - 1, (int) (0.25f * sampleRate));
        else if (--v.ringing <= 0) { if (v.ringing == 0) { v.body.rest(); v.ground.rest(); v.struck.rest(); } v.ringing = -1; v.out = 0; return; } // the body has rung out
        if (a.stage != Agent::cocoon || ! v.alive) v.envelope *= v.decay;

        const float m = v.link >= 0 ? v.linkDepth * heard[(size_t) v.link] : 0.0f;
        v.throatShare += 0.0005f * (v.wantThroat - v.throatShare);
        const bool frozen = a.stage == Agent::cocoon;
        const float onsets = calling && frozen ? 3.0f / frozenLength (p) : calling && v.envelope > 0.003f && v.throatShare < 0.98f ? (1.0f - v.fused) * std::min (baseOnsets * power2 (p.neighbourToOnsets * v.feelsOnsets * m), maxGrainHz / sampleRate) : 0.0f;
        // A gust takes hold of the voice: its pitch, its timing and its loudness flutter, each sample a little different.
        float bent = 0, hurried = 1, torn = 1;
        if (v.blow > 0.002f || v.wantBlow > 0.002f)
        {
            v.blow += 0.0004f * (v.wantBlow - v.blow);
            v.rough += flutterRate * (windRng.range (-1, 1) - v.rough);
            v.flutter += flutterRate * (v.rough - v.flutter);
            const float scale = 1.0f / std::sqrt (flutterRate / 12.0f), slow = std::clamp (scale * v.flutter, -2.5f, 2.5f);
            bent = 0.45f * v.blow * slow;
            hurried = power2 (0.9f * v.blow * std::clamp (scale * v.rough, -2.5f, 2.5f));
            torn = 1.0f - 0.75f * v.blow * std::clamp (0.5f + slow, 0.0f, 1.0f);
        }
        const GrainModulation mod { power2 (p.neighbourToPitch * v.feelsPitch * m + bent),
                                    p.neighbourToPosition * v.feelsPosition * 0.001f * SoundBank::sampleRate * m };

        // The common pulse, a little early or late by where it is in the flock: fractions of a sample that move as the flock does. The nearer to
        // fully fused, the more of its grains fall on it.
        if (together)
        {
            v.lag += 0.0004f * (a.lag - v.lag);
            float pulse = flockPhase[(size_t) v.flock] - v.lag;
            pulse -= std::floor (pulse);
            const float step = std::max (1.0e-6f, flockNow[(size_t) v.flock]);
            if (pulse < v.lastPulse - 0.5f && rng.next() < v.fused) v.grains.start (makeFused (a, v, p, step), std::min (1.0f, pulse / step), mod.speed);
            v.lastPulse = pulse;
        }

        float s = v.grains.process (onsets * hurried, std::min (1.0f, frozen ? 0.5f : p.irregular + 0.7f * a.sky.wind), mod, rng, [&] { return makeGrain (a, v, p, onsets); });
        if (v.throatShare > 0.003f)
        {
            // It sings where its grains would, bends as they do, and feels the others as they do.
            const float at = v.octave + a.tune + v.note.pitch + v.note.bend * (1.0f - std::min (1.0f, v.envelope / v.note.loud)) - 0.4f * a.sky.cold;
            const float made = v.throat.next (power2 (at) / sampleRate * mod.speed, calling ? v.envelope : 0.0f, v.gestureStep, mod.offset,
                                              p.neighbourToOnsets > 0.0f ? power2 (p.neighbourToOnsets * v.feelsOnsets * m) : 1.0f, std::min (1.0f, p.irregular + 0.7f * a.sky.wind), rng);
            s += v.throatShare * (1.0f - 0.8f * v.fused) * (made - s);
        }
        s *= std::max (0.0f, 1.0f + 2.0f * p.neighbourToLevel * v.feelsLevel * m);
        s *= torn;
        if (p.body > 0.0f) s = v.body.sing (s, p.body, sounding);
        if (v.struck.sounding()) s += v.struck.next();
        if (v.biteDepth > 0.002f || v.wantBite > 0.0f) // hollowed out where it is being eaten
        {
            v.biteDepth += 0.0005f * (v.wantBite - v.biteDepth);
            s -= v.biteDepth * v.eaten.next (s);
        }
        s = colour (v, s, sounding);
        remember (index, v, s);
        v.dull += v.air * (s - v.dull); // the air between us and far agents takes the top
        v.out = std::clamp (v.dull, -1.5f, 1.5f);

        v.gain += 0.001f * (v.wantGain - v.gain);
        v.panL += v.moveSpeed * (v.wantL - v.panL);
        v.panR += v.moveSpeed * (v.wantR - v.panR);
        v.shown += 0.001f * ((p.solo < 0 || p.solo == index ? 1.0f : 0.0f) - v.shown);
        everyone += v.out * v.gain * (v.panL + v.panR);
        if (p.ring > 0) speak (v, v.shown * v.out * v.gain);
        const float left = v.shown * v.out * v.gain * v.panL, right = v.shown * v.out * v.gain * v.panR, send = p.space * v.farness;
        l += left;
        r += right;
        farL += left * send;
        farR += right * send;
        chorus[(size_t) a.species] += v.out * v.gain;
    }

    void speak (Voice& v, float s)
    {
        for (size_t i = 0; i < round.size(); ++i)
        {
            v.pan[i] += v.moveSpeed * (v.wantPan[i] - v.pan[i]);
            round[i] += s * v.pan[i];
        }
    }

    // The place an agent stands in rings along with it.
    static float colour (Voice& v, float s, bool sounding)
    {
        v.groundMix += 0.0002f * (v.wantGround - v.groundMix);
        return v.groundMix > 0.003f ? v.ground.sing (s, v.groundMix, sounding) : s;
    }

    // You: your own sound, bitten and coloured like any other, with grains of what you have eaten sounding along whenever you do.
    // The others hear all of it. The speakers get the grains, and as much of the rest as Hear you says.
    void renderYou (int index, const WorldEngineParams& p, float baseOnsets, float& l, float& r)
    {
        auto& v = voices[(size_t) index];
        const auto& a = world.agents[(size_t) index];
        const float vigour = 0.3f + 0.7f * std::min (1.0f, a.health / World::fullHealth);
        v.envelope = yours.loudness();
        v.callIn = -1;
        float s = vigour * yourSample;
        if (v.biteDepth > 0.002f || v.wantBite > 0.0f)
        {
            v.biteDepth += 0.0005f * (v.wantBite - v.biteDepth);
            s -= v.biteDepth * v.eaten.next (s);
        }
        s = colour (v, s, v.envelope > 0.003f);

        const float m = v.link >= 0 ? v.linkDepth * heard[(size_t) v.link] : 0.0f;
        const float onsets = a.meals > 0 && v.envelope > 0.01f ? std::min (baseOnsets, maxGrainHz / sampleRate) : 0.0f;
        const GrainModulation mod { power2 (p.neighbourToPitch * m), p.neighbourToPosition * 0.001f * SoundBank::sampleRate * m };
        const float eaten = v.grains.process (onsets, p.irregular, mod, rng, [&] { return makeGrain (a, v, p, onsets); });

        remember (index, v, s + eaten);
        v.out = std::clamp (s + eaten, -1.5f, 1.5f);
        v.gain += 0.001f * (v.wantGain - v.gain);
        v.panL += v.moveSpeed * (v.wantL - v.panL);
        v.panR += v.moveSpeed * (v.wantR - v.panR);
        v.shown += 0.001f * ((p.solo < 0 || p.solo == index ? 1.0f : 0.0f) - v.shown);
        hearYou += 0.001f * (p.hearYou - hearYou);
        everyone += v.out * v.gain * (v.panL + v.panR);
        const float audible = v.shown * v.gain * std::clamp (eaten + hearYou * s, -1.5f, 1.5f), send = p.space * v.farness;
        if (p.ring > 0) speak (v, audible);
        l += audible * v.panL;
        r += audible * v.panR;
        farL += audible * v.panL * send;
        farR += audible * v.panR * send;
        chorus[(size_t) a.species] += v.out * v.gain; // the display shows you whether or not the speakers do
    }

    // The last second or so of every agent's singing, pauses inside a phrase included.
    void remember (int index, Voice& v, float s) { memory[(size_t) index * (size_t) memorySize + (size_t) (v.recorded++ & (memorySize - 1))] = s; }

    void leave (const Agent& a, int index, const WorldEngineParams& p)
    {
        const auto& v = voices[(size_t) index];
        if (a.fate == Agent::living || sinceRelic < 0.3f * sampleRate || rng.next() >= p.remains) return;
        write (a, v, index, 1.4f);
    }

    // The last seconds of an agent's voice, for the collecting thread. eater: who takes it, or nobody.
    void write (const Agent& a, const Voice& v, int index, float seconds, const Agent* eater = nullptr, float transform = 0)
    {
        const int length = (int) std::min ({ v.recorded, (int64_t) memorySize, (int64_t) (seconds * sampleRate) });
        const auto &sung = world.sounds[a.sound], &eaten = world.sounds[a.meal];
        const int generation = 1 + (a.digestion > 0.0f ? std::max (sung.generation, eaten.generation) : sung.generation);
        if ((float) length < 0.15f * sampleRate || relicReady.load (std::memory_order_acquire)) return;
        sinceRelic = 0;
        for (int i = 0; i < length; ++i) relic.samples[(size_t) i] = memory[(size_t) index * (size_t) memorySize + (size_t) ((v.recorded - length + i) & (memorySize - 1))];
        relic.length = length;
        relic.id = a.id;
        relic.species = a.species;
        relic.generation = generation;
        relic.eater = eater != nullptr ? eater->id : 0;
        relic.earHz = eater != nullptr ? Hearing::lowest * std::exp2 (eater->earBand() / Hearing::bandsPerOctave) : 0.0f;
        relic.you = a.you;
        relic.eaterIsYou = eater != nullptr && eater->you;
        relic.day = world.day();
        relic.stomach = {};
        if (eater != nullptr) relic.stomach = { Stomach::dose (eater->dna[Agent::stretch], transform), Stomach::dose (eater->dna[Agent::fold], transform), Stomach::dose (eater->dna[Agent::shatter], transform) };
        relic.throat = a.you ? 0.0f : v.throatShare;
        relic.seed = (uint32_t) world.ticks * 31u + (uint32_t) a.id;
        // What it was mostly singing: a uid, or -(n + 1) for recording n. You are the beginning of a line yourself.
        const int mostly = a.digestion > 0.5f ? a.meal : a.sound;
        relic.parent = a.you ? 0 : mostly < SoundBank::maxUnits ? -(mostly + 1) : world.sounds[mostly].uid;
        relic.fromRoom = a.you || sung.fromRoom || (a.digestion > 0.0f && eaten.fromRoom);
        relic.position = a.position.limited (0.92f);
        relic.sampleRate = sampleRate;
        relicReady.store (true, std::memory_order_release);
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
            // A recording of its own family sounds natural. Everything else, and whatever has been through another's voice, is brought into its range by
            // whole octaves: otherwise voices creep up from bite to bite until nobody can hear them.
            const float rate = unit.pool == a.species && unit.generation == 0 ? std::exp2 (0.25f * (gene - 0.5f)) : nicheRate (bank.niche[(size_t) a.species], gene, unit.hz);
            step = { &unit, gene, rate * SoundBank::sampleRate / sampleRate };
            if (! meal) v.octave = std::log2 (unit.hz * rate);
        }
        return step.value;
    }

    // In a cocoon time stands still: long overlapping grains of one and the same moment.
    float frozenLength (const WorldEngineParams& p) const { return 0.4f * sampleRate / std::max (1.0f, 0.25f * p.timeSpeed); }

    // One period or two of the same place in its sound, so that the pulse becomes a tone and the sound its colour.
    GrainStart makeFused (const Agent& a, Voice& v, const WorldEngineParams& p, float step)
    {
        auto g = makeGrain (a, v, p, step);
        const float size = (float) g.unit->samples.size();
        g.length = std::max (GrainVoice::minLength, std::min (1.7f / step, 0.9f * size / g.step));
        g.first = std::clamp (0.85f * std::min (1.0f, a.age / a.lifespan) * size, 1.0f, std::max (1.0f, size - g.length * g.step - 3.0f));
        // Together they add up more than strangers would: about as loud as before.
        g.amp = std::max (v.envelope, 0.4f * v.fused) / std::pow ((float) std::max (1, a.flockSize), 0.35f * v.fused);
        return g;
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
        g.step = stepFor (a, v, meal) * power2 (a.tune + v.note.pitch + v.note.bend * (1.0f - std::min (1.0f, v.envelope / v.note.loud))
                                                         - 0.4f * a.sky.cold + 0.35f * a.sky.wind * (rng.next() - 0.5f)); // cold lowers a voice, wind blows it about
        g.length = p.grainMs * 0.001f * sampleRate * power2 (a.dna[Agent::grainSize] - vigour);
        if (a.stage == Agent::larva) g.length *= 0.08f; // clicks
        if (a.stage == Agent::cocoon) g.length = frozenLength (p);
        g.length = std::min ({ g.length, overlap / std::max (1.0e-6f, onsets), 0.9f * size / g.step });
        g.length = std::max (g.length, GrainVoice::minLength);
        const float along = a.stage == Agent::cocoon ? 0.15f + 0.6f * std::fmod (0.618f * (float) a.id, 1.0f) + 0.01f * rng.next()
                          : 0.85f * std::min (1.0f, a.age / a.lifespan) + (0.12f * (1.3f - vigour) + 0.3f * a.sky.wind) * rng.next();
        g.first = std::clamp (along * size, 1.0f, std::max (1.0f, size - g.length * g.step - 3.0f));
        g.peak = p.shape;
        g.amp = v.envelope / std::sqrt (std::max (1.0f, onsets * g.length)); // overlap must not add loudness
        return g;
    }

    void follow (int index, const WorldEngineParams& p, float samplesPerTick, float late)
    {
        auto& a = world.agents[(size_t) index];
        auto& v = voices[(size_t) index];
        if (v.alive && ! a.alive) leave (a, index, p);
        if (! v.alive && a.alive) v.recorded = 0;
        v.alive = a.alive;
        if (! a.alive) { v.callIn = -1; v.envelope = v.waiting = 0; v.wantLink = -1; return; } // grains already sounding finish on their own

        // Unless something is happening, every fourth tick (every sixteenth in a very fast world) is enough for all of this.
        const float at = world.callAt[(size_t) index];
        if (at < 0.0f && v.waiting <= 0.0f && ! a.you && v.idle < (p.timeSpeed > 100.0f ? 15 : 3) && v.bodySize >= 0.0f) { ++v.idle; return; }
        const float since = World::tickSeconds * (float) (v.idle + 1);
        v.idle = 0;

        if (const float size = a.dna[Agent::bodySize], shape = a.dna[Agent::bodyShape], ring = a.dna[Agent::bodyRing];
            std::abs (size - v.bodySize) + std::abs (shape - v.bodyShape) + std::abs (ring - v.bodyRing) > 0.0f)
        {
            v.bodySize = size;
            v.bodyShape = shape;
            v.bodyRing = ring;
            v.body.grow (bodyHz (bank.niche[(size_t) a.species], size), shape, ring, sampleRate);
        }

        v.wantThroat = a.stage == Agent::adult ? Throat::share (a.dna[Agent::throat], p.world.throat) : 0.0f; // it grows in the cocoon
        if (v.wantThroat > 0.0f)
        {
            v.throat.shape (a.dna[Agent::pulse], a.dna[Agent::tension], a.dna[Agent::second], sampleRate);
            v.gestureStep = std::min (0.02f, std::max (1.0f, p.timeSpeed) / (world.sounds[a.sound].gesture.seconds * sampleRate));
        }

        v.wantBite = a.bitten > 0.02f ? 0.9f * std::min (1.0f, 2.0f * a.bitten) : 0.0f;
        if (v.wantBite > 0.0f) v.eaten.tune (Hearing::lowest * std::exp2 (a.bittenBand / Hearing::bandsPerOctave), sampleRate);

        v.wantGround = 0;
        if (p.ground > 0.0f)
            if (const auto here = world.ground.at (a.position); here.strength > 0.01f)
            {
                v.wantGround = 0.85f * p.ground * here.strength;
                for (size_t i = 0; i < here.hz.size(); ++i) v.groundHz[i] += (v.groundMix < 0.01f ? 1.0f : 0.2f) * (here.hz[i] - v.groundHz[i]); // glides as it walks
                v.ground.tune (v.groundHz, 9.0f, sampleRate);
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
        const auto crowding = [&] (float b) // rain fills a band of its own, for those who stand in it
        {
            const float off = (b - a.sky.rainBand) / 1.8f;
            return std::min (1.0f, hearing.crowding (b) + (a.sky.rain > 0.0f ? a.sky.rain * std::exp (-off * off) : 0.0f));
        };
        const float crowded = crowding (band);
        if (v.envelope < 0.05f && ! a.you)
        {
            a.clarity += 0.5f * since * (1.0f - crowded - a.clarity);
            if (p.findGap > 0.0f)
            {
                const float above = crowding (band + 1.0f), below = crowding (band - 1.0f);
                const float lean = std::clamp (3.0f * (below - above) + 0.6f * (rng.next() - 0.5f), -1.0f, 1.0f);
                a.tune += since * p.findGap * (0.5f * crowded * lean - 0.01f * a.tune);
                // Rain doesn't move over for anyone: sing above it or below it.
                if (const float off = band - a.sky.rainBand; a.sky.rain > 0.0f && std::abs (off) < 2.5f) a.tune += since * p.findGap * 0.3f * a.sky.rain * (off < 0 ? -1.0f : 1.0f);
                a.tune = std::clamp (a.tune, -farthestTune, farthestTune);
            }
        }
        if (p.findGap <= 0.0f) a.tune *= 0.999f; // back home
        // The quietest band of all is the one nobody can hear: keep voices between about 60 Hz and 12 kHz.
        if (const float lowest = 5.9f - v.octave, highest = 13.55f - v.octave; ! a.you) a.tune = std::clamp (a.tune, std::max (-farthestTune, std::min (lowest, farthestTune)), std::min (farthestTune, std::max (highest, -farthestTune)));

        const float angle = 0.7853982f * (1.0f + std::clamp (a.position.x, -1.0f, 1.0f));
        v.wantL = std::cos (angle);
        v.wantR = std::sin (angle);
        if (p.ring > 0) v.wantPan = Ring::at (a.position.x, a.position.y, p.ring);
        v.moveSpeed = std::min (0.3f, 0.0005f * std::max (1.0f, p.timeSpeed)); // fast worlds pan at audio rate too
        const float far = 0.5f - 0.5f * std::clamp (a.position.z, -1.0f, 1.0f) + 0.5f * a.sky.fog; // 0 close, 1 far. Fog puts everything further away
        v.farness = 0.25f + 1.25f * far;
        v.air = 1.0f - std::exp (-6.2831853f * std::min (0.45f * sampleRate, 20000.0f * std::exp2 (-3.0f * far * std::min (1.0f, 2.0f * p.space))) / sampleRate);
        const float distance = 0.65f + 0.35f * std::clamp (a.position.z, -1.0f, 1.0f);
        const float busy = 1.6f / std::sqrt (std::sqrt (std::max (1.0f, p.timeSpeed))); // fast life calls without pause: keep the loudness level
        const float many = std::sqrt (16.0f / (float) std::clamp (p.world.room, 1, World::perSpecies)); // a fuller world must not be a louder one
        v.wantGain = many * busy * v.balance * distance * (1.0f - 0.7f * std::min (1.0f, a.age / a.lifespan));

        if (a.you) return; // you call when you like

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
            const float seconds = (a.stage == Agent::larva ? 0.3f : 1.0f) * v.nextNote.length * (0.10f + 0.35f * (1.0f - a.crowd)) / std::max (1.0f, p.timeSpeed);
            v.decay = std::exp (-1.0f / (std::max (0.0005f, seconds) * sampleRate));
            v.callIn = callIn;
        }
    }

    const SoundBank& bank;
    World world;
    Random rng;
    Hearing hearing;
    Place place;
    Elements elements;
    Random windRng { 77 };
    float flutterRate = 0.0018f, unheard = 1;
    int gustsIn = 0;
    YourVoice yours;
    float yourSample = 0, hearYou = 0;
    Ring::Gains round {};
    std::array<float, World::numAgents> flockPhase {}, flockStep {}, flockNow {}; // by the lowest place in each flock
    std::array<int, World::numAgents> flocks {};
    int numFlocks = 0;
    float farL = 0, farR = 0, everyone = 0, sinceRelic = 0;
    std::vector<float> memory = std::vector<float> ((size_t) World::numAgents * (size_t) memorySize);
    Relic relic = [] { Relic r; r.samples.resize ((size_t) memorySize); return r; }();
    std::atomic<bool> relicReady { false };
    std::atomic<const SoundUnit*> offered { nullptr };
    std::array<Voice, World::numAgents> voices;
    std::array<float, World::numAgents> heard {};
    std::array<float, World::numSpecies> chorus {};
    float sampleRate = 48000.0f, clock = 0, level = 0, overlap = GrainVoice::maxOverlap;
};
}
