#include "input.h"
#include "events.h"
#include "window.h"

namespace Lumos
{
    void Input::attach(EventBus& eventbus)
    {
        eventbus.subscribe<KeyPressEvent>([this](const KeyPressEvent& e) {
            if (e.action == GLFW_PRESS) {
                m_keysdown.insert(e.key);
                m_keyspressed.insert(e.key);
            } else if (e.action == GLFW_RELEASE) {
                m_keysdown.erase(e.key);
                m_keysreleased.insert(e.key);
            }
        });
        eventbus.subscribe<MouseClickEvent>([this](const MouseClickEvent& e) {
            if (e.action == GLFW_PRESS) {
                m_buttonsdown.insert(e.button);
                m_buttonspressed.insert(e.button);
            } else if (e.action == GLFW_RELEASE) {
                m_buttonsdown.erase(e.button);
                m_buttonsreleased.insert(e.button);
            }
        });
        eventbus.subscribe<CursorMoveRawEvent>([this](const CursorMoveRawEvent& e) {
            m_mouseposition = {static_cast<float>(e.x), static_cast<float>(e.y)};
        });
        eventbus.subscribe<ScrollEvent>([this](const ScrollEvent& e) {
            m_scroll += static_cast<float>(e.yoffset);
        });
    }

    // call before polling events
    void Input::newFrame()
    {
        m_keyspressed.clear();
        m_keysreleased.clear();
        m_buttonspressed.clear();
        m_buttonsreleased.clear();
        m_scroll = 0.0f;
    }

    bool Input::keyDown(int key) const { return m_keysdown.contains(key); }
    bool Input::keyPressed(int key) const { return m_keyspressed.contains(key); }
    bool Input::keyReleased(int key) const { return m_keysreleased.contains(key); }

    bool Input::mouseDown(int button) const { return m_buttonsdown.contains(button); }
    bool Input::mousePressed(int button) const { return m_buttonspressed.contains(button); }
    bool Input::mouseReleased(int button) const { return m_buttonsreleased.contains(button); }

    glm::vec2 Input::mousePosition() const { return m_mouseposition; }
    float Input::scrollDelta() const { return m_scroll; }
} //namespace Lumos
