#pragma once
#include "Look.h"
#include "sound/SoundBank.h"

// The ground of the world, made from its sounds: it glows where many lie close together, in the colours of their families.
// Every folder of recordings has its own.
class Landscape
{
public:
    bool needs (const void* habitat, juce::Rectangle<int> area) const { return habitat != madeFor || area != madeAt; }

    void make (const void* habitat, juce::Rectangle<int> area, const swarmscape::SoundBank& bank, juce::Point<float> middle, float scale)
    {
        madeFor = habitat;
        madeAt = area;
        constexpr float cell = 7.0f;
        const int w = (int) ((float) area.getWidth() / cell) + 2, h = (int) ((float) area.getHeight() / cell) + 2;
        std::vector<float> height ((size_t) (w * h));
        std::vector<std::array<float, 3>> kinds (height.size());
        float top = 1.0e-6f;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float wx = ((float) x * cell - middle.x) / scale, wy = (middle.y - (float) y * cell) / scale;
                auto& kind = kinds[(size_t) (y * w + x)];
                for (const auto& u : bank.units)
                {
                    const float dx = u.position.x - wx, dy = u.position.y - wy, d = (dx * dx + dy * dy) * 26.0f;
                    if (d < 9.0f) kind[(size_t) u.pool] += std::exp (-d);
                }
                top = juce::jmax (top, height[(size_t) (y * w + x)] = kind[0] + kind[1] + kind[2]);
            }

        ground = juce::Image (juce::Image::ARGB, w, h, true);
        {
            const juce::Image::BitmapData pixels (ground, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const auto n = (size_t) (y * w + x);
                    const float sum = height[n], share = sum / top;
                    float r = 0, g = 0, b = 0;
                    for (size_t s = 0; s < 3; ++s)
                    {
                        const float part = kinds[n][s] / (sum + 1.0e-6f);
                        r += part * look::species[s].getFloatRed();
                        g += part * look::species[s].getFloatGreen();
                        b += part * look::species[s].getFloatBlue();
                    }
                    pixels.setPixelColour (x, y, juce::Colour::fromFloatRGBA (r, g, b, 0.26f * std::sqrt (share)));
                }
        }
    }

    void draw (juce::Graphics& g) const
    {
        g.setOpacity (1.0f);
        g.drawImage (ground, juce::Rectangle<float> ((float) ground.getWidth(), (float) ground.getHeight()) * 7.0f);
    }

    static juce::Colour season (float yearPhase)
    {
        static const std::array<juce::Colour, 4> colours { juce::Colour (0xff6fc48a), juce::Colour (0xfff0c060), juce::Colour (0xffd0693c), juce::Colour (0xff7fa8d8) };
        const float at = yearPhase * 4.0f;
        const int s = juce::jlimit (0, 3, (int) at);
        return colours[(size_t) s].interpolatedWith (colours[(size_t) ((s + 1) % 4)], at - (float) s);
    }

private:
    const void* madeFor = nullptr;
    juce::Rectangle<int> madeAt;
    juce::Image ground;
};
