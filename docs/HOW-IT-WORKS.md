# How Swarmscape works

1. [In one minute](#1-in-one-minute) · 2. [Time](#2-time) · 3. [Sounds and the map](#3-sounds-and-the-map) · 4. [An agent](#4-an-agent) ·
5. [Feeding on voices](#5-feeding-on-voices) · 6. [Moving, breeding, dying](#6-moving-breeding-dying) · 7. [Songs](#7-songs) ·
8. [The voice, sample by sample](#8-the-voice-sample-by-sample) · 9. [Hearing and niches](#9-hearing-and-niches) · 10. [The dead](#10-the-dead) ·
11. [Weather](#11-weather) · 12. [The microphone](#12-the-microphone) · 13. [Every knob](#13-every-knob) · 14. [The window](#14-the-window) ·
15. [Patches, moments, files](#15-patches-moments-files) · 16. [Threads](#16-threads) · 17. [Tests](#17-tests) · 18. [Limits](#18-known-limits) · 19. [Ideas](#19-ideas-not-built) ·
20. [The ground remembers](#20-the-ground-remembers) · 21. [You as a creature](#21-you-as-a-creature) ·
22. [Lineage](#22-lineage) · 23. [Stomachs](#23-stomachs) · 24. [Throats](#24-throats) · 25. [Speakers](#25-speakers) ·
26. [Duets](#26-duets) · 27. [Fused flocks](#27-fused-flocks) · 28. [Growing up](#28-growing-up) · 29. [Rain and wind](#29-rain-and-wind)

## 1. In one minute

Three species share a round world: **Ochre** (low), **Moss** (middle) and **Heather** (high). Ochre feeds on Moss, Moss on Heather, Heather on Ochre.

```
recordings ──seed──> voices ──bitten by the next species──> digested ──sung on──> bitten again ──> ...
                       ^                                                              |
                       └──────────────── children inherit what was digested <─────────┘
```

They do not eat symbols of sound but sound: an agent has an **ear**, a band it feeds in, and lives on the energy its prey sings there. It also takes
a piece of that audio, filtered by its ear, and starts to sing it. Its own species' hunters then bite that. The prey tries to sing where it isn't
being eaten. So the spectrum is the territory, and it evolves without anyone steering it.

Everything heard is agents, plus the room they sing in. Everything an agent does comes from its genes, its neighbours, the season and the weather.

## 2. Time

- The world ticks every **0.01 world seconds**. One world second is a "day"; a year is 360 days.
- *World speed* is world seconds per real second, 0.1 to 400. The audio clock drives it, and a call is placed at its exact fraction of a sample, so
  the world has no block size. Above about 50x calls come so fast that they are tones, and at 400x a year lasts 0.9 s.
- To save work, an agent looks around every 4 ticks (8 above 100x) and looks for food every 16. Moving, eating and singing happen every tick.

## 3. Sounds and the map

The app starts with the 18 recordings in `sounds/Normals`, which the build copies into the app (`starterSounds` in `app/Habitat.h`). After that it opens the last folder you
loaded, or these again if that folder is gone. Moments made with them say `starter:Normals` instead of a path, so they open on another computer too.

`core/sound/Corpus.h`, `Timbre.h`, `SoundBank.h`

A folder of recordings (up to 10 minutes each, 30 in all, mixed to mono at 48 kHz) is cut at silences and sudden changes into up to 256 calls. No
recording supplies more than about a quarter, unless there are few. Each call is described by MFCCs, noisiness, spectral width, roughness, height and
movement. A small UMAP lays them out in a sphere (left to right roughly tone to noise, bottom to top dark to bright), and
clustering splits them into three **families**. The lowest family belongs to Ochre, then Moss, then Heather. A species' **niche** is its family's
typical frequency.

A sound from another family, or one that has been through another's voice, is moved into the singer's range by whole octaves. Each sound also exists in band-limited lower octaves
(`SoundUnit::halves`), so fast playback doesn't alias.

Places in the world's list of sounds (`SoundSet`):

| Places | What |
|---|---|
| 0–255 | recordings, or the built-in synthetic sounds |
| 256–279 | caught by the microphone (24) |
| 280–319 | left by the dead (40) |
| 320–639 | pieces bitten out of voices (320); each belongs to its eater and is not on the map |

When a group is full, the oldest sound nobody is singing or digesting makes room.

## 4. An agent

`core/agents/World.h`

Up to 48 per species. State: position, velocity, health (100 is full, up to 130), age and lifespan (90–240 days), a song, a **sound** it sings, a
**meal** it is digesting and how far, its **tune** (octaves it has moved to be heard), and a family record: number, parent, generation, children, meals, kills.

**33 genes**, each 0 to 1. A child's are its parent's ± 0.1.

| Gene | Effect |
|---|---|
| Speed | top speed; costs hunger |
| Cohesion, Separation, Alignment | flocking |
| Hunting, Fleeing, Foraging | strength of those urges |
| Pitch | place in the species' range |
| Calling | how often it sings |
| Grain size, Grain rate | relative to the knobs, half to double |
| Listens to | nearest, kin, prey or predator, when *listening to* is "By genes" |
| Feels pitch, position, onsets, level | depth of each modulation, as far as *Genes* is up |
| Likes: noise, height, depth; Pickiness | taste: a favourite place on the map, and how much it matters |
| Body size, shape, ring | three resonances (section 8) |
| **Ear** | the band it feeds in, 90 Hz to 16 kHz |
| **Ear width** | narrow: more from what fits. Wide: more voices fit |
| **Stretch, Fold, Shatter** | what it does to what it bites off (section 23) |
| **Throat, Pulse, Tension, Second** | the voice it makes itself (section 24) |
| **Youth** | how long it stays a larva and a cocoon (section 28) |

The first agents of a line have random genes, except that the ear starts near where the prey's family sings.

## 5. Feeding on voices

This is the heart of the piece. All of it scales with *Diet* (1 in the app). Constants are in `World::live`.

1. **Finding.** Of the prey within sight or hearing, one that suits the ear counts as nearer.
2. **Fit.** `exp(-((ear band - prey's band) / (1.2 + 3 x width))^2) x (1.25 - 0.5 x width)`.
3. **Feeding.** Within 0.6 of the sight range, strength = how loudly the prey is singing now x fit x closeness. A silent prey feeds nobody. Health
   flows at up to 40 a day; the eater gains 2.5 times what the prey loses.
4. **The bite is heard.** The eaten band is cut out of the prey's voice while it is being fed on, and closes again over about 1.5 days.
5. **The prey dodges.** It moves its pitch away from the eater's ear, which children inherit as part of `tune`.
6. **The mouthful.** For every 4 units of health taken (or on a kill), the last 0.7 s of the prey's actual output is copied, filtered with the eater's
   ear (80% the band, 20% the whole, so it stays recognisable), changed by the eater's stomach (section 23), levelled,
   placed on the timbre map, and given to the eater as a meal.
7. **Digestion.** Each mouthful replaces *Digestion* (35%) of the voice; meanwhile grains come from both sounds in proportion. When another meal
   arrives first, the half-digested one is kept with that probability.
8. **Passing on.** Children inherit the digested sound. Each sound counts how often it has been passed on (`generation`), which the inspector shows.

Only one mouthful at a time can be copied, at most one every 40 ms, so in fast worlds many are not. The energy is transferred regardless.

**Where energy enters.** Light: every agent below 90 health gains up to 0.5 a day x *Food* x season, shared between the members of its species. It keeps
them alive but not above 100, which breeding needs. Recordings that were ripe when the world began are eaten once and don't grow back at Diet 1.

**What to expect** (four test worlds, 500 days each): about 15 alive per species with room for 32, one species missing 3% of the time, 78% of agents
singing something bitten out of another, voices up to 7 bites deep, and ears fitting their prey 2.4 times better than by chance.

**Diet 0** is the older ecology: ripe recordings grow back by season, are eaten by touch, and prey is killed by touch. Values between mix the two.

## 6. Moving, breeding, dying

Each urge asks for a direction; genes, knobs and hunger weigh them: flock (cohesion, alignment, separation), hunt, search where prey was last
noticed (2.5 days), flee, forage, wander. Wind pushes on top.

- **Breeding**: over 10 days old and over 100 health, a chance of 0.25 a day, less if it isn't heard clearly (*Find a gap*) and, with *Hunt by ear*, if its
  kin haven't heard it. The child takes half the parent's health. A few children (2% at Diet 1, 20% at 0) draw a fresh recording.
- **Dying**: starved, hunted, or old. **Species return**: a species that is gone comes back after 30 days with a few newcomers.
- **Hunt by ear**: at 0 prey is seen. Turned up, callers are found from up to three times as far, the silent from less.
- Sight shrinks as *Agents* rises, so a fuller world is not a more deadly one.

## 7. Songs

A song is 2–6 notes; each has a gap, pitch, bend, length and loudness, over a beat of its own. *Song* fades from single calls to whole phrases.
Neighbours of a kind pull their calls together (*Sync*). After singing, an agent may move one note halfway to its nearest kin's, with small
mistakes, so groups drift into **dialects**. Children inherit the song.

## 8. The voice, sample by sample

`core/WorldEngine.h`, `core/sound/GrainVoice.h`, `Body.h`, `Place.h`

`grains, mixed with the throat (section 24) → level modulation → body → bite → ground → memory → air → gain and pan → mix; far agents also → the place`

- **Grains.** Onset, length, window and reading position are fractional; reading is interpolated. Weak agents have longer, wandering grains; age moves
  the reading point through the sound. Overlap is shared: about 100 grains in all.
- **Modulation.** Each sample, an agent hears the previous sample of one other agent, which bends its pitch, position, grain rate and loudness, as strongly as
  that agent is close. Everyone uses the same previous sample, so the order doesn't matter.
- **Body.** Three resonances. The lowest is `0.8 x niche x 2^(1.6 (0.5 - size))`; the others are 1.5–3.2 and 2.7–5.3 times that, by shape.
- **Memory.** The last 1.4 s of every agent, for mouthfuls and remains (about 37 MB in all).
- **Air and place.** Far agents (depth on the map, or fog) lose treble and send more into one shared reverb.
- **Loudness** is evened out by pitch, by the number of agents and by world speed; `tanh` at the very end.

## 9. Hearing and niches

`core/sound/Hearing.h`

Sixteen half-octave bands from 90 Hz listen to the whole mix, reverb included. While silent, an agent measures how crowded its own band is.
*Find a gap* moves its pitch to the quieter side, up to 1.5 octaves. *Give way* holds a call back up to 0.8 days while the band is busy.
**Clarity** (how free its band has been) decides how many young it has. With feeding on top, an agent wants a band that is free of rivals *and* of ears.

However hard they look for a gap, voices stay between about 60 Hz and 12 kHz, where they can be heard.

## 10. The dead

With the chance set by *Remains*, an agent that dies leaves the last 1.4 s of its song where it fell: a small star, and food for anyone.
Uneaten, it goes after 120 days. Remains are sounds like any other, so they are sung again, and bitten again.

## 11. Weather

`core/agents/Weather.h`. Up to four fronts drift across; each comes up and dies down. Rain and wind can be heard: section 29. Cold and fog make no sound themselves.

| | Effect on those inside | Likely in |
|---|---|---|
| Wind | pushes them, scatters grains and pitch | autumn |
| Rain | fills a band about two octaves wide: they sing above or below it | spring |
| Cold | slower movement, calls and songs; voices up to 0.4 octaves lower | winter |
| Fog | sight and hearing halved; they sound further away | autumn |

*Weather* is how strongly it is felt, *Change* how often fronts come and how fast they move.

## 12. The microphone

**Listen** opens the input. Calls that rise 12 dB above the room are cut out, placed beside similar sounds, and become food (shown with a ring). Use
headphones, or the world also hears itself. Sounds from the room stay in memory: neither they nor anything bitten out of a voice made of them is saved in
a moment (`fromRoom`). A **recording** you make does contain them, as agents sing them.

## 13. Every knob

| Knob | What it does |
|---|---|
| World speed | world seconds per second, 0.1–400 |
| Agents | most agents alive, 12–144 |
| Food | light, and how fast recordings grow back (Diet below 1) |
| Hunger | how fast health drains |
| Predation | how hard they hunt, and how fast they feed |
| Flocking | cohesion, alignment and separation together |
| Sync | how strongly kin pull their calls together |
| Digestion | how much of a voice one meal replaces |
| Transform | how strongly stomachs change it: section 23 |
| Stages | how long the young take to grow up: section 28 |
| Duets | pairs that sing in turns: section 26 |
| Taste | how much picky agents gain by eating what they like on the map |
| Hunt by ear | from seeing prey to hearing it |
| Diet | from eating recordings (0) to living on each other's voices (1) |
| Remains | how often the dead leave their sound |
| Find a gap, Give way | section 9 |
| Space, Decay | how much of the place is heard; how long it rings |
| Ground, Memory | section 20 |
| Your ear, Hear you | section 21 |
| Size, Rate, Irregular, Shape | grains: ms, per second, steady to random, percussive to reversed |
| Level | output only |
| Song, Body | phrases; resonances |
| Fuse | flocks that sing as one tone: section 27 |
| Throat | how much agents sing with throats of their own: section 24 |
| listening to; > Pitch, > Position, > Onsets, > Level | who modulates whom, and how deeply |
| Genes | from everyone feeling the modulation alike to each as its genes say |
| Weather, Change | section 11 |
| Its sound | how loud rain and wind are: section 29 |

Double-click a knob to put it back.

## 14. The window

- **The world.** Soft glows are families of sounds, dots the recordings (bright when they can be eaten). An agent's body is its species (Ochre has a broad head and a
  tail, Moss is a leaf, Heather has swept wings), points where it swims and brightens as it sings; its core is the family of its voice, blending as it digests. Swells
  of light are calls; thin white lines show who modulates whom; **a stream with sparks running along it is one agent feeding on another's voice**: it leaves in the
  colour of the prey and arrives in the eater's. A curved thread joins a pair. A shared glow with a pitch is a fused flock. Small round ones are larvae, closed ovals cocoons. Coloured patches with a name are weather. The wide
  soft glow is what the ground remembers: red low, green middle, blue high. Hover over it for the frequencies. You have a white outline.
  The bodies are drawn in `app/Creature.h`. The background is painted only every tenth picture and kept.
- **Spectrum.** Each species' sound in its colour, with the agents beside it at the pitch where they sing.
- **Agent.** Click an agent. What it is doing and why; its song beside its nearest kin's; what it sings, digests and was born with; where it eats and where it
  is being eaten; body, modulator, family line; all genes against the species' average. **Solo** lets you hear it alone; the world goes on as before.
- **Lineage.** The chosen agent's voice traced back to its recording (section 22).
- **Species.** Numbers, generation, how alike the songs are, and every gene's average since the world began.
- **The river** below shows the populations over time.

## 15. Patches, moments, files

- A **patch** is the knobs, without Level, Your ear and Hear you, which belong to you and your room. It loads into the living world and can glide there over 0, 2, 8 or 30 s; a knob you hold leaves the
  glide. `*` means changed. Sixteen starters are built in. They were chosen by reasoning, not by ear. Yours are in `~/Music/Swarmscape/Patches/*.swarmpatch`.
- A **moment** is the knobs and the exact world: agents (not you), genes, songs, weather, the ground, random state, the folder of sounds, and the audio of remains and mouthfuls in use.
  `~/Music/Swarmscape/*.swarmscape`, usually a few MB. If the folder of sounds has changed, you get the knobs and a new world. Old
  `.auspex` moments open too; knobs they don't know are set so that they sound as they did.
- **Record** writes a 24-bit WAV (stereo, or a channel per speaker) to `~/Music/Swarmscape`, with a moment of when it began.

All are readable JSON, except the audio inside.

## 16. Threads

| Thread | Does | Talks through |
|---|---|---|
| Audio | world and voices; allocates nothing | `Latest<Picture>` out; atomics and `arriving` in |
| Message | window, knobs, files chosen | |
| Loader | folder to `Habitat` (sounds + engine), then a crossfade | `arriving` |
| Gatherer | microphone calls, mouthfuls, remains: resample, filter, digest, level, place | `waitingRelic()` out of the engine, `offer()` into it |
| Recorder | writes the WAV | JUCE's threaded writer |

`Habitat` owns gathered sounds and frees one only 300 pictures after the world stopped using it, so no grain can still be reading it.

## 17. Tests

| Test | Checks |
|---|---|
| core | the parked equations |
| world | balance, inheritance, seasons, replay (Diet 0) |
| grain | sub-sample accuracy, limits, CPU |
| corpus | cutting, families, placing |
| niche | finding gaps, giving way, modulation, saved moments |
| voice | clean pitch, songs, bodies, the place |
| you | the ground's memory and colour; your voice, being eaten, hunger, dying and returning, kin learning from you |
| stomach | stretching, folding, shattering, and that voices thin out less with them |
| throat | pulses, purity, exact starts, borrowed rhythm, CPU, and six worlds with and without |
| ring | four and eight speakers: placing, loudness, no jumps, the same world as in stereo, CPU |
| elements | drops between samples, drizzle and downpour, struck bodies, gusts that move and tear, silence at 0 |
| company | pairs taking turns, children of two, fused tones, larvae and cocoons, replay |
| life | weather, remains, **feeding on voices**, solo, family records, replay |

`Swarmscape --snapshot file.png [folder]` checks the app itself: patches, moments, recording, the microphone path, and a picture of each tab.

## 18. Known limits

- Everything at maximum at 400x needs 61-73% of one M1 Pro core with 96 agents and 93-104% with 144, over the test's 60% limit.
- A mouthful reaches its eater a few milliseconds of real time later. In very fast worlds that is several days, and only some are copied.
- A saved world continues exactly only in the engine; in the app, when mouthfuls arrive depends on the computer.
- With *Transform* at 0, voices become narrow and resonant after many bites. Up, they stay broader but lose resemblance to the recording.
- Four or eight speakers in one flat circle only, and no headphone version of it. Nobody has tuned the starter patches by ear yet.

## 19. Ideas, not built

MIDI and knob automation; speakers above you, or in other shapes; ESP32-S3 speakers that each carry a part of the world; the May-Leonard equations as climate (parked).

**Spectral stomachs.** Mouthfuls are processed on the Gatherer thread before anyone sings them, so FFT work fits there without touching the
sub-sample timing of live voices. As genes, like stretch, fold and shatter:

- *Cross-breeding*: the eater's spectral envelope filled with the prey's fine detail.
- *Partial eating*: the strongest partials are bitten out, and the prey keeps the hollowed rest.
- *Tone and noise*: one sound split into two kinds of food.
- *Freeze and blur*: partials smeared through time, smoother than Stretch.
- *Inharmonic warping*: partials pushed apart or together, towards bells and metal.

**Spectral ecology.** *Camouflage*: prey shape their spectrum like the background, and ears evolve to find them. *Consonance*: agents whose partials fit drift
together, so harmony can emerge. *Fossils*: the ground keeps whole spectra instead of three resonances. *Swarm as spectrum*: each agent is one partial of its flock.

**Others.** Mimics and parasites; symbiosis between species; nests built from collected sounds; slow arcs that give a world a shape over an hour; a catcher that saves
rare moments; breeding by ear, where marked voices have more young; OSC out to other instruments.

## 20. The ground remembers

`core/agents/Ground.h`

The map is a grid of 16 x 16 places, each with the 16 bands of hearing. Every note adds to the band it was sung in where it was sung, by its
loudness; every bite adds to the band that was eaten. Once a day it all fades (*Memory*: days until about a third is left) and 1% bleeds into the
neighbouring places, so territories have soft borders and drift.

A place's **resonance** is its three strongest bands. Its **strength** grows with how much was sung there (half at 30 loud notes) and with how clearly
some bands stand out: ground where everything has been sung has no character.

An agent's voice goes through those three resonances where it stands, as far as *Ground* is up, at about the same loudness, gliding as it walks. This
comes *before* its voice is remembered, so mouthfuls and remains carry the colour of the place they were taken, and leave it elsewhere.

The ground doesn't need the agents: it stays when a species dies out, and newcomers sing in its colour. It is saved in moments. Only the voices are
affected; agents don't choose where to go by it.

## 21. You as a creature

`World::play`, `core/sound/YourVoice.h`, `WorldEngine::renderYou`

**Join** opens the input (choose the device in Audio setup: a microphone or an instrument, first channel) and gives you a body in one of the species.
Listen is separate: it turns the room's sounds into food, Join turns you into somebody. Both can be on.

- **Moving.** Drag yourself, or double-click where you want to be. You walk there at your own pace, faster in a faster world.
- **Your voice** is levelled automatically and gated against the noise of the room. The engine follows how loud you are, your strongest band, and when notes begin.
- **Others hear you.** You take up a niche, bend whoever listens to you at audio rate, mark the ground, and draw your kin's calls into your rhythm. Your phrases
  (two to six notes, ended by a pause of 1.2 world seconds) can be learned by your kin.
- **Eating.** Like everyone: the prey must be near, singing, and in your ear's band (*Your ear*, set to your prey's niche when you join). What you bite off
  sounds along, as grains, whenever you do.
- **Being eaten.** Hunters can live on you. The band they eat is hollowed out of your voice, and the piece is digested and sung back by them.
- **Hunger.** You get no light, so without prey 100 health lasts about 100 world seconds. The hungry are quieter. If you die, you return after 10 days.
- **Hear you** puts your own voice in the speakers. It starts at 0 each time you join, because with a microphone near speakers it would howl.

Pieces of you are marked like everything from the microphone: they are never saved in a moment, though a recording you make contains them as they are sung.
In fast worlds you live and starve fast too; 1x to 4x is playable.

## 22. Lineage

`app/Ancestry.h`, `app/Lineage.h`, `app/Player.h`

Every piece bitten out of a voice, and every sound left by the dead, remembers what its singer was singing at that moment. Following those links back always
ends at a beginning: a recording, a microphone catch, or you.

The **Lineage** tab shows the line of the agent you clicked, newest first: who bit it out of whom, on which day, in which band, what their stomach did to it, how much of it came from the singer's throat, with the spectrum of each
step (90 Hz to 16 kHz). Click a step to hear it. **Play the line** starts at the recording and plays every step up to now, with the world turned down; it
works with Sound off, and recordings don't contain it.

- An agent digesting something sings two sounds. The line follows the one it sings most, here and at every bite before.
- You hear the pieces themselves, as they were bitten: before the next singer's octave shift, body and grains. The next step contains those.
- Only steps that lead to a sound still in the world are kept. If their audio passes 150 MB, the oldest is dropped and its row turns grey; its story stays.
- A moment stores the steps, but not their audio, to stay small. Pieces of you, and of the room, are not in moments at all.

## 23. Stomachs

`core/sound/Stomach.h`

A mouthful is first filtered by the eater's ear, then changed by its stomach, in this order:

- **Stretch**: up to three times as long at the same pitch, each moment smeared over its surroundings. Attacks become textures.
- **Fold**: the loud parts fold back on themselves and grow overtones (worked out at four times the sample rate, so nothing aliases).
- **Shatter**: broken into splinters of 2 to 25 ms, scattered up to 0.12 s from where they were, some moved by octaves and fifths, with gaps.

Three genes set how much of each, times *Transform*. A gene below 0.25 does nothing, so a line can lose an ability. The first agents have random
stomachs and children inherit them with small changes.

**These are genes and not traits of a species on purpose.** Each species is tied to a range of the spectrum, so a fixed stomach per species would process each range
the same way for ever. This way any species can come to digest in any way, and two groups of one species can differ. Nothing rewards a stomach directly: it matters
through how clearly its owner is heard and how well it fits the ears of those who hunt it. How strong that pressure is has not been measured.

In three test worlds, voices passed on three times or more filled 4.8 of the 16 bands when only filtered and 6.9 with *Transform* at 1.
Digesting takes about 7 ms per mouthful, on the Gatherer thread.

## 24. Throats

`core/sound/Throat.h`; `Gesture` in `core/sound/SoundBank.h`

Eating only passes sound on. A throat adds new sound: a synthesised membrane that an agent sings with instead of, or mixed with, its grains. One model covers
frogs, birds and everything between them.

| Gene | Low | High |
|---|---|---|
| Throat | below 0.25: none | all of its voice, as far as the *Throat* knob is up |
| Pulse | 6 beats a second | 192 |
| Tension | loose, frog-like: four partials, each beat opens and closes the **loudness** | tight, bird-like: nearly pure, each beat bends the **pitch** |
| Second | below 0.25: one voice | a second one, louder and up to three quarters of an octave higher |

- **It sings what the agent would sing anyway**: its pitch, song, calls and body are the same, so hearing, niches, hunting and being eaten work unchanged.
- **What it ate moves it.** Every sound carries a `Gesture`: its loudness and brightness over time, in 48 steps. The throat follows that of the sound it sings, or
  of its meal, by chance as far as that is digested. A frog that ate a raven croaks in the raven's rhythm. Phrases start the gesture again.
- **Audio rate.** Notes begin between samples. The agent it listens to bends its pitch, moves its membrane in time, and pushes its beats and loudness, sample by
  sample, with the same knobs as the grains. *Irregular* makes the beats uneven. Partials are left out before they could alias.
- **It costs energy**, up to a quarter more hunger, whether it sings or not.
- Not tied to species: a frog can evolve in the high species and a bird in the low one.
- You have no throat of this kind. You brought your own.
- In Lineage, "30% throat" is how much of a piece its singer made itself. The line back to a recording follows the rest.

## 25. Speakers

`core/sound/Ring.h`; the *Stereo / Quad / Octo* button

You sit in the middle of the map, facing its top. Quad puts speakers at 45, 135, 225 and 315 degrees; Octo at 22.5 and every 45 from there, so both have
a front pair and no centre speaker.

- **Placing.** An agent sounds from the two speakers nearest its direction, at constant power. Within about a third of the way to the edge it opens up, until right at the
  centre it comes from everywhere, so nothing jumps as it passes you. The movement is worked out sample by sample, and in fast worlds is audio-rate too.
- **Near and far** (depth on the map) are the same as in stereo: loudness, treble, reverb. The reverb comes from all speakers, each with delay lines of its own.
- **The world doesn't notice.** Agents hear the same mix whatever you listen on, so a moment develops alike in stereo and in the round.
- **Numbering.** Clockwise from the front left, or in left and right pairs from front to back. The map shows each speaker with the number of its output, glowing with what
  it plays. **Play noise from each speaker in turn** checks the wiring; it goes clockwise from the front left, and works with Sound off.
- Outputs are the first ones of the device, or those chosen in *Audio setup*. With too few you hear the stereo mix.
- **Recordings** have one channel per speaker, numbered like the outputs, **even if the device has only two**. The layout can't change while recording.
- In Lineage, single pieces play from the front pair.
- The layout belongs to your room: it is remembered by the app and not stored in patches or moments.

## 26. Duets

`core/agents/World.h`

Two grown agents of a kind that are near each other pair up: sooner with *Duets* up, and the more alike their songs are.

- **In turns.** One leads. When its phrase ends the other answers, one beat later; after the answer comes a pause, and the leader begins again. The moment is exact to
  a fraction of a sample, like any call. *Sync* doesn't pull on pairs. With *Give way* up, a busy band can still hold a phrase back.
- They learn from each other instead of from the nearest neighbour, and keep some distance: near enough to answer, far enough to be two voices.
- **Children** get each block of genes (movement, voice, listening, taste, body, ear, stomach, throat, youth) whole from one parent or the other, then small
  changes. Their song is one parent's with every second note from the other. The mate pays part of the energy.
- Pairs have young more readily and singles less, as far as the knob is up.
- **When one dies**, the other goes on singing for 25 days and leaves a gap as long as the last answer it heard.
- You can't be anyone's mate.

## 27. Fused flocks

`World::gather`; `tuneFlocks`, `makeFused` in `core/WorldEngine.h`

Grown agents of a kind who stand close together, directly or through others, are a flock. From four on they begin to fuse, fully at seven if *Fuse* is at 0.5 or more.
*Fuse* also sets how close is close.

- **One pulse.** The flock has one clock. The more it has fused, the more of its members' grains fall on that clock and the fewer on their own. A steady pulse is heard as
  a **pitch**: from 45, 90 or 180 Hz up to an octave higher for the low, middle and high species, lower for a big flock, and up or down with where the leader has moved to be heard. While the leader (the lowest place in the flock) calls, it follows the leader's melody.
- **The sound is the colour.** Each grain is under two periods long and always reads the same place in its singer's sound, so the pulse gives the pitch and the sounds the vowel.
- **The shape is the colour too.** Each member comes up to a fifth of a period early or late, by where it stands from the middle. The delays are fractions of a sample and glide as
  it moves, so a flock that turns or stretches sweeps its own spectrum, and its loudness too.
- It holds the tone between calls, more softly, and swells when members call. Throats step back. Hunters hear it.
- *> Onsets* pushes the common pulse through the leader, at audio rate.
- When it scatters, the grains fall back to their own time over a day or so.
- In test worlds at the starting setting, about one agent in seven was fused on average, and up to one in three in some worlds.

## 28. Growing up

With *Stages* up, whoever is born goes through three lives. At 1 a larva takes 8 to 24 days and a cocoon 4 to 10, by its *Youth* gene; at lower settings less.
Newcomers (a new world, or a species that returns) arrive grown.

- **Larva**: only clicks, one at a time, made of grains a twelfth as long. Slower, quieter, no throat, no young.
- **Cocoon**: keeps still, eats nothing, needs little. It hums one frozen moment of its sound, in long overlapping grains, which dissolves into what it last ate.
- **Adult**: comes out with that voice, a throat if it has one, and calls at once.

## 29. Rain and wind

`core/sound/Elements.h`; `land` and the gust part of `render` in `core/WorldEngine.h`

Synthesized: no recordings. *Its sound* sets how loud both are and how hard they act on voices (fully from 0.5 up). At 0 the weather is as silent as it used to be.

**Rain** is single drops. The time between them is random and ends anywhere between two samples; each starts at that exact fraction.
- About 7 a second at 0.03, 320 at 0.3, 2500 at 1, for each front, times how strongly the weather is felt (*Weather* times the front's strength).
- Each falls somewhere inside the front and sounds from there, on two speakers or eight. A few are big, most are small.
- Just over half are splashes at 3 to 10 kHz. Most others are ticks around **the band that rain fills for the agents** (section 11), so what they sing around is
  what you hear. One in ten closes over a bubble whose pitch rises: *plink*.
- In a downpour a hiss comes in behind the near drops. At most 96 drops ring at once.
- **A drop that lands within 0.07 of an agent rings its body** at its own three resonances. That is part of its voice from then on: neighbours are bent by it, hunters
  bite it out, and it passes round the ring. The *Body ring* gene sets how long it rings.

**Wind** is up to four gusts. Each comes in on the side the wind blows from and crosses the whole map in about 2 to 8 seconds, so you hear it pass.
- It is filtered noise: a low rush and a narrower whistle, both rising as it blows harder. It never blows evenly.
- **It tears the voices it passes**: pitch up to about an octave, grain timing up to two octaves and loudness flutter together, about 14 times a second and computed every sample.

The agents hear rain and wind along with everything else, so *Find a gap* and *Give way* react to them. They have random numbers of their own: with the knob at 0 a world goes exactly as it
did before they existed. While one agent is heard alone the weather is silent, but still acts on it.

On the map, small rings are drops that have just fallen (in heavy rain only some of them) and pale moving lights are gusts.
