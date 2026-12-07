<p align="center"><img src="resources/krumb.svg" alt="" width="200"></p>

<h1 align="center">Krumb</h1>
<p align="center"><strong>Drop a sound. Play it grain by grain.</strong><br>
A standalone granular synth for samples and live audio.</p>

## Download

<!-- release-downloads:start -->
**LATEST VERSION · [v0.1.5](https://github.com/PixelStereo/Krumb/releases/tag/v0.1.5)**

[![macOS Apple Silicon](https://img.shields.io/badge/macOS-Apple_Silicon-6b7787?style=for-the-badge&logo=apple&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.5/Krumb-macos-arm64-v0.1.5.zip)&nbsp;&nbsp;[![macOS Intel](https://img.shields.io/badge/macOS-Intel-515b69?style=for-the-badge&logo=apple&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.5/Krumb-macos-x64-v0.1.5.zip)&nbsp;&nbsp;[![Windows Installer](https://img.shields.io/badge/Windows-Installer-2b6fb6?style=for-the-badge&logo=windows&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.5/Krumb-windows-x64-v0.1.5-Setup.exe)&nbsp;&nbsp;[![Linux AppImage](https://img.shields.io/badge/Linux-AppImage-b8821c?style=for-the-badge&logo=linux&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.5/Krumb-linux-x64-v0.1.5.AppImage)&nbsp;&nbsp;[![Raspberry Pi AppImage](https://img.shields.io/badge/Raspberry_Pi-AppImage-a22846?style=for-the-badge&logo=raspberrypi&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.1.5/Krumb-linux-arm64-v0.1.5.AppImage)
<!-- release-downloads:end -->

## What you can play

- **◈ Granular synthesis** · Drop a file or a folder, pick a region in the waveform, and shape it with grain duration, density and pitch.
- **◉ Live sampling** · Freeze the latest 5, 10 or 20 seconds of audio and play the capture back as grains.
- **⌘ Performance controls** · Play with MIDI or a computer keyboard, map controls with MIDI Learn, or drive Krumb over OSC/OSCQuery.
- **✦ Presets and effects** · Morph between scoped presets, build an output effects chain, and keep sounds and settings together in a `.krumb` project.

## Plugin (VST3 and Audio Unit)

KRUMB also builds as an instrument for your DAW, in VST3 and, on macOS, Audio Unit. It is not part of the downloads yet: [build it from source](plugin/README.md).

## Credits

KRUMB adapts the **Granola** engine from the ossia score ecosystem, developed by Pia Baltazar (`bltzr`) and Jean-Michaël Celerier (`jcelerier`). [Granola source](https://github.com/PixelStereo/granola)

Granola began as a port of **granubuf**, Rama Gottfried’s granular processor for Max and Pd. [granubuf source](https://github.com/ramagottfried/tilde/tree/master/src/granubuf.mc~)

The standalone app is built on Pixel Stereo’s [pxs-qt](https://github.com/PixelStereo/pxs-qt) and [pxs-core](https://github.com/PixelStereo/pxs-core). KRUMB is [AGPL-3.0](LICENSE) and the bundled Granola engine is [GPL-3.0](src/granola/LICENSE-GPL-3.0).
