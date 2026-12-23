#pragma once
#include "Creature.h"
#include "Landscape.h"
#include "Picture.h"
#include "Spectrogram.h"

// The world seen from the front: left-right is panning, height is brightness, size is health and nearness.
// An agent's body is its species; its core is the pool its present sound came from, so you can see voices spread.
class WorldView : public juce::Component, public juce::SettableTooltipClient
{
public:
    Picture picture;
    juce::Rectangle<int> open; // the part of the view that nothing covers

    int chosen = -1;                          // the agent being inspected
    std::function<juce::Rectangle<int>()> backdrop; // where a panel lies over the world
    std::function<void (int)> onChoose;       // -1: the ground was clicked

    int agentAt (juce::Point<float> where) const
    {
        int nearest = -1;
        float best = 16.0f;
        for (int i = 0; i < World::numAgents; ++i)
            if (picture.alive (i))
                if (const float d = place (picture.world.agents[(size_t) i].position).getDistanceFrom (where); d < best) { best = d; nearest = i; }
        return nearest;
    }

    std::function<void (float, float)> onWalk; // where you want to go, if you are in the world
    juce::Point<float> goal;                   // the same, for the picture

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int who = agentAt (e.position);
        walking = picture.alive (picture.world.you) && who == picture.world.you;
        if (onChoose) onChoose (who);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (walking) walkTo (e.position); }
    void mouseUp (const juce::MouseEvent&) override { walking = false; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (picture.alive (picture.world.you)) walkTo (e.position); }

    void walkTo (juce::Point<float> at)
    {
        const auto from = (at - open.toFloat().getCentre()) / scale();
        const auto to = swarmscape::Vec3 { from.x, -from.y, 0 }.limited (0.9f);
        if (onWalk) onWalk (to.x, to.y);
    }

    // Hovering over a sound names the recording it came from.
    juce::String getTooltip() override
    {
        if (picture.habitat == nullptr) return {};
        const auto mouse = getMouseXYRelative().toFloat();
        if (const int who = agentAt (mouse); who >= 0) return picture.nameOf (who) + ". Click to look closer";
        const swarmscape::SoundUnit* nearest = nullptr;
        float best = 9.0f;
        for (int i = 0; i < SoundSet::maxEdible; ++i)
            if (const auto* u = picture.unit (i))
                if (const float d = place (u->position).getDistanceFrom (mouse); d < best) { best = d; nearest = u; }
        if (nearest == nullptr)
        {
            const auto from = (mouse - open.toFloat().getCentre()) / scale();
            const auto here = picture.world.ground.at ({ from.x, -from.y, 0 });
            if (picture.ground <= 0.0f || here.strength < 0.05f || from.getDistanceFromOrigin() > 1.0f) return {};
            juce::StringArray hz;
            for (float f : here.hz) hz.addIfNotAlreadyThere (juce::String (juce::roundToInt (f)));
            return "The ground here remembers " + hz.joinIntoString (", ") + " Hz (" + juce::String (juce::roundToInt (100 * here.strength)) + "% of what it can hold)";
        }
        return juce::String (nearest->name.empty() ? "built-in" : nearest->name) + "  " + juce::String (juce::roundToInt (nearest->hz)) + " Hz, "
             + juce::String ((float) nearest->samples.size() / SoundBank::sampleRate, 2) + " s";
    }

    // Call after changing the picture: remembers where everyone was, for the trails.
    void follow()
    {
        if (picture.serial == lastSerial) return;
        lastSerial = picture.serial;
        now = (now + 1) % trailLength;
        for (size_t i = 0; i < trails.size(); ++i)
        {
            const auto& a = picture.world.agents[i];
            // A newcomer in this slot starts a trail of its own.
            if (! a.alive || ! wasAlive[i] || (a.position - trails[i][(now + trailLength - 1) % trailLength]).length() > 0.3f) trails[i].fill (a.position);
            trails[i][now] = a.position;
            // Bodies turn a little at a time, or they would twitch with every change of mind.
            const auto way = juce::Point<float> (a.velocity.x, -a.velocity.y);
            if (const float fast = way.getDistanceFromOrigin(); fast > 1.0e-4f) heading[i] += (way / fast - heading[i]) * (wasAlive[i] ? 0.2f : 1.0f);
            wasAlive[i] = a.alive;

            const float loud = picture.voices[i].loudness;
            ripples[i].age += 1.0f / 36.0f;
            if (a.alive && loud > ripples[i].loud + 0.25f) ripples[i] = { 0.0f, loud, a.position };
            ripples[i].loud = loud;
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto circle = [] (juce::Point<float> c, float radius) { return juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c); };
        if (picture.habitat == nullptr) { g.fillAll (look::background); return; }
        drawStillness (g);

        for (int i = 0; i < SoundSet::maxEdible; ++i)
        {
            const auto* u = picture.unit (i);
            if (u == nullptr) continue;
            const bool ripe = picture.world.ripe[(size_t) i];
            const auto at = place (u->position);
            const auto colour = look::species[(size_t) u->pool];
            g.setColour (colour.withAlpha (ripe ? 0.75f : 0.16f));
            g.fillEllipse (circle (at, ripe ? 2.2f : 1.4f));
            if (i >= SoundSet::firstRemains) // left by the dead: a small star that goes out when it has been eaten or has faded
            {
                if (! ripe) continue;
                juce::Path star;
                star.addStar (at, 4, 2.0f, 7.0f);
                g.setColour (colour.brighter (0.4f));
                g.fillPath (star);
            }
            else if (i >= SoundBank::maxUnits) // caught live
            {
                g.setColour (look::text.withAlpha (ripe ? 0.9f : 0.3f));
                g.drawEllipse (circle (at, 5.0f), 1.0f);
            }
        }

        // Where the speakers stand, numbered as on your interface, glowing with what they play.
        for (int i = 0; i < picture.ring; ++i)
        {
            const float turnTo = juce::MathConstants<float>::twoPi * swarmscape::Ring::turn (i, picture.ring), loud = juce::jlimit (0.0f, 1.0f, 1.5f * std::sqrt (picture.speakers[(size_t) i]));
            const auto at = place ({ 0.97f * std::sin (turnTo), 0.97f * std::cos (turnTo), 0 });
            g.setColour (look::text.withAlpha (0.06f + 0.22f * loud));
            g.fillEllipse (circle (at, 12.0f + 5.0f * loud));
            g.setFont (SwarmLook::font (13.0f, true));
            g.setColour (look::text.withAlpha (0.55f + 0.45f * loud));
            g.drawText (juce::String (swarmscape::Ring::output (i, picture.ring, picture.pairs) + 1), circle (at, 12.0f), juce::Justification::centred);
        }

        // Weather: a soft patch of its own colour, named at its centre.
        for (const auto& f : picture.world.weather.fronts)
            if (const float felt = f.power() * picture.weather; f.kind >= 0 && felt > 0.01f)
            {
                const auto at = place ({ f.x, f.y, 0 });
                g.setOpacity (0.75f * felt);
                g.drawImage (sky[(size_t) f.kind], circle (at, f.radius * scale() * 1.25f));
                g.setFont (SwarmLook::font (13.0f));
                g.setColour (look::text.withAlpha (juce::jmin (0.8f, felt)));
                if (open.toFloat().contains (at)) g.drawText (swarmscape::Weather::name (f.kind), juce::Rectangle<float> (60, 16).withCentre (at), juce::Justification::centred);
            }

        // What you hear of it: gusts on their way across, and the drops that have just fallen.
        for (const auto& gust : picture.gusts)
            if (gust.power > 0.01f)
            {
                g.setOpacity (juce::jmin (1.0f, 0.25f + gust.power));
                g.drawImage (sky[swarmscape::Weather::wind], circle (place ({ gust.x, gust.y, 0 }), 0.42f * scale()));
            }
        for (const auto& s : picture.splashes)
            if (s.age < 0.5f)
            {
                const float left = 1.0f - 2.0f * s.age;
                g.setColour (juce::Colour (0xff9cc4f0).withAlpha (0.6f * left * left));
                g.drawEllipse (circle (place ({ s.x, s.y, 0 }), 2.0f + 11.0f * (1.0f - left)), 1.2f);
            }

        // Calls spread as a swell of light.
        for (size_t i = 0; i < ripples.size(); ++i)
            if (const auto& r = ripples[i]; r.age < 0.8f) // too faint to see after that
            {
                g.setOpacity (0.42f * (1.0f - r.age) * (1.0f - r.age));
                g.drawImage (swell[i / World::perSpecies], circle (place (r.from), 10.0f + 50.0f * std::sqrt (r.age)));
            }

        const auto& agents = picture.world.agents;
        for (size_t i = 0; i < agents.size(); ++i)
        {
            if (! agents[i].alive) continue;
            std::array<juce::Point<float>, 8> been; // every third place, the last one being where it is now
            for (size_t k = 0; k < been.size(); ++k) been[k] = place (trails[i][(now + 3 * (k + 1)) % trailLength]);
            creature::drawWake (g, been, look::species[i / World::perSpecies], agents[i].stage == Agent::larva ? 1.0f : 2.4f);
        }

        struct Pitch { juce::Point<float> at; float firm; int hz; };
        std::vector<Pitch> pitches; // written on top of everything
        // Flocks that sing as one: a soft light over all of them, with the pitch of their common pulse.
        for (size_t f = 0; f < agents.size(); ++f)
        {
            juce::Point<float> centre;
            float sum = 0, firm = 0, wide = 0;
            const size_t start = f / World::perSpecies * World::perSpecies;
            for (size_t i = start; i < start + World::perSpecies; ++i) if (agents[i].alive && agents[i].flock == (int) f) { centre += place (agents[i].position); firm += agents[i].fused; sum += 1; }
            if (sum < 4 || firm < 0.1f * sum) continue;
            centre /= sum;
            firm /= sum;
            for (size_t i = start; i < start + World::perSpecies; ++i) if (agents[i].alive && agents[i].flock == (int) f) wide = juce::jmax (wide, centre.getDistanceFrom (place (agents[i].position)));
            g.setOpacity (0.55f * firm);
            g.drawImage (glow[f / World::perSpecies], circle (centre, 1.5f * wide + 30.0f));
            if (picture.flockHz[f] > 0) pitches.push_back ({ centre.translated (0, -wide - 22.0f), firm, juce::roundToInt (picture.flockHz[f]) });
        }

        // Pairs: a curved thread between them, bright while one of them sings.
        for (size_t i = 0; i < agents.size(); ++i)
            if (const auto& a = agents[i]; a.alive && a.mate > (int) i && agents[(size_t) a.mate].alive)
            {
                const auto from = place (a.position), to = place (agents[(size_t) a.mate].position), across = to - from;
                juce::Path thread;
                thread.startNewSubPath (from);
                thread.quadraticTo ((from + to) * 0.5f + juce::Point<float> (-across.y, across.x) * 0.25f, to);
                g.setColour (look::species[i / World::perSpecies].brighter (0.5f).withAlpha (0.25f + 0.55f * juce::jmin (1.0f, picture.voices[i].loudness + picture.voices[(size_t) a.mate].loudness)));
                g.strokePath (thread, juce::PathStrokeType (1.6f));
            }

        // Who is feeding on whose voice: a stream that turns from the colour of the eaten into that of the eater, running towards it.
        for (size_t i = 0; i < agents.size(); ++i)
            if (const auto& a = agents[i]; a.alive && a.feedingOn >= 0)
            {
                const auto& prey = agents[(size_t) a.feedingOn];
                creature::drawFeeding (g, place (prey.position), place (a.position), look::species[(size_t) prey.species], look::species[(size_t) a.species], (float) (picture.serial % 100) * 0.03f);
            }

        // Who is modulating whom.
        for (size_t i = 0; i < agents.size(); ++i)
            if (const auto& v = picture.voices[i]; agents[i].alive && v.listeningTo >= 0 && agents[(size_t) v.listeningTo].alive)
            {
                g.setColour (look::text.withAlpha (0.45f * juce::jlimit (0.0f, 1.0f, v.depth)));
                g.drawLine ({ place (agents[i].position), place (agents[(size_t) v.listeningTo].position) }, 1.0f);
            }

        for (size_t i = 0; i < agents.size(); ++i)
        {
            const auto& a = agents[i];
            if (! a.alive) continue;
            const auto species = look::species[i / World::perSpecies];
            const auto at = place (a.position);
            const float near = 1.0f + 0.35f * a.position.z;
            const float radius = (a.stage == Agent::larva ? 0.5f : 1.0f) * near * (3.0f + 6.0f * juce::jlimit (0.0f, 1.3f, a.health / World::fullHealth));
            const float strength = (1.0f - 0.5f * juce::jmin (1.0f, a.age / a.lifespan)) * juce::jlimit (0.5f, 1.0f, 0.75f + 0.3f * a.position.z);

            const float loud = juce::jlimit (0.0f, 1.0f, picture.voices[i].loudness);
            if (loud > 0.02f)
            {
                g.setOpacity (0.9f * loud);
                g.drawImage (glow[i / World::perSpecies], circle (at, radius + 12.0f + 14.0f * loud));
            }
            juce::Path body;
            if (a.stage == Agent::adult)
            {
                const float fast = juce::jlimit (0.0f, 1.0f, a.velocity.length() / 0.3f); // drawn out by speed
                body = outline[(size_t) a.species];
                body.applyTransform (juce::AffineTransform::scale (radius * (1.0f + 0.25f * fast), radius * (1.05f - 0.15f * fast)).rotated (std::atan2 (heading[i].y, heading[i].x)).translated (at));
            }
            else if (a.stage == Agent::cocoon) body.addEllipse (juce::Rectangle<float> (1.3f * radius, 2.4f * radius).withCentre (at)); // closed, and opening as its time comes
            else body.addEllipse (circle (at, radius));
            g.setColour (species.withAlpha (strength * (a.stage == Agent::cocoon ? 0.55f : 0.3f + 0.3f * loud)));
            g.fillPath (body);
            g.setColour (species.brighter (0.25f * loud).withAlpha (strength * (0.75f + 0.25f * loud)));
            g.strokePath (body, juce::PathStrokeType (a.stage == Agent::cocoon ? 1.0f + 1.5f * a.within : 1.1f, juce::PathStrokeType::curved));

            const auto *voice = picture.unit (a.sound), *meal = picture.unit (a.meal);
            if (voice != nullptr)
            {
                const auto from = look::species[(size_t) voice->pool];
                const auto core = (meal == nullptr ? from : from.interpolatedWith (look::species[(size_t) meal->pool], a.digestion)).brighter (0.15f + 0.45f * loud);
                g.setColour (core.withAlpha (0.35f * strength));
                g.fillEllipse (circle (at, radius * 0.68f));
                g.setColour (core.withAlpha (strength));
                g.fillEllipse (circle (at, radius * 0.45f));
            }
            if (a.you)
            {
                g.setColour (look::text);
                g.strokePath (body, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved));
                if ((int) i != chosen)
                {
                    g.setFont (SwarmLook::font (13.0f, true));
                    g.drawText ("You", juce::Rectangle<float> (60, 16).withCentre (at.translated (0, -1.5f * radius - 14.0f)), juce::Justification::centred);
                }
                if (const auto to = place ({ goal.x, goal.y, 0 }); to.getDistanceFrom (at) > 14.0f) g.fillEllipse (circle (to, 3.0f));
            }
            if ((int) i == chosen)
            {
                g.setColour (look::text);
                g.drawEllipse (circle (at, 1.5f * radius + 6.0f), 1.5f);
                g.setFont (SwarmLook::font (13.0f, true));
                g.drawText (picture.nameOf (chosen), juce::Rectangle<float> (120, 16).withCentre (at.translated (0, -1.5f * radius - 17.0f)), juce::Justification::centred);
            }
        }
        g.setFont (SwarmLook::font (13.0f, true));
        for (const auto& p : pitches)
        {
            const auto box = juce::Rectangle<float> (56, 18).withCentre (p.at);
            g.setColour (look::background.withAlpha (0.6f * juce::jmin (1.0f, 2.0f * p.firm)));
            g.fillRoundedRectangle (box, 9);
            g.setColour (look::text.withAlpha (juce::jmin (1.0f, 0.3f + p.firm)));
            g.drawText (juce::String (p.hz) + " Hz", box, juce::Justification::centred);
        }
        if (backdrop)
        {
            g.setColour (look::background.withAlpha (0.8f));
            g.fillRoundedRectangle (backdrop().toFloat(), 10.0f);
        }
    }

