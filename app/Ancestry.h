#pragma once
#include <JuceHeader.h>
#include "sound/Hearing.h"
#include "sound/SoundBank.h"
#include "sound/Stomach.h"
#include <map>

// Where a sound came from: one step for every time a piece was bitten out of a voice, or left by somebody who died.
struct Ancestor
{
    int uid = 0;
    int parent = 0;                      // the uid of what the singer was singing, or -(n + 1) for recording n, or 0: nothing before this
    int species = 0, singer = 0;         // whose voice it was
    int eater = 0;                       // who took it, or 0 if it was left behind
    bool you = false, eaterIsYou = false, fromRoom = false, caught = false; // caught: straight from the microphone
    double day = 0;
    float hz = 440, earHz = 0;
    swarmscape::Stomach stomach;         // what the eater did to it
    float throat = 0;                    // how much of it the singer made itself, new, rather than from the step before
    std::array<float, swarmscape::Hearing::numBands> bands {}; // its spectrum, the strongest band at 1
    std::shared_ptr<const std::vector<juce::int16>> audio;     // 48 kHz. Null if it is no longer kept

    static std::array<float, swarmscape::Hearing::numBands> spectrum (const std::vector<float>& x)
    {
        swarmscape::Hearing ear;
        ear.prepare (swarmscape::SoundBank::sampleRate);
        std::array<float, swarmscape::Hearing::numBands> sum {};
        for (size_t i = 0; i < x.size(); ++i)
        {
            ear.hear (x[i]);
            if (i % 480 != 479) continue;
            ear.listen();
            for (size_t b = 0; b < sum.size(); ++b) sum[b] += ear.share[b];
        }
        const float top = *std::max_element (sum.begin(), sum.end());
        if (top > 0) for (auto& v : sum) v /= top;
        return sum;
    }
};

// Every step that leads to a sound still in the world. The rest is forgotten, so this grows with the depth of the living lines and not with time.
// Not thread safe: Habitat locks it.
class Ancestry
{
public:
    using Line = std::vector<std::shared_ptr<const Ancestor>>; // newest first

    int add (Ancestor a, const std::vector<float>& samples)
    {
        a.uid = ++last;
        a.bands = Ancestor::spectrum (samples);
        std::vector<juce::int16> pcm (samples.size());
        for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = (juce::int16) juce::roundToInt (32767.0f * juce::jlimit (-1.0f, 1.0f, samples[i]));
        bytes += pcm.size() * sizeof (juce::int16);
        a.audio = std::make_shared<const std::vector<juce::int16>> (std::move (pcm));
        steps[a.uid] = std::make_shared<const Ancestor> (std::move (a));
        for (auto it = steps.begin(); bytes > budget && it != steps.end(); ++it) drop (it->second); // the oldest sounds go first, their stories stay
        return last;
    }

    // From a saved moment.
    void adopt (const Ancestor& a) { steps[a.uid] = std::make_shared<const Ancestor> (a); last = juce::jmax (last, a.uid); }

    Line lineOf (int uid) const
    {
        Line line;
        for (auto it = steps.find (uid); uid > 0 && it != steps.end(); it = steps.find (uid))
        {
            line.push_back (it->second);
            if (it->second->parent >= uid) break; // a parent is always older: a damaged file can't make a circle
            uid = it->second->parent;
        }
        return line;
    }

    template <typename Uids> void keepOnly (const Uids& living)
    {
        std::map<int, std::shared_ptr<const Ancestor>> kept;
        for (int uid : living)
            for (auto it = steps.find (uid); uid > 0 && it != steps.end() && kept.insert (*it).second; it = steps.find (uid)) uid = it->second->parent;
        steps.swap (kept);
        bytes = 0;
        for (const auto& [uid, a] : steps) if (a->audio != nullptr) bytes += a->audio->size() * sizeof (juce::int16);
    }

    size_t size() const { return steps.size(); }
    static constexpr size_t budget = 150u << 20;

private:
    void drop (std::shared_ptr<const Ancestor>& a)
    {
        if (a->audio == nullptr) return;
        bytes -= a->audio->size() * sizeof (juce::int16);
        auto silent = *a;
        silent.audio = nullptr;
        a = std::make_shared<const Ancestor> (std::move (silent));
    }

    std::map<int, std::shared_ptr<const Ancestor>> steps;
    int last = 0;
    size_t bytes = 0;
};
