# Swarmscape

An ecosystem you listen to: three species of agents live on each other's voices, and every agent is a grain stream. C++17, JUCE 8 for the app only.
It was called Auspex until December 2026; the folder on disk still is, and the GitHub repository is `Swarmscape3`.
**Read [docs/HOW-IT-WORKS.md](docs/HOW-IT-WORKS.md) before changing behaviour**, and update it in the same change.

## The idea that must not get lost

**The niches eat each other.** Species *s* feeds on the sounding voice of species *(s + 1) % 3*, in the band its ear is tuned to. The mouthful is real
audio out of the prey's own output. The eater digests it and sings it on, so material passes round the ring and the spectrum evolves (compare Alice
Eldridge's Filterscape). Recordings only seed the world. *Diet* at 0 is the older ecology, where agents eat recordings.
What matters most to the artist is **audio-rate, sub-sample granulation and modulation**: never quantise onsets, windows, read positions or
modulation to blocks or ticks.

## Build and test

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release     # JUCE from ~/Downloads/Software/JUCE, or -DJUCE_DIR=...
cmake --build build -j 6
ctest --test-dir build -j 4 --output-on-failure        # core, grain, throat, ring and elements run on their own: they measure CPU time
Swarmscape.app/Contents/MacOS/Swarmscape --snapshot /tmp/shot.png [folder of sounds]
```

- A single test needs no CMake: `clang++ -std=c++17 -O3 -Wall -Wextra tests/life_test.cpp -o /tmp/life && /tmp/life`.
- `--snapshot` opens no audio device. It writes `shot0..5.png` (three tabs, you, Lineage, and a storm), and checks lineage, patches, moments, recording, the microphone, joining in and eight speakers.
  Look at the pictures after any change to the interface.
- **Known failure:** `grain` allows 60% of a core, and its two deliberate worst cases (everything at maximum at 400x) go over: 61-73% with 96
  agents and 93-104% with 144, depending on what else the Mac is doing. Normal use is about 9%. Don't raise the limit to hide it.

## Rules

- **Never build over a running app bundle**: macOS may kill the running copy. Build in a scratch folder, then copy.
- `core/` has **no JUCE** and allocates nothing while running (it should run on an ESP32-S3 later). The app hands it finished `SoundUnit`s.
- Every sound the app makes gets a `uid` from `Habitat::remember`; the engine reports the parent in `Relic::parent`. A sound without one breaks the Lineage tab.
- Don't tie a way of processing sound to a species: species are tied to ranges, so it would fix each range's sound. Use genes.
- The ring of speakers is an extra output. Nothing the agents hear may depend on it (`ring_test` checks that worlds are identical).
- `Agent::mate` and `Agent::flock` are places in the world and can be reused by someone else: check `isMate` before trusting `mate`.
- `World::live` is for agents, `World::play` for the person who joined (`Agent::you`). You are never saved, never breed, and don't count when deciding whether a
  species is extinct.
- Audio thread: no locks, files, allocation or printing. Threads talk through `Latest<Picture>`, `offer()` and `waitingRelic()` only.
- Genes, saved fields and `Counters` are **only added at the end**: saved worlds store them by position.
- A new knob needs: `add (...)` in `MainComponent`, its line in `readParams()`, room in `resized()`, a neutral value in `apply()` for moments
  from before it existed, and a line in the docs.
- **Nothing from the microphone is written to disk by itself.** `SoundUnit::fromRoom` follows a sound through every bite and death; `capture()` skips it.
- The user's recordings are only ever read.
- Interface: dark, soft glows, no line or noise patterns in the background, no stock JUCE looks. Colours are in `app/Common.h`, drawing in `app/Look.h`.
- Style: spaces before parentheses, comments that say why, plain words in tooltips. Compile without warnings.
- After tuning the ecology, run many seeds for a long time. One world proves nothing: species rise and fall.
- Nobody but a person can judge the sound. Say when something has not been listened to.
- `Engine.h` and `dynamics/MayLeonard.h` are parked. Leave them until asked.
