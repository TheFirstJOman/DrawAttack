#include "PauseState.hpp"
#include "../GameAudio.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include <cpp3ds/Window/Window.hpp>

namespace DrawAttack {
namespace {
void styleButton(gui3ds::Button& button, const cpp3ds::Texture& texture,
                 const cpp3ds::String& label, float width, float height,
                 unsigned int textSize, const cpp3ds::Color& fill,
                 const cpp3ds::Color& text, const cpp3ds::Color& active) {
    button.setTexture(&texture);
    button.setSize(width, height);
    button.getText().setCharacterSize(textSize);
    button.setColor(fill);
    button.setTextColor(text);
    button.setTextActiveColor(ui::coral());
    button.setActiveColor(active);
    button.setString(label);
}
}

PauseState::PauseState(StateStack& stack, Context& context)
: State(stack, context)
, m_confirmAction(NoConfirmation)
{
    m_texture.loadFromFile("images/button.9.png");

    // Audio controls share the first row and keep their settings independent.
    styleButton(m_buttonBgm, m_texture,
        GameAudio::isMusicEnabled() ? _("BGM: On") : _("BGM: Off"),
        136.f, 46.f, 13, ui::teal(), ui::paper(), cpp3ds::Color(190, 245, 235));
    styleButton(m_buttonEffects, m_texture,
        GameAudio::isEffectsEnabled() ? _("Effects: On") : _("Effects: Off"),
        136.f, 46.f, 13, ui::gold(), ui::ink(), cpp3ds::Color(255, 235, 185));

    // Session actions occupy the second row.
    styleButton(m_buttonQuit, m_texture, _("Quit"),
        88.f, 56.f, 12, ui::coral(), ui::paper(), cpp3ds::Color(255, 205, 195));
    styleButton(m_buttonDisconnect, m_texture, _("Disconnect"),
        88.f, 56.f, 11, ui::paper(), ui::ink(), cpp3ds::Color(220, 230, 240));
    styleButton(m_buttonResume, m_texture, _("Resume"),
        88.f, 56.f, 12, ui::teal(), ui::paper(), cpp3ds::Color(190, 245, 235));

    // Confirmation actions replace the session row after Quit or Disconnect.
    styleButton(m_buttonCancel, m_texture, _("Cancel"),
        132.f, 50.f, 13, ui::paper(), ui::ink(), cpp3ds::Color(220, 230, 240));
    styleButton(m_buttonConfirm, m_texture, _("Confirm"),
        132.f, 50.f, 13, ui::coral(), ui::paper(), cpp3ds::Color(255, 205, 195));

    m_buttonBgm.setPosition(20.f, 65.f);
    m_buttonEffects.setPosition(164.f, 65.f);
    m_buttonQuit.setPosition(20.f, 143.f);
    m_buttonDisconnect.setPosition(116.f, 143.f);
    m_buttonResume.setPosition(212.f, 143.f);
    m_buttonCancel.setPosition(24.f, 150.f);
    m_buttonConfirm.setPosition(164.f, 150.f);

    m_buttonBgm.onClick([this]{
        GameAudio::toggleMusic();
        refreshAudioLabels();
    });
    m_buttonEffects.onClick([this]{
        GameAudio::toggleEffects();
        refreshAudioLabels();
    });
    m_buttonQuit.onClick([this]{ m_confirmAction = ConfirmQuit; });
    m_buttonDisconnect.onClick([this]{ m_confirmAction = ConfirmDisconnect; });
    m_buttonResume.onClick([this]{ requestStackPop(); });
    m_buttonCancel.onClick([this]{ m_confirmAction = NoConfirmation; });
    m_buttonConfirm.onClick([this]{ confirmSelectedAction(); });
}

void PauseState::refreshAudioLabels()
{
    m_buttonBgm.setString(GameAudio::isMusicEnabled() ? _("BGM: On") : _("BGM: Off"));
    m_buttonEffects.setString(GameAudio::isEffectsEnabled() ? _("Effects: On") : _("Effects: Off"));
}

void PauseState::confirmSelectedAction()
{
    if (m_confirmAction == ConfirmQuit) {
        requestStackClear();
        requestStackPush(States::Title);
    } else if (m_confirmAction == ConfirmDisconnect) {
        requestStackClear();
        requestStackPush(States::ServerSelect);
    }
}

void PauseState::renderTopScreen(cpp3ds::Window& window)
{
    ui::topBase(window);
    const bool confirming = m_confirmAction != NoConfirmation;
    ui::panel(window, 22.f, 38.f, 356.f, 164.f, ui::paper(), confirming ? ui::coral() : ui::teal());
    if (!confirming) {
        ui::label(window, "TAKE A BREATHER", 42.f, 57.f, 11, ui::teal(), true);
        ui::label(window, "PAUSED", 42.f, 87.f, 32, ui::ink(), true);
        ui::label(window, "Your room is waiting for you.", 42.f, 139.f, 15, ui::muted());
    } else {
        ui::label(window, "PLEASE CONFIRM", 42.f, 60.f, 11, ui::coral(), true);
        if (m_confirmAction == ConfirmQuit) {
            ui::label(window, "QUIT DRAWATTACK?", 42.f, 91.f, 26, ui::ink(), true);
            ui::label(window, "Return to the title screen?", 42.f, 139.f, 14, ui::muted());
        } else {
            ui::label(window, "DISCONNECT?", 42.f, 91.f, 26, ui::ink(), true);
            ui::label(window, "Leave this room and return to the room list?", 42.f, 139.f, 12, ui::muted());
        }
    }
}

void PauseState::renderBottomScreen(cpp3ds::Window& window)
{
    ui::bottomBase(window);
    ui::panel(window, 12.f, 12.f, 296.f, 216.f, ui::paper(),
              m_confirmAction == NoConfirmation ? ui::teal() : ui::coral());

    if (m_confirmAction == NoConfirmation) {
        ui::label(window, "GAME MENU", 27.f, 25.f, 12, ui::ink(), true);
        ui::label(window, "AUDIO", 27.f, 48.f, 9, ui::muted(), true);
        window.draw(m_buttonBgm);
        window.draw(m_buttonEffects);
        ui::label(window, "ACTIONS", 27.f, 124.f, 9, ui::muted(), true);
        window.draw(m_buttonQuit);
        window.draw(m_buttonDisconnect);
        window.draw(m_buttonResume);
    } else {
        ui::label(window, "ARE YOU SURE?", 28.f, 52.f, 17, ui::ink(), true);
        if (m_confirmAction == ConfirmQuit)
            ui::label(window, "Quit and return to the title screen?", 28.f, 91.f, 11, ui::muted());
        else
            ui::label(window, "Disconnect and return to the room list?", 28.f, 91.f, 11, ui::muted());
        window.draw(m_buttonCancel);
        window.draw(m_buttonConfirm);
    }
}

bool PauseState::update(float delta)
{
    return true;
}

bool PauseState::processEvent(const cpp3ds::Event& event)
{
    if (m_confirmAction == NoConfirmation) {
        m_buttonBgm.processEvent(event);
        m_buttonEffects.processEvent(event);
        m_buttonQuit.processEvent(event);
        m_buttonDisconnect.processEvent(event);
        m_buttonResume.processEvent(event);
    } else {
        m_buttonCancel.processEvent(event);
        m_buttonConfirm.processEvent(event);
    }

    if (event.type == cpp3ds::Event::KeyPressed) {
        if (event.key.code == cpp3ds::Keyboard::Start) {
            if (m_confirmAction != NoConfirmation) m_confirmAction = NoConfirmation;
            else requestStackPop();
        } else if (event.key.code == cpp3ds::Keyboard::B && m_confirmAction != NoConfirmation) {
            m_confirmAction = NoConfirmation;
        }
    }

    return false;
}

} // namespace DrawAttack
