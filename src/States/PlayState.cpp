#include "PlayState.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include "../Notification.hpp"
#include <TweenEngine/Tween.h>
#include <cstdio>
#include "../GameAudio.hpp"


namespace DrawAttack {

PlayState::PlayState(StateStack& stack, Context& context)
: State(stack, context)
, m_roundDuration(0.f)
, m_mode(Mode::Spectate)
, m_boardCopy(nullptr)
, m_hideBottomBoardDuringWaitTransition(false)
, m_ready(false)
, m_readyPending(false)
, m_startPending(false)
, m_isHost(false)
, m_isGlobal(false)
, m_isCountdown(false)
, m_readyCount(0)
, m_personalBest(0)
, m_chatLogVelocity(0.f)
{
	m_textBackgroundTexture.loadFromFile("images/button-radius.9.png");
	m_buttonTexture.loadFromFile("images/button.9.png");
	m_iconFont.loadFromFile("fonts/fontawesome.ttf");

	m_buttonClear.setTexture(&m_buttonTexture);
	m_buttonClear.getText().setCharacterSize(20);
	m_buttonClear.setTextOffset(cpp3ds::Vector2f(-1, -1));
	m_buttonClear.setColor(ui::paper());
	m_buttonClear.setTextColor(ui::ink());
	m_buttonClear.setTextActiveColor(ui::coral());
	m_buttonClear.setActiveColor(cpp3ds::Color(200,200,255));
	m_buttonClear.getText().setFont(m_iconFont);
	m_buttonClear.setString(L"\uf1f8");
	m_buttonClear.setPosition(0, 240 - m_buttonClear.getSize().y);
	m_buttonClear.onClick([this]{
		getContext().client.sendClear();
		m_board.clear();
	});

	m_buttonUndo.setTexture(&m_buttonTexture);
	m_buttonUndo.getText().setCharacterSize(20);
	m_buttonUndo.setColor(ui::paper());
	m_buttonUndo.setTextColor(ui::ink());
	m_buttonUndo.setTextActiveColor(ui::coral());
	m_buttonUndo.setActiveColor(cpp3ds::Color(200,200,255));
	m_buttonUndo.getText().setFont(m_iconFont);
	m_buttonUndo.setString(L"\uf0e2");
	m_buttonUndo.setPosition(m_buttonClear.getSize().x, 240 - m_buttonUndo.getSize().y);
	m_buttonUndo.onClick([this]{
		getContext().client.sendUndo();
		m_board.undo();
	});

	m_buttonColor.setTexture(&m_buttonTexture);
	m_buttonColor.getText().setCharacterSize(20);
	m_buttonColor.setColor(ui::paper());
	m_buttonColor.setTextColor(ui::ink());
	m_buttonColor.setTextActiveColor(ui::coral());
	m_buttonColor.setActiveColor(cpp3ds::Color(200,200,255));
	m_buttonColor.getText().setFont(m_iconFont);
	m_buttonColor.setString(L"\uf1fb");
	m_buttonColor.setPosition(m_buttonUndo.getPosition().x + m_buttonUndo.getSize().x, 240 - m_buttonColor.getSize().y);
	m_buttonColor.onClick([this]{
		requestStackPush(States::ColorPicker);
	});

	m_buttonPass.setTexture(&m_buttonTexture);
	m_buttonPass.getText().setCharacterSize(20);
	m_buttonPass.setColor(ui::paper());
	m_buttonPass.setTextColor(ui::ink());
	m_buttonPass.setTextActiveColor(ui::coral());
	m_buttonPass.setActiveColor(cpp3ds::Color(200,200,255));
	m_buttonPass.setTextOffset(cpp3ds::Vector2f(0, -1));
	m_buttonPass.getText().setFont(m_iconFont);
	m_buttonPass.setString(L"\uf064");
	m_buttonPass.setPosition(320.f - m_buttonPass.getSize().x, 240.f - m_buttonPass.getSize().y);
	m_buttonPass.onClick([this]{
		getContext().client.sendRoundPass();
	});

	m_buttonReady.setTexture(&m_buttonTexture);
	m_buttonReady.setSize(132.f, 38.f);
	m_buttonReady.setPosition(4.f, 160.f);
	m_buttonReady.setString(_("READY"));
	m_buttonReady.getText().setCharacterSize(13);
	m_buttonReady.setColor(ui::teal());
	m_buttonReady.setTextColor(ui::paper());
	m_buttonReady.setTextActiveColor(ui::gold());
	m_buttonReady.setActiveColor(cpp3ds::Color(200, 255, 255));
	m_buttonReady.onClick([this]{
		if (m_readyPending || m_startPending) return;
		const bool nextReady = !m_ready;
		m_ready = nextReady;
		m_readyPending = true;
		const cpp3ds::String status = nextReady ? _("MARKING READY...") : _("UPDATING READY STATUS...");
		m_onlineActionTextTop.setString(status);
		m_onlineActionTextBottom.setString(status);
		m_buttonReady.setString(_("UPDATING..."));
		getContext().client.sendReady(m_ready);
	});

	m_buttonStartRound.setTexture(&m_buttonTexture);
	m_buttonStartRound.setSize(176.f, 38.f);
	m_buttonStartRound.setPosition(140.f, 160.f);
	m_buttonStartRound.setString(_("START ROUND"));
	m_buttonStartRound.getText().setCharacterSize(13);
	m_buttonStartRound.setColor(ui::coral());
	m_buttonStartRound.setTextColor(ui::paper());
	m_buttonStartRound.setTextActiveColor(ui::gold());
	m_buttonStartRound.setActiveColor(cpp3ds::Color(255, 220, 210));
	m_buttonStartRound.onClick([this]{
		if (m_isHost && !m_isGlobal && m_readyCount >= 2 && !m_startPending) {
			m_startPending = true;
			m_onlineActionTextTop.setString(_("STARTING ROUND..."));
			m_onlineActionTextBottom.setString(_("STARTING ROUND..."));
			m_buttonStartRound.setString(_("STARTING..."));
			getContext().client.sendHostStart();
			Notification::spawn(_("Starting the round..."));
		}
	});

	m_readyCountText.setCharacterSize(12);
	m_readyCountText.setStyle(cpp3ds::Text::Bold);
	m_readyCountText.setFillColor(ui::teal());
	m_readyCountText.setPosition(16.f, 10.f);
	m_onlineActionTextTop.setCharacterSize(16);
	m_onlineActionTextTop.setStyle(cpp3ds::Text::Bold);
	m_onlineActionTextTop.setFillColor(ui::paper());
	m_onlineActionTextBottom.setCharacterSize(13);
	m_onlineActionTextBottom.setStyle(cpp3ds::Text::Bold);
	m_onlineActionTextBottom.setFillColor(ui::paper());
	{
		const cpp3ds::FloatRect bounds = m_readyCountText.getLocalBounds();
		m_readyCountText.setOrigin(bounds.left + bounds.width / 2.f, bounds.top + bounds.height / 2.f);
		m_readyCountText.setPosition(160.f, 218.f);
	}

	m_board.create(320, 240);
	m_board.setLineThickness(1);
	m_board.setPosition(40.f, 0.f);

	m_roundWordText.setTexture(&m_textBackgroundTexture);
	m_roundWordText.setColor(cpp3ds::Color(255, 255, 255, 50));
	m_roundWordText.getText().setCharacterSize(30);
	m_roundWordText.getText().setStyle(cpp3ds::Text::Bold);

	m_countdownText.setTexture(&m_textBackgroundTexture);

	m_personalScoreText.setCharacterSize(14);
	m_personalScoreText.setStyle(cpp3ds::Text::Bold);
	m_personalScoreText.setFillColor(ui::ink());
	m_personalScoreText.setPosition(52.f, 30.f);
	m_personalScoreText.setString("0");
	m_personalBestText.setCharacterSize(14);
	m_personalBestText.setStyle(cpp3ds::Text::Bold);
	m_personalBestText.setFillColor(ui::ink());
	m_personalBestText.setPosition(128.f, 30.f);
	m_personalBestText.setString("0");
	{
		std::FILE* file = std::fopen("sdmc:/drawattack-highscore.txt", "r");
		if (file) {
			unsigned int savedBest = 0;
			if (std::fscanf(file, "%u", &savedBest) == 1)
				m_personalBest = savedBest;
			std::fclose(file);
		}
		m_personalBestText.setString(_("%d", static_cast<int>(m_personalBest)));
	}

	m_chatLog.setCharacterSize(14);
	m_chatLog.setPosition(40.f, -3.f);

	m_keyboard.loadFromFile("kb/keyboard.xml");

	changeMode(Mode::Spectate);
}


PlayState::~PlayState()
{
	getContext().client.disconnect();
}


void PlayState::renderTopScreen(cpp3ds::Window& window)
{
    if (m_mode == Mode::Wait || m_mode == Mode::Spectate)
        ui::rect(window, 0.f, 0.f, 400.f, 240.f, cpp3ds::Color::White);

	if (m_mode == Mode::Draw) {
		if (m_boardCopy) {
			window.draw(m_board);
		} else {
			window.draw(m_countdownText);
		}

		if (!m_roundWord.empty())
			window.draw(m_roundWordText);
	} else {
		if (m_boardCopy) {
			window.draw(*m_boardCopy);
		} else {
			window.draw(m_board);
		}
	}

	for (auto& player : m_players) {
		if (player.second.bubble.isVisible())
			window.draw(player.second.bubble);
	}

	if (m_chatLog.isVisible())
		window.draw(m_chatLog);

	if (m_readyPending || m_startPending) {
		ui::panel(window, 46.f, 82.f, 308.f, 76.f, ui::ink(), ui::coral());
		ui::label(window, "ROOM UPDATE", 70.f, 96.f, 11, ui::gold(), true);
		const cpp3ds::FloatRect bounds = m_onlineActionTextTop.getLocalBounds();
		m_onlineActionTextTop.setPosition(200.f - bounds.width / 2.f, 119.f);
		window.draw(m_onlineActionTextTop);
	}

    // Every gameplay mode uses the same full-width upper-screen frame.
    ui::gameFrame(window, 0.f, 0.f, 400.f, 240.f, false);
}


void PlayState::renderBottomScreen(cpp3ds::Window& window)
{
    if (m_mode == Mode::Wait || m_mode == Mode::Spectate || m_hideBottomBoardDuringWaitTransition)
        ui::rect(window, 0.f, 0.f, 320.f, 240.f, cpp3ds::Color::White);

    if (m_mode == Mode::Draw && !m_hideBottomBoardDuringWaitTransition) {
        if (m_boardCopy && !m_hideBottomBoardDuringWaitTransition) {
            window.draw(*m_boardCopy);
            window.draw(m_keyboard);
        } else {
            window.draw(m_board);
        }
        ui::rect(window,0.f,201.f,320.f,39.f,ui::paper());
        ui::rect(window,0.f,201.f,320.f,2.f,ui::coral());
        window.draw(m_buttonUndo);
        window.draw(m_buttonPass);
        window.draw(m_buttonColor);
        window.draw(m_buttonClear);
    } else {
        if (m_boardCopy && !m_hideBottomBoardDuringWaitTransition) {
            window.draw(m_board);
            ui::rect(window,0.f,201.f,320.f,39.f,ui::paper());
            ui::rect(window,0.f,201.f,320.f,2.f,ui::teal());
            window.draw(m_buttonUndo);
            window.draw(m_buttonPass);
            window.draw(m_buttonColor);
            window.draw(m_buttonClear);
        }
    }

    if (m_mode == Mode::Guess) {
        window.draw(m_keyboard);
        if (!m_boardCopy)
            window.draw(m_countdownText);
    }

    if (m_mode == Mode::Wait) {
        window.draw(m_buttonReady);
        if (m_isHost && !m_isGlobal)
            window.draw(m_buttonStartRound);
        if (m_isCountdown)
            window.draw(m_countdownText);
    } else if (m_mode == Mode::Spectate) {
        window.draw(m_buttonReady);
        if (m_roundDuration > 0.f)
            window.draw(m_countdownText);
    }

    if (m_readyPending || m_startPending) {
        ui::panel(window, 24.f, 88.f, 272.f, 64.f, ui::ink(), ui::gold());
        ui::label(window, "PLEASE WAIT", 42.f, 99.f, 10, ui::teal(), true);
        const cpp3ds::FloatRect bounds = m_onlineActionTextBottom.getLocalBounds();
        m_onlineActionTextBottom.setPosition(160.f - bounds.width / 2.f, 121.f);
        window.draw(m_onlineActionTextBottom);
    }

    // Compact status card on the lower display; keep the upper drawing display clear.
    ui::panel(window, 8.f, 6.f, 304.f, 82.f,
              cpp3ds::Color(247, 243, 233, 232), ui::teal());
    if (m_mode == Mode::Wait || m_mode == Mode::Spectate)
        window.draw(m_readyCountText);
    ui::label(window, "SCORE", 16.f, 30.f, 8, ui::coral(), true);
    ui::label(window, "BEST", 94.f, 30.f, 8, ui::teal(), true);
    window.draw(m_personalScoreText);
    window.draw(m_personalBestText);
    ui::label(window, "Press START for pause menu", 16.f, 51.f, 10, ui::muted(), true);
    ui::label(window, "Hold Y for standings", 16.f, 66.f, 10, ui::muted(), true);

    // The full player standings panel is also kept on the lower display.
    if (m_scoreBoard.isVisible())
        window.draw(m_scoreBoard);

    if (m_mode == Mode::Draw && !m_hideBottomBoardDuringWaitTransition) {
        // DRAWATTACK_BOTTOM_DRAW_FRAME_V068
        ui::gameFrame(window, 0.f, 0.f, 320.f, 201.f, true);
    } else if (m_mode == Mode::Guess) {
        ui::gameFrame(window, 0.f, 0.f, 320.f, 240.f, true);
    } else if (m_mode == Mode::Wait || m_mode == Mode::Spectate || m_hideBottomBoardDuringWaitTransition) {
        ui::gameFrame(window, 0.f, 0.f, 320.f, 240.f, true);
    }
}


bool PlayState::update(float delta)
{
	NetworkEvent event;
	cpp3ds::Packet packet;

	// Update network events
	if (getContext().client.pollPacket(packet)) {
		while (NetworkEvent::packetToEvent(packet, event))
			if (!processNetworkEvent(event))
				break;
	} else {
		event.type = NetworkEvent::ServerShutdown;
		const std::string& disconnectDetail = getContext().client.getConnectionError();
        event.server.message = disconnectDetail.empty()
            ? "Connection lost without a WebSocket close reason."
            : disconnectDetail;
		processNetworkEvent(event);
	}
	getContext().client.flushPacket();

	// Update keyboard
	if (m_mode == Mode::Guess) {
		cpp3ds::String text;
		if (m_keyboard.popString(text))
			getContext().client.sendText(getContext().name, text);
	}
	m_keyboard.update(delta);

	// Update text bubbles
	for (auto& player : m_players) {
		player.second.bubble.update(delta);
	}

	// Update only a live round or an active ready countdown. Round completion
	// clears m_roundDuration immediately, including while the board transition
	// animates back to the lobby, so the old round clock cannot keep ticking.
	if (m_roundDuration > 0.f && (m_mode != Mode::Wait || m_isCountdown)) {
		float time = m_roundDuration - m_countdownClock.getElapsedTime().asSeconds();
		if (time < 0.f)
			time = 0.f;
		m_countdownText.setString(_("%.0f", time));
	} else {
		m_countdownText.setString("");
	}
	if (m_isHost && !m_isGlobal)
		m_buttonStartRound.setString(m_startPending ? _("STARTING...") : (m_readyCount >= 2 ? _("START ROUND") : _("NEED 2 READY")));
	else
		m_buttonStartRound.setString(_("START ROUND"));
	if (m_readyPending)
		m_buttonReady.setString(_("UPDATING..."));
	else
		m_buttonReady.setString(m_ready ? _("CANCEL READY") : _("READY"));
	m_readyCount = static_cast<unsigned int>(m_readyPlayers.size());
	m_readyCountText.setString(_("%d/%d Ready", static_cast<int>(m_readyCount), static_cast<int>(m_players.size())));
	m_readyCountText.setPosition(16.f, 10.f);

	m_scoreBoard.update(delta);

	m_chatLog.update(delta);
	if (m_chatLog.isVisible())
		m_chatLog.moveScrollPosition(m_chatLogVelocity * delta);

	cpp3ds::Color color = getContext().color;
	if (m_buttonColor.getColor() != color) {
		color.a = m_buttonColor.getColor().a;
		m_buttonColor.setColor(color);
		if ((color.r * 0.299f) + (color.g * 0.587f) + (color.b * 0.114f) < 160.f)
			m_buttonColor.setTextColor(cpp3ds::Color(255, 255, 255, m_buttonColor.getTextColor().a));
		else
			m_buttonColor.setTextColor(cpp3ds::Color(0, 0, 0, m_buttonColor.getTextColor().a));
	}

	m_tweenManager.update(delta);
	return true;
}


bool PlayState::processEvent(const cpp3ds::Event& event)
{
	if (m_mode == Mode::Wait || m_mode == Mode::Spectate) {
		if (!m_buttonReady.processEvent(event))
			return false;
		if (m_mode == Mode::Wait && m_isHost && !m_isGlobal && !m_buttonStartRound.processEvent(event))
			return false;
	}

	if (m_mode == Mode::Guess)
	{
		if (!m_keyboard.processEvents(event))
			return false;
	}

	if (m_mode == Mode::Draw)
	{
		if (!m_buttonClear.processEvent(event))
			return false;
		if (!m_buttonUndo.processEvent(event))
			return false;
		if (!m_buttonColor.processEvent(event))
			return false;
		if (!m_buttonPass.processEvent(event))
			return false;

		if (event.type == cpp3ds::Event::TouchMoved) {
			m_board.setColor(getContext().color);
			if (!m_boardCopy) {
				const cpp3ds::Vector2f p = m_board.getInverseTransform().transformPoint(event.touch.x, event.touch.y);
				m_board.addPoint(p.x, p.y);
				getContext().client.sendDrawMove(p.x, p.y);
			}
		}
		if (event.type == cpp3ds::Event::TouchEnded) {
			if (!m_boardCopy) {
				const cpp3ds::Vector2f p = m_board.getInverseTransform().transformPoint(event.touch.x, event.touch.y);
				m_board.endLine();
				getContext().client.sendDrawEndline(p.x, p.y);
				GameAudio::playDrawing();
			}
		}
	}

	if (event.type == cpp3ds::Event::KeyPressed)
	{
		switch (event.key.code) {
			case cpp3ds::Keyboard::X:
				if (m_chatLog.isVisible())
					m_chatLog.hide();
				else
					m_chatLog.show();
				return false;
			case cpp3ds::Keyboard::Y:
				m_scoreBoard.show();
				return false;
			case cpp3ds::Keyboard::Start:
				requestStackPush(States::Pause);
				return false;
			default:
				break;
		}
	}

	if (event.type == cpp3ds::Event::KeyReleased)
	{
		switch (event.key.code)
		{
			case cpp3ds::Keyboard::Y:
				m_scoreBoard.hide();
				break;
			default:
				break;
		}
	}

	if (event.type == cpp3ds::Event::JoystickMoved)
		m_chatLogVelocity = -event.joystickMove.y * 6.f;

	return true;
}


void PlayState::changeMode(PlayState::Mode mode)
{
	if (m_mode == mode)
		return;
	if (m_boardCopy) {
		m_modeChangeQueue.push(mode);
		return;
	}

	m_hideBottomBoardDuringWaitTransition =
		(m_mode == Mode::Draw && (mode == Mode::Wait || mode == Mode::Spectate));

	auto tweenCallback = [this, mode](TweenEngine::BaseTween* source) {
		m_mode = mode;
		m_hideBottomBoardDuringWaitTransition = false;
		delete m_boardCopy;
		m_boardCopy = nullptr;
		if (!m_modeChangeQueue.empty()) {
			changeMode(m_modeChangeQueue.front());
			m_modeChangeQueue.pop();
		}
	};

	if (m_mode == Mode::Draw) {
		m_boardCopy = new DrawingBoard(m_board);
		m_board.setPosition(40, 290);

		setTimerPosition(false);

		TweenEngine::Tween::to(*m_boardCopy, DrawingBoard::POSITION_Y, 1.f)
			.target(-290.f)
			.ease(TweenEngine::TweenEquations::easeOutCubic)
			.setCallback(TweenEngine::TweenCallback::COMPLETE, tweenCallback)
			.start(m_tweenManager);
		TweenEngine::Tween::to(m_board, DrawingBoard::POSITION_Y, 1.f)
			.target(0.f)
			.ease(TweenEngine::TweenEquations::easeOutCubic)
			.start(m_tweenManager);

		m_keyboard.setPosition(0.f, 240.f);
		// Only reveal the keyboard when this transition is entering Guess.
		// A completed round returns to Wait and must not briefly show input UI.
		if (mode == Mode::Guess) {
			TweenEngine::Tween::to(m_keyboard, DrawingBoard::POSITION_Y, 1.f)
				.target(0.f)
				.ease(TweenEngine::TweenEquations::easeOutCubic)
				.start(m_tweenManager);
		}

		TweenEngine::Tween::to(m_buttonUndo, gui3ds::Button::COLOR_ALPHA, 0.5f).target(0.f).start(m_tweenManager);
		TweenEngine::Tween::to(m_buttonUndo, gui3ds::Button::TEXTCOLOR_ALPHA, 0.5f).target(0.f).start(m_tweenManager);
		TweenEngine::Tween::to(m_buttonClear, gui3ds::Button::COLOR_ALPHA, 0.5f).target(0.f).start(m_tweenManager);
		TweenEngine::Tween::to(m_buttonClear, gui3ds::Button::TEXTCOLOR_ALPHA, 0.5f).target(0.f).start(m_tweenManager);
		TweenEngine::Tween::to(m_buttonColor, gui3ds::Button::COLOR_ALPHA, 0.5f).target(0.f).start(m_tweenManager);
		TweenEngine::Tween::to(m_buttonColor, gui3ds::Button::TEXTCOLOR_ALPHA, 0.5f).target(0.f).start(m_tweenManager);
		TweenEngine::Tween::to(m_buttonPass, gui3ds::Button::COLOR_ALPHA, 0.5f).target(0.f).start(m_tweenManager);
		TweenEngine::Tween::to(m_buttonPass, gui3ds::Button::TEXTCOLOR_ALPHA, 0.5f).target(0.f).start(m_tweenManager);
	}
	else
	{
		if (mode == Mode::Draw) {
			setTimerPosition(true);
			m_boardCopy = new DrawingBoard(m_board);

			TweenEngine::Tween::to(m_buttonUndo, gui3ds::Button::COLOR_ALPHA, 2.f).target(200.f).delay(1.f).start(m_tweenManager);
			TweenEngine::Tween::to(m_buttonUndo, gui3ds::Button::TEXTCOLOR_ALPHA, 2.f).target(255.f).delay(1.f).start(m_tweenManager);
			TweenEngine::Tween::to(m_buttonClear, gui3ds::Button::COLOR_ALPHA, 2.f).target(200.f).delay(1.f).start(m_tweenManager);
			TweenEngine::Tween::to(m_buttonClear, gui3ds::Button::TEXTCOLOR_ALPHA, 2.f).target(255.f).delay(1.f).start(m_tweenManager);
			TweenEngine::Tween::to(m_buttonColor, gui3ds::Button::COLOR_ALPHA, 2.f).target(255.f).delay(1.f).start(m_tweenManager);
			TweenEngine::Tween::to(m_buttonColor, gui3ds::Button::TEXTCOLOR_ALPHA, 2.f).target(200.f).delay(1.f).start(m_tweenManager);
			TweenEngine::Tween::to(m_buttonPass, gui3ds::Button::COLOR_ALPHA, 2.f).target(200.f).delay(1.f).start(m_tweenManager);
			TweenEngine::Tween::to(m_buttonPass, gui3ds::Button::TEXTCOLOR_ALPHA, 2.f).target(255.f).delay(1.f).start(m_tweenManager);

			TweenEngine::Tween::to(*m_boardCopy, DrawingBoard::POSITION_Y, 1.f)
				.target(-240.f)
				.ease(TweenEngine::TweenEquations::easeOutCubic)
				.setCallback(TweenEngine::TweenCallback::COMPLETE, tweenCallback)
				.start(m_tweenManager);
			m_board.setPosition(0.f, -240.f);
			TweenEngine::Tween::to(m_board, DrawingBoard::POSITION_Y, 1.f)
				.target(0.f)
				.ease(TweenEngine::TweenEquations::easeOutCubic)
				.start(m_tweenManager);

			TweenEngine::Tween::to(m_keyboard, DrawingBoard::POSITION_Y, 1.f)
				.target(240.f)
				.ease(TweenEngine::TweenEquations::easeOutCubic)
				.start(m_tweenManager);
		} else {
			setTimerPosition(false);
			if (mode == Mode::Guess) {
				// Wait/Spectate keeps the keyboard off-screen. Reveal it when a
				// later round actually enters Guess, regardless of the prior mode.
				TweenEngine::Tween::to(m_keyboard, DrawingBoard::POSITION_Y, 1.f)
					.target(0.f)
					.ease(TweenEngine::TweenEquations::easeOutCubic)
					.start(m_tweenManager);
			} else if (mode == Mode::Wait || mode == Mode::Spectate) {
				m_keyboard.setPosition(0.f, 240.f);
			}
			m_mode = mode;
		}
	}

	if (mode == Mode::Spectate)
		m_mode = mode;
}


bool PlayState::processNetworkEvent(const NetworkEvent &event)
{
	switch (event.type) {
		case NetworkEvent::PlayerConnected: {
			if (event.player.name.compare(getContext().name.toAnsiString()) == 0 && m_mode == Mode::Spectate) {
				changeMode(Mode::Wait);
				// NameSelectState is stacked above PlayState. Dismiss it once
				// the server acknowledges this player's join.
				requestStackPop();
			}
			Notification::spawn(_("%s joined the game.", event.player.name.c_str()));
			m_players.emplace(std::piecewise_construct,
							  std::forward_as_tuple(event.player.name),
							  std::forward_as_tuple(event.player.name));
			m_readyPlayers.erase(event.player.name);
			m_readyCount = static_cast<unsigned int>(m_readyPlayers.size());
			updatePlayerInfo();
			break;
		}
		case NetworkEvent::PlayerNameCollision:
			Notification::spawn(_("Name \"%s\" already taken.", event.player.name.c_str()));
			// NameSelectState is still waiting above PlayState. Replace it with
			// a fresh input screen so the player can choose another name.
			requestStackPop();
			requestStackPush(States::NameSelect);
			break;
		case NetworkEvent::PlayerDisconnected: {
			Notification::spawn(_("%s left the game.", event.player.name.c_str()));
			m_readyPlayers.erase(event.player.name);
			m_readyCount = static_cast<unsigned int>(m_readyPlayers.size());
			m_players.erase(event.player.name);
			updatePlayerInfo();
			break;
		}
		case NetworkEvent::ServerShutdown:
			getContext().transition.message = _("Disconnected from server.\nReason: %s", event.server.message.c_str());
			getContext().transition.nextStateID = States::Title;
			requestStackClear();
			requestStackPush(States::TransitionMessage);
			return false;
		case NetworkEvent::PlayerData: {
			int i = 1;
			std::cout << event.playerData.size() << " players connected:" << std::endl;
			for (const auto &player : event.playerData) {
				std::cout << player.name << std::endl;
				m_players.emplace(std::piecewise_construct,
								  std::make_tuple(player.name),
								  std::make_tuple(player.name));
				m_players.find(player.name)->second.player.setScore(player.score);
			}
			updatePlayerInfo();
			break;
		}
		case NetworkEvent::Text: {
			auto player = m_players.find(event.text.name);
			if (player != m_players.end()) {
				player->second.bubble.pushString(event.text.value);
				m_chatLog.addLine(event.text.name, event.text.value.toAnsiString());
				std::cout << event.text.name << ": " << event.text.value.toAnsiString() << std::endl;
			}
			break;
		}
		case NetworkEvent::RoundStart:
			GameAudio::playRoundStart();
			m_startPending = false;
			m_readyPending = false;
			if (event.round.player.compare(getContext().name.toAnsiString()) == 0)
				changeMode(Mode::Draw);
			else
				changeMode(Mode::Guess);
			m_isCountdown = false;
			m_roundDuration = event.round.time;
			m_roundDrawer = event.round.player;
			m_countdownClock.restart();
			m_roundWord.clear();
			m_board.clear();
			m_board.setColor(cpp3ds::Color::Black);
			getContext().color = cpp3ds::Color::Black;
			Notification::spawn(_("%s is now drawing.", event.round.player.c_str()));
			break;
		case NetworkEvent::Spectate:
			changeMode(Mode::Spectate);
			m_isCountdown = false;
			m_roundDrawer = event.round.player;
			m_roundDuration = event.round.time;
			m_countdownClock.restart();
			m_roundWord.clear();
			break;
		case NetworkEvent::ReadyState:
			if (event.readyState.ready)
				m_readyPlayers.insert(event.readyState.name);
			else
				m_readyPlayers.erase(event.readyState.name);
			m_readyCount = static_cast<unsigned int>(m_readyPlayers.size());
			if (event.readyState.name.compare(getContext().name.toAnsiString()) == 0) {
				m_ready = event.readyState.ready;
				m_readyPending = false;
			}
			break;
		case NetworkEvent::HostStatus:
			m_isHost = event.hostStatus.isHost;
			m_isGlobal = event.hostStatus.isGlobal;
			break;
		case NetworkEvent::RoundCountdown:
			m_readyPending = false;
			m_startPending = false;
			m_roundDuration = event.countdown.value > 0.f ? event.countdown.value : 0.f;
			m_isCountdown = event.countdown.value > 0.f;
			m_countdownClock.restart();
			if (!m_isCountdown) {
				m_countdownText.setString("");
				if (m_mode != Mode::Wait && !m_boardCopy)
					changeMode(Mode::Wait);
			}
			break;
		case NetworkEvent::RoundWord:
			m_roundWord = event.roundWord;
			m_roundWordText.setString(m_roundWord);
			m_roundWordText.setPosition(std::round(200.f - m_roundWordText.getSize().x / 2),
			                            std::round(235.f - m_roundWordText.getSize().y));
			break;
		case NetworkEvent::RoundWin: {
			GameAudio::playRoundStart();
			Notification::spawn(_("%s guessed the word: %s", event.round.player.c_str(), m_roundWord.c_str()));
			auto player = m_players.find(event.round.player);
			if (player != m_players.end())
				player->second.player.incrementScore();
			player = m_players.find(m_roundDrawer);
			if (player != m_players.end())
				player->second.player.incrementScore();
			updatePlayerInfo();
			m_roundDuration = 0.f;
			m_isCountdown = false;
			m_countdownText.setString("");
			m_readyPending = false;
			m_startPending = false;
			changeMode(Mode::Wait);
			break;
		}
		case NetworkEvent::RoundFail:
			Notification::spawn(_("Round ended."));
			Notification::spawn(_("Word was: %s", m_roundWord.c_str()));
			m_roundDuration = 0.f;
			m_isCountdown = false;
			m_countdownText.setString("");
			m_readyPending = false;
			m_startPending = false;
			changeMode(Mode::Wait);
			break;
		case NetworkEvent::RoundPass:
			Notification::spawn(_("%s passed.", m_roundDrawer.c_str()));
			Notification::spawn(_("Word was: %s", m_roundWord.c_str()));
			m_roundDuration = 0.f;
			m_isCountdown = false;
			m_countdownText.setString("");
			m_readyPending = false;
			m_startPending = false;
			changeMode(Mode::Wait);
			break;
		case NetworkEvent::RoundTimeout:
			Notification::spawn(_("Round ended."));
			Notification::spawn(_("Word was: %s", m_roundWord.c_str()));
			m_roundDuration = 0.f;
			m_isCountdown = false;
			m_countdownText.setString("");
			m_readyPending = false;
			m_startPending = false;
			changeMode(Mode::Wait);
			break;
		case NetworkEvent::WaitForPlayers:
			m_startPending = false;
			if (m_mode == Mode::Spectate)
				break;
			changeMode(Mode::Wait);
			Notification::spawn(_("At least %d players must be ready.", static_cast<int>(event.wait.value)));
			break;
		case NetworkEvent::DrawData:
			m_board.clear();
			break;
		case NetworkEvent::DrawUndo:
			if (m_mode != Draw)
				m_board.undo();
			break;
		case NetworkEvent::DrawClear:
			if (m_mode != Draw)
				m_board.clear();
			break;
		case NetworkEvent::DrawMove:
			if (m_mode != Draw)
				m_board.addPoint(event.draw.x, event.draw.y);
			break;
		case NetworkEvent::DrawEndline:
			if (m_mode != Draw) {
				m_board.endLine();
				GameAudio::playDrawing();
			}
			break;
		case NetworkEvent::DrawColor:
			if (m_mode != Draw)
				m_board.setColor(event.color);
			break;
		case NetworkEvent::Ping:
			// Respond to PING so we're not disconnected
			getContext().client.sendPing();
			break;
		default:
			break;
	}
	return true;
}


void PlayState::updatePlayerInfo()
{
	// Update player score board
	m_scoreBoard.clear();
	for (auto& player : m_players) {
		m_scoreBoard.addText(_("%d\t%s", player.second.player.getScore(), player.second.player.getName().c_str()));
	}
	updatePersonalScore();

	// Update speech bubble positioning
	int i = 0;
	int count = m_players.size();
	if (count == 0)
		return;
	float y = 230 / (count%2 == 0 ? count : count+1);
	for (auto& player : m_players) {
		if (i % 2 == 0) {
			player.second.bubble.setSide(SpeechBubble::Left);
			player.second.bubble.setPosition(0, y * (i+1) - 10);
		} else {
			player.second.bubble.setSide(SpeechBubble::Right);
			player.second.bubble.setPosition(400, y * i - 10);
		}
		i++;
	}
}


void PlayState::updatePersonalScore()
{
	const std::string localName = getContext().name.toAnsiString();
	std::map<std::string, PlayerData>::const_iterator player = m_players.find(localName);
	const unsigned int score = player == m_players.end() ? 0 : player->second.player.getScore();
	m_personalScoreText.setString(_("%d", static_cast<int>(score)));

	if (score > m_personalBest) {
		m_personalBest = score;
		m_personalBestText.setString(_("%d", static_cast<int>(m_personalBest)));
		std::FILE* file = std::fopen("sdmc:/drawattack-highscore.txt", "w");
		if (file) {
			std::fprintf(file, "%u\n", m_personalBest);
			std::fflush(file);
			std::fclose(file);
		}
	}
}


void PlayState::setTimerPosition(bool top)
{
	if (top) {
		m_countdownText.getText().setFillColor(cpp3ds::Color(100, 0, 0));
		m_countdownText.getText().setCharacterSize(22);
		m_countdownText.setColor(cpp3ds::Color(255, 255, 255, 50));
		m_countdownText.setPosition(cpp3ds::Vector2f(180, 100));
	} else {
		m_countdownText.getText().setFillColor(cpp3ds::Color(100, 0, 0));
		m_countdownText.getText().setCharacterSize(16);
		m_countdownText.setColor(cpp3ds::Color(0, 0, 0, 50));
		m_countdownText.setPosition(cpp3ds::Vector2f(290, 5));
	}
}


} // namespace DrawAttack
