#pragma once
#include "Look.h"
#include "Lineage.h"
#include "Picture.h"

// What is inside the agents: one of them close up, or the three species as they evolve. Everything here is only read.
namespace genes
{
struct Info { const char *name, *tip; };
// In the order of Agent::Gene.
inline const std::array<Info, Agent::numGenes>& info()
{
    static const std::array<Info, Agent::numGenes> all { {
        { "Speed", "How fast it can move. Fast agents also starve sooner." },
        { "Cohesion", "How strongly it heads for the middle of its flock." },
        { "Separation", "How strongly it keeps clear of the ones right beside it." },
        { "Alignment", "How strongly it turns the way its flock is going." },
        { "Hunting", "How strongly it goes after prey." },
        { "Fleeing", "How strongly it runs from its hunters." },
        { "Foraging", "How strongly it goes for sounds to eat." },
        { "Pitch", "Its place inside its species' range." },
        { "Calling", "How often it sings." },
        { "Grain size", "Longer or shorter grains than the Size knob says." },
        { "Grain rate", "More or fewer grains than the Rate knob says." },
        { "Listens to", "Who modulates it when listening is set to By genes: nearest, kin, prey, predator, from low to high." },
        { "Feels pitch", "With Genes up: how much others bend its pitch." },
        { "Feels position", "With Genes up: how much others shake its place in the sound." },
        { "Feels onsets", "With Genes up: how much others push its grain rate." },
        { "Feels level", "With Genes up: how much others modulate its loudness." },
        { "Likes: noise", "The sounds it likes: from left (tones) to right (noise) on the map." },
        { "Likes: height", "The sounds it likes: from the bottom (dark) to the top (bright) of the map." },
        { "Likes: depth", "The sounds it likes: from far to near on the map." },
        { "Pickiness", "How much its taste matters to it." },
        { "Body size", "A big body resonates lower." },
        { "Body shape", "How far apart its three resonances lie." },
        { "Body ring", "How long and clearly its body rings." },
        { "Ear", "The band it feeds in, from low to high. It lives on what its prey sings there." },
        { "Ear width", "A narrow ear gets more out of what fits it; a wide one hears more voices." },
        { "Stretch", "Digestion: how much it draws out and smears what it bites off. Below a quarter: not at all." },
        { "Fold", "Digestion: how much it bends the sound back on itself, which adds overtones. Below a quarter: not at all." },
        { "Shatter", "Digestion: how finely it breaks the sound into scattered splinters. Below a quarter: not at all." },
        { "Throat", "How much of its voice it makes itself instead of replaying what it ate. Below a quarter: none. Costs energy." },
        { "Pulse", "How fast its throat beats, from 6 to 192 times a second." },
        { "Tension", "Loose: rich, beating in loudness, like a frog. Tight: pure, beating and gliding in pitch, like a bird." },
        { "Second", "A second voice in the same throat, as birds have. Further up: louder and higher. Below a quarter: none." },
        { "Youth", "How long it stays a larva and a cocoon, with Stages up: from 12 to 34 days in all." },
    } };
    return all;
}

using Means = std::array<std::array<float, Agent::numGenes>, 3>;
inline Means means (const Picture& p)
{
    Means m {};
    std::array<int, 3> n {};
    for (const auto& a : p.world.agents)
        if (a.alive) { ++n[(size_t) a.species]; for (size_t g = 0; g < a.dna.size(); ++g) m[(size_t) a.species][g] += a.dna[g]; }
    for (size_t s = 0; s < 3; ++s) for (auto& v : m[s]) v = n[s] > 0 ? v / (float) n[s] : -1.0f;
    return m;
}
}

