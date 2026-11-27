#include "DrawAttack.hpp"
#include "GameAudio.hpp"
#include "ShutdownDiagnostics.hpp"
#include "States/TitleState.hpp"
#include "States/ServerSelectState.hpp"
#include "States/ServerSourceState.hpp"
#include "States/ManualServerState.hpp"
#include "States/RoomHubState.hpp"
#include "States/PlayState.hpp"
#include "States/PauseState.hpp"
#include "States/TransitionMessageState.hpp"
#include "States/NameSelectState.hpp"
#include "States/LoadingState.hpp"
#include "Notification.hpp"
#include "ServerListItem.hpp"
#include "SpeechBubble.hpp"
#include "States/ColorPickerState.hpp"


using namespace cpp3ds;
using namespace TweenEngine;

namespace DrawAttack {


DrawAttack::DrawAttack()
: m_color(cpp3ds::Color::Black)
, m_stateStack(State::Context(m_client, m_name, m_data, m_transition, m_color))
{
	GameAudio::initialize();
	GameAudio::startMusic();
	m_stateStack.registerState<TitleState>(States::Title);
	m_stateStack.registerState<ServerSelectState>(States::ServerSelect);
	m_stateStack.registerState<ServerSourceState>(States::ServerSource);
	m_stateStack.registerState<ManualServerState>(States::ManualServer);
	m_stateStack.registerState<RoomHubState>(States::RoomHub);
	m_stateStack.registerState<NameSelectState>(States::NameSelect);
	m_stateStack.registerState<PlayState>(States::Play);
	m_stateStack.registerState<PauseState>(States::Pause);
	m_stateStack.registerState<TransitionMessageState>(States::TransitionMessage);
	m_stateStack.registerState<LoadingState>(States::Loading);
	m_stateStack.registerState<ColorPickerState>(States::ColorPicker);
	m_stateStack.pushState(States::Title);
}

DrawAttack::~DrawAttack()
{
    shutdownTrace("DRAWATTACK_DTOR_BEGIN");
    shutdownTrace("CLIENT_SHUTDOWN_BEGIN");
    m_client.shutdown();
    shutdownTrace("CLIENT_SHUTDOWN_END");
    shutdownTrace("GAMEAUDIO_SHUTDOWN_BEGIN");
    GameAudio::shutdown();
    shutdownTrace("GAMEAUDIO_SHUTDOWN_END");
    shutdownTrace("STATESTACK_SHUTDOWN_BEGIN");
    m_stateStack.shutdown();
    shutdownTrace("STATESTACK_SHUTDOWN_END");
    Notification::releaseGraphicsResources();
    shutdownTrace("NOTIFICATION_RESOURCES_RELEASED");
    ServerListItem::releaseGraphicsResources();
    shutdownTrace("SERVERLIST_RESOURCES_RELEASED");
    SpeechBubble::releaseGraphicsResources();
    shutdownTrace("DRAWATTACK_DTOR_BODY_END");
}

void DrawAttack::update(float delta)
{
	// APT restore callbacks only request music restart. Process it here after
	// libctru has completed DSP wakeup and the main loop is running again.
	GameAudio::processLifecycle();
	// Need to update before checking if empty
	m_stateStack.update(delta);
	if (m_stateStack.isEmpty())
		exit();

	Notification::update(delta);
}

void DrawAttack::processEvent(Event& event)
{
	m_stateStack.processEvent(event);
}

void DrawAttack::renderTopScreen(Window& window)
{
	window.clear(Color::White);
	m_stateStack.renderTopScreen(window);
	window.setView(window.getDefaultView());
	for (auto& notification : Notification::notifications)
		window.draw(*notification);
}

void DrawAttack::renderBottomScreen(Window& window)
{
	window.clear(Color(100, 100, 220));
	m_stateStack.renderBottomScreen(window);
}


} // namespace DrawAttack
