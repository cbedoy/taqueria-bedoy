# 🌮 Taquería Bedoy

A growing series of audio plugins for Logic Pro and other DAWs: effects, instruments and generators, served hot.

**[See the menu: taqueria-bedoy.vercel.app](https://taqueria-bedoy.vercel.app)**

| Plugin | Type | What it does |
|---|---|---|
| [**Comal**](plugins/comal/README.md) | Effect | Tape-style saturation and delay |
| [**Trompo**](plugins/trompo/README.md) | Instrument | Synthesizer whose oscillators orbit the note |
| [**Milpa**](plugins/milpa/README.md) | Generator | Three Euclidean rhythms that write MIDI for other instruments |
| [**Macha**](plugins/macha/README.md) | Effect | Guitar amp with gate, overdrive, cabinet and reverb |
| [**Tortillera**](plugins/tortillera/README.md) | Effect | Compressor that flattens and glues |
| [**Molcajete**](plugins/molcajete/README.md) | Instrument | Rock drum kit with built-in grooves for metalcore, punk, alternative and more |

Each plugin builds as an Audio Unit (AU), a VST3 and a standalone app. **Logic Pro only loads Audio Units**; the VST3 versions are for DAWs such as Ableton Live, Cubase and Reaper.

## Download

Get the [latest release](https://github.com/cbedoy/taqueria-bedoy/releases/latest) for macOS 12 or later and follow the `INSTALL.txt` inside. The plugins are not notarized by Apple, so macOS asks you to allow them.

## Install from source

You need macOS 12 or later, Apple's Command Line Tools, CMake and Ninja:

```bash
xcode-select --install
brew install cmake ninja
```

Then build, test and install:

```bash
scripts/install.sh
```

The first run also downloads [JUCE](https://juce.com), so it takes longer. The plugins go to `~/Library/Audio/Plug-Ins`. If Logic Pro was open, restart it.

## Find them in Logic Pro

- **Comal:** Audio FX slot → Audio Units → Bedoy → Comal
- **Trompo:** Instrument slot → AU Instruments → Bedoy → Trompo
- **Milpa:** MIDI FX slot of a software instrument track → Audio Units → Bedoy → Milpa, then press Play
- **Macha:** Audio FX slot of a guitar track → Audio Units → Bedoy → Macha
- **Tortillera:** Audio FX slot → Audio Units → Bedoy → Tortillera
- **Molcajete:** Instrument slot → AU Instruments → Bedoy → Molcajete, then press Play

If one is missing, open Logic Pro → Settings → Plug-in Manager, select it and choose *Reset & Rescan Selection*.

## Develop

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

- [Adding a plugin](docs/adding-a-plugin.md)
- [The website and how it documents itself](docs/website.md)
- [Releases](docs/releases.md)

```
cmake/      the function that defines a plugin
shared/     DSP blocks, base processor, editor and signature
plugins/    one folder per plugin: engine, plugin and README
tests/      engine tests and the check run on every plugin
site/       the website, generated from the plugins
```

## License

[GNU AGPLv3](LICENSE). The plugins use the JUCE framework under the same license. See [third-party notices](THIRD_PARTY_NOTICES.md).

---

Made by 🌮 Bedoy · Carlos Cervantes Bedoy · [GitHub](https://github.com/cbedoy) · [LinkedIn](https://www.linkedin.com/in/carlos-cervantes-bedoy-34248187)

The code was written with Claude and directed by Carlos Cervantes Bedoy.
