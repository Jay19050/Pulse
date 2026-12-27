#include "MainComponent.h"
#include "PulseTheme.h"

namespace
{
    constexpr int kHeaderHeight    = 56;
    constexpr int kModeBarHeight   = 84;
    constexpr int kStereoRowHeight = 140;
    constexpr int kSettingsWidth   = 300;
    constexpr int kGap = 12;
}

MainComponent::MainComponent()
{
    setSize(1180, 720);
    setWantsKeyboardFocus(true);

    header.setDeviceInfo("starting audio capture...");
    header.onSettingsClicked = [this] { setSettingsPanelOpen(! settingsOpen); };

    settingsPanel.onCloseClicked = [this] { setSettingsPanelOpen(false); };
    settingsPanel.onDeviceSelected = [this](juce::String id) { switchOutputDevice(id); };
    settingsPanel.onRefreshDevicesRequested = [this] { refreshDeviceList(); };
    settingsPanel.onToggleFullscreenClicked = [this]
    {
        if (onToggleFullscreenRequested != nullptr)
            onToggleFullscreenRequested();
    };
    settingsPanel.onAppearanceChanged = [this](VisualizerSettings s) { visualizer.setAppearance(s); };

    // Now Playing is a separate metadata path. The manager guarantees that
    // this callback is delivered on JUCE's message thread, so the component
    // can be updated directly without touching the real-time audio thread.
    nowPlayingManager.onChanged = [this](const NowPlayingManager::Info& info)
    {
        nowPlaying.setInfo(info);
    };

    visualizer.onResetPeaks = [this] { analyzer.resetPeakHold(); };

    audio.setBlockCallback([this](const float* const* channels,
                                   int numChannels,
                                   int numSamples,
                                   double rate)
    {
        if (numChannels <= 0 || channels == nullptr || channels[0] == nullptr)
            return;

        const float* left = channels[0];
        const float* right = numChannels > 1 && channels[1] != nullptr
                           ? channels[1]
                           : channels[0];

#if JUCE_LINUX
        // The capture worker publishes running=true after the first callback.
        if (audio.isStarting())
        {
            waveform.clear();
            analyzer.prepare(rate);
        }
#else
        juce::ignoreUnused(rate);
#endif
        analyzer.pushStereo(left, right, numSamples);
        waveform.push(left, right, numSamples);
        goniometer.pushStereo(left, right, numSamples);
        levelMeter.pushStereo(left, right, numSamples);
    });

    addAndMakeVisible(header);
    addAndMakeVisible(visualizer);
    addAndMakeVisible(goniometer);
    addAndMakeVisible(levelMeter);
    addAndMakeVisible(modeSelector);
    addAndMakeVisible(nowPlaying);

    nowPlayingManager.start();
    // Settings panel is added on demand in setSettingsPanelOpen() so it never
    // eats mouse events over the visualizer while closed.

    startAudio();
    refreshDeviceList();
    // Sample and publish visualizer data at display-friendly cadence. The
    // analyzer runs on the capture thread; this is only the UI handoff.
    startTimerHz(60);
}

MainComponent::~MainComponent()
{
    stopTimer();
    stopAudio();
    nowPlayingManager.stop();
}

void MainComponent::startAudio()
{
#if JUCE_LINUX
    reconnectCooldownTicks = 0;
    audioActive.store(false);
    settingsPanel.setSampleRate(0);
    settingsPanel.setSelectedDevice(audio.getOutputDeviceId());
    header.setDeviceInfo("connecting to output...");
    audio.start();
#else
    if (!audio.start())
    {
        audioActive.store(false);
        header.setDeviceInfo(audio.getLastError());
        return;
    }

    analyzer.prepare(audio.getSampleRate());
    showAudioFormat();
#endif
}

void MainComponent::showAudioFormat()
{
    visualizer.prepare(audio.getSampleRate());
    audioActive.store(true);

    const juce::String deviceName = audio.getDeviceName();
    cachedDeviceInfoText = deviceName + "  |  " + juce::String(audio.getSampleRate(), 0) + " Hz";
    header.setDeviceInfo(cachedDeviceInfoText);
    settingsPanel.setSampleRate(audio.getSampleRate());
    settingsPanel.setSelectedDevice(audio.getOutputDeviceId());
}

void MainComponent::stopAudio()
{
    audio.stop();
    audioActive.store(false);
}

void MainComponent::refreshDeviceList()
{
#if JUCE_LINUX
    // Never block the message thread on a server connection. The worker owns
    // its context and has no references to the window or its components.
    if (!pendingOutputs.valid())
        pendingOutputs = std::async(std::launch::async, AudioEngine::enumerateOutputDevices);
#else
    auto devices = AudioEngine::enumerateOutputDevices();
    settingsPanel.setDevices(devices, audio.getOutputDeviceId());
#endif
}

void MainComponent::switchOutputDevice(const juce::String& id)
{
    if (id == audio.getOutputDeviceId())
        return;

#if JUCE_LINUX
    // Join the old worker before changing its selection.
    audio.stop();
#endif
    audio.setOutputDeviceId(id);
    startAudio();
}

