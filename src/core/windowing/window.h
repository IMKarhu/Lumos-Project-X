#pragma once
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "types.h"
#include <string>
#include <functional>
#include <vector>

namespace Lumos
{
    class EventBus;
    class Window
    {
        public:
            Window() = default;
            Window(const Window& win) = delete;
            Window& operator=(const Window& win) = delete;
            ~Window();

            bool initWindow(i32 width, i32 height, const std::string& title);
            GLFWwindow *handle() const;
            i32 width() const;
            i32 height() const;
            std::vector<const char*> instanceExtensions();

            bool shouldClose() const;
            void pollEvents();
            void waitEvents();
            void swapBuffers();
            void setWindowTitle(const std::string& title);
            void setWindowShouldClose(bool close);
            void windowDimensions(i32& width, i32& height);
            // in screen coordinates, the same space as cursor positions
            void windowSize(i32& width, i32& height) const;
            void setResizeCallback(std::function<void(i32, i32)> callback);
            void setEventBus(EventBus* eventbus);
        private:
            GLFWwindow *m_window = nullptr;
            i32 m_width = 0;
            i32 m_height = 0;
            std::string m_title = "";
            bool m_windowresized = false;
            std::function<void(int, int)> m_resizecallback;
            EventBus* m_eventbus = nullptr;

            bool m_firstcursor = true;
            f64 m_lastcursorx = 0.0;
            f64 m_lastcursory = 0.0;

            static void windowResizeCallback(GLFWwindow *window, i32 width, i32 height);
            static void keyCallback(GLFWwindow *window, i32 key, i32 scancode, i32 action, i32 mods);
            static void cursorCallback(GLFWwindow* window, f64 xpos, f64 ypos);
            static void mouseClickCallback(GLFWwindow* window, i32 button, i32 action, i32 mods);
            static void scrollcallback(GLFWwindow* window, f64 xoffset, f64 yoffset);
    };
}
