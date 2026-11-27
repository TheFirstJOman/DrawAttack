#ifndef DRAWATTACK_ROOMHUBSTATE_HPP
#define DRAWATTACK_ROOMHUBSTATE_HPP

#include "State.hpp"
#include "../GUI/Button.hpp"
#include "../GUI/DrawAttackTheme.hpp"
#include "../Keyboard/Keyboard.hpp"
#include "../Network/PBJHttp.hpp"
#include "../Network/RoomJson.hpp"
#include "../Notification.hpp"
#include <cpp3ds/Graphics/Text.hpp>
#include <cpp3ds/Graphics/Texture.hpp>
#include <cpp3ds/Window/Window.hpp>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace DrawAttack {



class RoomHubState : public State
{
public:
    RoomHubState(StateStack& stack, Context& context);
    virtual void renderTopScreen(cpp3ds::Window& window);
    virtual void renderBottomScreen(cpp3ds::Window& window);
    virtual bool update(float delta);
    virtual bool processEvent(const cpp3ds::Event& event);

private:
    struct RoomEntry {
        std::string name;
        std::string wsPath;
        unsigned int players;
        unsigned int maximum;
        bool global;
    };

    enum View { Browse, ChooseCreate, CreateName, EnterCode, ShowPrivateCode, Loading };
    enum PendingAction { ActionNone, ActionRefresh, ActionCreate, ActionJoinPrivate, ActionConnect };

    void scheduleAction(PendingAction action, const cpp3ds::String& message,
                        const std::string& argument = std::string(),
                        View returnView = Browse);
    void runPendingAction();
    void styleButton(gui3ds::Button& button, const char* label, unsigned int size = 15);
    void rebuildRoomButtons();
    void refreshRooms();
    void beginCreate(const std::string& visibility);
    void createRoom();
    void joinPrivateRoom();
    void connectRoom(const std::string& wsPath);
    void showHttpError(const PBJHttpResult& response, const char* fallback);
    void setInput(const std::string& value);

    cpp3ds::Texture m_buttonTexture;
    cpp3ds::Text m_kicker;
    cpp3ds::Text m_title;
    cpp3ds::Text m_subtitle;
    cpp3ds::Text m_pageHint;
    cpp3ds::Text m_inputText;
    cpp3ds::Text m_promptText;
    cpp3ds::Text m_loadingTextTop;
    cpp3ds::Text m_loadingTextBottom;
    gui3ds::Button m_buttonCreate;
    gui3ds::Button m_buttonJoinCode;
    gui3ds::Button m_buttonGlobal;
    gui3ds::Button m_buttonCreatePublic;
    gui3ds::Button m_buttonCreatePrivate;
    gui3ds::Button m_buttonConfirm;
    gui3ds::Button m_buttonCancel;
    util3ds::Keyboard m_keyboard;
    std::vector<RoomEntry> m_rooms;
    std::vector<std::unique_ptr<gui3ds::Button> > m_roomButtons;
    std::string m_input;
    std::string m_pendingVisibility;
    std::string m_pendingWsPath;
    std::string m_pendingActionArgument;
    View m_view;
    View m_loadingReturnView;
    PendingAction m_pendingAction;
    unsigned int m_loadingFrames;
    unsigned int m_page;
    bool m_replaceInputOnNextKey;
};

