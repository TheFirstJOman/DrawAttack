#include "TransitionMessageState.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include <cpp3ds/Window/Window.hpp>


namespace DrawAttack {

TransitionMessageState::TransitionMessageState(StateStack& stack, Context& context)
: State(stack, context)
{
	m_text.setFillColor(ui::ink());
	m_text.setCharacterSize(16);
	m_text.setPosition(37.f, 99.f);
	m_text.setString(getContext().transition.message);

	m_rectangle.setSize(cpp3ds::Vector2f(400, 240));
	m_rectangle.setFillColor(cpp3ds::Color(0, 0, 0, 200));
}

void TransitionMessageState::renderTopScreen(cpp3ds::Window& window)
{
    ui::topBase(window);
    ui::panel(window,22.f,35.f,356.f,170.f,ui::paper(),ui::gold());
    ui::label(window,"ROUND UPDATE",40.f,49.f,11,ui::teal(),true);
    window.draw(m_text);
}

void TransitionMessageState::renderBottomScreen(cpp3ds::Window& window)
{
    ui::bottomBase(window);
    ui::panel(window,16.f,72.f,288.f,92.f,ui::paper(),ui::coral());
    ui::label(window,"PRESS A TO CONTINUE",64.f,104.f,15,ui::ink(),true);
}

bool TransitionMessageState::update(float delta)
{
	return true;
}

bool TransitionMessageState::processEvent(const cpp3ds::Event& event)
{
	// If any key is pressed, trigger the next screen
	if (event.type == cpp3ds::Event::KeyPressed && event.key.code == cpp3ds::Keyboard::A)
	{
		requestStackPop();

		States::ID newState = getContext().transition.nextStateID;
		if (newState != States::None) {
			requestStackClear();
			requestStackPush(newState);
		}

		getContext().transition.message.clear();
		getContext().transition.nextStateID = States::None;
		return false;
	}

	return true;
}

} // namespace DrawAttack
