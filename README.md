<p align="center"><img src="resources/krumb.svg" alt="Krumb" width="240"></p>

# Krumb

A granular synthesizer, standalone. Its audio engine is **Granola**, the granular processor of
[ossia score](https://ossia.io) (based on Rama Gottfried's granubuf), with all of its controls. Krumb is what is around it, built on
[pxs-qt](https://github.com/PixelStereo/pxs-qt) / pxs-core.

<!-- release-downloads:start -->
**LATEST VERSION · [v0.1.3](https://github.com/PixelStereo/Krumb/releases/tag/v0.1.3)**

[![macOS Apple Silicon](https://img.shields.io/badge/macOS-Apple_Silicon-6b7787?style=for-the-badge&logo=apple&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-macos-arm64-v0.1.3.zip)&nbsp;&nbsp;[![macOS Intel](https://img.shields.io/badge/macOS-Intel-515b69?style=for-the-badge&logo=apple&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-macos-x64-v0.1.3.zip)&nbsp;&nbsp;[![Windows Installer](https://img.shields.io/badge/Windows-Installer-2b6fb6?style=for-the-badge&logo=windows&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-windows-x64-v0.1.3-Setup.exe)&nbsp;&nbsp;[![Linux AppImage](https://img.shields.io/badge/Linux-AppImage-b8821c?style=for-the-badge&logo=linux&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-linux-x64-v0.1.3.AppImage)&nbsp;&nbsp;[![Raspberry Pi AppImage](https://img.shields.io/badge/Raspberry_Pi-AppImage-a22846?style=for-the-badge&logo=raspberrypi&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-linux-arm64-v0.1.3.AppImage)
<!-- release-downloads:end -->

- **Sounds**: drop a file or a folder on the window (WAV, AIFF, MP3, FLAC, M4A…), or File menu. Source, Sound in folder, Sound order, Scan in folder.
- **Waveform**: click for Position, drag the triangles at the top for the region, drag the right edge of the box for Duration.
- **All the controls of Granola**: Play (Continuous, Trigger, Density, Max voices, Velocity, Low/High note, Quantize, Quantize mode, On MIDI, Keep time), Grain, Pitch, Output (Outputs, Spread, Channel mode), Window. Numbers are dragged sideways, or double-clicked and typed.
- **MIDI**: pick an input in Audio > Audio and MIDI settings; the keys A W S E D F T G Y H U J K play notes from C4; `/krumb/midi/note <note> <velocity>` over OSC.
- **Audio settings**: output device, sample rate, output channels, buffer (kept for the machine, not the project).
- **OSC / OSCQuery**: every control is at `/krumb/<section>/<name>`, plus `/krumb/play/trigger`. Ports in the status bar.
- **MIDI mapping**: MIDI learn, a click on a control (or Trigger), then move a controller; Alt + click on a dial learns its spread. Each mapping goes through pxs's interaction filters (Cmd M shows the list and the filter editor); it is saved in the project. Click the name of a control to put it back to its default.
- **Presets**: pxs's preset library (Presets menu in the top row, or the library with Cmd P): capture, update, recall with a fade in seconds, per parameter times if you edit.
- **Projects**: File > Save project: a `.krumb` folder with `project.json` (values, presets) and the sounds in `sounds/`.

Quantize is a list of grids (notes, bars, seconds) at the Tempo control; Duration Time is in seconds.

## Source

`src/granola/` is the Granola processor from score. In Krumb, `sanitize_inputs` lists its inputs explicitly, and folder playback checks the loaded sound set supplied by the host.
`src/compat/` is the little of avendish, libossia, libremidi and rnd it needs, so it builds here without Boost.
`src/host.*` is what a host gives it: the controls, the sounds, MIDI, a clock, the outputs.

## Licence

AGPL-3.0, as the Pixel Stereo applications (`LICENSE`). `src/granola/` is Granola, GPL-3.0 (`src/granola/LICENSE-GPL-3.0`), which GPL-3.0 section 13 lets AGPL-3.0 work combine with.

## Build

```sh
git clone --recurse-submodules <this repository>
./build.sh            # builds, then opens the app (--no-run to only build)
```

or `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build`. Qt 6.4 or later with Multimedia.
`third_party/pxs-qt` is pinned to its release tag v0.72.0 (which pins pxs-core v0.25.0).

## Bela

See [Krumb on Bela](Bela/README.md) for the headless build. In the desktop app,
**Engine → Connect to Bela…** switches the controls and keyboard to a running
Bela instance via OSCQuery. **Engine → Use local engine** restores local playback.

## Releases

A `v*` tag builds macOS (Apple Silicon and Intel zips), Windows (installer), Linux x64 and arm64 (AppImage and tar.gz; the arm64 file is the
Raspberry Pi 4 and 5 one) and publishes them as `Krumb-<os>-<arch>-<tag>.<suffix>`; the download badges above follow.

## Icons

The logo is `resources/krumb.svg`; the app icons (`packaging/krumb.icns`, `.ico`, `.png`) are painted from it by `src/logo.cpp`:
`cmake --build build --target make_icons && ./build/make_icons packaging && iconutil -c icns packaging/krumb.iconset -o packaging/krumb.icns && rm -r packaging/krumb.iconset`.
