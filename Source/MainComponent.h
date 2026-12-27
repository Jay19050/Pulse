#pragma once

#include <JuceHeader.h>
#if JUCE_LINUX
#include <future>
#endif
#include "AudioEngine.h"
#include "SpectrumAnalyzer.h"
#include "VisualizerModeManager.h"
#include "WaveformBuffer.h"
#include "MonitorFrames.h"
#include "FxVisualizer/GoniometerView.h"
#include "FxVisualizer/LevelMeterView.h"
#include "HeaderBar.h"
#include "ModeSelectorBar.h"
#include "SettingsPanel.h"
#include "NowPlayingManager.h"
#include "NowPlayingComponent.h"

class MainComponent final : public juce::Component, private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    // Wired up from Main.cpp's DocumentWindow, which is the thing that
    // actually knows how to go fullscreen. MainComponent only decides *when*
    // (F11/Esc/the settings row) - the window decides *how*.
    std::function<void()> onToggleFullscreenRequested;
    std::function<void()> onExitFullscreenRequested;

private:
    void timerCallback() override;
    void updateFrame();
    void startAudio();
    void showAudioFormat();
    void stopAudio();
    void refreshDeviceList();
    void switchOutputDevice(const juce::String& id);
    void setSettingsPanelOpen(bool open);
    juce::Rectangle<int> settingsPanelBounds() const;

    AudioEngine audio;
#if JUCE_LINUX
    std::future<std::vector<AudioEngine::DeviceInfo>> pendingOutputs;
#endif
    SpectrumAnalyzer analyzer;
    WaveformBuffer waveform;
    std::vector<float> waveformScratch; // reused every tick - see WaveformBuffer::getRecent()
    MonitorFrames frames;
    PreviewEq preview;
    VisualizerModeManager visualizer { frames, preview };
    GoniometerView goniometer;
    LevelMeterView levelMeter;
    double lastSignal = -1000;

    HeaderBar header;
    ModeSelectorBar modeSelector { visualizer };
    juce::String cachedDeviceInfoText; // "device | sample rate" - rebuilt only in startAudio(), not every tick
    SettingsPanel settingsPanel;
    bool settingsOpen = false;

    std::atomic<bool> audioActive { false };

    // Entirely independent of the audio/visualizer pipeline.
    NowPlayingManager nowPlayingManager;
    NowPlayingComponent nowPlaying;

    // Reconnect watchdog: if the capture thread dies mid-session (device
    // unplugged etc), retry at a throttled interval rather than hammering
    // WASAPI every UI tick. See timerCallback().
    int reconnectCooldownTicks = 0;
    static constexpr int kReconnectIntervalTicks = 120; // ~2s at the 60Hz timer

#if JUCE_LINUX
    double nextFrameTime = 0.0;
    double lastPaintRequest = 0.0;
    juce::VBlankAttachment displayRefresh;
#endif
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