//==============================================================================
class AgentView : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (bool)> onSolo;

    AgentView()
    {
        solo.setClickingTogglesState (true);
        solo.setTooltip ("Hear only this agent. The others live on, and still hear and modulate each other.");
        solo.setColour (juce::TextButton::buttonOnColourId, look::species[0]);
        solo.onClick = [this] { if (onSolo) onSolo (solo.getToggleState()); };
        addChildComponent (solo);
    }

    int getChosen() const { return chosen; }

    void choose (int agent, const Picture& p)
    {
        chosen = agent;
        id = agent >= 0 ? p.world.agents[(size_t) agent].id : 0;
        farewell.clear();
        solo.setToggleState (false, juce::dontSendNotification);
        solo.setVisible (agent >= 0);
        picture = p;
    }

    void update (const Picture& p)
    {
        picture = p;
        if (chosen < 0) return;
        const auto& a = p.world.agents[(size_t) chosen];
        if (a.alive && a.id == id) { last = a; return; }
        // Dead. Its record stays until its place is taken by another.
        const auto fate = a.id == id ? a.fate : Agent::living;
        farewell = (last.you ? juce::String ("You") : look::name (last.species, id)) + (fate == Agent::starved ? " starved" : fate == Agent::hunted ? last.you ? " were hunted down" : " was hunted down" : fate == Agent::oldAge ? " died of old age" : last.you ? " left" : " died") + ", "
                 + juce::String ((int) last.age) + " days old, after " + juce::String (last.meals) + " meals, " + juce::String (last.kills) + " kills and " + juce::String (last.children) + " children.";
        choose (-1, p, farewell);
    }

    juce::String getTooltip() override
    {
        const auto at = getMouseXYRelative().toFloat();
        for (size_t g = 0; g < rows.size(); ++g) if (chosen >= 0 && ! picture.world.agents[(size_t) chosen].you && rows[g].contains (at)) return genes::info()[g].tip;
        return {};
    }

    void resized() override { solo.setBounds (getWidth() - 76, 6, 64, 24); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (14, 6);
        if (chosen < 0)
        {
            g.setFont (SwarmLook::font (14.0f));
            g.setColour (look::dim);
            g.drawFittedText (farewell.isEmpty() ? "Click an agent to see what it is doing and why, its song, its voice and its genes." : farewell + "\n\nClick another agent.",
                              r.toNearestInt().withHeight (110), juce::Justification::topLeft, 6);
            return;
        }
        const auto& a = picture.world.agents[(size_t) chosen];
        const auto& v = picture.voices[(size_t) chosen];
        const auto colour = look::species[(size_t) a.species];

        // ---- Who ----
        auto line = r.removeFromTop (26);
        g.setColour (colour);
        g.fillEllipse (juce::Rectangle<float> (11, 11).withCentre ({ line.getX() + 6, line.getCentreY() }));
        g.setFont (SwarmLook::font (18.0f, true));
        g.setColour (look::text);
        g.drawText (picture.nameOf (chosen), line.withTrimmedLeft (20), juce::Justification::centredLeft);

        // ---- Now ----
        g.setFont (SwarmLook::font (13.5f));
        g.drawFittedText (doing (a, v), r.removeFromTop (36).toNearestInt(), juce::Justification::topLeft, 2);
        auto bars = r.removeFromTop (18);
        bar (g, bars.removeFromLeft (bars.getWidth() * 0.5f).withTrimmedRight (8), "Health", a.health / 130.0f, colour);
        bar (g, bars, "Age", a.age / a.lifespan, colour);

        // ---- Song ----
        const bool duet = picture.alive (a.mate);
        const int neighbour = duet ? a.mate : a.closest[Agent::kin];
        title (g, r, "SONG", a.widowed > 0 ? "leaving room for " + look::name (a.species, a.mateId) + ", who died" : duet ? "in turns with " + picture.nameOf (a.mate) + " (white), " + juce::String (juce::roundToInt (100.0f * juce::jlimit (0.0f, 1.0f, 1.0f - a.song.distanceTo (picture.world.agents[(size_t) a.mate].song)))) + "% alike" : picture.alive (neighbour) ? "white outline: " + picture.nameOf (neighbour) + ", " + juce::String (juce::roundToInt (100.0f * juce::jlimit (0.0f, 1.0f, 1.0f - a.song.distanceTo (picture.world.agents[(size_t) neighbour].song)))) + "% alike"
                                                       : juce::String ("no kin nearby to learn from"));
        const auto staff = r.removeFromTop (44);
        g.setColour (look::raised.withAlpha (0.7f));
        g.fillRoundedRectangle (staff, 6);
        const auto* other = picture.alive (neighbour) ? &picture.world.agents[(size_t) neighbour].song : nullptr;
        const float whole = juce::jmax (duration (a.song), other != nullptr ? duration (*other) : 0.0f);
        song (g, staff.reduced (8, 6), a.song, whole, colour, a.note >= 0 ? a.sung : -1, true);
        if (other != nullptr) song (g, staff.reduced (8, 6), *other, whole, look::text.withAlpha (0.55f), -1, false);

        // ---- Voice ----
        title (g, r, "VOICE", {});
        g.setFont (SwarmLook::font (12.5f));
        const auto hz = [] (float f) { return f < 1000 ? juce::String (juce::roundToInt (f)) + " Hz" : juce::String (f / 1000, 1) + " kHz"; };
        const auto bandHz = [] (float b) { return swarmscape::Hearing::lowest * std::exp2 (b / swarmscape::Hearing::bandsPerOctave); };
        const auto body = swarmscape::Body::resonances (swarmscape::WorldEngine::bodyHz (picture.habitat->bank->niche[(size_t) a.species], a.dna[Agent::bodySize]), a.dna[Agent::bodyShape]);
        fact (g, r, "Sings", a.you ? "your input" + (a.meals > 0 ? ", with " + sound (a.sound) : juce::String()) + " at " + hz (bandHz (a.band)) : sound (a.sound) + " at " + hz (std::exp2 (v.octave)));
        fact (g, r, "Digesting", a.digestion > 0.001f ? sound (a.meal) + ", " + juce::String (juce::roundToInt (100 * a.digestion)) + "% of its voice so far" : juce::String ("nothing new"));
        if (! a.you) fact (g, r, "Born with", sound (a.bornWith));
        if (! a.you) fact (g, r, "Moved", std::abs (a.tune) < 0.03f ? juce::String ("not at all, to be heard") : juce::String (std::abs (a.tune), 2) + (a.tune > 0 ? " octaves up" : " octaves down") + " to be heard, now " + juce::String (juce::roundToInt (100 * a.clarity)) + "% clear");
        fact (g, r, "Eats", look::name ((a.species + 1) % 3) + " voices around " + hz (bandHz (a.earBand())));
        using swarmscape::Stomach;
        fact (g, r, "Stomach", picture.transform <= 0 ? juce::String ("only filters: Transform is at 0")
                                                      : LineageView::inWords ({ Stomach::dose (a.dna[Agent::stretch], picture.transform), Stomach::dose (a.dna[Agent::fold], picture.transform), Stomach::dose (a.dna[Agent::shatter], picture.transform) }, true));
        if (! a.you) fact (g, r, "Throat", throat (a));
        fact (g, r, "Eaten", a.bitten > 0.03f ? juce::String (juce::roundToInt (100 * a.bitten)) + "% hollowed out around " + hz (bandHz (a.bittenBand)) : juce::String ("not at the moment"));
        if (! a.you) fact (g, r, "Body", hz (body[0]) + ", " + hz (body[1]) + ", " + hz (body[2]));
        const auto here = picture.world.ground.at (a.position);
        fact (g, r, "Ground", here.strength < 0.03f || picture.ground <= 0 ? juce::String ("no character here") : "rings at " + hz (here.hz[0]) + ", " + hz (here.hz[1]) + ", " + hz (here.hz[2]) + ", " + juce::String (juce::roundToInt (100 * here.strength)) + "%");
        fact (g, r, "Bent by", picture.alive (v.listeningTo) ? picture.nameOf (v.listeningTo) + ", " + juce::String (juce::roundToInt (100 * juce::jlimit (0.0f, 1.0f, v.depth))) + "% close" : juce::String ("nobody near"));

        // ---- Life ----
        title (g, r, "LIFE", {});
        if (! a.you) fact (g, r, "Line", (a.parent > 0 ? "child of " + look::name (a.species, a.parent) + (a.otherParent > 0 ? " and " + look::name (a.species, a.otherParent) : juce::String()) + ", generation " + juce::String (a.generation + 1) : juce::String ("first of its line")));
        fact (g, r, "So far", juce::String (a.meals) + " meals, " + juce::String (a.kills) + " kills" + (a.you ? juce::String() : ", " + juce::String (a.children) + (a.children == 1 ? " child" : " children")));
        if (a.you) return; // your genes are your own business

        // ---- Genes ----
        title (g, r, "GENES", "mark: the average " + look::name (a.species));
        const auto mean = genes::means (picture)[(size_t) a.species];
        const float height = juce::jlimit (8.5f, 17.0f, r.getHeight() / 11.0f);
        for (size_t k = 0; k < rows.size(); ++k)
        {
            const float w = r.getWidth() / 3.0f;
            rows[k] = { r.getX() + w * (float) (k / 11), r.getY() + height * (float) (k % 11), w - 8.0f, height };
            bar (g, rows[k], genes::info()[k].name, a.dna[k], colour, mean[k], 72);
        }
    }

