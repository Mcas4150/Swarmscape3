#pragma once
#include <JuceHeader.h>
#include "Ancestry.h"
#include "WorldEngine.h"
#include "sound/Corpus.h"
#include <mutex>

// A set of sounds and the world that lives on it. Loading a folder builds a new one, and the audio thread moves over to it.
struct Habitat
{
    using Bank = std::shared_ptr<const swarmscape::SoundBank>; // several worlds can live on the same sounds

    Habitat (Bank b, juce::uint32 seed, juce::String text, juce::File from) : bank (std::move (b)), engine (*bank, seed), description (std::move (text)), source (std::move (from)) {}
    const Bank bank;
    swarmscape::WorldEngine engine;
    const juce::String description;
    std::atomic<double> day { 0 };  // as last shown
    const juce::File source;     // where the sounds came from; none for the built-in ones

    // Sounds caught by the microphone. They live here, and only here: nothing from the room is written to disk.
    const swarmscape::SoundUnit* keep (swarmscape::SoundUnit unit)
    {
        const std::lock_guard<std::mutex> lock (caughtLock);
        caught.push_back ({ std::make_unique<swarmscape::SoundUnit> (std::move (unit)), 0 });
        return caught.back().unit.get();
    }

    // The family tree of the sounds in this world.
    int remember (Ancestor a, const std::vector<float>& samples) { const std::lock_guard<std::mutex> lock (caughtLock); return newest = ancestry.add (std::move (a), samples); }
    void adopt (const Ancestor& a) { const std::lock_guard<std::mutex> lock (caughtLock); ancestry.adopt (a); }
    Ancestry::Line lineOf (int uid) const { const std::lock_guard<std::mutex> lock (caughtLock); return ancestry.lineOf (uid); }
    size_t numAncestors() const { const std::lock_guard<std::mutex> lock (caughtLock); return ancestry.size(); }

    // Lets go of the ones the world replaced long enough ago that no grain can still be playing them.
    // Call once for every new picture of the world, with the live sounds it shows.
    template <typename Live> void forget (const Live& live)
    {
        const std::lock_guard<std::mutex> lock (caughtLock);
        for (auto& c : caught)
            c.absent = std::find (live.begin(), live.end(), c.unit.get()) != live.end() || engine.waitingOffer() == c.unit.get() ? 0 : c.absent + 1;
        caught.erase (std::remove_if (caught.begin(), caught.end(), [] (const Caught& c) { return c.absent > 300; }), caught.end());
        if (++pictures % 256 == 0)
        {
            std::vector<int> living { newest }; // the newest may not have reached `caught` yet
            for (const auto& c : caught) living.push_back (c.unit->uid);
            ancestry.keepOnly (living);
        }
    }

private:
    struct Caught { std::unique_ptr<swarmscape::SoundUnit> unit; int absent; };
    mutable std::mutex caughtLock;
    Ancestry ancestry;
    int pictures = 0, newest = 0;
    std::vector<Caught> caught;
};

// The recordings that come with the app. Settings and moments call them by this name: their path differs on every computer.
inline const juce::String starterName { "starter:Normals" };
inline juce::File starterSounds() { return juce::File::getSpecialLocation (juce::File::currentApplicationFile).getChildFile ("Contents/Resources/Normals"); }
inline juce::String soundsToText (const juce::File& f) { return f != juce::File() && f == starterSounds() ? starterName : f.getFullPathName(); }
inline juce::File soundsFromText (const juce::String& t) { return t == starterName ? starterSounds() : t.isEmpty() ? juce::File() : juce::File (t); }

// Reads every recording in a folder (or one file) and builds a habitat from it. Slow: not for the audio or message thread.
// Null if there was nothing usable. Only ever reads the files.
inline std::unique_ptr<Habitat> loadHabitat (const juce::File& source, juce::uint32 seed)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto files = source.isDirectory() ? source.findChildFiles (juce::File::findFiles, true, formats.getWildcardForAllFormats()) : juce::Array<juce::File> { source };
    files.sort();

    std::vector<swarmscape::Recording> recordings;
    double seconds = 0;
    for (const auto& file : files)
    {
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples < 4096 || reader->sampleRate <= 0) continue;
        const double length = juce::jmin ((double) reader->lengthInSamples / reader->sampleRate, 600.0, 1800.0 - seconds); // 10 minutes a file, 30 in all
        if (length < 0.1) break;
        seconds += length;

        const int n = (int) (length * reader->sampleRate);
        juce::AudioBuffer<float> audio ((int) reader->numChannels, n);
        reader->read (&audio, 0, n, 0, true, true);
        for (int c = 1; c < audio.getNumChannels(); ++c) audio.addFrom (0, 0, audio, c, 0, n);
        audio.applyGain (0, 0, n, 1.0f / (float) audio.getNumChannels());

        swarmscape::Recording r { file.getFileNameWithoutExtension().toStdString(), {} };
        const double ratio = reader->sampleRate / (double) swarmscape::SoundBank::sampleRate;
        r.samples.resize ((size_t) (n / ratio));
        if (std::abs (ratio - 1.0) < 1.0e-6)
            std::copy_n (audio.getReadPointer (0), r.samples.size(), r.samples.begin());
        else
        {
            juce::WindowedSincInterpolator resampler;
            resampler.process (ratio, audio.getReadPointer (0), r.samples.data(), (int) r.samples.size(), n, 0);
        }
        recordings.push_back (std::move (r));
    }

    auto bank = swarmscape::buildCorpus (recordings);
    if (bank.units.empty()) return nullptr;
    const auto text = source.getFileName() + ": " + juce::String (bank.units.size()) + " sounds from " + juce::String (recordings.size()) + " recordings";
    return std::make_unique<Habitat> (std::make_shared<const swarmscape::SoundBank> (std::move (bank)), seed, text, source);
}
