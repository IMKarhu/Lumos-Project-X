#include "window.h"
#include "events.h"

namespace Lumos
{
    Window& userptr(GLFWwindow* window)
    {
        return *static_cast<Window*>(glfwGetWindowUserPointer(window));
    }

    void windowResizeCallback(GLFWwindow *window, i32 width, i32 height)
    {
        Window& w = userptr(window);
        w.m_width = width;
        w.m_height = height;
        w.m_resized = true;
    }

    void keyCallback(GLFWwindow *window, i32 key, i32 scancode, i32 action, i32 mods)
    {
        Window& w = userptr(window);
        if (!w.m_eventbus) {
            return;
        }
        KeyPressEvent event;
        event.key = key;
        event.scancode = scancode;
        event.action = action;
        event.mods = mods;
        w.m_eventbus->publish(event);
    }

    void cursorCallback(GLFWwindow* window, f64 xpos, f64 ypos)
    {
        Window& w = userptr(window);
        if (w.m_firstcursor) {
            w.m_lastcursorx = xpos;
            w.m_lastcursory = ypos;
            w.m_firstcursor = false;
        }
        if (w.m_eventbus) {
            CursorMoveEvent event;
            event.x = xpos - w.m_lastcursorx;
            event.y = w.m_lastcursory - ypos;
            w.m_eventbus->publish(event);

            CursorMoveRawEvent rawevent;
            rawevent.x = xpos;
            rawevent.y = ypos;
            w.m_eventbus->publish(rawevent);
        }
        w.m_lastcursorx = xpos;
        w.m_lastcursory = ypos;
    }

    void mouseClickCallback(GLFWwindow* window, i32 button, i32 action, i32 mods)
    {
        Window& w = userptr(window);
        if (!w.m_eventbus) {
            return;
        }
        MouseClickEvent event;
        event.button = button;
        event.action = action;
        event.mods = mods;
        w.m_eventbus->publish(event);
    }

    void scrollcallback(GLFWwindow* window, f64 xoffset, f64 yoffset)
    {
        Window& w = userptr(window);
        if (!w.m_eventbus) {
            return;
        }
        ScrollEvent event;
        event.xoffset = xoffset;
        event.yoffset = yoffset;
        w.m_eventbus->publish(event);
    }

    bool createWindow(Window& window, i32 width, i32 height, const char* title)
    {
        if(!glfwInit()) {
            return false;
        }

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

        window.m_window = glfwCreateWindow(width, height, title, nullptr, nullptr);
        if(!window.m_window) {
            glfwTerminate();
            return false;
        }

        glfwSetWindowUserPointer(window.m_window, &window);
        glfwSetFramebufferSizeCallback(window.m_window, windowResizeCallback);
        glfwSetKeyCallback(window.m_window, keyCallback);
        glfwSetCursorPosCallback(window.m_window, cursorCallback);
        glfwSetMouseButtonCallback(window.m_window, mouseClickCallback);
        glfwSetScrollCallback(window.m_window, scrollcallback);
        glfwGetFramebufferSize(window.m_window, &window.m_width, &window.m_height);
        return true;
    }

    void destroyWindow(Window& window)
    {
        if (!window.m_window) {
            return;
        }
        glfwDestroyWindow(window.m_window);
        glfwTerminate();
    }

    void pollWindowEvents()
    {
        glfwPollEvents();
    }

    void waitWindowEvents()
    {
        glfwWaitEvents();
    }

    bool shouldWindowClose(Window& window)
    {
        return glfwWindowShouldClose(window.m_window);
    }

    void closeWindow(Window& window)
    {
        glfwSetWindowShouldClose(window.m_window, true);
    }

    void setWindowTitle(Window& window, const char* title)
    {
        glfwSetWindowTitle(window.m_window, title);
    }

    glm::ivec2 framebufferSize(const Window& window)
    {
        glm::ivec2 size{0};
        glfwGetFramebufferSize(window.m_window, &size.x, &size.y);
        return size;
    }

    glm::ivec2 windowSize(const Window& window)
    {
        glm::ivec2 size{0};
        glfwGetWindowSize(window.m_window, &size.x, &size.y);
        return size;
    }

    std::span<const char* const> requiredInstanceExtensions()
    {
        u32 count = 0;
        const char** glfwextensions;
        glfwextensions = glfwGetRequiredInstanceExtensions(&count);
        return { glfwextensions, count };
    }
}// namespace Lumos

