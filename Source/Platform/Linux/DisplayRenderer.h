#pragma once

#include <JuceHeader.h>
#include <atomic>

// The context paints the whole content tree, including settings and popovers.
// JUCE acquires its message lock before calling the existing component painters.
class DisplayRenderer final : private juce::OpenGLRenderer, private juce::Timer
{
public:
    DisplayRenderer() = default;
    ~DisplayRenderer() override
    {
        stopTimer();
        context.detach();
    }

    void attach(juce::Component& target)
    {
        if (juce::SystemStats::getEnvironmentVariable("PULSE_RENDERER", {}).equalsIgnoreCase("software"))
            return;

        context.setRenderer(this);
        context.setImageCacheSize(32 * 1024 * 1024);
        context.setContinuousRepainting(false);
        context.attachTo(target);
        // Failed EGL initialisation may leave an attached component with no
        // renderer callbacks. Restore the native peer on the message thread.
        startTimer(500);
    }

private:
    enum class State { starting, ready, unavailable };
    std::atomic<State> state { State::starting };
    int attempts = 0;
    juce::OpenGLContext context;

    void newOpenGLContextCreated() override
    {
        const auto* name = juce::gl::glGetString(juce::gl::GL_RENDERER);
        const auto renderer = juce::String::fromUTF8(reinterpret_cast<const char*>(name));
        const bool software = renderer.isEmpty() || renderer.containsIgnoreCase("llvmpipe")
                           || renderer.containsIgnoreCase("softpipe") || renderer.containsIgnoreCase("swrast")
                           || renderer.containsIgnoreCase("software rasterizer") || renderer.containsIgnoreCase("swiftshader");
        juce::Logger::writeToLog("Pulse OpenGL device: " + renderer);
        if (software || !context.areShadersAvailable())
            state.store(State::unavailable);
        else
            state.store(State::ready);
    }

    void renderOpenGL() override {}
    void openGLContextClosing() override { state.store(State::starting); }

    void timerCallback() override
    {
        const auto status = state.load();
        auto* target = context.getTargetComponent();
        if (status == State::ready || target == nullptr || !target->isShowing())
        {
            attempts = 0;
            return;
        }
        if (status == State::starting && ++attempts < 6)
            return;

        stopTimer();
        juce::Logger::writeToLog("Pulse falling back to software rendering");
        context.detach();
        target->repaint();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DisplayRenderer)
};
