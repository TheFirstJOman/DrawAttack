#include "ServerSourceState.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include "StateStack.hpp"
#include "../Notification.hpp"
#include <cpp3ds/Window/Window.hpp>

namespace DrawAttack {

ServerSourceState::ServerSourceState(StateStack& stack, Context& context)
: State(stack, context)
{
    m_kicker.setString(_("PBJ MULTIPLAYER"));
    m_kicker.setCharacterSize(11);
    m_kicker.setStyle(cpp3ds::Text::Bold);
    m_kicker.setFillColor(cpp3ds::Color(35, 126, 137));
    m_kicker.setPosition(25.f, 28.f);

    m_bottomTitle.setString(_("CHOOSE A CONNECTION"));
    m_bottomTitle.setCharacterSize(12);
    m_bottomTitle.setStyle(cpp3ds::Text::Bold);
    m_bottomTitle.setFillColor(cpp3ds::Color(42, 51, 67));
    m_bottomTitle.setPosition(20.f, 24.f);

    m_bottomFooter.setString(_("B / SELECT TO RETURN"));
    m_bottomFooter.setCharacterSize(10);
    m_bottomFooter.setFillColor(cpp3ds::Color(105, 112, 121));
    m_bottomFooter.setPosition(20.f, 190.f);

    m_title.setString(_("CHOOSE YOUR WAY IN"));
    m_title.setCharacterSize(28);
    m_title.setStyle(cpp3ds::Text::Bold);
    m_title.setFillColor(ui::ink());
    m_title.setPosition(28.f, 64.f);

    m_help.setString(_("PBJ rooms, approved servers, or a private host."));
    m_help.setCharacterSize(15);
    m_help.setFillColor(cpp3ds::Color(55, 55, 55));
    m_help.setPosition(28.f, 112.f);

    m_buttonTexture.loadFromFile("images/button.9.png");

    m_buttonOnline.setTexture(&m_buttonTexture);
    m_buttonOnline.setString(_("Approved servers"));
    m_buttonOnline.getText().setCharacterSize(16);
    m_buttonOnline.setTextColor(cpp3ds::Color::Black);
    m_buttonOnline.setTextActiveColor(cpp3ds::Color::Blue);
    m_buttonOnline.setActiveColor(cpp3ds::Color(200, 255, 255));
    m_buttonOnline.setPosition(160.f - m_buttonOnline.getSize().x / 2.f, 45.f);
    m_buttonOnline.onClick([this] {
        if (!cpp3ds::Service::isEnabled(cpp3ds::Network)) {
            Notification::spawn(_("No internet connection."));
            return;
        }
        requestStackPop();
        requestStackPush(States::ServerSelect);
    });

    m_buttonRooms.setTexture(&m_buttonTexture);
    m_buttonRooms.setString(_("PBJ Global rooms"));
    m_buttonRooms.getText().setCharacterSize(16);
    m_buttonRooms.setTextColor(cpp3ds::Color::Black);
    m_buttonRooms.setTextActiveColor(cpp3ds::Color::Blue);
    m_buttonRooms.setActiveColor(cpp3ds::Color(200, 255, 255));
    m_buttonRooms.setPosition(160.f - m_buttonRooms.getSize().x / 2.f, 113.f);
    m_buttonRooms.onClick([this] {
        if (!cpp3ds::Service::isEnabled(cpp3ds::Network)) {
            Notification::spawn(_("No internet connection."));
            return;
        }
        requestStackPop();
        requestStackPush(States::RoomHub);
    });

    m_buttonManual.setTexture(&m_buttonTexture);
    m_buttonManual.setString(_("Enter server manually"));
    m_buttonManual.getText().setCharacterSize(16);
    m_buttonManual.setTextColor(cpp3ds::Color::Black);
    m_buttonManual.setTextActiveColor(cpp3ds::Color::Blue);
    m_buttonManual.setActiveColor(cpp3ds::Color(200, 255, 255));
    m_buttonManual.setPosition(160.f - m_buttonManual.getSize().x / 2.f, 181.f);
    m_buttonManual.onClick([this] {
        requestStackPop();
        requestStackPush(States::ManualServer);
    });
}

void ServerSourceState::renderTopScreen(cpp3ds::Window& window)
{
    ui::topBase(window);
    ui::panel(window,22.f,34.f,356.f,170.f,ui::paper(),ui::teal());
    ui::label(window,"PBJ ONLINE",40.f,49.f,11,ui::coral(),true);
    window.draw(m_title);
    window.draw(m_help);
    ui::label(window,"THREE WAYS TO PLAY",29.f,174.f,10,ui::muted(),true);
    ui::label(window,"Press SELECT to go back",24.f,218.f,9,ui::muted(),true);
}

void ServerSourceState::renderBottomScreen(cpp3ds::Window& window)
{
    ui::bottomBase(window);
    ui::panel(window,9.f,8.f,302.f,224.f,ui::paper(),ui::teal());
    ui::panel(window,17.f,24.f,286.f,61.f,cpp3ds::Color(255,255,255),ui::coral());
    ui::panel(window,17.f,92.f,286.f,61.f,cpp3ds::Color(255,255,255),ui::gold());
    ui::panel(window,17.f,160.f,286.f,61.f,cpp3ds::Color(255,255,255),ui::teal());
    ui::label(window,"01  /  APPROVED SERVERS",27.f,27.f,9,ui::muted(),true);
    ui::label(window,"02  /  PBJ GLOBAL ROOMS",27.f,95.f,9,ui::muted(),true);
    ui::label(window,"03  /  SELF-HOSTED",27.f,163.f,9,ui::muted(),true);
    window.draw(m_buttonOnline);
    window.draw(m_buttonRooms);
    window.draw(m_buttonManual);
}

bool ServerSourceState::update(float)
{
    return true;
}

bool ServerSourceState::processEvent(const cpp3ds::Event& event)
{
    if (event.type == cpp3ds::Event::KeyPressed &&
        (event.key.code == cpp3ds::Keyboard::B || event.key.code == cpp3ds::Keyboard::Select)) {
        requestStackPop();
        requestStackPush(States::Title);
        return false;
    }

    if (!m_buttonOnline.processEvent(event))
        return false;
    if (!m_buttonRooms.processEvent(event))
        return false;
    if (!m_buttonManual.processEvent(event))
        return false;
    return true;
}

} // namespace DrawAttack