inline RoomHubState::RoomHubState(StateStack& stack, Context& context)
: State(stack, context)
, m_view(Browse)
, m_loadingReturnView(Browse)
, m_pendingAction(ActionNone)
, m_loadingFrames(0)
, m_page(0)
, m_replaceInputOnNextKey(false)
{
    m_kicker.setString(_("COMMUNITY MULTIPLAYER"));
    m_kicker.setCharacterSize(12);
    m_kicker.setStyle(cpp3ds::Text::Bold);
    m_kicker.setFillColor(cpp3ds::Color(40, 135, 128));
    m_kicker.setPosition(24.f, 16.f);

    m_title.setString(_("PBJ GLOBAL ROOMS"));
    m_title.setCharacterSize(30);
    m_title.setStyle(cpp3ds::Text::Bold);
    m_title.setFillColor(cpp3ds::Color(24, 34, 54));
    m_title.setPosition(24.f, 39.f);

    m_subtitle.setCharacterSize(15);
    m_subtitle.setFillColor(cpp3ds::Color(55, 70, 90));
    m_subtitle.setPosition(24.f, 86.f);

    m_pageHint.setCharacterSize(11);
    m_pageHint.setStyle(cpp3ds::Text::Bold);
    m_pageHint.setFillColor(ui::paper());
    m_pageHint.setPosition(8.f, 165.f);

    m_inputText.setCharacterSize(25);
    m_inputText.setStyle(cpp3ds::Text::Bold);
    m_inputText.setFillColor(cpp3ds::Color(20, 70, 150));
    m_inputText.setPosition(24.f, 128.f);

    m_promptText.setCharacterSize(18);
    m_promptText.setFillColor(cpp3ds::Color(24, 34, 54));
    m_promptText.setPosition(24.f, 164.f);

    m_loadingTextTop.setCharacterSize(16);
    m_loadingTextTop.setStyle(cpp3ds::Text::Bold);
    m_loadingTextTop.setFillColor(ui::paper());
    m_loadingTextBottom.setCharacterSize(13);
    m_loadingTextBottom.setStyle(cpp3ds::Text::Bold);
    m_loadingTextBottom.setFillColor(ui::paper());

    m_buttonTexture.loadFromFile("images/button.9.png");
    styleButton(m_buttonCreate, "CREATE", 12);
    styleButton(m_buttonJoinCode, "JOIN PRIVATE", 10);
    styleButton(m_buttonGlobal, "QUICK JOIN", 10);
    m_buttonCreate.setSize(96.f, 38.f);
    m_buttonJoinCode.setSize(96.f, 38.f);
    m_buttonGlobal.setSize(96.f, 38.f);
    styleButton(m_buttonCreatePublic, "CREATE PUBLIC", 16);
    styleButton(m_buttonCreatePrivate, "CREATE PRIVATE", 16);
    styleButton(m_buttonConfirm, "CONFIRM", 15);
    styleButton(m_buttonCancel, "BACK", 15);

    // Fixed three-action dock: 6 px margins and 10 px gutters.
    m_buttonCreate.setPosition(6.f, 198.f);
    m_buttonJoinCode.setPosition(112.f, 198.f);
    m_buttonGlobal.setPosition(218.f, 198.f);
    m_buttonCreatePublic.setPosition(160.f - m_buttonCreatePublic.getSize().x / 2.f, 74.f);
    m_buttonCreatePrivate.setPosition(160.f - m_buttonCreatePrivate.getSize().x / 2.f, 124.f);
    m_buttonConfirm.setPosition(8.f, 4.f);
    m_buttonCancel.setPosition(160.f, 4.f);

    m_buttonCreate.onClick([this] { m_view = ChooseCreate; m_promptText.setString(""); m_subtitle.setString(_("Choose whether the new room is public or private.")); });
    m_buttonCreatePublic.onClick([this] { beginCreate("public"); });
    m_buttonCreatePrivate.onClick([this] { beginCreate("private"); });
    m_buttonJoinCode.onClick([this] {
        m_input.clear();
        m_inputText.setCharacterSize(25);
        m_inputText.setPosition(24.f, 128.f);
        m_buttonConfirm.setString(_("CONFIRM"));
        m_view = EnterCode;
        setInput("____");
        m_subtitle.setString(_("Enter the private room's four-digit code."));
    });
    m_buttonGlobal.onClick([this] {
        scheduleAction(ActionConnect, _("CONNECTING TO GLOBAL ROOM..."), "/game", Browse);
    });
    m_buttonConfirm.onClick([this] {
        if (m_view == CreateName)
            scheduleAction(ActionCreate, _("CREATING ROOM..."), std::string(), CreateName);
        else if (m_view == EnterCode)
            scheduleAction(ActionJoinPrivate, _("LOOKING UP ROOM..."), std::string(), EnterCode);
        else if (m_view == ShowPrivateCode)
            scheduleAction(ActionConnect, _("CONNECTING TO ROOM..."), m_pendingWsPath, ShowPrivateCode);
    });
    m_buttonCancel.onClick([this] {
        m_input.clear();
        m_pendingWsPath.clear();
        m_view = Browse;
        scheduleAction(ActionRefresh, _("REFRESHING ROOMS..."), std::string(), Browse);
    });

    m_keyboard.loadFromFile("kb/keyboard.xml");
    scheduleAction(ActionRefresh, _("LOADING ROOMS..."), std::string(), Browse);
}

