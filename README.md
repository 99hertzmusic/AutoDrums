# AutoDrums

AutoDrums is a JUCE-based house and speed-garage drum generator/sampler plugin.

Current plugin features:

- AU, VST3, and standalone targets.
- Host-synced 16-step house and speed-garage patterns.
- Swing, density, variation, fallback BPM, and output controls.
- Four drum lanes: kick, snare, clap, and hat.
- Synthetic fallback drum voices.
- WAV/AIFF sample loading by file picker or drag/drop onto the selected lane.

Build:

```sh
cmake -S . -B build
cmake --build build --config Release
```

The first configure downloads JUCE through CMake FetchContent.

The original `drum-pattern-generator.py` is still useful as a quick offline WAV loop renderer.
