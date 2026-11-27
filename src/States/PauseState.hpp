#ifndef DRAWATTACK_PAUSESTATE_HPP
#define DRAWATTACK_PAUSESTATE_HPP

#include "State.hpp"
#include "../GUI/Button.hpp"
#include <cpp3ds/Graphics/Sprite.hpp>
#include <cpp3ds/Graphics/Text.hpp>
#include <cpp3ds/Graphics/RectangleShape.hpp>

namespace DrawAttack {

class PauseState : public State
{
public:
    PauseState(StateStack& stack, Context& context);

    virtual void renderTopScreen(cpp3ds::Window& window);
    virtual void renderBottomScreen(cpp3ds::Window& window);
    virtual bool update(float delta);
    virtual bool processEvent(const cpp3ds::Event& event);

private:
    enum ConfirmAction {
        NoConfirmation,
        ConfirmQuit,
        ConfirmDisconnect
    };

    void refreshAudioLabels();
    void confirmSelectedAction();

    cpp3ds::Texture m_texture;
    ConfirmAction m_confirmAction;
    gui3ds::Button m_buttonBgm;
    gui3ds::Button m_buttonEffects;
    gui3ds::Button m_buttonQuit;
    gui3ds::Button m_buttonDisconnect;
    gui3ds::Button m_buttonResume;
    gui3ds::Button m_buttonConfirm;
    gui3ds::Button m_buttonCancel;
};

} // namespace DrawAttack

#endif // DRAWATTACK_PAUSESTATE_HPP
