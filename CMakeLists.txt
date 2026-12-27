cmake_minimum_required(VERSION 3.22)

project(Pulse VERSION 0.1.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Keep JUCE's optional examples/extras disabled: Pulse only needs the core framework.
include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.1
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(Pulse
    PRODUCT_NAME "Pulse"
    COMPANY_NAME "Pulse"
    BUNDLE_ID "com.pulse.visualizer"
    VERSION "0.1.2"
    # Embed the Windows icon into Pulse.exe (Explorer/taskbar/window).
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Source/Pulse_big.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Source/Pulse_small.png"
)

juce_generate_juce_header(Pulse)

target_sources(Pulse
    PRIVATE
        Source/Main.cpp
        Source/MainComponent.h
        Source/MainComponent.cpp
        Source/AudioEngine.h
        Source/AudioEngine.cpp
        Source/SpectrumAnalyzer.h
        Source/SpectrumAnalyzer.cpp
        Source/PulseTheme.h
        Source/VisualizerMode.h
        Source/VisualizerSettings.h
        Source/BandEnergy.h
        Source/CurveUtils.h
        Source/VisualizerComponent.h
        Source/VisualizerComponent.cpp
        Source/FxVisualizer/EqCurveModel.cpp
        Source/FxVisualizer/EqGraphView.cpp
        Source/FxVisualizer/GoniometerView.cpp
        Source/FxVisualizer/LevelMeterView.cpp
        Source/FxVisualizer/MonitorSpectrum.cpp
        Source/VisualizerModeManager.h
        Source/VisualizerModeManager.cpp
        Source/ModeFilledSpectrum.h
        Source/ModeFilledSpectrum.cpp
        Source/ModeWaveform.h
        Source/ModeWaveform.cpp
        Source/ModeCircular.h
        Source/ModeCircular.cpp
        Source/ModeMirror.h
        Source/ModeMirror.cpp
        Source/ModeParticles.h
        Source/ModeParticles.cpp
        Source/WaveformBuffer.h
        Source/WaveformBuffer.cpp
        Source/IconButton.h
        Source/IconButton.cpp
        Source/HeaderBar.h
        Source/HeaderBar.cpp
        Source/ModeSelectorBar.h
        Source/ModeSelectorBar.cpp
        Source/SettingsPanel.h
        Source/SettingsPanel.cpp
        Source/DeviceSelectorControl.h
        Source/DeviceSelectorControl.cpp
        Source/AppearanceSlider.h
        Source/AppearanceSlider.cpp
        Source/NowPlayingComponent.h
        Source/NowPlayingComponent.cpp
        Source/NowPlayingManager.h
        Source/NowPlayingManager.cpp
)

target_compile_definitions(Pulse
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(Pulse
    PRIVATE
        juce::juce_audio_devices
        juce::juce_dsp
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
target_include_directories(Pulse PRIVATE Source)

if(WIN32)
    target_sources(Pulse PRIVATE Source/Platform/Windows/AudioEngine.cpp)
    target_compile_definitions(Pulse PRIVATE _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS)
    target_link_libraries(Pulse PRIVATE ole32 avrt windowsapp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    option(PULSE_ENABLE_OPENGL "Enable Linux GPU rendering when EGL and GL are available" ON)
    if(PULSE_ENABLE_OPENGL)
        pkg_check_modules(PULSE_GL QUIET egl gl)
        if(PULSE_GL_FOUND)
            target_link_libraries(Pulse PRIVATE juce::juce_opengl)
            target_compile_definitions(Pulse PRIVATE PULSE_LINUX_OPENGL=1)
        else()
            message(STATUS "EGL or GL development files unavailable, using software rendering")
        endif()
    endif()
    pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
    add_library(PulseOutputs STATIC
        Source/Platform/Linux/OutputMonitor.cpp
        Source/Platform/Linux/MonitorCapture.cpp)
    target_link_libraries(PulseOutputs PRIVATE PkgConfig::PULSE)

    target_sources(Pulse PRIVATE Source/Platform/Linux/AudioEngine.cpp)
    target_link_libraries(Pulse PRIVATE PulseOutputs)
else()
    message(FATAL_ERROR "Pulse supports Windows and Linux")
endif()

include(CTest)

if(BUILD_TESTING)
    juce_add_console_app(PulseCoreTests
        PRODUCT_NAME "Pulse Core Tests"
    )

    juce_generate_juce_header(PulseCoreTests)

    target_sources(PulseCoreTests
        PRIVATE
            Tests/PulseCoreTests.cpp
            Source/FxVisualizer/MonitorSpectrum.cpp
            Source/FxVisualizer/EqCurveModel.cpp
            Source/SpectrumAnalyzer.cpp
            Source/WaveformBuffer.cpp
    )

    target_include_directories(PulseCoreTests PRIVATE Source)

    target_compile_definitions(PulseCoreTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )

    target_link_libraries(PulseCoreTests
        PRIVATE
            juce::juce_dsp
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    add_test(NAME PulseCoreTests COMMAND PulseCoreTests)

    if(TARGET PulseOutputs)
        add_executable(LinuxAudioTests Tests/LinuxAudioTests.cpp)
        target_include_directories(LinuxAudioTests PRIVATE Source/Platform/Linux)
        target_link_libraries(LinuxAudioTests PRIVATE PulseOutputs)
        add_test(NAME LinuxAudioTests COMMAND LinuxAudioTests)
        add_test(NAME LinuxNoServer COMMAND LinuxAudioTests --expect-no-server)
        set_tests_properties(LinuxNoServer PROPERTIES
            ENVIRONMENT "PULSE_SERVER=unix:/dev/null/pulse"
            TIMEOUT 5)
    endif()
endif()
