# nCorpus 1.0 · by ny1u

[Download 1.0](https://github.com/ny1u/nCorpus/releases/tag/v1.0.0) · [nBundle](https://github.com/ny1u/nBundle) · [Русский](README.ru.md) · [Changes](CHANGELOG.md)

![nCorpus interface](docs/interface.png)

Give a short hit the ring of a plate, a string or a pipe.

Seven resonators respond to the input signal. Choose Beam, Marimba, String, Membrane, Plate, Pipe or Tube. Set the pitch with Tune and the length of the tail with Decay. Blend the attack back in with Dry/Wet or play the resonance from MIDI.

### Try it

- Add a short Plate tail to a snare.
- Feed clicks to Marimba and play a melody over MIDI.
- Extend the decay on Pipe and move the pitch with the LFO for a shifting noise bed.

An independent project inspired by Ableton Corpus. No affiliation with or endorsement by Ableton or Softube. Sound and behaviour may differ.

## Install

Windows 10 or 11 x64 with a 64-bit VST3 host. Apple Silicon with a native host and macOS 12+. No Intel Mac build.

1. Quit your DAW. Back up projects and previous versions outside scan folders.
2. Choose one method. Run the EXE or PKG, or extract the manual ZIP and copy the whole .vst3 folder to C:\Program Files\Common Files\VST3 on Windows or ~/Library/Audio/Plug-Ins/VST3 on Mac.
3. For Logic use the AU from the PKG. Manual archives include AU where provided. Copy .component to ~/Library/Audio/Plug-Ins/Components. Restart the host and rescan.

Windows installers are unsigned. Mac plug-ins use ad hoc signing. Packages are unsigned and not notarized. Gatekeeper may block installation. Verify the SHA-256 checksum and keep system protections enabled.

## Known limits

The limiter adds 64 samples of latency. Keep delay compensation on. MIDI control needs a host that can route notes to an effect. Check MIDI routing in your host.

## Build from source

Use Git, CMake 3.22+ and Visual Studio 2022 with Desktop C++ on Windows. Use JUCE 9.0.7. CMake can fetch it by tag. On Apple Silicon install Xcode and use the Mac commands below.

~~~sh
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target nCorpus_VST3 --parallel 3
~~~

~~~sh
cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build-mac --target nCorpus_VST3 nCorpus_AU --parallel 3
~~~

For the EXE, copy build/nCorpus_artefacts/Release/VST3/nCorpus.vst3 to dist/nCorpus.vst3 and run win/build.ps1 in PowerShell with Inno Setup 6.7+.

Original code © ny1u · [AGPL-3.0-only](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)

[Telegram](https://t.me/ny1u2007) · [GitHub](https://github.com/ny1u) · [YouTube](https://youtube.com/@ny1u) · [SoundCloud](https://soundcloud.com/ny1u)
