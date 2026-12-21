#pragma once
#include <glm/glm.hpp>
#include <bitset>
#include "types.h"

namespace Lumos
{
    class EventBus;

    class Input
    {
    public:
        static constexpr int KEYCOUNT = 512;
        static constexpr int BUTTONCOUNT = 8;

        void attach(EventBus& eventbus);
        void newFrame();
        void beginFixedStep();
        void endFixedStep();
        void setBlocked(bool keyboard, bool mouse);

        bool keyDown(int key) const;
        bool keyPressed(int key) const;
        bool keyReleased(int key) const;

        bool mouseDown(int button) const;
        bool mousePressed(int button) const;
        bool mouseReleased(int button) const;

        glm::vec2 mousePosition() const;
        f32 scrollDelta() const;

    private:
        using keybits = std::bitset<KEYCOUNT>;
        using buttonbits = std::bitset<BUTTONCOUNT>;
        keybits m_keysdown;
        keybits m_keyspressed;
        keybits m_keysreleased;
        keybits m_fixedkeyspressed;
        keybits m_fixedkeysreleased;
        buttonbits m_buttonsdown;
        buttonbits m_buttonspressed;
        buttonbits m_buttonsreleased;
        buttonbits m_fixedbuttonspressed;
        buttonbits m_fixedbuttonsreleased;

        glm::vec2 m_mouseposition{0.0f};
        f32 m_scroll = 0.0f;
        bool m_fixedStep = false;
        bool m_blockedkeyboard = false;
        bool m_blockedmouse = false;
    };
} //namespace Lumos
