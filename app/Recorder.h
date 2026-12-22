#pragma once
#include <JuceHeader.h>

// Writes what the app plays to a 24-bit stereo WAV, from a background thread so the disk can never make the sound stutter.
class Recorder
{
public:
    Recorder() { thread.startThread(); }
    ~Recorder() { stop(); }

    bool start (const juce::File& file, double sampleRate)
    {
        stop();
        file.getParentDirectory().createDirectory();
        auto opened = std::make_unique<juce::FileOutputStream> (file);
        if (! opened->openedOk()) return false;
        std::unique_ptr<juce::OutputStream> stream (std::move (opened));
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24));
        if (writer == nullptr) return false;
        threaded = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), thread, 1 << 17);
        threaded->setFlushInterval ((int) sampleRate * 5); // so a crash loses a few seconds at most
        rate = sampleRate;
        written = 0;
        dropped = false;
        const juce::SpinLock::ScopedLockType lock (swapping);
        active = threaded.get();
        return true;
    }

    void stop()
    {
        {
            const juce::SpinLock::ScopedLockType lock (swapping);
            active = nullptr;
        }
        threaded.reset(); // writes out what is left and closes the file
    }

    // Audio thread.
    void write (const float* const* channels, int numSamples)
    {
        const juce::SpinLock::ScopedTryLockType lock (swapping);
        if (! lock.isLocked() || active == nullptr) return;
        if (active->write (channels, numSamples)) written += numSamples;
        else dropped = true;
    }

    bool isRecording() const { return threaded != nullptr; }
    double seconds() const { return (double) written.load() / rate; }
    bool hasDropped() const { return dropped; }

private:
    juce::TimeSliceThread thread { "Recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threaded;
    juce::AudioFormatWriter::ThreadedWriter* active = nullptr;
    juce::SpinLock swapping;
    std::atomic<juce::int64> written { 0 };
    std::atomic<bool> dropped { false };
    double rate = 48000.0;
};