void MainComponent::timerCallback()
{
#if JUCE_LINUX
    if (pendingOutputs.valid()
        && pendingOutputs.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        auto devices = pendingOutputs.get();
        const auto selected = audio.getOutputDeviceId();
        if (selected.isNotEmpty() && std::none_of(devices.begin(), devices.end(),
                [&](const auto& device) { return device.id == selected; }))
        {
            switchOutputDevice({});
        }
        settingsPanel.setDevices(std::move(devices), audio.getOutputDeviceId());
    }

    if (!audio.isStarting())
    {
        if (audio.isRunning() && !audioActive.load())
        {
            showAudioFormat();
        }
        else if (!audio.isRunning())
        {
            if (reconnectCooldownTicks == 0)
            {
                audioActive.store(false);
                settingsPanel.setSampleRate(0);
                header.setDeviceInfo(audio.getLastError() + " - retrying...");
            }
            if (++reconnectCooldownTicks >= kReconnectIntervalTicks)
            {
                refreshDeviceList();
                startAudio();
            }
        }
    }
#else
    // Reconnect watchdog: the capture thread sets running=false on a genuine
    // WASAPI failure (see AudioEngine::captureThreadMain), most commonly the
    // selected device disappearing. Retry at a throttled interval instead of
    // spamming WASAPI every tick. AudioEngine::initialiseLoopback already
    // falls back to the system default if the previously-requested device is
    // gone, so this naturally recovers onto whatever's available.
    if (audioActive.load() && ! audio.isRunning())
    {
        if (reconnectCooldownTicks > 0)
        {
            --reconnectCooldownTicks;
        }
        else
        {
            reconnectCooldownTicks = kReconnectIntervalTicks;
            startAudio();
        }

        if (! audio.isRunning())
            header.setDeviceInfo("device disconnected - retrying...");
    }
#endif

    auto snapshot = analyzer.getSnapshot();
    // ~50ms window - enough to read as a real waveform, short enough that
    // Waveform mode's per-pixel min/max columns stay dense on screen.
    const int waveformSamples = juce::jmax(256, (int) (audio.getSampleRate() * 0.05));
    waveform.getRecent(waveformSamples, waveformScratch); // fills the reused buffer, no per-tick allocation
#if JUCE_LINUX
    if (!audioActive.load())
    {
        snapshot = {};
        waveformScratch.clear();
    }
#endif
    visualizer.updateData(snapshot, waveformScratch);

    goniometer.setActive(snapshot.active);
    levelMeter.setActive(snapshot.active);
    header.setActive(snapshot.active);

    if (audio.isRunning())
    {
        static const juce::String kListeningText("listening for audio...");
        if (!snapshot.active)
            header.setDeviceInfo(kListeningText);
        else
            header.setDeviceInfo(cachedDeviceInfoText); // built once in startAudio(), not reconstructed every tick
    }

    // Only the visualizer needs an unconditional per-tick repaint from this
    // timer: header/mode-selector/settings only repaint themselves when
    // their own state actually changes (see their setters above), and
    // Goniometer/LevelMeter already run their own independent 60Hz timers
    // that repaint themselves. The previous blanket repaint() on the whole
    // window forced all of those to redraw every tick regardless, even
    // though most of them had nothing new to show. At 60Hz these components
    // keep their own matching cadence for responsive stereo feedback.
    visualizer.repaint();
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(PulseTheme::WindowBackground));
}

bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::F11Key)
    {
        if (onToggleFullscreenRequested != nullptr)
            onToggleFullscreenRequested();
        return true;
    }

    if (key == juce::KeyPress::escapeKey)
    {
        if (onExitFullscreenRequested != nullptr)
            onExitFullscreenRequested();
        return true;
    }

    return false;
}

juce::Rectangle<int> MainComponent::settingsPanelBounds() const
{
    return { getWidth() - kSettingsWidth, kHeaderHeight, kSettingsWidth, getHeight() - kHeaderHeight };
}

void MainComponent::setSettingsPanelOpen(bool open)
{
    if (settingsOpen == open)
        return;

    settingsOpen = open;

    auto& animator = juce::Desktop::getInstance().getAnimator();
    const auto target = settingsPanelBounds();

    if (open)
    {
        addAndMakeVisible(settingsPanel);
        settingsPanel.setBounds(target.withX(getWidth()));
        animator.animateComponent(&settingsPanel, target, 1.0f, 160, false, 3.0, 0.0);
    }
    else
    {
        animator.animateComponent(&settingsPanel, target.withX(getWidth()), 0.0f, 140, false, 3.0, 1.0);
        // Removed from the hierarchy once the slide-out finishes, via a timer
        // one-shot rather than a ComponentAnimator callback (kept simple -
        // this is a rare, deliberate UI action, not a hot path). Guarded with
        // a SafePointer in case MainComponent is destroyed mid-animation.
        juce::Component::SafePointer<MainComponent> safeThis(this);
        juce::Timer::callAfterDelay(150, [safeThis]
        {
            if (safeThis != nullptr && ! safeThis->settingsOpen)
                safeThis->removeChildComponent(&safeThis->settingsPanel);
        });
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds();

    header.setBounds(area.removeFromTop(kHeaderHeight));

    auto modeBarArea = area.removeFromBottom(kModeBarHeight);
    modeBarArea.reduce(18, 0);
    modeBarArea.removeFromBottom(14);
    modeSelector.setBounds(modeBarArea);

    area = area.reduced(18, 0);
    area.removeFromTop(14);
    area.removeFromBottom(14);

    auto stereoRow = area.removeFromBottom(kStereoRowHeight);
    area.removeFromBottom(kGap);

    auto gonArea = stereoRow.removeFromLeft(kStereoRowHeight);
    stereoRow.removeFromLeft(kGap);
    goniometer.setBounds(gonArea);
    levelMeter.setBounds(stereoRow);

    visualizer.setBounds(area);

    // Keep Now Playing in the upper-right of the visualization area, clear of
    // the header controls and the bottom goniometer/meter row.
    const int nowPlayingWidth = juce::jmin(300, juce::jmax(180, area.getWidth() / 3));
    nowPlaying.setBounds(area.getRight() - nowPlayingWidth - 12,
                         area.getY() + 10,
                         nowPlayingWidth,
                         42);

    if (settingsOpen)
        settingsPanel.setBounds(settingsPanelBounds());
}
