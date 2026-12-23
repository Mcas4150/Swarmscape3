#pragma once
#include "Common.h"

// How the living things of the world are drawn: bodies, the wake behind them, their calls, and the stream from the eaten to the eater.
namespace creature
{
using Point = juce::Point<float>;

inline juce::Rectangle<float> circle (Point c, float radius) { return juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c); }

// One outline for each species, about one unit in radius and swimming to the right: the lowest voices are the heaviest, the highest the most like birds.
inline juce::Path outline (int species)
{
    juce::Path p;
    if (species == 0) // Ochre: a broad head and a tail
    {
        p.startNewSubPath (-1.7f, 0);
        p.cubicTo (-0.9f, -0.15f, -0.6f, -0.95f, 0.2f, -0.9f);
        p.cubicTo (0.8f, -0.85f, 1.1f, -0.4f, 1.1f, 0);
        p.cubicTo (1.1f, 0.4f, 0.8f, 0.85f, 0.2f, 0.9f);
        p.cubicTo (-0.6f, 0.95f, -0.9f, 0.15f, -1.7f, 0);
    }
    else if (species == 1) // Moss: a leaf
    {
        p.startNewSubPath (-1.5f, 0);
        p.quadraticTo (0.1f, -1.6f, 1.4f, 0);
        p.quadraticTo (0.1f, 1.6f, -1.5f, 0);
    }
    else // Heather: swept wings
    {
        p.startNewSubPath (1.4f, 0);
        p.cubicTo (0.7f, -0.4f, -0.1f, -1.0f, -1.4f, -1.1f);
        p.quadraticTo (-0.75f, -0.5f, -0.65f, 0);
        p.quadraticTo (-0.75f, 0.5f, -1.4f, 1.1f);
        p.cubicTo (-0.1f, 1.0f, 0.7f, 0.4f, 1.4f, 0);
    }
    p.closeSubPath();
    return p;
}

// A call: a swell of light that is brightest near its edge, with no hard line anywhere.
inline juce::Image makeSwell (juce::Colour c)
{
    juce::Image image (juce::Image::ARGB, 128, 128, true);
    juce::Graphics g (image);
    juce::ColourGradient fade (c.withAlpha (0.0f), 64, 64, c.withAlpha (0.0f), 64, 0, true);
    fade.addColour (0.35, c.withAlpha (0.06f));
    fade.addColour (0.74, c.withAlpha (0.55f));
    g.setGradientFill (fade);
    g.fillAll();
    return image;
}

// A smooth band through these points, whose half width goes from `first` to `last`.
template <size_t n> juce::Path ribbon (const std::array<Point, n>& points, float first, float last)
{
    std::array<Point, n> left, right;
    Point across;
    for (size_t i = 0; i < n; ++i)
    {
        const auto along = points[juce::jmin (i + 1, n - 1)] - points[i > 0 ? i - 1 : 0];
        if (const float length = along.getDistanceFromOrigin(); length > 0.01f) across = Point (-along.y, along.x) / length; // standing still, it keeps its direction
        const float wide = first + (last - first) * (float) i / (float) (n - 1);
        left[i] = points[i] + across * wide;
        right[n - 1 - i] = points[i] - across * wide;
    }
    juce::Path p;
    const auto side = [&p] (const std::array<Point, n>& edge)
    {
        for (size_t i = 1; i + 1 < n; ++i) p.quadraticTo (edge[i], i + 2 < n ? (edge[i] + edge[i + 1]) * 0.5f : edge[i + 1]);
    };
    p.startNewSubPath (left[0]);
    side (left);
    p.lineTo (right[0]);
    side (right);
    p.closeSubPath();
    p.setUsingNonZeroWinding (true);
    return p;
}

// Where it has been, oldest first: narrow and clear at the far end.
template <size_t n> void drawWake (juce::Graphics& g, const std::array<Point, n>& been, juce::Colour c, float width)
{
    float length = 0;
    for (size_t i = 1; i < n; ++i) length += been[i].getDistanceFrom (been[i - 1]);
    if (length < 3.0f) return;
    g.setGradientFill (juce::ColourGradient (c.withAlpha (0.4f), been[n - 1], c.withAlpha (0.0f), been[0], false));
    // After turning right round, both ends of the gradient meet: a plain faint colour then.
    if (been[0].getDistanceFrom (been[n - 1]) < 0.25f * length) g.setColour (c.withAlpha (0.14f));
    g.fillPath (ribbon (been, 0.2f, width));
}

// A voice being eaten: it leaves in the colour of the prey, and has the eater's by the time it gets there.
inline void drawFeeding (juce::Graphics& g, Point prey, Point eater, juce::Colour from, juce::Colour to, float time)
{
    const auto across = eater - prey;
    if (across.getDistanceFromOrigin() < 1.0f) return;
    const auto bend = (prey + eater) * 0.5f + Point (-across.y, across.x) * 0.22f;
    const auto at = [&] (float t) { return prey * ((1 - t) * (1 - t)) + bend * (2 * t * (1 - t)) + eater * (t * t); };

    std::array<Point, 9> line;
    for (size_t i = 0; i < line.size(); ++i) line[i] = at ((float) i / (float) (line.size() - 1));
    g.setGradientFill (juce::ColourGradient (from.withAlpha (0.6f), prey, to.withAlpha (0.75f), eater, false));
    g.fillPath (ribbon (line, 2.2f, 0.7f));
    for (int k = 0; k < 4; ++k)
    {
        const float t = std::fmod (time + (float) k / 4.0f, 1.0f), there = juce::jmin (1.0f, 6.0f * t, 6.0f * (1 - t)); // no popping in or out
        const auto colour = from.interpolatedWith (to, t).brighter (0.5f);
        g.setColour (colour.withAlpha (0.25f * there));
        g.fillEllipse (circle (at (t), 4.6f - 1.4f * t));
        g.setColour (colour.withAlpha (0.95f * there));
        g.fillEllipse (circle (at (t), 2.5f - 0.8f * t));
    }
}
}
