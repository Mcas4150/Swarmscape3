#pragma once
#include "Look.h"
#include "Picture.h"
#include "Player.h"

// Where an agent's voice came from: bite by bite, back to a recording. Every step can be heard, and its spectrum is drawn beside it.
class LineageView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LineageView (Player& p) : player (p)
    {
        all.setTooltip ("Hear the recording first, and then every step, up to what the agent sings now. The world steps back meanwhile. Not part of recordings.");
        all.onClick = [this] { if (player.playing() >= 0) player.stop(); else playFrom (rows.empty() ? 0 : (int) rows.size() - 1, 0); };
        addChildComponent (all);
    }

    // agent -1: nobody chosen. The line of an agent that has died stays until you choose another.
    void update (const Picture& p, int agent)
    {
        sounding = player.playing();
        all.setButtonText (sounding >= 0 ? "Stop" : "Play the line");
        if (p.habitat != habitat) { rows.clear(); habitat = p.habitat; shownSound = nullptr; title = {}; }
        if (! p.alive (agent) || habitat == nullptr) { all.setVisible (! rows.empty()); return; }

        const auto& a = p.world.agents[(size_t) agent];
        const int which = a.digestion > 0.5f ? a.meal : a.sound;
        const auto* unit = p.unit (which);
        if (unit == nullptr || (a.id == shownAgent && unit == shownSound)) return;
        if (sounding >= 0 && a.id == shownAgent) return; // don't change the line while it is being heard
        if (a.id != shownAgent) scroll = 0;
        shownAgent = a.id;
        shownSound = unit;
        title = p.nameOf (agent);
        rows.clear();
        handedDown = {};

        const auto line = habitat->lineOf (unit->uid);
        int parent = which < SoundBank::maxUnits ? -(which + 1) : 0;
        for (const auto& step : line)
        {
            const auto singer = step->you ? juce::String ("you") : look::name (step->species, step->singer);
            const int hunters = (step->species + 2) % 3;
            Row r;
            r.step = step;
            r.bands = step->bands;
            r.species = step->eater > 0 ? hunters : step->species;
            const auto day = "Day " + juce::String ((int) step->day + 1);
            if (step->caught) { r.what = "Caught by the microphone"; r.detail = day; }
            else if (step->eater > 0)
            {
                r.what = (step->eaterIsYou ? juce::String ("You") : look::name (hunters, step->eater)) + " bit it out of " + singer + (step->throat > 0.05f ? " (" + juce::String (juce::roundToInt (100 * step->throat)) + "% throat)" : juce::String());
                r.detail = day + ", " + hertz (step->earHz) + (step->stomach.idle() ? juce::String() : ": " + inWords (step->stomach));
                if (rows.empty() && step->eater != a.id) handedDown = step->eaterIsYou ? juce::String ("you") : look::name (hunters, step->eater);
            }
            else { r.what = (step->you ? juce::String ("You") : singer) + " left it on dying"; r.detail = day; }
            rows.push_back (r);
            parent = step->parent;
        }
        if (parent < 0 && -parent - 1 < (int) habitat->bank->units.size())
        {
            const auto& u = habitat->bank->units[(size_t) (-parent - 1)];
            Row r;
            r.recording = &u;
            r.bands = Ancestor::spectrum (u.samples);
            r.species = u.pool;
            r.what = "Recording: " + (u.name.empty() ? juce::String ("built-in sound ") + juce::String (-parent) : juce::String (u.name));
            r.detail = "Where it all began, around " + hertz (u.hz);
            rows.push_back (r);
        }
        else if (! line.empty() && line.back()->you) { Row r; r.what = "You sang it"; r.detail = "The first of this line. Your own sound isn't kept"; r.species = line.back()->species; rows.push_back (r); }
        else if (line.empty() || ! line.back()->caught) { Row r; r.what = "Before that: not known"; r.detail = "From a moment saved without its history"; r.species = a.species; rows.push_back (r); }
        all.setVisible (true);
    }

    // What a stomach does, strongest first: "folds 60%, stretches 20%".
    static juce::String inWords (const swarmscape::Stomach& s, bool present = false)
    {
        std::array<std::pair<float, const char*>, 3> does { std::pair { s.stretch, present ? "stretches" : "stretched" }, { s.fold, present ? "folds" : "folded" }, { s.shatter, present ? "shatters" : "shattered" } };
        std::sort (does.begin(), does.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
        juce::StringArray words;
        for (const auto& [dose, what] : does) if (dose >= 0.05f) words.add (juce::String (what) + " " + juce::String (juce::roundToInt (100 * dose)) + "%");
        return words.isEmpty() ? juce::String (present ? "only filters" : "only filtered") : words.joinIntoString (", ");
    }

    int numRows() const { return (int) rows.size(); }
    bool reachesARecording() const { return ! rows.empty() && rows.back().recording != nullptr; }

    // Rows count from the newest. Plays from an older one up to a newer one.
    void playFrom (int oldest, int newest)
    {
        std::vector<std::vector<float>> pieces;
        order.clear();
        for (int i = juce::jmin (oldest, (int) rows.size() - 1); i >= newest; --i)
            if (auto s = samplesOf (rows[(size_t) i]); ! s.empty()) { pieces.push_back (std::move (s)); order.push_back (i); }
        player.play (pieces);
    }

    juce::String getTooltip() override
    {
        const int i = rowAt (getMouseXYRelative().toFloat());
        return i < 0 ? juce::String() : samplesOf (rows[(size_t) i]).empty() ? juce::String ("The sound of this step is no longer kept") : juce::String ("Click to hear this step");
    }

    void mouseDown (const juce::MouseEvent& e) override { if (const int i = rowAt (e.position); i >= 0) playFrom (i, i); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { scroll -= 300.0f * w.deltaY; repaint(); }
    void resized() override { all.setBounds (getWidth() - 124, 6, 112, 24); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (14, 6);
        if (rows.empty())
        {
            g.setFont (SwarmLook::font (14.0f));
            g.setColour (look::dim);
            g.drawFittedText ("Click an agent to follow its voice back, bite by bite, to the recording it began as, and to hear every step.", r.toNearestInt().withHeight (80), juce::Justification::topLeft, 4);
            return;
        }
        auto head = r.removeFromTop (26);
        g.setFont (SwarmLook::font (18.0f, true));
        g.setColour (look::text);
        g.drawText (title, head, juce::Justification::centredLeft);
        g.setFont (SwarmLook::font (13.0f));
        g.setColour (look::dim);
        int bites = 0;
        for (const auto& row : rows) bites += row.step != nullptr && ! row.step->caught;
        g.drawText (bites == 0 ? juce::String ("Sings it as it was recorded") : "Passed on " + juce::String (bites) + (bites == 1 ? " time" : " times") + (handedDown.isEmpty() ? juce::String (". Newest first; spectrum 90 Hz to 16 kHz") : ". Inherited, first bitten off by " + handedDown), r.removeFromTop (20), juce::Justification::centredLeft);
        r.removeFromTop (6);

        list = r;
        scroll = juce::jlimit (0.0f, juce::jmax (0.0f, (float) rows.size() * rowHeight - list.getHeight()), scroll);
        const juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (list.toNearestInt());
        const int heard = juce::isPositiveAndBelow (sounding, (int) order.size()) ? order[(size_t) sounding] : -1;
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto& row = rows[(size_t) i];
            auto box = area (i);
            if (! box.intersects (list)) continue;
            const auto colour = look::species[(size_t) row.species];
            if (i == heard) { g.setColour (look::raised); g.fillRoundedRectangle (box.reduced (0, 2), 8.0f); }
            const juce::Point<float> dot { box.getX() + 11, box.getCentreY() };
            if (i + 1 < (int) rows.size()) { g.setColour (look::line); g.drawLine ({ dot, dot.translated (0, rowHeight) }, 1.5f); }
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre (dot));
            box.removeFromLeft (26);
            const auto spectrum = box.removeFromRight (100).reduced (4, 10);
            const float w = spectrum.getWidth() / (float) row.bands.size();
            for (size_t b = 0; b < row.bands.size(); ++b)
            {
                const float h = juce::jmax (1.5f, spectrum.getHeight() * std::sqrt (row.bands[b]));
                g.setColour (colour.withAlpha (0.35f + 0.65f * row.bands[b]));
                g.fillRoundedRectangle (spectrum.getX() + w * (float) b, spectrum.getBottom() - h, w - 1.5f, h, 1.0f);
            }
            g.setFont (SwarmLook::font (13.0f));
            g.setColour (row.step != nullptr && row.step->audio == nullptr ? look::dim : look::text);
            g.drawText (row.what, box.removeFromTop (rowHeight * 0.52f), juce::Justification::bottomLeft);
            g.setFont (SwarmLook::font (11.5f));
            g.setColour (look::dim);
            g.drawText (row.detail, box, juce::Justification::topLeft);
        }
    }