private:
    // The world sits in the part no panel covers; the land carries on behind them.
    float scale() const { return juce::jmin ((float) open.getWidth() / 2.1f, (float) open.getHeight() / 2.1f); }
    juce::Point<float> place (swarmscape::Vec3 v) const { return open.toFloat().getCentre().translated (v.x * scale(), -v.y * scale()); }

    // Everything behind the living: it changes so slowly that it is painted only a few times a second, and kept. All of it is soft, so one
    // pixel per point is enough on any screen.
    void drawStillness (juce::Graphics& screen)
    {
        if (stillness.getBounds() != getLocalBounds() || stillOpen != open || stillHabitat != picture.habitat || stillAge++ % 10 == 0)
        {
            if (stillness.getBounds() != getLocalBounds()) stillness = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), false);
            stillOpen = open;
            stillHabitat = picture.habitat;
            juce::Graphics g (stillness);
            paintStillness (g);
        }
        screen.setOpacity (1.0f);
        screen.drawImageAt (stillness, 0, 0);
    }

    void paintStillness (juce::Graphics& g)
    {
        const auto middle = place ({});
        g.fillAll (look::background);

        // The light of the season, and a sun that goes once round the horizon every year.
        const auto light = Landscape::season (picture.yearPhase);
        const float turn = juce::MathConstants<float>::twoPi * picture.yearPhase, reach = scale();
        const auto sun = middle.translated (-std::cos (turn) * reach * 1.25f, -std::sin (turn) * reach * 0.95f);
        g.setGradientFill ({ light.withAlpha (0.10f), middle.x, middle.y, light.withAlpha (0.0f), middle.x, middle.y + reach * 1.9f, true });
        g.fillAll();
        g.setGradientFill ({ light.withAlpha (0.26f), sun.x, sun.y, light.withAlpha (0.0f), sun.x, sun.y + reach * 1.1f, true });
        g.fillAll();

        if (land.needs (picture.habitat, getLocalBounds()))
            land.make (picture.habitat, getLocalBounds(), *picture.habitat->bank, middle, scale());
        land.draw (g);
        drawGround (g);
    }

    // What the ground remembers: red for low through green to blue for high, stronger where more has been sung. Blended into one soft glow.
    void drawGround (juce::Graphics& g)
    {
        if (picture.ground <= 0.0f) return;
        constexpr int side = swarmscape::Ground::side, fine = 72;
        struct Tint { float r = 0, g = 0, b = 0, a = 0; };
        std::array<Tint, side * side> tints;
        for (size_t c = 0; c < tints.size(); ++c)
        {
            const auto& cell = picture.world.ground.cells[c];
            float total = 1.0e-6f, middle = 0;
            for (size_t b = 0; b < cell.size(); ++b) { total += cell[b]; middle += cell[b] * (float) b; }
            const auto colour = juce::Colour::fromHSV (0.72f * middle / total / (float) (cell.size() - 1), 0.6f, 0.9f, 1.0f);
            const float a = 0.3f * swarmscape::Ground::describe (cell).strength * std::sqrt (picture.ground);
            tints[c] = { a * colour.getFloatRed(), a * colour.getFloatGreen(), a * colour.getFloatBlue(), a };
        }
        memoryGlow = juce::Image (juce::Image::ARGB, fine, fine, true);
        const juce::Image::BitmapData pixels (memoryGlow, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < fine; ++y)
            for (int x = 0; x < fine; ++x)
            {
                const float u = ((float) x + 0.5f) / (float) fine, v = 1.0f - ((float) y + 0.5f) / (float) fine;
                const float edge = juce::jlimit (0.0f, 1.0f, 3.0f * (1.0f - 2.0f * std::hypot (u - 0.5f, v - 0.5f))); // the world is round
                const float cx = u * (float) side - 0.5f, cy = v * (float) side - 0.5f;
                Tint sum;
                float weights = 1.0e-6f;
                for (int j = juce::jmax (0, (int) cy - 2); j <= juce::jmin (side - 1, (int) cy + 3); ++j)
                    for (int i = juce::jmax (0, (int) cx - 2); i <= juce::jmin (side - 1, (int) cx + 3); ++i)
                    {
                        const float dx = (float) i - cx, dy = (float) j - cy, w = std::exp (-0.6f * (dx * dx + dy * dy));
                        const auto& t = tints[(size_t) (j * side + i)];
                        sum = { sum.r + w * t.r, sum.g + w * t.g, sum.b + w * t.b, sum.a + w * t.a };
                        weights += w;
                    }
                if (sum.a > 0) pixels.setPixelColour (x, y, juce::Colour::fromFloatRGBA (sum.r / sum.a, sum.g / sum.a, sum.b / sum.a, edge * sum.a / weights));
            }
        const juce::Graphics::ScopedSaveState keep (g);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImage (memoryGlow, juce::Rectangle<float> (2.0f * scale(), 2.0f * scale()).withCentre (open.toFloat().getCentre()));
    }

    static juce::Image makeGlow (juce::Colour c)
    {
        juce::Image image (juce::Image::ARGB, 96, 96, true);
        juce::Graphics g (image);
        juce::ColourGradient fade (c.withAlpha (0.75f), 48, 48, c.withAlpha (0.0f), 48, 0, true);
        fade.addColour (0.45, c.withAlpha (0.25f));
        g.setGradientFill (fade);
        g.fillAll();
        return image;
    }

    const std::array<juce::Image, 4> sky { makeGlow (juce::Colour (0xffd8d2b0)), makeGlow (juce::Colour (0xff4a86c8)), makeGlow (juce::Colour (0xffa8d8f0)), makeGlow (juce::Colour (0xffb8c0c0)) }; // wind, rain, cold, fog

    bool walking = false;
    juce::Image memoryGlow;
    juce::Image stillness;
    juce::Rectangle<int> stillOpen;
    const Habitat* stillHabitat = nullptr;
    int stillAge = 0;
    static constexpr size_t trailLength = 24;
    struct Ripple { float age = 1, loud = 0; swarmscape::Vec3 from; };
    std::array<Ripple, World::numAgents> ripples;
    Landscape land;
    std::array<std::array<swarmscape::Vec3, trailLength>, World::numAgents> trails {};
    std::array<bool, World::numAgents> wasAlive {};
    std::array<juce::Point<float>, World::numAgents> heading {}; // which way each body points
    size_t now = 0;
    juce::uint32 lastSerial = 0;
    const std::array<juce::Image, 3> glow { makeGlow (look::species[0]), makeGlow (look::species[1]), makeGlow (look::species[2]) };
    const std::array<juce::Image, 3> swell { creature::makeSwell (look::species[0]), creature::makeSwell (look::species[1]), creature::makeSwell (look::species[2]) };
    const std::array<juce::Path, 3> outline { creature::outline (0), creature::outline (1), creature::outline (2) };
};

