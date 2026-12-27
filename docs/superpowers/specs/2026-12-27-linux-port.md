# Pulse on Linux · proposed scope

**Decision** — Maintain Windows and Linux in one C++20/JUCE project. Target Fedora KDE x86-64 first, then validate a second distribution. The first useful demo is a real song moving the existing spectrum, stereo scope and meters, with playback unaffected. A silent window only proves the build.

**Baseline** — [main at 550ecab, tagged v0.1.2](https://github.com/Jay19050/Pulse/tree/550ecab). This is a source review and read-only environment check. No Linux compile, audio capture or performance measurements yet.

## What the code actually ships

| Area | Evidence and implication |
| --- | --- |
| Build | Root CMakeLists.txt pins JUCE 9.0.1 and requires CMake 3.22+ and C++20. It links ole32, avrt and windowsapp unconditionally. Source/CMakeLists.txt uses C++17, outdated paths and HeaderComponent. Use the root target and retire the duplicate after checking references. |
| Capture | Source/AudioEngine.cpp owns COM, WASAPI, event waits, device lookup and packet conversion. AudioEngine.h already exposes a portable callback and DeviceInfo. Source/AudioBufferPolicy.h includes audioclient.h even in Tests/PulseCoreTests.cpp. |
| Signal path | MainComponent.cpp sends planar float blocks to SpectrumAnalyzer, WaveformBuffer, GoniometerComponent and LevelMeterComponent. The FFT uses 2,048 samples. The UI samples snapshots at 60 Hz with about 50 ms of waveform history. VisualizerModeManager updates all six modes. Profile that cost before optimizing. |
| Recovery | start() waits for initialization. MainComponent synchronously refreshes devices. Its retry condition requires audioActive, but startAudio() clears that flag on failure. Startup without a server and repeated failures need explicit recovery. |
| Desktop | Main.cpp uses JUCE kiosk mode and restores bounds. [Pinned JUCE source](https://github.com/juce-framework/JUCE/blob/9.0.1/modules/juce_gui_basics/juce_gui_basics.cpp) includes the Linux X window system. Test X11 and XWayland. Native Wayland is a separate investigation. |
| Track data | NowPlayingManager.cpp already guards WinRT and publishes empty info elsewhere. Keep the existing fade and message-thread delivery. README lists BPM and track details, but commit ad0cd8d removed that feature from the active build. Exclude dormant files from parity. |
| Distribution | Pulse.iss and installer/PulseSetup.exe are Windows-specific. Keep those separate. No root LICENSE was found. Confirm project distribution terms and JUCE licensing before publishing binaries. |

## Proposed behavior

- Use [libpulse through pipewire-pulse](https://docs.pipewire.org/page_module_protocol_pulse.html) or a PulseAudio server. The local Fedora 45 KDE Wayland session reports PipeWire 1.6.12 via pactl, one monitor and XWayland installed. This supports a prototype. A bare PipeWire server without Pulse protocol support is outside the first release.
- Visualize the mix sent to the selected output. Resolve its [monitor_source_name](https://freedesktop.org/software/pulseaudio/doxygen/structpa__sink__info.html). Never use a default microphone, change system routing, save samples or launch external capture processes. A missing monitor means unavailable.
- Offer “Follow system default” and explicit outputs. Follow changes only in automatic mode. If a pinned sink disappears, switch to automatic and show the change. A present sink with an inaccessible monitor should report why capture failed. Silence should settle to idle.
- Preserve Spectrum, Waveform, Filled, Circular, Mirror, Particles, peak reset, appearance settings, stereo scope, meters, device switching and F11/Esc. Treat the existing 60 Hz timer as a target. Measure actual frame times, drops, CPU and memory on the test hardware.
- For beta, read [MPRIS PlaybackStatus and Metadata](https://specifications.freedesktop.org/mpris-spec/latest/Player_Interface.html) via session D-Bus. Show title and artist only when available. Metadata is player-wide and may differ from the selected output mix. Audio must work without a player or bus.
- First deliver a local build, then an installable Fedora RPM. Validate a second distro from source before choosing broader packaging. Defer Flatpak permissions, direct PipeWire graph integration, per-app isolation, new modes and preference persistence.

**Decision point** — If a pure Wayland session without XWayland, a system without pipewire-pulse, or sandboxed distribution is essential at launch, prototype that requirement before committing to this scope.
