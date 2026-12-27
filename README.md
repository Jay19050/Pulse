# Pulse

**Pulse is a real-time audio visualizer built with C++ and JUCE.**

Windows and the [Linux preview](#linux-preview) support live system audio in all six visualizer modes.

It analyzes system audio and turns it into a live visual representation with a frequency spectrum, stereo goniometer, and level metering.

The project is inspired by the visual style and experience of modern audio monitoring tools, with a focus on a clean, responsive interface.

---

##  Features

### Real-time Spectrum Analyzer

* The Spectrum view uses a 2,048-sample FFT and 256 logarithmic points from 20 Hz to 20 kHz.
* **IN** shows system audio. **OUT** shows a visual EQ preview. With the EQ flat, the traces overlap.
* The yellow **Live bands** line shows the strongest output level in each of ten frequency bands. Select **Edit EQ** to switch to gain controls. Drag a dot vertically to preview up to ±12 dB or double-click to reset it. Select **Done** to see the live levels again. Playback stays unchanged.
* Hover for readings, toggle **smooth** for frequency averaging, or click the plot to reset peak hold.

The graph, scope and meters adapt [FxSound Mac's experimental visualizer](https://github.com/okku007/fxsound-macos/tree/experimental/FxSoundMac/Source/UI/Visualizer). See the [source notes and AGPLv3 license](Source/FxVisualizer/README.md).

### Multiple Visualizer Modes

* All six modes use the same system audio capture.
  * **Spectrum** — IN, OUT, peak hold and live bands or EQ curve with a collapsible legend and individual trace switches
  * **Filled Spectrum** — a clean, single-trace filled version of the spectrum
  * **Waveform** — a real-time scrolling oscilloscope of the raw audio signal
  * **Circular** — a 360° radial spectrum with a peak-hold ring
  * **Mirror** — a symmetrical bar spectrum mirrored above/below a centerline
  * **Particles** — a layered, flowing audio-reactive particle field: background dust, flowing ribbon streams, a level-driven central energy vortex, and high-frequency sparks — all deterministic functions of the real spectrum, not a random particle simulation
* Compact mode-selector bar with icons — switch modes live, no restart required
* Every mode goes idle/flat automatically when there's no audio — nothing is faked or randomly animated

###  Output Device Selector

* Lists Windows playback devices and Linux outputs with monitors
* Switch which device Pulse listens to while running — no restart required
* Refresh the device list on demand
* Falls back to the system default if the selected device disconnects

###  True Fullscreen

* **F11** toggles genuine borderless fullscreen — no title bar, no window frame, no taskbar
* **Esc** exits fullscreen
* Restores the previous window size/position (and maximized state) on exit

###  Visualizer Appearance Settings

* Sensitivity, Smoothing, Brightness, Peak Intensity, and Background controls, applied live across all six modes
* Custom-styled sliders matching Pulse's own visual language
* Visual-only — never touches captured audio, system volume, or Windows audio settings

###  Level Metering

* Two fixed-height RMS bars show the system mix and EQ preview. Thin markers show peak levels.
* The gain readout compares RMS levels. The clip counter counts preview samples at or above 0.999 in absolute amplitude.

### Stereo Goniometer

* Grey dots show input and red dots show the preview. Mono produces a vertical line and opposite-phase channels produce a horizontal line.
* **FIT** is on by default so quiet signals remain visible. Click the scope to switch between fitted and raw amplitude. The display zoom leaves the correlation and meters unchanged.

###  Interface

* Dark, premium, custom Pulse visual theme — header, mode selector bar, and settings drawer all match
* Header with logo, LIVE/IDLE audio-activity indicator, and current device readout
* Slide-out settings drawer (device selector, fullscreen, visualizer appearance)
* Designed around real-time visual feedback

###  Now Playing

* Windows system media-session integration using the Windows System Media Transport Controls layer
* Displays the currently playing track title and artist directly in the Pulse visualization area
* Apple Music is explicitly preferred when its Windows media session is available
* Falls back to the current Windows media session and other active playing sessions
* Updates automatically when the track, artist, or playback state changes
* Paused playback remains visible with a dimmed presentation
* Smooth fade-in/fade-out when metadata becomes available or disappears
* Runs independently from Pulse's real-time audio capture and visualization pipeline
* Non-interactive display designed to remain visually subtle and avoid competing with the visualizer

---

##  Platform

* **Windows** uses WASAPI loopback capture and Windows media sessions.
* **Linux** uses X11 or XWayland and captures stereo playback from an output monitor through PipeWire’s PulseAudio service or PulseAudio. Now Playing stays hidden.

CMake selects one audio backend from `Source/Platform/`. The root `CMakeLists.txt` is the build entry point for both systems.

---

##  Technology

Pulse is built using:

* **C++20**
* **JUCE 9.0.1**
* **CMake**
* **MSVC on Windows or GCC on Linux**

JUCE is fetched automatically by CMake, so it does not need to be manually copied into this repository.

---

#  Installation

## Option 1 — Download a Release

The easiest way to use Pulse is to download the latest Windows release from the **Releases** section of this repository.

1. Open the latest release.
2. Download the Windows `.zip`.
3. Extract it.
4. Run `Pulse.exe`.

> Releases will be added as stable builds become available.

---

#  Build From Source

## Windows requirements

Before building Pulse, install:

* Git
* CMake 3.22 or newer
* Visual Studio with C++ desktop development tools
* A working Windows audio device

## Linux preview

Install Git, CMake 3.22+, Ninja, a C++20 compiler and the JUCE development dependencies. On Fedora run

```sh
sudo dnf install git cmake ninja-build gcc-c++ pulseaudio-libs-devel alsa-lib-devel freetype-devel fontconfig-devel \
  libX11-devel libXcomposite-devel libXcursor-devel libXext-devel libXi-devel \
  libXinerama-devel libXrandr-devel libXrender-devel libglvnd-devel
```

From the repository root, build the app and the core tests. JUCE downloads during the first configuration. Lower the parallelism to 1 if memory is limited.

```sh
export CMAKE_BUILD_PARALLEL_LEVEL=2
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/linux
ctest --test-dir build/linux --output-on-failure
./build/linux/Pulse_artefacts/Release/Pulse
```

The Linux build enables OpenGL when CMake finds EGL and GL development files
(`libglvnd-devel` on Fedora or `libegl-dev libgl-dev` on Ubuntu). Pulse uses
JUCE's existing component drawing with an OpenGL context and falls back to
software if context setup fails or a software rasterizer is detected.
To compare renderers or troubleshoot a driver, run
`PULSE_RENDERER=software ./build/linux/Pulse_artefacts/Release/Pulse`.
To build without OpenGL, pass `-DPULSE_ENABLE_OPENGL=OFF` to CMake.
Windows keeps its native JUCE renderer.

Play music through the default output. The header changes from **IDLE** to **LIVE** when Pulse detects a signal. Select a different output in Settings to monitor its mix. Pulse requests stereo float samples at the output rate, keeps analysis in memory, and does not change playback routing or save audio.

- Use **Refresh Devices** after plugging in or removing hardware. Choose the new output explicitly if you change the system default while Pulse is running.
- If the list is empty, check that `pactl list sinks` shows an output with a monitor. Pulse retries unavailable connections and never requests the default microphone.
- To check discovery from a test build, run `./build/linux/LinuxAudioTests --list`. The columns show the output ID, label, monitor name and default flag.


---

#  Project Structure

```text
Pulse/
│
├── Source/
│   ├── AudioEngine.cpp
│   ├── AudioEngine.h
│   ├── Platform/
│   │   ├── Windows/AudioEngine.cpp
│   │   └── Linux/AudioEngine.cpp
│   ├── FxVisualizer/
│   ├── MonitorFrames.h
│   ├── Main.cpp
│   ├── MainComponent.cpp
│   ├── MainComponent.h
│   ├── NowPlayingComponent.cpp
│   ├── NowPlayingComponent.h
│   ├── NowPlayingManager.cpp
│   ├── NowPlayingManager.h
│   ├── TrackDetailsComponent.cpp
│   ├── TrackDetailsComponent.h
│   ├── PulseTheme.h
│   ├── SpectrumAnalyzer.cpp
│   ├── SpectrumAnalyzer.h
│   ├── VisualizerMode.h
│   ├── VisualizerSettings.h
│   ├── VisualizerComponent.cpp
│   ├── VisualizerComponent.h
│   ├── VisualizerModeManager.cpp
│   ├── VisualizerModeManager.h
│   ├── CurveUtils.h
│   ├── WaveformBuffer.cpp
│   ├── WaveformBuffer.h
│   ├── ModeFilledSpectrum.cpp
│   ├── ModeFilledSpectrum.h
│   ├── ModeWaveform.cpp
│   ├── ModeWaveform.h
│   ├── ModeCircular.cpp
│   ├── ModeCircular.h
│   ├── ModeMirror.cpp
│   ├── ModeMirror.h
│   ├── ModeParticles.cpp
│   ├── ModeParticles.h
│   ├── HeaderBar.cpp
│   ├── HeaderBar.h
│   ├── ModeSelectorBar.cpp
│   ├── ModeSelectorBar.h
│   ├── SettingsPanel.cpp
│   ├── SettingsPanel.h
│   ├── DeviceSelectorControl.cpp
│   ├── DeviceSelectorControl.h
│   ├── AppearanceSlider.cpp
│   ├── AppearanceSlider.h
│   ├── IconButton.cpp
│   └── IconButton.h
│
├── CMakeLists.txt
├── .gitignore
└── README.md
```

### Main components

| Component               | Purpose                                           |
| ------------------------ | -------------------------------------------------- |
| `AudioEngine`            | WASAPI loopback or Linux monitor capture, output selection |
| `SpectrumAnalyzer`       | Shared FFT for alternate visualizer modes  |
| `VisualizerMode`         | Common interface implemented by every visualizer mode |
| `VisualizerSettings`     | Shared visual-only appearance parameters (sensitivity, smoothing, brightness, peak intensity, background) |
| `VisualizerModeManager`  | Owns all modes, handles switching                  |
| `VisualizerComponent`    | Spectrum mode and EQ preview    |
| `ModeFilledSpectrum`     | Filled Spectrum mode                               |
| `ModeWaveform`           | Waveform (oscilloscope) mode                       |
| `ModeCircular`           | Circular spectrum mode                             |
| `ModeMirror`             | Mirror spectrum mode                               |
| `ModeParticles`          | Layered flowing particle-field mode                |
| `WaveformBuffer`         | Rolling raw-sample buffer feeding Waveform mode     |
| `GoniometerView`    | Stereo field visualization                         |
| `LevelMeterView`    | Audio level visualization                          |
| `HeaderBar`              | Logo, LIVE/IDLE indicator, device readout, settings button |
| `ModeSelectorBar`        | Bottom mode-selector bar                           |
| `SettingsPanel`          | Slide-out drawer: device selector, fullscreen, appearance sliders |
| `DeviceSelectorControl`  | Custom output-device dropdown                      |
| `AppearanceSlider`       | Custom-styled slider used in the settings drawer   |
| `IconButton`             | Shared gear/close icon button                      |
| `PulseTheme`             | Application visual styling                         |
| `MainComponent`          | Main application interface                         |
| `NowPlayingManager`      | Windows media-session metadata retrieval and playback-state monitoring |
| `NowPlayingComponent`    | Non-interactive title/artist display with smooth fade animation |

---

#  Development Status

Pulse is currently under active development.

### Working

* [x] CMake project
* [x] JUCE integration
* [x] Windows application
* [x] Real-time audio input
* [x] FFT spectrum analysis
* [x] Spectrum visualization
* [x] Stereo goniometer
* [x] Level metering
* [x] Custom dark UI (header, mode selector bar, settings drawer)
* [x] Multiple visualizer modes (Spectrum, Filled Spectrum, Waveform, Circular, Mirror, Particles)
* [x] Live mode switching (no restart required)
* [x] Output device selection, switching, and disconnect fallback
* [x] True borderless fullscreen (F11 / Esc)
* [x] Visualizer appearance settings (Sensitivity, Smoothing, Brightness, Peak Intensity, Background)
* [x] Layered, flowing Particles mode
* [x] Windows Now Playing integration
* [x] Apple Music metadata display
* [x] Playback-state and track-change updates
* [x] Smooth Now Playing fade animation
* [x] Real-time BPM and beat analysis
* [x] Energy, peak, stereo-width, and band-energy metrics

### In development

* [ ] Further spectrum response tuning
* [ ] Improved stereo visualization behavior
* [ ] Improved audio-device compatibility
* [ ] Performance settings (FPS limit, render quality)
* [ ] Preference persistence across launches
* [ ] Packaged Windows releases

---

#  Roadmap

The long-term goal is to turn Pulse into a polished desktop audio visualization and monitoring application.

Planned areas include:

* More responsive visual animations
* Improved spectrum rendering
* More accurate stereo-field visualization
* Better audio-device handling
* Configurable visualization settings
* Additional audio-analysis tools
* Improved Windows distribution
* Performance optimization

---

#  Development

Clone the repository:

```powershell
git clone https://github.com/Jay19050/Pulse.git
cd Pulse
```

Configure:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026"
```

Build:

```powershell
cmake --build build --config Release
```

Run the core regression tests:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

After making changes:

```powershell
cmake --build build --config Release
```

---

#  Contributing

Pulse is currently primarily developed as an independent project.

Issues, suggestions, and improvements are welcome.

If you want to contribute, please open an issue first for larger changes so the direction can be discussed before implementation.

##  Inspiration & Credits

Pulse is inspired by the excellent **[fxsound-mac](https://github.com/okku007/fxsound-mac)** project by **[@okku007](https://github.com/okku007)**.

`fxsound-mac` is a macOS-focused audio visualizer that served as the primary inspiration for the concept and visual direction of Pulse.

The first version of Pulse — the native Windows/WASAPI port with the Spectrum visualizer, stereo goniometer, and level metering — was **[Jay](https://github.com/Jay19050)'s own build**, in C++ and JUCE, inspired by `fxsound-mac`'s concept and visual direction.

**Multiple visualizer modes** (Filled Spectrum, Waveform, Circular, Mirror, and Particles), live mode switching, and the shared `VisualizerMode` architecture behind them were then added on top of that original Spectrum build, reusing the same audio pipeline without modifying it.

### Original Project

* **fxsound-mac:** https://github.com/okku007/fxsound-mac
* **Author:** [@okku007](https://github.com/okku007)

All credit for the original inspiration and concept goes to the original project and its author.

===

## Author

**Jay19050**

GitHub: https://github.com/Jay19050

Built the original Windows/JUCE Spectrum visualizer, and added the multiple visualizer modes, output device selection, true fullscreen, visualizer appearance settings, and Windows Now Playing integration.

---

<p align="center">
  Built with C++ and JUCE.
</p>