inline void RoomHubState::scheduleAction(PendingAction action, const cpp3ds::String& message,
                                                const std::string& argument, View returnView)
{
    m_pendingAction = action;
    m_pendingActionArgument = argument;
    m_loadingReturnView = returnView;
    m_loadingFrames = 1;
    m_loadingTextTop.setString(message);
    m_loadingTextBottom.setString(message);
    m_view = Loading;
}

inline void RoomHubState::runPendingAction()
{
    const PendingAction action = m_pendingAction;
    const std::string argument = m_pendingActionArgument;
    m_pendingAction = ActionNone;
    m_pendingActionArgument.clear();

    switch (action) {
    case ActionRefresh:
        refreshRooms();
        break;
    case ActionCreate:
        createRoom();
        break;
    case ActionJoinPrivate:
        joinPrivateRoom();
        break;
    case ActionConnect:
        connectRoom(argument);
        break;
    case ActionNone:
    default:
        break;
    }

    // An action may schedule a follow-up connect or change to the private-code
    // view. Restore the originating view only when it left us on Loading.
    if (m_view == Loading && m_pendingAction == ActionNone)
        m_view = m_loadingReturnView;
}

inline void RoomHubState::styleButton(gui3ds::Button& button, const char* label, unsigned int size)
{
    button.setTexture(&m_buttonTexture);
    button.setString(_("%s", label));
    button.getText().setCharacterSize(size);
    button.setTextColor(cpp3ds::Color::Black);
    button.setTextActiveColor(cpp3ds::Color::Blue);
    button.setActiveColor(cpp3ds::Color(200, 255, 255));
}

inline void RoomHubState::setInput(const std::string& value)
{
    m_inputText.setString(value);
}

inline void RoomHubState::refreshRooms()
{
    m_rooms.clear();
    m_page = 0;
    const PBJHttpResult response = pbjHttpGet("/api/rooms");
    if (!response.isHttpSuccess()) {
        showHttpError(response, "Could not load PBJ rooms.");
        rebuildRoomButtons();
        return;
    }

    const std::vector<std::string> objects = roomhub_detail::objectArrayField(response.body, "rooms");
    for (std::size_t i = 0; i < objects.size(); ++i) {
        RoomEntry room;
        if (!roomhub_detail::stringField(objects[i], "name", room.name)) continue;
        if (!roomhub_detail::stringField(objects[i], "wsPath", room.wsPath)) continue;
        std::string visibility;
        roomhub_detail::stringField(objects[i], "visibility", visibility);
        room.players = roomhub_detail::numberField(objects[i], "playerCount", 0);
        room.maximum = roomhub_detail::numberField(objects[i], "maxPlayers", 16);
        room.global = roomhub_detail::boolField(objects[i], "isGlobal", false);
        if (visibility == "public" || room.global) m_rooms.push_back(room);
    }

    if (m_rooms.empty()) {
        Notification::spawn(_("PBJ room list was empty. Try refreshing."));
    }
    rebuildRoomButtons();
    m_subtitle.setString(_("%d ROOMS AVAILABLE", static_cast<int>(m_rooms.size())));
}

