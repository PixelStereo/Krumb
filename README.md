<p align="center"><img src="resources/krumb.svg" alt="Krumb" width="200"></p>

# Krumb

**Turn any sound into an experience.** Drop in a field recording, a voice or any sound and play it grain by grain. KRUMB is a standalone granular synth.

## Download

<!-- release-downloads:start -->
**LATEST VERSION · [v0.1.3](https://github.com/PixelStereo/Krumb/releases/tag/v0.1.3)**

[![macOS Apple Silicon](https://img.shields.io/badge/macOS-Apple_Silicon-6b7787?style=for-the-badge&logo=apple&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-macos-arm64-v0.1.3.zip)&nbsp;&nbsp;[![macOS Intel](https://img.shields.io/badge/macOS-Intel-515b69?style=for-the-badge&logo=apple&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-macos-x64-v0.1.3.zip)&nbsp;&nbsp;[![Windows Installer](https://img.shields.io/badge/Windows-Installer-2b6fb6?style=for-the-badge&logo=windows&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-windows-x64-v0.1.3-Setup.exe)&nbsp;&nbsp;[![Linux AppImage](https://img.shields.io/badge/Linux-AppImage-b8821c?style=for-the-badge&logo=linux&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-linux-x64-v0.1.3.AppImage)&nbsp;&nbsp;[![Raspberry Pi AppImage](https://img.shields.io/badge/Raspberry_Pi-AppImage-a22846?style=for-the-badge&logo=raspberrypi&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.3/Krumb-linux-arm64-v0.1.3.AppImage)
<!-- release-downloads:end -->

[Browse GitHub releases](https://github.com/PixelStereo/Krumb/releases) for macOS (Apple Silicon and Intel), Windows, Linux and Raspberry Pi.

## Play your first sound

1. **Drop in a file or folder.** KRUMB reads WAV, AIFF, MP3, FLAC and M4A.
2. **Find a sweet spot.** Click the waveform to set the playback position, then drag the markers to select a region. Change the grain duration, density and pitch to shape the sound.
3. **Play it.** Use **Continuous** for a steady stream of grains, tap **Trigger**, or play notes with your computer keyboard or a MIDI controller.

Use **MIDI Learn** to map your hardware, or control KRUMB over **OSC/OSCQuery**. The device exposes controls directly at addresses such as `/play/density`. Save presets to morph between sounds and save a `.krumb` project to keep your sounds and settings together. You can also run the engine on [Bela](Bela/README.md) and control it from the desktop app.

### Noise and live audio

In the development build, **Source** also offers **White noise**, **Pink noise** and **Live input**. Choose your interface in **Audio → Audio and MIDI settings…**, then **Arm input**.

- In **Live input**, play the rolling waveform. The right edge is the newest audio.
- Choose **5**, **10** or **20 seconds**, then turn on **Freeze history** to hold the most recent audio. Click it again to return to the rolling input. **Stop recording** also freezes the take you started with **Record**.
- Click **Save WAV…** in the capture bar or use **File → Export capture as WAV…** to save the original input audio. Saving a project also stores its capture.

The footer shows all 128 MIDI notes and a peak meter for each output. Turn computer-keyboard notes on or off from **View**.

### Output effects

Open **Effects** (⌘E on macOS) to build a chain for all outputs. Each stereo pair has its own effect state. An unpaired last output is processed in mono. The 13 built-in effects come from NyxMap through [pxs-faust](https://github.com/PixelStereo/pxs-faust) and include filters, EQ, delay, Freeverb, distortion, compressor, noise gate, chorus, flanger, tremolo and stereo width. Reorder effects, bypass them individually and adjust their wet mix. The chain is saved in the project.


### Projects and media

On macOS, Finder presents a `.krumb` package as one project document. It contains the project settings and its audio. If a sound has moved, use **File → Relink Missing Media…** to locate the file, the folder, or individual folder entries. **File → Collect Files…** saves a project copy with its sounds and frozen capture inside.

In the preset library, choose **All** or a top-level scope. **All** includes MIDI mappings and the effects chain.

## Where the code comes from

KRUMB adapts the **Granola** engine from the ossia score ecosystem, developed by Pia Baltazar (`bltzr`) and Jean-Michaël Celerier (`jcelerier`). [Granola source](https://github.com/PixelStereo/granola)

Granola began as a port of **granubuf**, Rama Gottfried’s granular processor for Max and Pd. [granubuf source](https://github.com/ramagottfried/tilde/tree/master/src/granubuf.mc~)

The standalone app is built on Pixel Stereo’s [pxs-qt](https://github.com/PixelStereo/pxs-qt) and [pxs-core](https://github.com/PixelStereo/pxs-core). KRUMB is [AGPL-3.0](LICENSE) and the bundled Granola engine is [GPL-3.0](src/granola/LICENSE-GPL-3.0).
