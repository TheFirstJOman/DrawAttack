#ifndef DRAWATTACK_SERVERSELECTSTATE_HPP
#define DRAWATTACK_SERVERSELECTSTATE_HPP

#include "State.hpp"
#include "../ServerList.hpp"
#include "../GUI/Button.hpp"

namespace DrawAttack {

class ServerSelectState : public State
{
public:
	ServerSelectState(StateStack& stack, Context& context);

	virtual void renderTopScreen(cpp3ds::Window& window);
	virtual void renderBottomScreen(cpp3ds::Window& window);
	virtual bool update(float delta);
	virtual bool processEvent(const cpp3ds::Event& event);

private:
	enum PendingAction { NoAction, RefreshAction, ConnectAction };
	void scheduleAction(PendingAction action, const cpp3ds::String& message);
	void runPendingAction();
	void connectSelectedServer();
	PendingAction m_pendingAction;
	unsigned int m_loadingFrames;
	bool m_loading;
	bool m_directoryChecking;
	std::string m_pendingHost;
	unsigned short m_pendingPort;
	cpp3ds::Text m_loadingTextTop;
	cpp3ds::Text m_loadingTextBottom;
	cpp3ds::Text m_kicker;
	cpp3ds::Text m_caption;
	cpp3ds::Text m_help;
	cpp3ds::Text m_hint;
	cpp3ds::Text m_pageHint;
	ServerList m_serverList;
	cpp3ds::Texture m_buttonTexture;
	gui3ds::Button m_buttonConnect;
	gui3ds::Button m_buttonRefresh;
};

} // namespace DrawAttack

#endif // DRAWATTACK_SERVERSELECTSTATE_HPP
