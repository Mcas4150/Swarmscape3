#pragma once
#include "Look.h"
#include "sound/Hearing.h"
#include "sound/Timbre.h"

// Scrolls from right to left on the same half-octave scale the agents hear with. Each species is analysed on its own and adds its colour.
class Spectrogram
{
public:
    // Audio thread. If the display falls behind, sound is skipped here, never in the output.
    template <typename Channels> void push (const Channels& channels, int n)
    {
        const auto w = fifo.write (n);
        for (size_t s = 0; s < 3; ++s)
        {
            std::copy_n (channels[s].data(), w.blockSize1, waiting[s].begin() + w.startIndex1);
            std::copy_n (channels[s].data() + w.blockSize1, w.blockSize2, waiting[s].begin() + w.startIndex2);
        }
    }

    // Message thread.
    void update (double sampleRate)
    {
        const int hop = (int) (sampleRate / 30.0);
        while (fifo.getNumReady() >= hop)
        {
            const auto r = fifo.read (hop);
            for (size_t s = 0; s < 3; ++s)
            {
                auto& p = past[s];
                std::copy (p.begin() + hop, p.end(), p.begin());
                std::copy_n (waiting[s].begin() + r.startIndex1, r.blockSize1, p.end() - hop);
                std::copy_n (waiting[s].begin() + r.startIndex2, r.blockSize2, p.end() - r.blockSize2);
            }
            if (image.isValid()) addColumn (sampleRate);
        }
    }

    void fit (juce::Rectangle<float> area)
    {
        const int w = juce::jmax (8, (int) area.getWidth()), h = juce::jmax (8, (int) area.getHeight());
        if (image.getWidth() == w && image.getHeight() == h) return;
        image = juce::Image (juce::Image::ARGB, w, h, true);
        column = 0;
    }

    void draw (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const int w = juce::jmax (8, (int) area.getWidth()), h = juce::jmax (8, (int) area.getHeight());
        fit (area);
        const int x = (int) area.getX(), y = (int) area.getY(), old = w - column;
        g.setOpacity (1.0f);
        if (old > 0) g.drawImage (image, x, y, old, h, column, 0, old, h);
        if (column > 0) g.drawImage (image, x + old, y, column, h, 0, 0, column, h);
    }

private:
    static constexpr int size = 4096;

    void addColumn (double sampleRate)
    {
        const int h = image.getHeight();
        const float perBin = (float) sampleRate / (float) size;
        std::vector<std::array<float, 3>> level ((size_t) h);
        for (size_t s = 0; s < 3; ++s)
        {
            for (size_t i = 0; i < (size_t) size; ++i)
                spectrum[i] = past[s][i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) size));
            swarmscape::timbre::fft (spectrum);
            const auto power = [&] (int bin) { return std::norm (spectrum[(size_t) juce::jlimit (1, size / 2 - 1, bin)]) * 16.0f / ((float) size * (float) size); };
            const auto edge = [&] (float y) { return swarmscape::Hearing::lowest * std::exp2 ((((float) h - y) / (float) h * (float) swarmscape::Hearing::numBands - 0.5f) / swarmscape::Hearing::bandsPerOctave) / perBin; };
            for (int y = 0; y < h; ++y)
            {
                const float hi = edge ((float) y), lo = edge ((float) y + 1.0f);
                float most = 0;
                if (hi - lo < 1.0f) // low down, several rows share a bin: blend between neighbours
                {
                    const float at = 0.5f * (hi + lo), f = at - std::floor (at);
                    most = power ((int) at) * (1.0f - f) + power ((int) at + 1) * f;
                }
                else for (int b = (int) lo; b <= (int) hi; ++b) most = juce::jmax (most, power (b));
                const float tilt = 3.0f * std::log2 (juce::jmax (0.1f, hi * perBin / 1000.0f)); // natural sounds fall off towards the top; show that detail too
                const float db = 10.0f * std::log10 (most + 1.0e-12f) + tilt;
                level[(size_t) y][s] = std::pow (juce::jlimit (0.0f, 1.0f, (db + 66.0f) / 54.0f), 2.4f);
            }
        }

        const juce::Image::BitmapData pixels (image, column, 0, 1, h, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
        {
            float r = 0, g = 0, b = 0;
            for (size_t s = 0; s < 3; ++s)
            {
                const float v = level[(size_t) y][s];
                r += v * look::species[s].getFloatRed();
                g += v * look::species[s].getFloatGreen();
                b += v * look::species[s].getFloatBlue();
            }
            const float a = juce::jlimit (0.0f, 1.0f, juce::jmax (r, g, b)), un = a > 0 ? 1.0f / juce::jmax (r, g, b) : 0.0f;
            pixels.setPixelColour (0, y, juce::Colour::fromFloatRGBA (juce::jmin (1.0f, r * juce::jmax (un, 1.0f)), juce::jmin (1.0f, g * juce::jmax (un, 1.0f)), juce::jmin (1.0f, b * juce::jmax (un, 1.0f)), a));
        }
        column = (column + 1) % image.getWidth();
    }

    juce::AbstractFifo fifo { 1 << 15 };
    std::array<std::vector<float>, 3> waiting { std::vector<float> (1 << 15), std::vector<float> (1 << 15), std::vector<float> (1 << 15) };
    std::array<std::vector<float>, 3> past { std::vector<float> (size), std::vector<float> (size), std::vector<float> (size) };
    std::vector<std::complex<float>> spectrum = std::vector<std::complex<float>> (size);
    juce::Image image;
    int column = 0;
};