inline void RoomHubState::rebuildRoomButtons()
{
    m_roomButtons.clear();
    const std::size_t pageSize = 4;
    const std::size_t start = static_cast<std::size_t>(m_page) * pageSize;
    const std::size_t pageCount = std::max<std::size_t>(1, (m_rooms.size() + pageSize - 1) / pageSize);

    for (std::size_t i = start; i < m_rooms.size() && i < start + pageSize; ++i) {
        const RoomEntry room = m_rooms[i];
        std::unique_ptr<gui3ds::Button> button(new gui3ds::Button());
        std::ostringstream label;
        label << (room.global ? "GLOBAL  " : "PUBLIC  ")
              << room.name.substr(0, 18) << "   " << room.players << "/" << room.maximum;
        const std::string buttonLabel = label.str();
        styleButton(*button, buttonLabel.c_str(), 13);
        // NinePatch content sizing widens the row without scaling its text.
        button->setSize(304.f, 38.f);
        button->setPosition(8.f, 4.f + static_cast<float>(i - start) * 38.f);
        button->onClick([this, room] {
            scheduleAction(ActionConnect, _("CONNECTING TO ROOM..."), room.wsPath, Browse);
        });
        m_roomButtons.emplace_back(std::move(button));
    }

    std::ostringstream hint;
    if (m_rooms.empty())
        hint << "NO PUBLIC ROOMS YET";
    else
        hint << "PAGE " << (m_page + 1) << "/" << pageCount;
    hint << "   |   L/R BROWSE   |   Y REFRESH";
    const std::string hintText = hint.str();
    m_pageHint.setString(_("%s", hintText.c_str()));
    const float hintWidth = m_pageHint.getLocalBounds().width;
    m_pageHint.setPosition(160.f - hintWidth / 2.f, 165.f);
}

inline void RoomHubState::beginCreate(const std::string& visibility)
{
    m_pendingVisibility = visibility;
    m_input = "My 3DS Room";
    m_replaceInputOnNextKey = true;
    m_inputText.setCharacterSize(25);
    m_inputText.setPosition(24.f, 128.f);
    setInput(m_input);
    m_buttonConfirm.setString(_("CONFIRM"));
    m_view = CreateName;
    m_subtitle.setString(visibility == "private"
        ? _("Name your private room. A four-digit code will be generated.")
        : _("Name your public room. It will appear in the room list."));
}

inline void RoomHubState::createRoom()
{
    if (m_input.size() < 3 || m_input.size() > 32) {
        Notification::spawn(_("Room names must be 3 to 32 characters."));
        return;
    }
    std::ostringstream body;
    body << "{\"name\":\"" << roomhub_detail::escapeJson(m_input)
         << "\",\"visibility\":\"" << m_pendingVisibility << "\"}";
    const PBJHttpResult response = pbjHttpPostJson("/api/rooms", body.str());
    if (!response.isHttpSuccess()) {
        showHttpError(response, "Could not create the room.");
        return;
    }
    std::string wsPath;
    if (!roomhub_detail::stringField(response.body, "wsPath", wsPath) || wsPath.empty()) {
        Notification::spawn(_("Room created, but the join address was missing."));
        return;
    }
    if (m_pendingVisibility == "private") {
        std::string joinCode;
        if (!roomhub_detail::stringField(response.body, "joinCode", joinCode) ||
            joinCode.size() != 4 || !std::all_of(joinCode.begin(), joinCode.end(),
                [](char c) { return c >= '0' && c <= '9'; })) {
            Notification::spawn(_("Private room created, but no valid four-digit code was returned."));
            return;
        }
        m_pendingWsPath = wsPath;
        m_view = ShowPrivateCode;
        m_inputText.setCharacterSize(48);
        m_inputText.setString(joinCode);
        m_inputText.setPosition(24.f, 112.f);
        m_promptText.setString(_("SHARE THIS CODE WITH YOUR FRIENDS"));
        m_promptText.setPosition(24.f, 174.f);
        m_buttonConfirm.setString(_("JOIN ROOM"));
        m_subtitle.setString(_("Your private room is ready. The code is required to join."));
        return;
    }
    scheduleAction(ActionConnect, _("CONNECTING TO NEW ROOM..."), wsPath, Browse);
}

inline void RoomHubState::joinPrivateRoom()
{
    if (m_input.size() != 4) {
        Notification::spawn(_("Enter exactly four digits."));
        return;
    }
    std::ostringstream body;
    body << "{\"code\":\"" << m_input << "\"}";
    const PBJHttpResult response = pbjHttpPostJson("/api/rooms/join", body.str());
    if (!response.isHttpSuccess()) {
        showHttpError(response, "Could not join the private room.");
        return;
    }
    std::string wsPath;
    if (!roomhub_detail::stringField(response.body, "wsPath", wsPath) || wsPath.empty()) {
        Notification::spawn(_("Private room response was missing its join address."));
        return;
    }
    scheduleAction(ActionConnect, _("CONNECTING TO PRIVATE ROOM..."), wsPath, EnterCode);
}

