#pragma once
#include <JuceHeader.h>
#include "sound/SoundBank.h"

// Plays single sounds over the world, for listening closely. The world steps back while it does. Recordings don't contain it.
class Player
{
public:
    // Message thread. Pieces are played one after the other.
    void play (const std::vector<std::vector<float>>& pieces)
    {
        auto clip = std::make_unique<Clip>();
        for (const auto& piece : pieces)
        {
            clip->starts.push_back ((int) clip->samples.size());
            const int n = (int) piece.size(), edge = juce::jmin (240, n / 2);
            for (int i = 0; i < n; ++i) clip->samples.push_back (piece[(size_t) i] * juce::jmin (1.0f, (float) juce::jmin (i, n - 1 - i) / (float) juce::jmax (1, edge)));
            clip->samples.insert (clip->samples.end(), 9600, 0.0f);
        }
        if (clip->samples.empty()) return;
        wanted = clip.get();
        clips.push_back (std::move (clip));
        tidyUp();
    }

    void stop() { wanted = nullptr; }

    // Which piece is sounding, or -1.
    int playing()
    {
        tidyUp();
        const auto* clip = wanted.load();
        if (clip == nullptr || inUse.load() != clip) return -1;
        const int where = position;
        return (int) (std::upper_bound (clip->starts.begin(), clip->starts.end(), where) - clip->starts.begin()) - 1;
    }

    // Audio thread. Mixes into what the world plays.
    void next (float* out, int channels, float level, double sampleRate) // the front pair comes first
    {
        const Clip* want = wanted.load();
        const float slope = (float) (1.0 / (0.005 * sampleRate));
        if (want != now)
        {
            fade -= slope;
            if (now == nullptr || fade <= 0) { now = want; inUse = want; at = 0; position = 0; fade = 0; }
        }
        else if (now != nullptr) fade = juce::jmin (1.0f, fade + slope);
        const bool busy = now != nullptr;
        world += (float) (1.0 / (0.05 * sampleRate)) * ((busy ? 0.15f : 1.0f) - world);
        for (int i = 0; i < channels; ++i) out[i] *= world;
        if (! busy) return;
        const auto i = (size_t) at;
        if (i + 1 >= now->samples.size())
        {
            const Clip* done = now;
            wanted.compare_exchange_strong (done, nullptr);
            now = nullptr;
            inUse = nullptr;
            return;
        }
        const float f = (float) (at - (double) i), s = level * fade * (now->samples[i] + f * (now->samples[i + 1] - now->samples[i]));
        out[0] += s;
        out[1] += s;
        at += swarmscape::SoundBank::sampleRate / sampleRate;
        position = (int) at;
    }

private:
    struct Clip { std::vector<float> samples; std::vector<int> starts; };

    // A clip goes only when the audio thread has neither been offered it nor holds it, twice in a row: it may be just about to take it.
    void tidyUp()
    {
        const auto idle = [this] (const Clip* c) { return c != wanted.load() && c != inUse.load(); };
        const auto t = juce::Time::getMillisecondCounter();
        for (auto& c : clips) if (! idle (c.get())) idleSince[c.get()] = t;
        clips.erase (std::remove_if (clips.begin(), clips.end(), [&] (const std::unique_ptr<Clip>& c)
        {
            if (t - idleSince.emplace (c.get(), t).first->second < 2000) return false;
            idleSince.erase (c.get());
            return true;
        }), clips.end());
    }

    std::vector<std::unique_ptr<Clip>> clips;
    std::map<const Clip*, juce::uint32> idleSince;
    std::atomic<const Clip*> wanted { nullptr }, inUse { nullptr };
    std::atomic<int> position { 0 };
    const Clip* now = nullptr; // audio thread from here on
    double at = 0;
    float fade = 0, world = 1;
};
