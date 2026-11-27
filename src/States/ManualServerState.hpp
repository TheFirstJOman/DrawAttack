#ifndef DRAWATTACK_MANUALSERVERSTATE_HPP
#define DRAWATTACK_MANUALSERVERSTATE_HPP

#include "State.hpp"
#include "../GUI/Button.hpp"
#include "../Keyboard/Keyboard.hpp"
#include "../Network/ServerAddress.hpp"
#include <cpp3ds/Graphics/Text.hpp>
#include <cpp3ds/Graphics/Texture.hpp>

namespace DrawAttack {

class ManualServerState : public State
{
public:
    ManualServerState(StateStack& stack, Context& context);

    virtual void renderTopScreen(cpp3ds::Window& window);
    virtual void renderBottomScreen(cpp3ds::Window& window);
    virtual bool update(float delta);
    virtual bool processEvent(const cpp3ds::Event& event);

private:
    enum PendingAction { NoPendingAction, ConnectAction, SubmitAction };
    bool readAddress(ServerAddress& address);
    void connectToAddress();
    void submitAddressForReview();

    cpp3ds::Texture m_buttonTexture;
    cpp3ds::Text m_kicker;
    cpp3ds::Text m_title;
    cpp3ds::Text m_addressText;
    cpp3ds::Text m_help;
    cpp3ds::Text m_footer;
    gui3ds::Button m_buttonConnect;
    gui3ds::Button m_buttonSubmit;
    util3ds::Keyboard m_keyboard;
    std::string m_address;
    bool m_replaceAddressOnNextInput;
    PendingAction m_pendingAction;
    unsigned int m_loadingFrames;
    bool m_loading;
    cpp3ds::Text m_loadingTextTop;
    cpp3ds::Text m_loadingTextBottom;
};

} // namespace DrawAttack

#endif // DRAWATTACK_MANUALSERVERSTATE_HPP
