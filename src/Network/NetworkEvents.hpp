#ifndef DRAWATTACK_NETWORKEVENTS_HPP
#define DRAWATTACK_NETWORKEVENTS_HPP

#include <cpp3ds/Network/Packet.hpp>
#include <cpp3ds/System/String.hpp>
#include <cpp3ds/Graphics/Color.hpp>

namespace DrawAttack {

class NetworkEvent {
public:

	struct ServerEvent {
		std::string message;
	};

	struct ServerInfoEvent {
		std::string name;
		std::string language;
		unsigned int playerCount;
		unsigned int playerMax;
	};

	struct PlayerEvent {
		std::string name;
	};

	struct DrawEvent {
		int x, y;
	};

	struct WaitEvent {
		float value;
	};

	struct ReadyStateEvent {
		std::string name;
		bool ready;
		cpp3ds::Uint8 readyCount;
	};

	struct HostStatusEvent {
		bool isHost;
		bool isGlobal;
	};

	struct RoundEvent {
		std::string player;
		float time;
	};

	struct TextEvent {
		std::string name;
		cpp3ds::String value;
	};

	enum EventType {
		Version,
		ServerShutdown, // These first two must not change for backwards compatibility
		PlayerData,
		PlayerConnected,
		PlayerDisconnected,
		PlayerNameCollision,
		Text,
		DrawData,
		DrawMove,
		DrawEndline,
		DrawUndo,
		DrawClear,
		WaitForPlayers,
		RoundStart,
		RoundWord,
		RoundWin,
		RoundFail,
		RoundPass,
		RoundTimeout,
		Empty,
		Ping,

		ServerInfo,
		DrawColor,

		Reserved23 = 23,
		Reserved24 = 24,
		SetReady = 25,
		HostStart = 26,
		ReadyState = 27,
		RoundCountdown = 28,
		Spectate = 29,
		HostStatus = 30,

		Count = 31
	};

	EventType type;

//	union {
		PlayerEvent player;
		DrawEvent draw;
		TextEvent text;
		ServerEvent server;
		ServerInfoEvent serverInfo;
		WaitEvent wait;
		ReadyStateEvent readyState;
		HostStatusEvent hostStatus;
		WaitEvent countdown;
		bool readyValue;
		RoundEvent round;
		std::string roundWord;
		cpp3ds::Color color;
//	};

	struct Player {
		std::string name;
		unsigned int score;
	};

	std::vector<Player> playerData;

	static bool packetToEvent(cpp3ds::Packet& packet, NetworkEvent& event);
	static bool eventToPacket(NetworkEvent& event, cpp3ds::Packet& packet);
};

cpp3ds::Packet& operator <<(cpp3ds::Packet& packet, const NetworkEvent::EventType& type);
cpp3ds::Packet& operator >>(cpp3ds::Packet& packet, NetworkEvent::EventType& type);

cpp3ds::Packet& operator <<(cpp3ds::Packet& packet, const cpp3ds::Color& color);
cpp3ds::Packet& operator >>(cpp3ds::Packet& packet, cpp3ds::Color& color);


}

#endif // DRAWATTACK_NETWORKEVENTS_HPP