inline void RoomHubState::connectRoom(const std::string& wsPath)
{
    if (!cpp3ds::Service::isEnabled(cpp3ds::Network)) {
        Notification::spawn(_("No internet connection."));
        return;
    }
    if (!cpp3ds::Service::isEnabled(cpp3ds::Audio)) {
        Notification::spawn(_("Audio failed to initialize. Check DSP firmware."));
        return;
    }

    if (getContext().client.connect("online.drawattack.programsbyjosh.ca", 443, wsPath) == cpp3ds::Socket::Done) {
        requestStackClear();
        requestStackPush(States::Play);
        requestStackPush(States::NameSelect);
    } else {
        const std::string& detail = getContext().client.getConnectionError();
        if (!detail.empty())
            Notification::spawn(_("Connection failed: %s", detail.c_str()));
        else
            Notification::spawn(_("Could not connect to that room. Please try again."));
    }
}

inline void RoomHubState::showHttpError(const PBJHttpResult& response, const char* fallback)
{
    std::string detail;
    if (roomhub_detail::stringField(response.body, "error", detail) && !detail.empty()) {
        Notification::spawn(_("%s", detail.c_str()));
    } else if (!response.error.empty()) {
        Notification::spawn(_("PBJ service error: %s", response.error.c_str()));
    } else {
        Notification::spawn(_("%s", fallback));
    }
}

inline void RoomHubState::renderTopScreen(cpp3ds::Window& window)
{
    if (m_view == Loading) {
        ui::topBase(window);
    } else {
        ui::topBase(window);
        ui::panel(window, 22.f, 28.f, 356.f, 184.f, ui::paper(), ui::coral());
        ui::rect(window, 39.f, 67.f, 72.f, 3.f, ui::gold());
    }
    window.draw(m_kicker);
    window.draw(m_title);
    window.draw(m_subtitle);
    if (m_view == CreateName || m_view == EnterCode || m_view == ShowPrivateCode)
        window.draw(m_inputText);
    if (m_view == ChooseCreate || m_view == ShowPrivateCode)
        window.draw(m_promptText);
    if (m_view == Loading) {
        ui::topBase(window);
        ui::panel(window, 28.f, 62.f, 344.f, 118.f, ui::ink(), ui::coral());
        ui::label(window, "PBJ ONLINE REQUEST", 52.f, 83.f, 11, ui::gold(), true);
        const cpp3ds::FloatRect bounds = m_loadingTextTop.getLocalBounds();
        m_loadingTextTop.setPosition(200.f - bounds.width / 2.f, 119.f);
        window.draw(m_loadingTextTop);
    } else {
        ui::label(window, "Press SELECT to go back", 24.f, 218.f, 9, ui::muted(), true);
    }
}

inline void RoomHubState::renderBottomScreen(cpp3ds::Window& window)
{
    if (m_view == Loading) {
        ui::bottomBase(window);
        ui::panel(window, 16.f, 66.f, 288.f, 108.f, ui::ink(), ui::gold());
        ui::label(window, "PLEASE WAIT", 34.f, 83.f, 11, ui::teal(), true);
        const cpp3ds::FloatRect bounds = m_loadingTextBottom.getLocalBounds();
        m_loadingTextBottom.setPosition(160.f - bounds.width / 2.f, 119.f);
        window.draw(m_loadingTextBottom);
    } else if (m_view == Browse) {
        ui::bottomBase(window);
        // Four wide room rows fill the upper part of the touch screen.
        for (std::size_t i = 0; i < m_roomButtons.size(); ++i)
            window.draw(*m_roomButtons[i]);
        // A dark, high contrast footer keeps the navigation legend readable.
        ui::panel(window, 9.f, 158.f, 302.f, 27.f, ui::ink(), ui::teal());
        ui::rect(window, 92.f, 159.f, 42.f, 2.f, ui::coral());
        ui::rect(window, 134.f, 159.f, 27.f, 2.f, ui::gold());
        window.draw(m_pageHint);
        // The three primary actions remain fixed and reachable at the bottom.
        window.draw(m_buttonCreate);
        window.draw(m_buttonJoinCode);
        window.draw(m_buttonGlobal);
    } else if (m_view == ChooseCreate) {
        window.draw(m_buttonCreatePublic);
        window.draw(m_buttonCreatePrivate);
        window.draw(m_buttonCancel);
    } else if (m_view == ShowPrivateCode) {
        window.draw(m_buttonConfirm);
        window.draw(m_buttonCancel);
    } else {
        window.draw(m_buttonConfirm);
        window.draw(m_buttonCancel);
        window.draw(m_keyboard);
    }
}

