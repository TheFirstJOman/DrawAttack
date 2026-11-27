#include "LoadingState.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include <cpp3ds/Window/Window.hpp>


namespace DrawAttack {

LoadingState::LoadingState(StateStack& stack, Context& context)
: State(stack, context)
{
	m_text.setFillColor(cpp3ds::Color::Black);
	m_text.setCharacterSize(20);
	m_text.setString("You have been disconnected.\nPress any key to continue.");
}

void LoadingState::renderTopScreen(cpp3ds::Window& window)
{
    ui::topBase(window);
    ui::panel(window,22.f,42.f,356.f,156.f,ui::paper(),ui::coral());
    ui::label(window,"ROOM CONNECTION",42.f,59.f,11,ui::teal(),true);
    ui::label(window,"YOU LEFT THE ROOM",42.f,91.f,25,ui::ink(),true);
    ui::label(window,"The connection has ended.",42.f,142.f,15,ui::muted());
}

void LoadingState::renderBottomScreen(cpp3ds::Window& window)
{
    ui::bottomBase(window);
    ui::panel(window,16.f,44.f,288.f,142.f,ui::paper(),ui::gold());
    ui::label(window,"READY FOR ANOTHER ROUND?",34.f,69.f,13,ui::teal(),true);
    ui::label(window,"Press any button to continue.",34.f,108.f,14,ui::ink());
}

bool LoadingState::update(float delta)
{
	return true;
}

bool LoadingState::processEvent(const cpp3ds::Event& event)
{
	// If any key is pressed, trigger the next screen
	if (event.type == cpp3ds::Event::KeyPressed)
	{
		requestStackPop();
		requestStackPush(States::ServerSelect);
	}

	return true;
}

} // namespace DrawAttack
