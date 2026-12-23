#pragma once
#include "Preset.h"

// The starter patches, your own, and the moments you saved. Your files live in Music/Swarmscape, one readable file each.
class Patches
{
public:
    struct Patch { juce::String name; juce::File file; Preset built; }; // a starter patch has no file
    std::vector<Patch> all;             // starters first, then your own by name
    juce::Array<juce::File> moments;
    int current = -1;
    Preset content;                     // the current patch as loaded, to see whether you have changed it since
    double glideSeconds = 2;

    static juce::File home() { return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Swarmscape"); }
    static juce::File folder() { return home().getChildFile ("Patches"); }

    void find()
    {
        const auto chosen = current >= 0 ? all[(size_t) current].name : juce::String();
        all = starters();
        auto files = folder().findChildFiles (juce::File::findFiles, false, "*.swarmpatch");
        files.sort();
        for (const auto& f : files) all.push_back (Patch { f.getFileNameWithoutExtension(), f, Preset() });
        moments = home().findChildFiles (juce::File::findFiles, false, "*.swarmscape;*.auspex");
        moments.sort();
        current = -1;
        for (size_t i = 0; i < all.size(); ++i) if (chosen.isNotEmpty() && all[i].name == chosen) current = (int) i;
    }

    std::optional<Preset> load (int index) const
    {
        const auto& patch = all[(size_t) index];
        return patch.file == juce::File() ? patch.built : Preset::fromJson (patch.file.loadFileAsString());
    }

private:
    // Each names only what differs from where the knobs start.
    static std::vector<Patch> starters()
    {
        const auto make = [] (const char* name, std::map<juce::String, double> knobs, int listenTo = 0)
        {
            Patch p { name, juce::File(), Preset() };
            p.built.hasWorld = false;
            p.built.knobs = std::move (knobs);
            p.built.listenTo = listenTo;
            return p;
        };
        return {
            make ("First light", {}),
            make ("Dawn chorus", { { "agents", 144 }, { "song", 1 }, { "sync", 0.3 }, { "findGap", 1 }, { "giveWay", 0.5 }, { "grainMs", 35 }, { "space", 0.45 }, { "decay", 3 }, { "weather", 0.2 } }),
            make ("Fireflies", { { "sync", 4 }, { "song", 0 }, { "grainMs", 8 }, { "grainHz", 90 }, { "irregular", 0 }, { "shape", 0.1 }, { "giveWay", 0 }, { "space", 0.4 } }),
            make ("Old forest", { { "agents", 48 }, { "grainMs", 90 }, { "grainHz", 22 }, { "body", 0.8 }, { "space", 0.7 }, { "decay", 7 }, { "remains", 1 }, { "weather", 0.6 }, { "change", 0.2 }, { "ground", 0.8 }, { "memory", 700 } }),
            make ("Storm season", { { "weather", 1 }, { "change", 1 }, { "predation", 1.6 }, { "irregular", 0.5 }, { "space", 0.5 }, { "decay", 4 }, { "skySound", 0.8 } }),
            make ("Rain on the swarm", { { "agents", 60 }, { "weather", 1 }, { "change", 0.6 }, { "skySound", 0.9 }, { "timeSpeed", 0.7 }, { "song", 0.7 }, { "findGap", 0.8 }, { "body", 0.7 }, { "space", 0.4 }, { "decay", 3 } }),
            make ("Insect engine", { { "grainMs", 3 }, { "grainHz", 600 }, { "irregular", 0 }, { "toPitch", 1 }, { "toOnsets", 1.5 }, { "genes", 1 }, { "body", 0.3 }, { "space", 0.15 } }, 4),
            make ("Ancestors", { { "timeSpeed", 4 }, { "remains", 1 }, { "food", 0.6 }, { "digestion", 0.8 }, { "body", 0.6 }, { "space", 0.5 }, { "decay", 5 } }),
            make ("Hunted", { { "agents", 72 }, { "huntByEar", 1 }, { "predation", 2 }, { "giveWay", 0.8 }, { "toPitch", 1.5 }, { "space", 0.55 }, { "decay", 4 } }, 2),
            make ("Metabolism", { { "transform", 1 }, { "digestion", 0.7 }, { "timeSpeed", 6 }, { "predation", 1.5 }, { "grainMs", 45 }, { "body", 0.3 }, { "space", 0.35 }, { "remains", 0.2 } }),
            make ("Night pond", { { "throat", 1 }, { "song", 0.9 }, { "sync", 0.6 }, { "findGap", 0.8 }, { "giveWay", 0.5 }, { "body", 0.4 }, { "space", 0.45 }, { "decay", 3 }, { "toPitch", 0.15 }, { "transform", 0.4 } }),
            make ("Old couples", { { "agents", 48 }, { "duets", 1 }, { "song", 1 }, { "fuse", 0 }, { "stages", 0.3 }, { "throat", 0.8 }, { "findGap", 0.8 }, { "space", 0.5 }, { "decay", 4 }, { "toPitch", 0.3 } }),
            make ("Hive", { { "agents", 144 }, { "fuse", 1 }, { "flocking", 2 }, { "duets", 0 }, { "song", 0.6 }, { "throat", 0.2 }, { "irregular", 0.1 }, { "body", 0.6 }, { "toPitch", 0.2 }, { "space", 0.35 } }),
            make ("Cocoons", { { "stages", 1 }, { "timeSpeed", 0.6 }, { "duets", 0.4 }, { "fuse", 0.2 }, { "transform", 1 }, { "body", 0.6 }, { "space", 0.6 }, { "decay", 6 } }),
            make ("Haunted ground", { { "agents", 60 }, { "ground", 1 }, { "memory", 1500 }, { "timeSpeed", 3 }, { "remains", 0.8 }, { "grainMs", 60 }, { "space", 0.5 }, { "decay", 4 } }),
            make ("Deep time", { { "timeSpeed", 150 }, { "song", 0.3 }, { "grainMs", 12 }, { "toPosition", 2 }, { "body", 0.7 }, { "space", 0.4 }, { "remains", 0.3 }, { "ground", 0.8 }, { "memory", 1000 } }, 1),
        };
    }
};