// Populations over time.
class History : public juce::Component
{
public:
    void add (const Picture& p)
    {
        // One point per world day while life is slow, one per screen refresh when it is fast.
        const auto today = (juce::int64) p.day;
        if (today == lastDay) return;
        lastDay = today;
        auto& point = points[(size_t) (count++ % points.size())];
        point = {};
        for (size_t i = 0; i < p.world.agents.size(); ++i) point[i / World::perSpecies] += p.world.agents[i].alive;
    }

    // A river, as wide as the world is full, with a current for each species.
    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (0.0f, 3.0f);
        const int shown = (int) juce::jmin (count, points.size());
        if (shown < 2) return;
        const auto at = [&] (int i) -> const std::array<int, 3>& { return points[(count - (size_t) shown + (size_t) i) % points.size()]; };
        int most = 30;
        for (int i = 0; i < shown; ++i) most = juce::jmax (most, at (i)[0] + at (i)[1] + at (i)[2]);
        const float each = area.getHeight() / (float) most;
        const auto edge = [&] (int i, int s) // the upper bank of current s
        {
            const auto& n = at (i);
            float y = area.getCentreY() - 0.5f * each * (float) (n[0] + n[1] + n[2]);
            for (int k = 0; k < s; ++k) y += each * (float) n[(size_t) (2 - k)]; // the highest voices on top
            return juce::Point<float> (area.getX() + area.getWidth() * (float) i / (float) (shown - 1), y);
        };
        for (int s = 0; s < 3; ++s)
        {
            juce::Path path;
            path.startNewSubPath (edge (0, s));
            for (int i = 1; i < shown; ++i) path.lineTo (edge (i, s));
            for (int i = shown; --i >= 0;) path.lineTo (edge (i, s + 1));
            path.closeSubPath();
            g.setColour (look::species[(size_t) (2 - s)].withAlpha (0.55f));
            g.fillPath (path);
        }
    }

