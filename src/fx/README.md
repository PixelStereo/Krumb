# Faust effects

The 13 built-in programs and generated C++ come from [NyxMap](https://github.com/PixelStereo/NyxMap) at `7d79ad7`. The Faust 2.88.0 architecture headers come from NyxMap's Faust dependency at `384f648988c05640a42637cb89e7191e9ad7d6eb`. The generated headers retain the DSP metadata and notices. See [the Faust license and architecture exception](FAUST-LICENSE.txt) and [the STK 4.3 license](STK-LICENSE.md).

The C++ effect catalog and stereo chain have no Qt dependency. KRUMB handles the panel and project format. To update the generated code, regenerate the programs in NyxMap with its pinned Faust toolchain, then copy the updated sources and headers here.
