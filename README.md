<p align="center"><img src="resources/krumb.svg" alt="" width="200"></p>

<h1 align="center">Krumb</h1>
<p align="center"><strong>Drop a sound. Break it into a thousand pieces. Play them.</strong><br>
A standalone granular synth for samples and live audio.<br>
macOS · Windows · Linux · Raspberry Pi</p>

## Download

<!-- release-downloads:start -->
**LATEST VERSION · [v0.2.1](https://github.com/PixelStereo/Krumb/releases/tag/v0.2.1)**

[![macOS Apple Silicon](https://img.shields.io/badge/macOS-Apple_Silicon-6b7787?style=for-the-badge&logo=apple&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.2.1/Krumb-macos-arm64-v0.2.1.zip)&nbsp;&nbsp;[![macOS Intel](https://img.shields.io/badge/macOS-Intel-515b69?style=for-the-badge&logo=apple&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.2.1/Krumb-macos-x64-v0.2.1.zip)&nbsp;&nbsp;[![Windows Installer](https://img.shields.io/badge/Windows-Installer-2b6fb6?style=for-the-badge&logo=windows&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.2.1/Krumb-windows-x64-v0.2.1-Setup.exe)&nbsp;&nbsp;[![Linux AppImage](https://img.shields.io/badge/Linux-AppImage-b8821c?style=for-the-badge&logo=linux&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.2.1/Krumb-linux-x64-v0.2.1.AppImage)&nbsp;&nbsp;[![Raspberry Pi AppImage](https://img.shields.io/badge/Raspberry_Pi-AppImage-a22846?style=for-the-badge&logo=raspberrypi&logoColor=white&labelColor=1a1c20)](https://github.com/PixelStereo/Krumb/releases/download/v0.2.1/Krumb-linux-arm64-v0.2.1.AppImage)
<!-- release-downloads:end -->

The builds are not notarized or code-signed by Apple or Microsoft: your system may ask you to confirm the first launch.

## What you can play

- **◈ Grains from anything.** Drop a file or a folder, pick a region in the waveform, and shape it with grain duration, density and pitch.
- **◉ Catch the moment.** Freeze the latest 5, 10 or 20 seconds of your input and play it back as grains, or record a take and save it as WAV.
- **⌘ Hands on.** Play with MIDI or your computer keyboard, map any control with **MIDI learn**, shape the mapping with filters, or drive Krumb over OSC and OSCQuery.
- **✦ Build a sound, keep it.** Morph between presets, chain output effects, and keep sounds and settings together in a `.krumb` project.
- **▣ Go headless.** Run the same engine on a [Bela](Bela/README.md) board and control it from your computer.

## Credits

KRUMB adapts the **Granola** engine from the ossia score ecosystem, developed by Pia Baltazar (`bltzr`) and Jean-Michaël Celerier (`jcelerier`). [Granola engine source](src/granola)

Granola began as a port of **granubuf**, Rama Gottfried’s granular processor for Max and Pd. [granubuf source](https://github.com/ramagottfried/tilde/tree/master/src/granubuf.mc~)

The standalone app is built on Pixel Stereo’s [pxs-qt](https://github.com/PixelStereo/pxs-qt) and [pxs-core](https://github.com/PixelStereo/pxs-core). KRUMB is [AGPL-3.0](LICENSE) and the bundled Granola engine is [GPL-3.0](src/granola/LICENSE-GPL-3.0).

