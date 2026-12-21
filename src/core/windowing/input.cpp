#include "input.h"
#include "events.h"
#include "window.h"

namespace Lumos
{
    namespace
    {
        template<size_t N>
        bool inrange(int code) {
            return code >= 0 && code < static_cast<int>(N);
        }
        template<size_t N>
        void setbit(std::bitset<N>& bits, int code, bool value = true) {
            if (inrange<N>(code)) {
                bits.set(static_cast<size_t>(code), value);
            }
        }
        template<size_t N>
        bool testbit(const std::bitset<N>& bits, int code) {
            return inrange<N>(code) && bits.test(static_cast<size_t>(code));
        }
        static_assert(GLFW_KEY_LAST < Input::KEYCOUNT);
        static_assert(GLFW_MOUSE_BUTTON_LAST < Input::BUTTONCOUNT);

    }

    void Input::attach(EventBus& eventbus)
    {
        eventbus.subscribe<KeyPressEvent>([this](const KeyPressEvent& e) {
            if (e.action == GLFW_PRESS) {
                setbit(m_keysdown, e.key);
                setbit(m_keyspressed, e.key);
                setbit(m_fixedkeyspressed, e.key);
            } else if (e.action == GLFW_RELEASE) {
                setbit(m_keysdown, e.key, false);
                setbit(m_keysreleased, e.key);
                setbit(m_fixedkeysreleased, e.key);
            }
        });
        eventbus.subscribe<MouseClickEvent>([this](const MouseClickEvent& e) {
            if (e.action == GLFW_PRESS) {
                setbit(m_buttonsdown, e.button);
                setbit(m_buttonspressed, e.button);
                setbit(m_fixedbuttonspressed, e.button);
            } else if (e.action == GLFW_RELEASE) {
                setbit(m_buttonsdown, e.button, false);
                setbit(m_buttonsreleased, e.button);
                setbit(m_fixedbuttonsreleased, e.button);
            }
        });
        eventbus.subscribe<CursorMoveRawEvent>([this](const CursorMoveRawEvent& e) {
            m_mouseposition = {static_cast<float>(e.x), static_cast<float>(e.y)};
        });
        eventbus.subscribe<ScrollEvent>([this](const ScrollEvent& e) {
            m_scroll += static_cast<float>(e.yoffset);
        });
    }

    void Input::newFrame()
    {
        m_keyspressed.reset();
        m_keysreleased.reset();
        m_buttonspressed.reset();
        m_buttonsreleased.reset();
        m_scroll = 0.0f;
    }

    void Input::beginFixedStep()
    {
        m_fixedStep = true;
    }

    void Input::endFixedStep()
    {
        m_fixedStep = false;
        m_fixedkeyspressed.reset();
        m_fixedkeysreleased.reset();
        m_fixedbuttonspressed.reset();
        m_fixedbuttonsreleased.reset();
    }

    void Input::setBlocked(bool keyboard, bool mouse)
    {
        m_blockedkeyboard = keyboard;
        m_blockedmouse = mouse;
    }


    bool Input::keyDown(int key) const
    {
        return !m_blockedkeyboard && testbit(m_keysdown, key);
    }
    bool Input::keyPressed(int key) const
    {
        return !m_blockedkeyboard && testbit((m_fixedStep ? m_fixedkeyspressed : m_keyspressed), key);
    }

    bool Input::keyReleased(int key) const
    {
        return !m_blockedkeyboard && testbit((m_fixedStep ? m_fixedkeysreleased : m_keysreleased), key);
    }

    bool Input::mouseDown(int button) const
    {
        return !m_blockedmouse && testbit(m_buttonsdown, button);
    }

    bool Input::mousePressed(int button) const
    {
        return !m_blockedmouse && testbit((m_fixedStep ? m_fixedbuttonspressed : m_buttonspressed), button);
    }
    bool Input::mouseReleased(int button) const
    {
        return !m_blockedmouse && testbit((m_fixedStep ? m_fixedbuttonsreleased : m_buttonsreleased), button);
    }

    glm::vec2 Input::mousePosition() const
    {
        return m_mouseposition;
    }

    float Input::scrollDelta() const
    {
        return m_blockedmouse ? 0.0f : m_scroll;
    }
} //namespace Lumos
