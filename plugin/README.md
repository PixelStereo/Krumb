# KRUMB as a plugin

The KRUMB sound engine, and nothing else, as a stereo instrument, in VST3 and, on macOS, Audio Unit. It is built with [JUCE](https://github.com/juce-framework/JUCE) (used under the AGPLv3) and does not need Qt.

## Build

```bash
git submodule update --init --recursive
cmake -S plugin -B build-plugin -DCMAKE_BUILD_TYPE=Release
cmake --build build-plugin --parallel
ctest --test-dir build-plugin --output-on-failure
```

The plugins are in `build-plugin/KrumbPlugin_artefacts/Release/`. Copy them where your DAW looks, on macOS:

- `VST3/Krumb.vst3` to `~/Library/Audio/Plug-Ins/VST3/`
- `AU/Krumb.component` to `~/Library/Audio/Plug-Ins/Components/`

macOS is where the plugin has been built and tested. Windows and Linux have not been tried.

## Play

Open or drop a sound, or a folder of sounds. MIDI notes play it, and every control can be automated; **All settings** shows the ones the panel leaves out. Quantize follows the DAW's tempo. A session saves the settings and the paths of the sounds, not the audio itself.

## What the app has and the plugin does not

- Live input and capture
- The output effects (use your DAW's)
- `.krumb` projects, presets and morphing
- MIDI Learn and OSC/OSCQuery (map controls in your DAW)
- More than two outputs
- Following the DAW's bar position: Quantize keeps its own grid at the DAW's tempo