private:
    std::array<std::array<int, 3>, 720> points {};
    size_t count = 0;
    juce::int64 lastDay = -1;
};

// The sound of the world as it scrolls by, each species in its own colour, and at the right edge the agents, each at the pitch where it now sings.
class NicheView : public juce::Component, public juce::SettableTooltipClient
{
public:
    NicheView() { setTooltip ("What the world sounds like, low to high. Colours are species; white is where they sing on top of each other. The dots are the agents now."); }

    Picture picture;
    Spectrogram spectrum;

    void resized() override { spectrum.fit (getLocalBounds().toFloat().reduced (10.0f, 4.0f).withTrimmedRight (56.0f)); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        area.reduce (10.0f, 4.0f);

        const auto now = area.removeFromRight (56.0f);
        spectrum.draw (g, area);
        const float step = area.getHeight() / (float) swarmscape::Hearing::numBands;
        g.setFont (SwarmLook::font (11.0f));
        for (int b = 0; b < swarmscape::Hearing::numBands; b += 4)
        {
            const float hz = swarmscape::Hearing::centre (b), y = area.getBottom() - step * ((float) b + 0.5f);
            g.setColour (look::text.withAlpha (0.08f));
            g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
            g.setColour (look::text.withAlpha (0.6f));
            g.drawText (hz < 1000 ? juce::String ((int) hz) + " Hz" : juce::String (hz / 1000, 1) + " kHz", area.withY (y - 15.0f).withHeight (14.0f).withTrimmedLeft (4), juce::Justification::left);
        }
        for (size_t i = 0; i < picture.voices.size(); ++i)
        {
            if (! picture.world.agents[i].alive) continue;
            const float y = now.getBottom() - step * (picture.voices[i].band + 0.5f);
            const float x = now.getX() + 8.0f + (now.getWidth() - 14.0f) * (float) (i * 29 % picture.voices.size()) / (float) picture.voices.size();
            const float loud = juce::jlimit (0.0f, 1.0f, picture.voices[i].loudness), radius = 1.8f + 3.0f * loud;
            g.setColour (look::species[i / World::perSpecies].withAlpha (0.5f + 0.5f * loud));
            g.fillEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre ({ x, y }));
        }
    }
};