private:
    struct Row
    {
        std::shared_ptr<const Ancestor> step;                 // one of these two, or neither if the sound isn't known
        const swarmscape::SoundUnit* recording = nullptr;
        juce::String what, detail;
        int species = 0;
        std::array<float, swarmscape::Hearing::numBands> bands {};
    };

    static juce::String hertz (float f) { return f < 1000 ? juce::String (juce::roundToInt (f)) + " Hz" : juce::String (f / 1000, 1) + " kHz"; }

    static std::vector<float> samplesOf (const Row& r)
    {
        if (r.recording != nullptr) return r.recording->samples;
        std::vector<float> x;
        if (r.step != nullptr && r.step->audio != nullptr) for (auto v : *r.step->audio) x.push_back ((float) v / 32767.0f);
        return x;
    }

    juce::Rectangle<float> area (int row) const { return { list.getX(), list.getY() + rowHeight * (float) row - scroll, list.getWidth(), rowHeight }; }
    int rowAt (juce::Point<float> p) const
    {
        const int i = (int) std::floor ((p.y - list.getY() + scroll) / rowHeight);
        return list.contains (p) && juce::isPositiveAndBelow (i, (int) rows.size()) ? i : -1;
    }

    static constexpr float rowHeight = 46.0f;
    Player& player;
    const Habitat* habitat = nullptr;
    const swarmscape::SoundUnit* shownSound = nullptr; // only compared, never read
    int shownAgent = 0, sounding = -1;
    std::vector<Row> rows;
    std::vector<int> order; // which row each playing piece is
    juce::String title, handedDown;
    juce::Rectangle<float> list;
    float scroll = 0;
    juce::TextButton all { "Play the line" };
};
