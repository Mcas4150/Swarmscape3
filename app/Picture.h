#pragma once
#include "Common.h"
#include "Habitat.h"

using swarmscape::Agent;
using swarmscape::SoundBank;
using swarmscape::SoundSet;
using swarmscape::World;

// What the display needs to know about the world, copied out of the audio thread.
struct Picture
{
    const Habitat* habitat = nullptr;
    swarmscape::WorldState world;
    double day = 0;
    float ground = 0, transform = 0, throat = 0; // the knobs
    std::array<swarmscape::Elements::Gust, swarmscape::Elements::maxGusts> gusts {};
    struct Splash { float x = 0, y = 0, age = 100; }; // seconds since that drop fell
    std::array<Splash, 24> splashes {};
    float weather = 0; // the knob: how strongly it is felt
    float yearPhase = 0;
    struct Voice { float loudness = 0, band = 0, depth = 0; int listeningTo = -1; float octave = 9; bool holding = false; }; // octave: log2 of the Hz it sings at
    std::array<Voice, World::numAgents> voices;
    std::array<float, swarmscape::Hearing::numBands> bands {};
    std::array<const swarmscape::SoundUnit*, SoundSet::maxLive> live {};
    juce::uint32 serial = 0;
    std::array<float, World::numAgents> flockHz {}; // the pitch of a fused flock, by its lowest place, or 0
    int ring = 0;                                   // speakers around the listener, or 0 for stereo
    bool pairs = false;                             // how they are numbered
    swarmscape::Ring::Gains speakers {};            // how loud each one is

    bool alive (int agent) const { return juce::isPositiveAndBelow (agent, (int) World::numAgents) && world.agents[(size_t) agent].alive; }
    juce::String nameOf (int agent) const { return world.agents[(size_t) agent].you ? juce::String ("You") : look::name (world.agents[(size_t) agent].species, world.agents[(size_t) agent].id); }

    const swarmscape::SoundUnit* unit (int id) const
    {
        if (habitat == nullptr || id < 0 || id >= SoundSet::maxSounds) return nullptr;
        if (id >= SoundBank::maxUnits) return live[(size_t) (id - SoundBank::maxUnits)];
        return id < (int) habitat->bank->units.size() ? &habitat->bank->units[(size_t) id] : nullptr;
    }
};

// Hands the newest picture from one thread to another without either ever waiting.
template <typename T> class Latest
{
public:
    T& back() { return slots[(size_t) writing]; }
    void publish() { writing = shared.exchange (writing | fresh) & 3; }
    const T& read()
    {
        if (shared.load() & fresh) reading = shared.exchange (reading) & 3;
        return slots[(size_t) reading];
    }
private:
    static constexpr int fresh = 4;
    std::array<T, 3> slots;
    std::atomic<int> shared { 1 };
    int writing = 0, reading = 2;
};
