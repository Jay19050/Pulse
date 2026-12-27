# Pulse Linux Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal** — Ship a Linux desktop build that visualizes system output while keeping Windows working.

**Architecture** — Select one capture implementation at build time behind AudioEngine. Keep analysis, rendering and UI shared. Deliver metadata independently.

**Tech Stack** — CMake 3.22+, C++20, JUCE 9.0.1, libpulse, optional GIO/GDBus, CTest and RPM.

**Spec** — [Source audit and proposed behavior](../specs/2026-12-27-linux-port.md)

## Global constraints

- Use root CMake. Keep Windows WASAPI, WinRT and its 10/20 ms fallback tests.
- Capture output monitors only. Preserve the single producer and existing callback lifetime. No UI work, blocking waits or allocation in the sample delivery path.
- Start on Fedora KDE with XWayland and pipewire-pulse. Keep metadata optional.
- Each task below ends with a separate local commit during implementation. Record failures and test results before moving on.

## Review focus

1. Server missing at launch or lost twice should recover without relaunch (4).
2. Duplicate labels and default changes should select the right sink (2, 4).
3. A missing monitor must never open a microphone (2, 3).
4. Suspended output or a stream moved by server policy must not leave misleading levels (3, 4).
5. Closing during connection or metadata updates must cancel pending work safely (4, 5).

## 1 · Build the shared application

- [ ] Reproduce the current failure with the commands below. The reviewed host has g++ and pkg-config. CMake and Ninja were absent and pkg-config could not find libpulse, ALSA, X11, FreeType or GIO. Provision a development environment using [JUCE dependencies](https://github.com/juce-framework/JUCE/blob/9.0.1/docs/Linux%20Dependencies.md), Fedora pulseaudio-libs-devel and optional glib2-devel. Check the JUCE configure log for host helper requirements.

```sh
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/linux --target PulseCoreTests Pulse
ctest --test-dir build/linux --output-on-failure
```

- [ ] In Tests/PulseCoreTests.cpp guard the policy include, testBufferFallbackPolicy definition and invocation with JUCE_WINDOWS. Keep waveform ordering, wraparound, concurrent read/write, spectrum and peak reset tests on both platforms.
- [ ] In CMakeLists.txt select Source/AudioEngineWasapi.cpp (rename existing implementation) or Source/AudioEngineLinux.cpp. Move Windows libraries and coroutine definition under WIN32. In Source/AudioEngine.h isolate private WASAPI declarations. Keep shared getters and callback setup in Source/AudioEngine.cpp. Initially return a clear unavailable state on Linux. Leave the current empty metadata fallback.
- [ ] Run the commands again. Launch the window and switch all modes. Build Release and run CTest on Windows using README commands. Commit the platform split once both pass.

## 2 · Discover output monitors

- [ ] Add Tests/LinuxAudioTests.cpp to Linux CTest. First fail fixtures for duplicate descriptions, empty default, missing sink, null monitor and a microphone-only server.
- [ ] Create Source/Linux/OutputMonitor.h with Sink { name, description, monitor, isDefault } and std::optional<Sink> resolveMonitor(const std::vector<Sink>&, const std::string& requestedId). Empty ID resolves the server default. A missing pinned sink can fall back to default. Reject absent or empty monitor names.
- [ ] Link PkgConfig::PULSE via pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse). In Source/AudioEngineLinux.cpp query server info and sinks on a worker using the asynchronous libpulse API. Key DeviceInfo by sink name, display description, and retain the exact monitor name internally. Compare results with pactl list sinks. Run CTest and commit.

## 3 · Prove live stereo capture