private:
    void choose (int agent, const Picture& p, const juce::String& words)
    {
        choose (agent, p);
        farewell = words;
    }

    juce::String throat (const Agent& a) const
    {
        const float share = swarmscape::Throat::share (a.dna[Agent::throat], picture.throat), tension = a.dna[Agent::tension];
        if (picture.throat <= 0) return "silent: Throat is at 0";
        if (share < 0.01f) return "none: it sings only what it has eaten";
        return juce::String (juce::roundToInt (100 * share)) + "% of its voice, " + (tension < 0.35f ? "frog-like" : tension > 0.65f ? "bird-like" : "between frog and bird")
             + ", " + juce::String (juce::roundToInt (swarmscape::Throat::pulseHz (a.dna[Agent::pulse]))) + " beats/s" + (swarmscape::Throat::secondShare (a.dna[Agent::second]) > 0.05f ? ", two voices" : "");
    }

    // In words: its strongest urge, what its voice is up to, and the weather it stands in.
    juce::String doing (const Agent& a, const Picture::Voice& v) const
    {
        const auto near = [&] (Agent::Relation r) { return picture.alive (a.closest[(size_t) r]) ? picture.nameOf (a.closest[(size_t) r]) : juce::String ("another"); };
        const int food = picture.world.foodTarget[(size_t) chosen];
        juce::String s;
        if (a.stage == Agent::cocoon) return "In its cocoon, " + juce::String (juce::roundToInt (100 * a.within)) + "% through: humming one frozen moment while its voice dissolves into its last meal.";
        if (a.stage == Agent::larva) s << "Larva, " << juce::roundToInt (100 * a.within) << "% through: only clicks yet. ";
        if (a.fused > 0.3f && a.flock >= 0) s << "Fused with " << a.flockSize - 1 << " others at " << juce::roundToInt (picture.flockHz[(size_t) a.flock]) << " Hz. ";
        if (picture.alive (a.feedingOn)) s << "Feeding on the voice of " << picture.nameOf (a.feedingOn) << ".";
        else if (a.you)
        {
            const int prey = a.closest[Agent::prey];
            s << (! picture.alive (prey) ? "Nobody you can eat is near. Drag yourself towards " + look::name ((a.species + 1) % 3) + "."
                  : a.fit (picture.world.agents[(size_t) prey]) < 0.2f ? picture.nameOf (prey) + " is near, but doesn't sing where you listen. Turn Your ear." : "Close to " + picture.nameOf (prey) + ", waiting for it to sing.");
            if (a.health < 30) s << " You are starving, and hard to hear.";
        }
        else switch (a.doing)
        {
            case Agent::flocking:   s << "Keeping with its flock of " << a.seen.kin + 1 << "."; break;
            case Agent::hunting_:   s << "Hunting " << near (Agent::prey) << (a.closeness[Agent::prey] > 0 ? "." : ", which it can hear but not see."); break;
            case Agent::searching:  s << "Searching where it last noticed prey."; break;
            case Agent::fleeing_:   s << "Running from " << near (Agent::predator) << "."; break;
            case Agent::foraging_:  s << "Hungry: going for " << sound (food) << "."; break;
            case Agent::wandering:  s << "Wandering."; break;
        }
        if (v.holding)        s << " Holding its call: its band is busy.";
        else if (a.note >= 0) s << " Singing.";
        if (a.bitten > 0.05f && a.you) s << " Something is eating your voice.";
        if (a.you) return s + (a.sky.fog > 0.05f ? " In fog: you hear less far." : "");
        const auto& sky = a.sky;
        juce::StringArray in;
        if (sky.wind > 0.05f) in.add ("wind: its grains scatter, and gusts tear at its voice");
        if (sky.rain > 0.05f) in.add ("rain: it sings around " + juce::String (juce::roundToInt (swarmscape::Hearing::centre (0) * std::exp2 (sky.rainBand / 2))) + " Hz and rings when a drop hits it");
        if (sky.cold > 0.05f) in.add ("cold: slower and lower");
        if (sky.fog > 0.05f)  in.add ("fog: it hears less far");
        if (! in.isEmpty()) s << " In " << in.joinIntoString (", ") << ".";
        return s;
    }

    juce::String sound (int which) const
    {
        const auto* u = picture.unit (which);
        return u == nullptr ? juce::String ("a sound now gone") : u->name.empty() ? juce::String ("a built-in sound") : juce::String (u->name) + (u->generation > 0 ? " (passed on " + juce::String (u->generation) + "x)" : juce::String());
    }

    static float duration (const swarmscape::Song& s)
    {
        float beats = 0;
        for (int i = 0; i < s.count; ++i) beats += s.notes[(size_t) i].gap;
        return juce::jmax (0.05f, beats * s.beat);
    }

    // Left to right is time, height is pitch, thickness is loudness, slope is glide.
    static void song (juce::Graphics& g, juce::Rectangle<float> r, const swarmscape::Song& s, float seconds, juce::Colour colour, int now, bool filled)
    {
        float t = 0;
        for (int i = 0; i < s.count; ++i)
        {
            const auto& n = s.notes[(size_t) i];
            const float gap = n.gap * s.beat, x = r.getX() + r.getWidth() * t / seconds, w = juce::jmax (4.0f, r.getWidth() * gap * (0.35f + 0.55f * n.length) / seconds);
            const auto y = [&] (float octave) { return r.getCentreY() - juce::jlimit (-1.0f, 1.0f, octave) * r.getHeight() * 0.5f; };
            juce::Path p;
            p.startNewSubPath (x, y (n.pitch));
            p.quadraticTo (x + w * 0.4f, y (n.pitch + 0.7f * n.bend), x + w, y (n.pitch + n.bend));
            const float thick = filled ? 2.0f + 5.0f * n.loud : 1.2f;
            g.setColour (i == now ? juce::Colours::white : colour);
            g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            t += gap;
        }
    }

    static void title (juce::Graphics& g, juce::Rectangle<float>& r, const juce::String& text, const juce::String& aside)
    {
        r.removeFromTop (5);
        const auto line = r.removeFromTop (17);
        g.setFont (SwarmLook::font (12.0f, true));
        g.setColour (look::dim);
        g.drawText (text, line, juce::Justification::centredLeft);
        g.setFont (SwarmLook::font (11.5f));
        g.drawText (aside, line, juce::Justification::centredRight);
    }

    static void fact (juce::Graphics& g, juce::Rectangle<float>& r, const juce::String& what, const juce::String& text)
    {
        auto line = r.removeFromTop (15);
        g.setFont (SwarmLook::font (12.5f));
        g.setColour (look::dim);
        g.drawText (what, line.removeFromLeft (68), juce::Justification::centredLeft);
        g.setColour (look::text);
        g.drawText (text, line, juce::Justification::centredLeft);
    }

    static void bar (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& what, float value, juce::Colour colour, float mark = -1, float label = 84)
    {
        g.setFont (SwarmLook::font (juce::jmin (12.0f, r.getHeight())));
        g.setColour (look::dim);
        g.drawText (what, r.removeFromLeft (label), juce::Justification::centredLeft);
        const auto track = r.withSizeKeepingCentre (r.getWidth(), 4);
        g.setColour (look::line);
        g.fillRoundedRectangle (track, 2);
        g.setColour (colour);
        g.fillRoundedRectangle (track.withWidth (juce::jmax (2.0f, track.getWidth() * juce::jlimit (0.0f, 1.0f, value))), 2);
        if (mark < 0) return;
        g.setColour (look::text);
        g.fillRect (track.getX() + track.getWidth() * mark - 0.75f, track.getY() - 3, 1.5f, 10.0f);
    }

    Picture picture;
    Agent last;
    int chosen = -1, id = 0;
    juce::String farewell;
    std::array<juce::Rectangle<float>, Agent::numGenes> rows;
    juce::TextButton solo { "Solo" };
};

