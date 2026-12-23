# Swarmscape

An ecosystem you listen to, successor to BoidGran and the 2023 Swarmscape. Called Auspex until December 2026.

Three species live on **each other's voices**. Each agent has an ear, a band it feeds in, and draws its energy from what its prey sings there. It takes
a real piece of that sound, digests it (stretching, folding or shattering it, as its genes say) and sings it on, until its own hunters bite it out again. Your recordings only seed the world; from there the
spectrum evolves by itself. Agents flock, breed, sing in dialects, dodge the ears that eat them, mark the ground they sing on, leave their sound when they die, and live through
seasons and weather.

Every agent is a grain stream computed sample by sample, with sub-sample timing and audio-rate modulation between agents.

**[How everything works](docs/HOW-IT-WORKS.md)**, with every knob, gene and file. For working on the code: [CLAUDE.md](CLAUDE.md).

## Your own sounds

It starts with the recordings in `sounds/Normals`, which are built into the app.

**Load sounds**, or drop a folder on the window. Recordings (mono or stereo, any rate; subfolders included) are cut into calls at silences and at
sudden changes, up to 256 calls. They are placed by similarity: neighbours sound alike, and as far as that allows, left to right is noisiness and bottom to top brightness.
Each species is born from one family of similar sounds, and brings foreign sounds into its own range by octaves. The old world plays until the new
one is ready, and the folder is loaded again next time. Your files are only read. Hover over a dot to see which recording it came from.

## Using it

- **Sound** starts it. **Listen** opens the microphone (use headphones). **Record** writes a WAV to `~/Music/Swarmscape`.
- Click an agent to see what it is doing and why, its song and its genes, and to hear it alone. The Species tab shows evolution, and
  Lineage follows its voice back, bite by bite, to a recording, playing every step.
- **Join** makes you one of them: your voice or instrument can be hunted, bitten and sung back. Drag yourself around, and use headphones.
- **Patches** set the knobs of the living world, at once or gliding. **Moments** bring back a whole world. Both are in the patch menu; Save makes either.

## Build and run (macOS)

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
open build/Swarmscape_artefacts/Release/Swarmscape.app
```

You need Xcode's command line tools, CMake, Ninja and [JUCE 8](https://github.com/juce-framework/JUCE).
JUCE is taken from `~/Downloads/Software/JUCE`; pass `-DJUCE_DIR=...` to use another checkout. Tests: `ctest --test-dir build -j 3`.

## Layout

- `core/`: the ecosystem, in plain C++ without JUCE. `agents/` the rules of life and weather, `sound/` the sounds and voices, `WorldEngine.h` both together.
- `app/`: the window (`Main.cpp`, `Views.h`, `Inspector.h`, `Look.h`), folders (`Habitat.h`), patches and moments, the microphone (`Gatherer.h`), recording.
- `sounds/`: the recordings it starts with, as FLAC.
- `tests/`: thirteen small programs. `app/MayLeonardMain.cpp` is the parked two-equation instrument.
