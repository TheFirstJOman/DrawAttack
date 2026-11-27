#include "NameSelectState.hpp"
#include "../GUI/DrawAttackTheme.hpp"


namespace DrawAttack {

NameSelectState::NameSelectState(StateStack& stack, Context& context)
: State(stack, context)
, m_submitting(false)
{
	m_rectangle.setSize(cpp3ds::Vector2f(400, 240));
	m_rectangle.setFillColor(cpp3ds::Color::White);

	m_keyboard.loadFromFile("kb/keyboard.xml");
	m_text.setString(_("CHOOSE YOUR PLAYER NAME"));
	m_text.setCharacterSize(17);
	m_text.setFillColor(ui::ink());
	m_text.setPosition(24.f, 16.f);
	m_loadingTextTop.setString(_("JOINING ROOM..."));
	m_loadingTextTop.setCharacterSize(16);
	m_loadingTextTop.setStyle(cpp3ds::Text::Bold);
	m_loadingTextTop.setFillColor(ui::paper());
	m_loadingTextBottom.setString(_("JOINING ROOM..."));
	m_loadingTextBottom.setCharacterSize(13);
	m_loadingTextBottom.setStyle(cpp3ds::Text::Bold);
	m_loadingTextBottom.setFillColor(ui::paper());
}

void NameSelectState::renderTopScreen(cpp3ds::Window& window)
{
    window.draw(m_rectangle);
    ui::panel(window,22.f,66.f,356.f,108.f,ui::paper(),ui::teal());
    ui::label(window,"PLAYER PROFILE",42.f,83.f,12,ui::coral(),true);
    ui::label(window,"How should the room know you?",42.f,113.f,18,ui::ink(),true);
    ui::label(window,"Pick a name your friends will recognize.",42.f,145.f,12,ui::muted());
    if (m_submitting) {
        ui::panel(window, 46.f, 82.f, 308.f, 76.f, ui::ink(), ui::coral());
        ui::label(window, "ROOM CONNECTION", 70.f, 96.f, 11, ui::gold(), true);
        const cpp3ds::FloatRect bounds = m_loadingTextTop.getLocalBounds();
        m_loadingTextTop.setPosition(200.f - bounds.width / 2.f, 119.f);
        window.draw(m_loadingTextTop);
    }
    ui::gameFrame(window, 0.f, 0.f, 400.f, 240.f, false);
}

void NameSelectState::renderBottomScreen(cpp3ds::Window& window)
{
    ui::rect(window, 0.f, 0.f, 320.f, 240.f, cpp3ds::Color::White);
    if (m_submitting) {
        ui::panel(window, 24.f, 88.f, 272.f, 64.f, ui::ink(), ui::gold());
        ui::label(window, "PLEASE WAIT", 42.f, 99.f, 10, ui::teal(), true);
        const cpp3ds::FloatRect bounds = m_loadingTextBottom.getLocalBounds();
        m_loadingTextBottom.setPosition(160.f - bounds.width / 2.f, 121.f);
        window.draw(m_loadingTextBottom);
        ui::gameFrame(window, 0.f, 0.f, 320.f, 240.f, true);
        return;
    }
    ui::panel(window,8.f,7.f,304.f,49.f,ui::paper(),ui::coral());
    window.draw(m_text);
    window.draw(m_keyboard);
    ui::gameFrame(window, 0.f, 0.f, 320.f, 240.f, true);
}

bool NameSelectState::update(float delta)
{
	if (!m_submitting && m_keyboard.popString(getContext().name)) {
		m_submitting = true;
		getContext().client.sendPlayerConnected(getContext().name);
	}

	if (!m_submitting)
		m_keyboard.update(delta);
	return true;
}

bool NameSelectState::processEvent(const cpp3ds::Event& event)
{
	if (!m_submitting)
		m_keyboard.processEvents(event);
	return false;
}

} // namespace DrawAttack