//==============================================================================
// The three species side by side: how they are doing, and how the average of every gene has drifted. This is where evolution shows.
class SpeciesView : public juce::Component, public juce::SettableTooltipClient
{
public:
    // Keeps the whole history: when it is full, every second point goes and from then on it looks half as often.
    void add (const Picture& p)
    {
        picture = p;
        if (p.day < lastDay) { past.clear(); every = 1; } // another world
        else if (p.day - lastDay < every) return;
        lastDay = p.day;
        past.push_back (genes::means (p));
        if (past.size() < 400) return;
        for (size_t i = 0; i < past.size() / 2; ++i) past[i] = past[i * 2];
        past.resize (past.size() / 2);
        every *= 2;
    }

    juce::String getTooltip() override
    {
        const auto at = getMouseXYRelative().toFloat();
        for (size_t g = 0; g < rows.size(); ++g) if (rows[g].contains (at)) return genes::info()[g].tip;
        return {};
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (14, 6);
        g.setFont (SwarmLook::font (12.5f));
        for (int s = 0; s < 3; ++s)
        {
            int n = 0, eldest = 0, pairs = 0;
            double generation = 0, alike = 0;
            for (int i = s * World::perSpecies; i < (s + 1) * World::perSpecies; ++i)
            {
                if (! picture.alive (i)) continue;
                const auto& a = picture.world.agents[(size_t) i];
                ++n;
                generation += a.generation + 1;
                eldest = juce::jmax (eldest, a.generation + 1);
                for (int j = s * World::perSpecies; j < i; ++j)
                    if (picture.alive (j)) { alike += juce::jlimit (0.0f, 1.0f, 1.0f - a.song.distanceTo (picture.world.agents[(size_t) j].song)); ++pairs; }
            }
            auto line = r.removeFromTop (19);
            g.setColour (look::species[(size_t) s]);
            g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre ({ line.getX() + 5, line.getCentreY() }));
            line.removeFromLeft (16);
            g.setColour (look::text);
            g.drawText (look::name (s) + "  " + juce::String (n), line.removeFromLeft (84), juce::Justification::centredLeft);
            g.setColour (look::dim);
            g.drawText (n == 0 ? juce::String ("extinct for now") : "generation " + juce::String (juce::roundToInt (generation / n)) + (pairs > 0 ? ",  songs " + juce::String (juce::roundToInt (100 * alike / pairs)) + "% alike" : juce::String()), line, juce::Justification::centredLeft);
        }
        r.removeFromTop (8);
        g.setColour (look::dim);
        g.setFont (SwarmLook::font (11.5f));
        g.drawText ("Average genes, from the beginning of this world until now", r.removeFromTop (18), juce::Justification::centredLeft);