- [ ] Add failing conversion tests in Tests/LinuxAudioTests.cpp for left-only, right-only, silence holes, oversized chunks and invalid byte counts. Verify exact channel ordering and frame totals.
- [ ] Implement Source/Linux/StereoBlocks.h and the Linux worker. Request PA_SAMPLE_FLOAT32NE stereo at the sink rate, start recording from the resolved monitor, verify the actual source before delivering frames and prevent stream moves. Use pa_stream_peek/drop, split into preallocated chunks and zero-fill holes. Reject malformed frames. Report negotiated stream rate and distinguish requested fragment size from measured latency.
- [ ] Feed AudioEngine::BlockCallback(const float* const*, int, int, double) with two planar channels. In Source/MainComponent.cpp use the callback rate on the first block of each stream to queue analyzer.prepare(rate) before pushStereo(). Keep visualizer.prepare() on the message thread. Keep the FFT on the existing producer initially. Measure callback time against block duration. If it overruns, isolate analysis behind a bounded preallocated queue and count drops.
- [ ] Run CTest. Play a known stereo fixture through a test output with 440 Hz left and 880 Hz right, then silence. Check frequency peaks, channel meters, waveform, scope, idle decay and uninterrupted playback. Repeat at 44.1 and 48 kHz. Commit when live capture works. This is the first demo.

## 4 · Make switching and recovery reliable

- [ ] Add deterministic lifecycle tests with a fake backend and clock in Tests/CaptureLifecycleTests.cpp. Cover no server, two failed retries then success, rapid A/B/A selection, a disappeared sink, suspended audio, wrong-source moves and shutdown while connecting.
- [ ] In Source/AudioEngine.h and both backends expose asynchronous status snapshots with generation, state, selected ID, actual name, rate and error. In Source/MainComponent.{h,cpp} separate desired capture from running state. Replace blocking start/list calls on the UI thread with worker requests. Ignore stale completions, stop the previous producer before starting another and cancel waits on exit.
- [ ] Subscribe to server and sink changes. Retry transient failures about every two seconds using a monotonic clock. Give permission errors an actionable message and manual retry. Clear stale waveform and activity on interruption, reprepare on rate changes. SpectrumAnalyzer::prepare() only queues a command for the next push, so publish an idle UI snapshot while disconnected. Inspect analyzer, scope and meter reset paths when callbacks cease.
- [ ] In Source/DeviceSelectorControl.cpp and Source/SettingsPanel.cpp give automatic selection its own row and single checkmark. Test unplug, Bluetooth profile change, default switch and server restart in a disposable session. Run both platforms’ tests and commit.

## 5 · Add optional track information

- [ ] Create Tests/MprisTests.cpp with two players, pause/resume, absent artist, empty title, player exit, missing bus and a late event after stop. Verify the existing Info equality suppresses duplicate updates.
- [ ] In CMakeLists.txt enable GIO when available. Implement Source/Linux/Mpris.cpp behind Source/NowPlayingManager.cpp. Watch org.mpris.MediaPlayer2.* owners and PropertiesChanged, read initial values, prefer the most recently active playing player and keep a stable tie-break. Map xesam:title and xesam:artist to Info. Use existing publish() and cancel subscriptions before worker teardown.
- [ ] Run CTest with metadata enabled and disabled. Test a browser and a desktop player together, then close both. Verify fade, correct player handoff and continued visualization. Commit.

## 6 · Qualify and distribute

- [ ] Add .github/workflows/build.yml for Linux and Windows build plus CTest, including Linux without GIO. Verify a clean checkout. Document real-device checks separately in docs/linux-testing.md.
- [ ] Exercise Source/Main.cpp fullscreen, focus and bounds restoration on KDE XWayland and X11. Test fractional scaling, two monitors, long names, the settings drawer, hover, peak reset and every mode. Run a 30-minute session recording hardware, frame times, CPU, memory, dropped blocks and switch latency. Investigate regressions against the live demo before release.
- [ ] Add CMake install rules, packaging/linux/com.pulse.visualizer.desktop, the existing PNG icon and packaging/linux/pulse.spec. Use a distinct executable name such as pulse-visualizer. Stage with cmake --install build/linux --prefix "$PWD/build/stage". Validate desktop entry, install, launch, upgrade and uninstall the RPM on a clean Fedora VM. Smoke-test a second distro from source.
- [ ] Update README.md with verified dependencies, supported environments, troubleshooting and a corrected feature list. Check distribution rights, align version strings in Main.cpp and CMake, and commit release files. Publish only after explicit release approval.
