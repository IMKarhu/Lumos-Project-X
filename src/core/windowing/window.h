#pragma once
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "types.h"

#include <glm/glm.hpp>
#include <span>

namespace Lumos
{
    class EventBus;

    struct Window
    {
        GLFWwindow* m_window = nullptr;
        EventBus* m_eventbus = nullptr;
        i32 m_width = 0;
        i32 m_height = 0;
        bool m_resized = false;
        bool m_firstcursor = true;
        f64 m_lastcursorx = 0.0;
        f64 m_lastcursory = 0.0;
    };

    [[nodiscard]] bool createWindow(Window& window, i32 width, i32 height, const char* title);
    void destroyWindow(Window& window);

    void pollWindowEvents();
    void waitWindowEvents();
    bool shouldWindowClose(Window& window);
    void closeWindow(Window& window);
    void setWindowTitle(Window& window, const char* title);
    glm::ivec2 framebufferSize(const Window& window);
    glm::ivec2 windowSize(const Window& window);
    std::span<const char* const> requiredInstanceExtensions();
}
