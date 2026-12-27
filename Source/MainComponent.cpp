#include "MainComponent.h"
#include "PulseTheme.h"

namespace
{
    constexpr int kHeaderHeight    = 56;
    constexpr int kModeBarHeight   = 84;
    constexpr int kSettingsWidth   = 300;
    constexpr int kGap = 8;
}

MainComponent::MainComponent()
{
    setOpaque(true);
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
        frames.push(left, right, numSamples);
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
#if JUCE_LINUX
    // JUCE dispatches pending Linux paints immediately after vblank listeners.
    // Read the newest data here instead of waiting another display interval.
    displayRefresh = juce::VBlankAttachment(this, [this](double timestamp)
    {
        // JUCE's Linux refresh callback is timer-driven. On a 60 Hz
        // display it can arrive a little early. Carry timing error forward
        // instead of skipping a whole display period on early ticks.
        constexpr double interval = 1.0 / 60.0;
        if (timestamp + 0.003 >= nextFrameTime)
        {
            nextFrameTime = juce::jmax(nextFrameTime + interval, timestamp + interval * 0.5);
            updateFrame();
        }
    });
#endif
    // Keep device discovery and retry timing independent of display refresh.
    startTimerHz(60);
}

MainComponent::~MainComponent()
{
    stopTimer();
#if JUCE_LINUX
    displayRefresh = juce::VBlankAttachment{};
#endif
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
    updateFrame();
#endif
}

void MainComponent::updateFrame()
{
    const bool connected = audioActive.load() && audio.isRunning();
    const double sampleRate = audio.getSampleRate();
    frames.drain(connected);
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (std::any_of(frames.input.begin(), frames.input.begin() + 2 * frames.count,
                    [](float x) { return std::abs(x) > 0.0001f; }))
        lastSignal = now;
#if JUCE_LINUX
    // Continue draining the capture queue every tick so incoming audio wakes
    // the view immediately. Only throttle once even the 90 dB peak has faded.
    if (connected && now - lastSignal > 7000.0 && now - lastPaintRequest < 100.0)
        return;
    lastPaintRequest = now;
#endif
    auto snapshot = connected ? analyzer.getSnapshot() : SpectrumAnalyzer::Snapshot {};
    snapshot.active = connected && now - lastSignal < 100.0;
    if (frames.count == 0 && !snapshot.active)
    {
        frames.count = juce::jlimit(1, MonitorFrames::capacity, static_cast<int>(sampleRate / 60));
        std::fill_n(frames.input.begin(), 2 * frames.count, 0.0f);
    }
    preview.process(frames);
    goniometer.setFrames(frames.input.data(), frames.count, frames.output.data(), frames.count);
    levelMeter.setFrames(frames.input.data(), frames.count, frames.output.data(), frames.count);

    if (connected && visualizer.needsWaveform())
        waveform.getRecent(juce::jmax(256, static_cast<int>(sampleRate * 0.022)), waveformScratch);
    else
        waveformScratch.clear();
    visualizer.updateData(snapshot, waveformScratch);
    header.setActive(snapshot.active);

    if (audio.isRunning())
    {
        static const juce::String kListeningText("listening for audio...");
        if (!snapshot.active)
            header.setDeviceInfo(kListeningText);
        else
            header.setDeviceInfo(cachedDeviceInfoText); // built once in startAudio(), not reconstructed every tick
    }

    // Spectrum already schedules its own repaint with the new traces.
    if (visualizer.getActiveIndex() != 0)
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

    area = area.reduced(12);
    const int stereoHeight = juce::jmin(200, area.getHeight() / 3);
    auto stereoRow = area.removeFromBottom(stereoHeight);
    area.removeFromBottom(kGap);

    auto gonArea = stereoRow.removeFromLeft(stereoHeight);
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
