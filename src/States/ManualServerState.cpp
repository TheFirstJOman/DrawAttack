#include "ManualServerState.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include "StateStack.hpp"
#include "../Notification.hpp"
#include "../Network/PBJHttp.hpp"
#include <cpp3ds/Window/Window.hpp>
#include <sstream>

namespace DrawAttack {

static const char* SERVER_SUBMIT_URI = "/api/servers/submit";
static const unsigned short DEFAULT_SERVER_PORT = 443;

ManualServerState::ManualServerState(StateStack& stack, Context& context)
: State(stack, context)
, m_address()
, m_replaceAddressOnNextInput(true)
, m_pendingAction(NoPendingAction)
, m_loadingFrames(0)
, m_loading(false)
{
    m_kicker.setString(_("PRIVATE  /  SELF-HOSTED"));
    m_kicker.setCharacterSize(11);
    m_kicker.setStyle(cpp3ds::Text::Bold);
    m_kicker.setFillColor(cpp3ds::Color(35, 126, 137));
    m_kicker.setPosition(24.f, 15.f);

    m_footer.setString(_("PBJ GLOBAL USES VERIFIED WSS ON PORT 443"));
    m_footer.setCharacterSize(10);
    m_footer.setStyle(cpp3ds::Text::Bold);
    m_footer.setFillColor(cpp3ds::Color(105, 112, 121));
    m_footer.setPosition(24.f, 205.f);

    m_title.setString(_("JOIN A SERVER"));
    m_title.setCharacterSize(28);
    m_title.setStyle(cpp3ds::Text::Bold);
    m_title.setFillColor(ui::ink());
    m_title.setPosition(28.f, 52.f);

    m_addressText.setString(_("No address entered"));
    m_addressText.setCharacterSize(17);
    m_addressText.setFillColor(cpp3ds::Color(20, 70, 150));
    m_addressText.setPosition(30.f, 104.f);

    m_help.setString(_("Hostname[:port] (default 443).\nUse :5000 for a self-hosted TCP server."));
    m_help.setCharacterSize(13);
    m_help.setFillColor(cpp3ds::Color(70, 70, 70));
    m_help.setPosition(30.f, 153.f);

    m_loadingTextTop.setCharacterSize(16);
    m_loadingTextTop.setStyle(cpp3ds::Text::Bold);
    m_loadingTextTop.setFillColor(ui::paper());
    m_loadingTextBottom.setCharacterSize(13);
    m_loadingTextBottom.setStyle(cpp3ds::Text::Bold);
    m_loadingTextBottom.setFillColor(ui::paper());

    m_buttonTexture.loadFromFile("images/button.9.png");

    m_buttonConnect.setTexture(&m_buttonTexture);
    m_buttonConnect.setString(_("Connect"));
    m_buttonConnect.getText().setCharacterSize(16);
    m_buttonConnect.setTextColor(cpp3ds::Color::Black);
    m_buttonConnect.setTextActiveColor(cpp3ds::Color::Blue);
    m_buttonConnect.setActiveColor(cpp3ds::Color(200, 255, 255));
    m_buttonConnect.setPosition(8.f, 5.f);
    m_buttonConnect.onClick([this] {
        ServerAddress parsed;
        if (!readAddress(parsed)) return;
        m_pendingAction = ConnectAction;
        m_loadingFrames = 1;
        m_loading = true;
        m_loadingTextTop.setString(_("CONNECTING..."));
        m_loadingTextBottom.setString(_("CONNECTING..."));
    });

    m_buttonSubmit.setTexture(&m_buttonTexture);
    m_buttonSubmit.setString(_("Submit for review"));
    m_buttonSubmit.getText().setCharacterSize(16);
    m_buttonSubmit.setTextColor(cpp3ds::Color::Black);
    m_buttonSubmit.setTextActiveColor(cpp3ds::Color::Blue);
    m_buttonSubmit.setActiveColor(cpp3ds::Color(200, 255, 255));
    m_buttonSubmit.setPosition(160.f, 5.f);
    m_buttonSubmit.onClick([this] {
        ServerAddress parsed;
        if (!readAddress(parsed)) return;
        m_pendingAction = SubmitAction;
        m_loadingFrames = 1;
        m_loading = true;
        m_loadingTextTop.setString(_("SUBMITTING SERVER..."));
        m_loadingTextBottom.setString(_("SUBMITTING SERVER..."));
    });

    m_keyboard.loadFromFile("kb/keyboard.xml");
}

void ManualServerState::renderTopScreen(cpp3ds::Window& window)
{
    ui::topBase(window);
    if (m_loading) {
        ui::panel(window, 28.f, 62.f, 344.f, 118.f, ui::ink(), ui::coral());
        ui::label(window, "ONLINE SERVER REQUEST", 52.f, 83.f, 11, ui::gold(), true);
        const cpp3ds::FloatRect bounds = m_loadingTextTop.getLocalBounds();
        m_loadingTextTop.setPosition(200.f - bounds.width / 2.f, 119.f);
        window.draw(m_loadingTextTop);
    } else {
        ui::panel(window, 22.f, 34.f, 356.f, 174.f, ui::paper(), ui::gold());
        ui::label(window, "PRIVATE  /  SELF-HOSTED", 42.f, 39.f, 10, ui::teal(), true);
        window.draw(m_title);
        window.draw(m_addressText);
        window.draw(m_help);
        ui::label(window,"Press SELECT to go back",24.f,218.f,9,ui::muted(),true);
    }
}

void ManualServerState::renderBottomScreen(cpp3ds::Window& window)
{
    if (m_loading) {
        ui::bottomBase(window);
        ui::panel(window, 16.f, 66.f, 288.f, 108.f, ui::ink(), ui::gold());
        ui::label(window, "PLEASE WAIT", 34.f, 83.f, 11, ui::teal(), true);
        const cpp3ds::FloatRect bounds = m_loadingTextBottom.getLocalBounds();
        m_loadingTextBottom.setPosition(160.f - bounds.width / 2.f, 119.f);
        window.draw(m_loadingTextBottom);
        return;
    }
    window.draw(m_buttonConnect);
    window.draw(m_buttonSubmit);
    window.draw(m_keyboard);
}

bool ManualServerState::update(float delta)
{
    if (m_loading) {
        if (m_loadingFrames > 0) {
            --m_loadingFrames;
            return true; // Render the loading state once before blocking I/O.
        }
        const PendingAction action = m_pendingAction;
        m_pendingAction = NoPendingAction;
        m_loading = false;
        if (action == ConnectAction) connectToAddress();
        else if (action == SubmitAction) submitAddressForReview();
        return true;
    }

    cpp3ds::String input;
    while (m_keyboard.popString(input)) {
        if (m_replaceAddressOnNextInput) {
            m_address.clear();
            m_replaceAddressOnNextInput = false;
        }
        m_address += input.toAnsiString();
        m_addressText.setString(m_address);
    }
    m_keyboard.update(delta);
    return true;
}

bool ManualServerState::processEvent(const cpp3ds::Event& event)
{
    if (m_loading) return false;
    if (event.type == cpp3ds::Event::KeyPressed) {
        if (event.key.code == cpp3ds::Keyboard::B || event.key.code == cpp3ds::Keyboard::Select) {
            requestStackPop();
            requestStackPush(States::ServerSource);
            return false;
        }
        if (event.key.code == cpp3ds::Keyboard::X) {
            m_address.clear();
            m_replaceAddressOnNextInput = false;
            m_addressText.setString(_("No address entered"));
            return false;
        }
    }

    if (!m_buttonConnect.processEvent(event))
        return false;
    if (!m_buttonSubmit.processEvent(event))
        return false;
    return m_keyboard.processEvents(event);
}

bool ManualServerState::readAddress(ServerAddress& address)
{
    if (m_address.empty()) {
        Notification::spawn(_("Enter an address using the touchscreen keyboard first."));
        return false;
    }

    if (!parseServerAddress(m_address, address, DEFAULT_SERVER_PORT)) {
        Notification::spawn(_("Invalid address. Use hostname:port or hostname."));
        return false;
    }
    return true;
}

void ManualServerState::connectToAddress()
{
    ServerAddress address;
    if (!readAddress(address))
        return;

    if (!cpp3ds::Service::isEnabled(cpp3ds::Network)) {
        Notification::spawn(_("No internet connection."));
        return;
    }
    if (!cpp3ds::Service::isEnabled(cpp3ds::Audio)) {
        Notification::spawn(_("Audio failed to initialize. Check DSP firmware."));
        return;
    }

    if (getContext().client.connect(address.host, address.port) == cpp3ds::Socket::Done) {
        requestStackClear();
        requestStackPush(States::Play);
        requestStackPush(States::NameSelect);
    } else {
        const std::string& detail = getContext().client.getConnectionError();
        if (!detail.empty()) {
            const std::string visible = detail.size() > 120 ? detail.substr(0, 120) : detail;
            Notification::spawn(_("Connection failed: %s", visible.c_str()));
        } else {
            Notification::spawn(_("Connection failed; no diagnostic was recorded."));
        }
    }
}

void ManualServerState::submitAddressForReview()
{
    ServerAddress address;
    if (!readAddress(address))
        return;
    if (!cpp3ds::Service::isEnabled(cpp3ds::Network)) {
        Notification::spawn(_("No internet connection."));
        return;
    }

    std::ostringstream body;
    // parseServerAddress() only permits DNS/IPv4 characters and a numeric
    // port, so this compact JSON value cannot contain JSON control characters.
    body << "{\"address\":\"" << address.host << ":" << address.port
         << "\",\"platform\":\"Nintendo 3DS\",\"clientVersion\":\"1.4\"}";

    const PBJHttpResult response = pbjHttpPostJson(SERVER_SUBMIT_URI, body.str());
    if (response.isHttpSuccess()) {
        Notification::spawn(_("Server submitted for review. Thank you!"));
    } else if (response.statusCode == 409) {
        Notification::spawn(_("That server is already listed or awaiting review."));
    } else {
        Notification::spawn(_("Submission failed. Please try again later."));
    }
    if (!response.error.empty())
        cpp3ds::err() << "PBJ submission: " << response.error << std::endl;
}

} // namespace DrawAttack