        const float height = r.getHeight() / (float) rows.size();
        for (size_t k = 0; k < rows.size(); ++k)
        {
            rows[k] = r.removeFromTop (height);
            auto row = rows[k].reduced (0, 1.5f);
            g.setFont (SwarmLook::font (12.0f));
            g.setColour (look::dim);
            g.drawText (genes::info()[k].name, row.removeFromLeft (90), juce::Justification::centredLeft);
            row.removeFromRight (5);
            g.setColour (look::raised.withAlpha (0.6f));
            g.fillRect (row);
            for (size_t s = 0; s < 3; ++s)
            {
                juce::Path path;
                bool drawing = false;
                juce::Point<float> at;
                for (size_t i = 0; i < past.size(); ++i)
                {
                    const float v = past[i][s][k];
                    if (v < 0) { drawing = false; continue; } // extinct
                    at = { row.getX() + row.getWidth() * (float) i / (float) juce::jmax<size_t> (1, past.size() - 1), row.getBottom() - row.getHeight() * v };
                    drawing ? path.lineTo (at) : path.startNewSubPath (at);
                    drawing = true;
                }
                g.setColour (look::species[s]);
                g.strokePath (path, juce::PathStrokeType (1.2f));
                if (drawing) g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre (at));
            }
        }
    }

private:
    Picture picture;
    std::vector<genes::Means> past;
    double lastDay = -1, every = 1;
    std::array<juce::Rectangle<float>, Agent::numGenes> rows;
};
