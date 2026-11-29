#pragma once
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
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

            bool initWindow(int width, int height, const std::string& title);
            GLFWwindow *handle() const;
            int width() const;
            int height() const;
            std::vector<const char*> instanceExtensions();

            bool shouldClose() const;
            void pollEvents();
            void waitEvents();
            void swapBuffers();
            void setWindowTitle(const std::string& title);
            void setWindowShouldClose(bool close);
            void windowDimensions(int& width, int& height);
            // in screen coordinates, the same space as cursor positions
            void windowSize(int& width, int& height) const;
            void setResizeCallback(std::function<void(int, int)> callback);
            void setEventBus(EventBus* eventbus);
        private:
            GLFWwindow *m_window = nullptr;
            int m_width = 0;
            int m_height = 0;
            std::string m_title = "";
            bool m_windowresized = false;
            std::function<void(int, int)> m_resizecallback;
            EventBus* m_eventbus = nullptr;

            bool m_firstcursor = true;
            double m_lastcursorx = 0.0;
            double m_lastcursory = 0.0;

            static void windowResizeCallback(GLFWwindow *window, int width, int height);
            static void keyCallback(GLFWwindow *window, int key, int scancode, int action, int mods);
            static void cursorCallback(GLFWwindow* window, double xpos, double ypos);
            static void mouseClickCallback(GLFWwindow* window, int button, int action, int mods);
            static void scrollcallback(GLFWwindow* window, double xoffset, double yoffset);
    };
}
