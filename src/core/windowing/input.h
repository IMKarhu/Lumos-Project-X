#pragma once
#include <glm/glm.hpp>
#include <unordered_set>

namespace Lumos
{
    class EventBus;

    /*
     * Keyboard and mouse state for the current frame, fed by the EventBus.
     * Pressed/released are true only on the frame the change happened.
     * Keys and buttons are GLFW codes.
     */
    class Input
    {
    public:
        void attach(EventBus& eventbus);
        void newFrame();

        bool keyDown(int key) const;
        bool keyPressed(int key) const;
        bool keyReleased(int key) const;

        bool mouseDown(int button) const;
        bool mousePressed(int button) const;
        bool mouseReleased(int button) const;

        glm::vec2 mousePosition() const;
        float scrollDelta() const;

    private:
        std::unordered_set<int> m_keysdown;
        std::unordered_set<int> m_keyspressed;
        std::unordered_set<int> m_keysreleased;
        std::unordered_set<int> m_buttonsdown;
        std::unordered_set<int> m_buttonspressed;
        std::unordered_set<int> m_buttonsreleased;
        glm::vec2 m_mouseposition{0.0f};
        float m_scroll = 0.0f;
    };
} //namespace Lumos
