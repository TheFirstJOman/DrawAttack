#ifndef DRAWATTACK_SERVERSOURCESTATE_HPP
#define DRAWATTACK_SERVERSOURCESTATE_HPP

#include "State.hpp"
#include "../GUI/Button.hpp"
#include <cpp3ds/Graphics/Text.hpp>
#include <cpp3ds/Graphics/Texture.hpp>

namespace DrawAttack {

class ServerSourceState : public State
{
public:
    ServerSourceState(StateStack& stack, Context& context);

    virtual void renderTopScreen(cpp3ds::Window& window);
    virtual void renderBottomScreen(cpp3ds::Window& window);
    virtual bool update(float delta);
    virtual bool processEvent(const cpp3ds::Event& event);

private:
    cpp3ds::Texture m_buttonTexture;
    cpp3ds::Text m_kicker;
    cpp3ds::Text m_title;
    cpp3ds::Text m_help;
    cpp3ds::Text m_bottomTitle;
    cpp3ds::Text m_bottomFooter;
    gui3ds::Button m_buttonOnline;
    gui3ds::Button m_buttonRooms;
    gui3ds::Button m_buttonManual;
};

} // namespace DrawAttack

#endif // DRAWATTACK_SERVERSOURCESTATE_HPP