inline bool RoomHubState::update(float delta)
{
    if (m_view == Loading) {
        if (m_loadingFrames > 0) {
            --m_loadingFrames;
            return true; // Give the loading screen one complete render before I/O.
        }
        runPendingAction();
        return true;
    }

    if (m_view == CreateName || m_view == EnterCode) {
        cpp3ds::String typed;
        while (m_keyboard.popString(typed)) {
            const std::string value = typed.toAnsiString();
            bool acceptedInput = false;
            for (std::size_t i = 0; i < value.size(); ++i) {
                const unsigned char c = static_cast<unsigned char>(value[i]);
                if (m_view == EnterCode) {
                    if (std::isdigit(c) && m_input.size() < 4) {
                        m_input.push_back(static_cast<char>(c));
                        acceptedInput = true;
                    }
                } else if (m_input.size() < 32 && (std::isalnum(c) || c == ' ' || c == '-' || c == '_')) {
                    if (m_replaceInputOnNextKey) {
                        m_input.clear();
                        m_replaceInputOnNextKey = false;
                    }
                    m_input.push_back(static_cast<char>(c));
                    acceptedInput = true;
                }
            }
            if (acceptedInput)
                setInput(m_input);
        }
        m_keyboard.update(delta);
    }
    return true;
}

inline bool RoomHubState::processEvent(const cpp3ds::Event& event)
{
    if (m_view == Loading)
        return false;

    if (event.type == cpp3ds::Event::KeyPressed) {
        if (event.key.code == cpp3ds::Keyboard::B || event.key.code == cpp3ds::Keyboard::Select) {
            if (m_view == Browse) requestStackPop();
            else {
                m_input.clear();
                m_pendingWsPath.clear();
                scheduleAction(ActionRefresh, _("REFRESHING ROOMS..."), std::string(), Browse);
            }
            return false;
        }
        if (m_view == Browse && event.key.code == cpp3ds::Keyboard::Y) {
            scheduleAction(ActionRefresh, _("REFRESHING ROOMS..."), std::string(), Browse);
            return false;
        }
        if (m_view == Browse && event.key.code == cpp3ds::Keyboard::L) {
            if (m_page > 0) { --m_page; rebuildRoomButtons(); }
            return false;
        }
        if (m_view == Browse && event.key.code == cpp3ds::Keyboard::R) {
            const unsigned int pages = static_cast<unsigned int>((m_rooms.size() + 3) / 4);
            if (m_page + 1 < pages) { ++m_page; rebuildRoomButtons(); }
            return false;
        }
        if ((m_view == CreateName || m_view == EnterCode) && event.key.code == cpp3ds::Keyboard::X) {
            m_input.clear();
            m_replaceInputOnNextKey = false;
            setInput(m_input);
            return false;
        }
    }

    if (m_view == Browse) {
        for (std::size_t i = 0; i < m_roomButtons.size(); ++i)
            if (!m_roomButtons[i]->processEvent(event)) return false;
        if (!m_buttonCreate.processEvent(event)) return false;
        if (!m_buttonJoinCode.processEvent(event)) return false;
        if (!m_buttonGlobal.processEvent(event)) return false;
        return true;
    }
    if (m_view == ChooseCreate) {
        if (!m_buttonCreatePublic.processEvent(event)) return false;
        if (!m_buttonCreatePrivate.processEvent(event)) return false;
        return m_buttonCancel.processEvent(event);
    }
    if (m_view == ShowPrivateCode) {
        if (!m_buttonConfirm.processEvent(event)) return false;
        return m_buttonCancel.processEvent(event);
    }
    if (!m_buttonConfirm.processEvent(event)) return false;
    if (!m_buttonCancel.processEvent(event)) return false;
    return m_keyboard.processEvents(event);
}

} // namespace DrawAttack

#endif // DRAWATTACK_ROOMHUBSTATE_HPP
