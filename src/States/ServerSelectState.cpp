#include "ServerSelectState.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include "../Notification.hpp"
#include <sstream>

namespace DrawAttack {

ServerSelectState::ServerSelectState(StateStack& stack, Context& context)
: State(stack, context)
, m_pendingAction(NoAction)
, m_loadingFrames(0)
, m_loading(true)
, m_directoryChecking(false)
, m_pendingPort(443)
{
	m_loadingTextTop.setCharacterSize(16);
	m_loadingTextTop.setStyle(cpp3ds::Text::Bold);
	m_loadingTextTop.setFillColor(ui::paper());
	m_loadingTextTop.setString(_("LOADING APPROVED SERVERS..."));
	m_loadingTextBottom.setCharacterSize(13);
	m_loadingTextBottom.setStyle(cpp3ds::Text::Bold);
	m_loadingTextBottom.setFillColor(ui::paper());
	m_loadingTextBottom.setString(_("LOADING APPROVED SERVERS..."));

	// Match the PBJ Global Rooms heading hierarchy and spacing.
	m_kicker.setString(_("APPROVED SERVER DIRECTORY"));
	m_kicker.setCharacterSize(12);
	m_kicker.setStyle(cpp3ds::Text::Bold);
	m_kicker.setFillColor(cpp3ds::Color(40, 135, 128));
	m_kicker.setPosition(24.f, 16.f);

	m_help.setString(_("Choose a server below, then connect."));
	m_help.setCharacterSize(15);
	m_help.setFillColor(cpp3ds::Color(55, 70, 90));
	m_help.setPosition(24.f, 86.f);

	m_hint.setString(_("Press SELECT to go back"));
	m_hint.setCharacterSize(9);
	m_hint.setStyle(cpp3ds::Text::Bold);
	m_hint.setFillColor(ui::muted());
	m_hint.setPosition(24.f, 218.f);

	m_pageHint.setCharacterSize(11);
	m_pageHint.setStyle(cpp3ds::Text::Bold);
	m_pageHint.setFillColor(ui::paper());
	m_pageHint.setPosition(8.f, 165.f);

	m_caption.setString(_("APPROVED SERVERS"));
	m_caption.setCharacterSize(30);
	m_caption.setStyle(cpp3ds::Text::Bold);
	m_caption.setFillColor(cpp3ds::Color(24, 34, 54));
	m_caption.setPosition(24.f, 39.f);

	m_buttonTexture.loadFromFile("images/button.9.png");

	// Two-button action dock mirrors the Global Rooms three-button dock.
	m_buttonRefresh.setTexture(&m_buttonTexture);
	m_buttonRefresh.setString(_("REFRESH"));
	m_buttonRefresh.setSize(146.f, 38.f);
	m_buttonRefresh.getText().setCharacterSize(12);
	m_buttonRefresh.setColor(cpp3ds::Color::White);
	m_buttonRefresh.setActiveColor(cpp3ds::Color(200, 255, 255));
	m_buttonRefresh.setTextColor(cpp3ds::Color::Black);
	m_buttonRefresh.setTextActiveColor(cpp3ds::Color::Blue);
	m_buttonRefresh.setPosition(6.f, 198.f);

	m_buttonRefresh.onClick([this]{
		scheduleAction(RefreshAction, _("LOADING APPROVED SERVERS..."));
	});

	m_buttonConnect.setTexture(&m_buttonTexture);
	m_buttonConnect.setString(_("CONNECT"));
	m_buttonConnect.setSize(146.f, 38.f);
	m_buttonConnect.getText().setCharacterSize(12);
	m_buttonConnect.setTextOffset(cpp3ds::Vector2f(-1, -1));
	m_buttonConnect.setColor(cpp3ds::Color::White);
	m_buttonConnect.setActiveColor(cpp3ds::Color(200, 255, 255));
	m_buttonConnect.setTextColor(cpp3ds::Color::Black);
	m_buttonConnect.setTextActiveColor(cpp3ds::Color::Blue);
	m_buttonConnect.setPosition(168.f, 198.f);

	m_buttonConnect.onClick([this]{
		ServerListItem* serverItem = m_serverList.getSelectedItem();
		if (serverItem) {
			if (!cpp3ds::Service::isEnabled(cpp3ds::Audio)) {
				Notification::spawn(_("Audio failed to initialize. Check DSP firmware."));
				return;
			}
			m_serverList.deselect();

			m_pendingHost = serverItem->getHost();
			m_pendingPort = serverItem->getPort();
			scheduleAction(ConnectAction, _("CONNECTING TO APPROVED SERVER..."));
		}
	});
	scheduleAction(RefreshAction, _("LOADING APPROVED SERVERS..."));
}

void ServerSelectState::scheduleAction(PendingAction action, const cpp3ds::String& message)
{
	m_pendingAction = action;
	m_loadingFrames = 1;
	m_loading = true;
	m_loadingTextTop.setString(message);
	m_loadingTextBottom.setString(message);
}

void ServerSelectState::runPendingAction()
{
	const PendingAction action = m_pendingAction;
	m_pendingAction = NoAction;
	if (action == RefreshAction) {
		m_serverList.reload();
		m_directoryChecking = m_serverList.isLoading();
	} else if (action == ConnectAction) {
		connectSelectedServer();
	}
}

void ServerSelectState::connectSelectedServer()
{
	if (getContext().client.connect(m_pendingHost, m_pendingPort) == cpp3ds::Socket::Done) {
		requestStackClear();
		requestStackPush(States::Play);
		requestStackPush(States::NameSelect);
	} else {
		const std::string& detail = getContext().client.getConnectionError();
		if (!detail.empty()) {
			const std::string visible = detail.size() > 100 ? detail.substr(0, 100) : detail;
			Notification::spawn(_("Connection failed: %s", visible.c_str()));
		} else {
			Notification::spawn(_("Connection failed: no diagnostic recorded."));
		}
	}
}

void ServerSelectState::renderTopScreen(cpp3ds::Window& window)
{
    ui::topBase(window);
    if (m_loading || m_directoryChecking) {
        ui::panel(window, 28.f, 62.f, 344.f, 118.f, ui::ink(), ui::coral());
        ui::label(window, "ONLINE DIRECTORY", 52.f, 83.f, 11, ui::gold(), true);
        const cpp3ds::FloatRect bounds = m_loadingTextTop.getLocalBounds();
        m_loadingTextTop.setPosition(200.f - bounds.width / 2.f, 119.f);
        window.draw(m_loadingTextTop);
        return;
    }
    // Keep the same top-screen frame, heading scale, and subtitle rhythm as
    // PBJ Global Rooms while retaining directory-specific wording.
    ui::panel(window,22.f,28.f,356.f,184.f,ui::paper(),ui::coral());
    ui::rect(window,39.f,67.f,72.f,3.f,ui::gold());
    window.draw(m_kicker);
    window.draw(m_caption);
    window.draw(m_help);
    window.draw(m_hint);
}

void ServerSelectState::renderBottomScreen(cpp3ds::Window& window)
{
    ui::bottomBase(window);
    if (m_loading || m_directoryChecking) {
        ui::panel(window, 16.f, 66.f, 288.f, 108.f, ui::ink(), ui::gold());
        ui::label(window, m_loading ? "CONTACTING DIRECTORY" : "CHECKING SERVER STATUS", 34.f, 83.f, 11, ui::teal(), true);
        const cpp3ds::FloatRect bounds = m_loadingTextBottom.getLocalBounds();
        m_loadingTextBottom.setPosition(160.f - bounds.width / 2.f, 119.f);
        window.draw(m_loadingTextBottom);
        return;
    }

    window.draw(m_serverList);
    std::ostringstream pageText;
    if (m_serverList.getPageCount() == 1 && m_serverList.getPage() == 0)
        pageText << "PAGE 1/1";
    else
        pageText << "PAGE " << (m_serverList.getPage() + 1) << "/" << m_serverList.getPageCount();
    pageText << "   |   L/R BROWSE   |   Y REFRESH";
    const std::string pageLabel = pageText.str();
    m_pageHint.setString(_("%s", pageLabel.c_str()));
    const cpp3ds::FloatRect pageBounds = m_pageHint.getLocalBounds();
    m_pageHint.setPosition(160.f - pageBounds.width / 2.f, 165.f);
    ui::panel(window, 9.f, 158.f, 302.f, 27.f, ui::ink(), ui::teal());
    ui::rect(window, 92.f, 159.f, 42.f, 2.f, ui::coral());
    ui::rect(window, 134.f, 159.f, 27.f, 2.f, ui::gold());
    window.draw(m_pageHint);
    if (!m_serverList.isLoading()) {
        window.draw(m_buttonRefresh);
        window.draw(m_buttonConnect);
    }
}

bool ServerSelectState::update(float delta)
{
	if (m_loading) {
		if (m_loadingFrames > 0) {
			--m_loadingFrames;
			return true;
		}
		m_loading = false;
		runPendingAction();
		return true;
	}
	m_serverList.update(delta);
	if (m_directoryChecking && !m_serverList.isLoading()) {
		m_directoryChecking = false;
		m_loadingTextTop.setString(_("SERVERS READY"));
		m_loadingTextBottom.setString(_("SERVERS READY"));
	}
	return true;
}

bool ServerSelectState::processEvent(const cpp3ds::Event& event)
{
	if (m_loading || m_directoryChecking)
		return false;
	m_buttonConnect.processEvent(event);
	if (!m_serverList.isLoading())
		m_buttonRefresh.processEvent(event);

	m_serverList.processEvent(event);

	if (event.type == cpp3ds::Event::KeyPressed)
	{
		if (event.key.code == cpp3ds::Keyboard::Y) {
			scheduleAction(RefreshAction, _("LOADING APPROVED SERVERS..."));
			return false;
		}
		if (event.key.code == cpp3ds::Keyboard::B || event.key.code == cpp3ds::Keyboard::Select) {
			requestStackPop();
			requestStackPush(States::ServerSource);
			return false;
		}
	}

	return true;
}

} // namespace DrawAttack
