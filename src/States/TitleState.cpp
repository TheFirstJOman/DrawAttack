#include "TitleState.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include <cpp3ds/Window/Window.hpp>


namespace DrawAttack {

TitleState::TitleState(StateStack& stack, Context& context)
: State(stack, context)
, m_text()
, m_showText(true)
, m_textEffectTime(0)
{
	m_brand.setString(_("PBJ PRESENTS"));
	m_brand.setCharacterSize(12);
	m_brand.setStyle(cpp3ds::Text::Bold);
	m_brand.setFillColor(cpp3ds::Color(35, 126, 137));
	m_brand.setPosition(30.f, 27.f);

	m_tagline.setString(_("SKETCH  /  GUESS  /  OUTSMART"));
	m_tagline.setCharacterSize(15);
	m_tagline.setStyle(cpp3ds::Text::Bold);
	m_tagline.setFillColor(cpp3ds::Color(62, 91, 112));
	m_tagline.setPosition(30.f, 139.f);

	m_exitHint.setString(_("SELECT TO EXIT"));
	m_exitHint.setCharacterSize(10);
	m_exitHint.setFillColor(cpp3ds::Color(105, 112, 121));
	m_exitHint.setPosition(30.f, 211.f);

	m_bottomTitle.setString(_("THE QUICK-DRAW PARTY GAME"));
	m_bottomTitle.setCharacterSize(14);
	m_bottomTitle.setStyle(cpp3ds::Text::Bold);
	m_bottomTitle.setFillColor(cpp3ds::Color(255, 232, 142));
	m_bottomTitle.setPosition(20.f, 36.f);

	m_bottomLine1.setString(_("One player draws. Everyone else guesses."));
	m_bottomLine1.setCharacterSize(12);
	m_bottomLine1.setFillColor(cpp3ds::Color(250, 252, 255));
	m_bottomLine1.setPosition(20.f, 91.f);

	m_bottomLine2.setString(_("Take turns, score points, keep the pencil moving."));
	m_bottomLine2.setCharacterSize(10);
	m_bottomLine2.setFillColor(cpp3ds::Color(222, 234, 250));
	m_bottomLine2.setPosition(20.f, 116.f);

	m_bottomFooter.setString(_("NINTENDO 3DS  +  WEB PLAYTEST"));
	m_bottomFooter.setCharacterSize(10);
	m_bottomFooter.setStyle(cpp3ds::Text::Bold);
	m_bottomFooter.setFillColor(cpp3ds::Color(255, 232, 142));
	m_bottomFooter.setPosition(20.f, 194.f);

	m_textTitle.setCharacterSize(46);
	m_textTitle.setStyle(cpp3ds::Text::Bold);
	m_textTitle.setFillColor(ui::ink());
	m_textTitle.setString(_("DrawAttack"));
	m_textTitle.setPosition(std::floor(200.f - m_textTitle.getLocalBounds().width / 2), 82.f);

	m_text.setCharacterSize(14);
	m_text.setFillColor(ui::coral());
	m_text.setString(_("PRESS ANY BUTTON TO PLAY"));
	m_text.setPosition(std::floor(200.f - m_text.getLocalBounds().width / 2), 183.f);
}

void TitleState::renderTopScreen(cpp3ds::Window& window)
{
    ui::topBase(window);
    ui::panel(window,22.f,28.f,356.f,184.f,ui::paper(),ui::coral());
    ui::label(window,"PBJ PRESENTS",39.f,43.f,12,ui::teal(),true);
    ui::rect(window,39.f,67.f,72.f,3.f,ui::gold());
    window.draw(m_textTitle);
    ui::label(window,"SKETCH  /  GUESS  /  OUTSMART",40.f,145.f,13,ui::muted(),true);
    if (m_showText) window.draw(m_text);
}

void TitleState::renderBottomScreen(cpp3ds::Window& window)
{
    ui::bottomBase(window);
    ui::panel(window,16.f,25.f,288.f,152.f,ui::paper(),ui::teal());
    ui::label(window,"THE PARTY GAME",34.f,43.f,11,ui::teal(),true);
    ui::panel(window,34.f,72.f,116.f,54.f,cpp3ds::Color(255,255,255),ui::coral());
    ui::panel(window,168.f,72.f,116.f,54.f,cpp3ds::Color(255,255,255),ui::gold());
    ui::label(window,"DRAW",61.f,88.f,20,ui::ink(),true);
    ui::label(window,"GUESS",191.f,88.f,20,ui::ink(),true);
    ui::label(window,"SELECT  /  EXIT",102.f,197.f,10,ui::muted(),true);
}

bool TitleState::update(float delta)
{
	m_textEffectTime += delta;

	if (m_textEffectTime >= 0.5f)
	{
		m_showText = !m_showText;
		m_textEffectTime = 0;
	}

	return true;
}

bool TitleState::processEvent(const cpp3ds::Event& event)
{
	// If any key is pressed, trigger the next screen
	if (event.type == cpp3ds::Event::KeyPressed)
	{
		if (event.key.code == cpp3ds::Keyboard::Select) {
			requestStackClear();
			return true;
		}

		requestStackPop();
		requestStackPush(States::ServerSource);
	}

	return true;
}

} // namespace DrawAttack
