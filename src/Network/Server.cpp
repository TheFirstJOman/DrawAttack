#include <fstream>
#include <algorithm>
#include <cstdlib>
#include "Server.hpp"
#include "NetworkEvents.hpp"


namespace DrawAttack {


Server::Server(unsigned short port, std::string configFilename, std::string wordFilename)
: m_port(port)
, m_running(false)
, m_config(configFilename)
, m_wordFilename(wordFilename)
, m_mode(Wait)
, m_currentDrawer(nullptr)
, m_hostSocket(nullptr)
{
	std::ifstream wordFile(wordFilename);
	std::string line;
	if (wordFile.is_open()) {
		while (std::getline(wordFile, line)) {
			std::transform(line.begin(), line.end(), line.begin(), ::tolower);
			m_wordList.push_back(line);
		}
		wordFile.close();
	} else {
		cpp3ds::err() << "Failed to open word file: " << wordFilename << std::endl;
	}

	clearDrawData();
}


Server::~Server() {
	for (auto& socket : m_sockets) {
		socket->disconnect();
		delete socket;
	}
	m_listener.close();
}


void Server::run() {
	cpp3ds::Clock pingClock;
	
	if (m_wordList.size() == 0)
		return;

	if (m_listener.listen(m_port) != cpp3ds::Socket::Done) {
		cpp3ds::err() << "Failed to listen on port " << m_port << std::endl;
		return;
	}
	
	m_selector.add(m_listener);
	std::cout << "Started DrawAttack server on port " << m_port << "..." << std::endl;
	m_running = true;
	while (m_running) {
		// Make the selector wait for data on any socket
		if (m_selector.wait(cpp3ds::milliseconds(1000))) {
			if (m_selector.isReady(m_listener)) {
				cpp3ds::TcpSocket* socket = new cpp3ds::TcpSocket;
				if (m_listener.accept(*socket) == cpp3ds::Socket::Done)
				{
					std::cout << "client connected" << std::endl;
					// Add the new client to the clients list
					sendPlayerData(socket);
					socket->send(m_drawDataPacket);
					m_pingResponses[socket] = true;
					m_sockets.emplace_back(socket);
					m_selector.add(*socket);
				} else {
					delete socket;
				}
			}
			else
			{
				for (auto& socket : m_sockets) {
					if (m_selector.isReady(*socket)) {
						processSocket(socket);
					}
				}
			}
		}

		// Ping clients and check for previous response
		if (pingClock.getElapsedTime() >= cpp3ds::seconds(PING_TIMEOUT)) {
			cpp3ds::Packet packet;
			packet << NetworkEvent::Ping;
			for (auto i = m_sockets.begin(); i != m_sockets.end();) {
				if (m_pingResponses[*i]) {
					(*i)->send(packet);
					m_pingResponses[*i] = false;
					i++;
				} else {
					// Timed out socket
					std::cout << "A socket timed out." << std::endl;
					removeSocket(*i);
				}
				pingClock.restart();
			}
			pingClock.restart();
		}

		if (m_mode == Play &&
			m_roundClock.getElapsedTime() >= cpp3ds::seconds(m_config.getRoundDuration())) {
			endRound(NetworkEvent::RoundFail);
		}
	}
}


void Server::exit(std::string reason)
{
	cpp3ds::Packet packet;
	if (reason.empty())
		reason = "Shutdown by admin";
	packet << NetworkEvent::ServerShutdown << reason;
	sendToAllSockets(packet);
	m_running = false;
}


void Server::sendToAllSockets(cpp3ds::Packet &packet)
{
	for (auto& socket : m_sockets) {
		socket->send(packet);
	}
}


void Server::sendToAllPlayers(cpp3ds::Packet &packet)
{
	for (auto& player : m_players) {
		player.first->send(packet);
	}
}


void Server::sendPlayerData(cpp3ds::TcpSocket* socket) {
	cpp3ds::Packet packet;
	packet << NetworkEvent::PlayerData;
	packet << static_cast<cpp3ds::Uint8>(m_players.size());
	for (const auto& player : m_players) {
		packet << player.second.getName();
		packet << player.second.getScore();
	}
	socket->send(packet);
}


void Server::processSocket(cpp3ds::TcpSocket* socket)
{
	cpp3ds::Packet packet;
	cpp3ds::Socket::Status status = socket->receive(packet);
	if (status == cpp3ds::Socket::Done)
	{
		cpp3ds::Packet packetSend;
		NetworkEvent event;

		while (NetworkEvent::packetToEvent(packet, event))
		{
			if (!validateEvent(socket, event))
				continue;

			switch(event.type) {
				case NetworkEvent::Version:
					if (event.server.message != SERVER_VERSION) {
						packet.clear();
						std::string message = _("Incompatible client version %s (needs %s)", event.server.message.c_str(), SERVER_VERSION);
						packet << NetworkEvent::ServerShutdown << message;
						socket->send(packet);
						removeSocket(socket);
					}
					break;
				case NetworkEvent::ServerInfo: {
					cpp3ds::Packet packet;
					packet << NetworkEvent::ServerInfo;
					packet << m_config.getServerName() << m_config.getLanguage();
					packet << static_cast<unsigned int>(m_players.size()) << m_config.getMaxPlayers();
					socket->send(packet);
					break;
				}
				case NetworkEvent::PlayerConnected: {
					std::cout << event.player.name << " connected." << std::endl;
					bool collision = false;
					for (auto& player : m_players) {
						if (event.player.name.compare(player.second.getName()) == 0) {
							collision = true;
							break;
						}
					}
					if (collision) {
						cpp3ds::Packet packet;
						packet << NetworkEvent::PlayerNameCollision << event.player.name;
						socket->send(packet);
						break;
					}
					Player player(event.player.name);
					m_players.emplace(socket, player);
					if (!m_hostSocket)
						m_hostSocket = socket;
					NetworkEvent::eventToPacket(event, packetSend);
					sendToAllSockets(packetSend);
					packetSend.clear();
					sendReadyStates();
					sendHostStatuses();
					if (m_mode == Play && m_currentDrawer && m_players.count(m_currentDrawer)) {
						cpp3ds::Packet spectate;
						float remaining = m_roundDuration - m_roundClock.getElapsedTime().asSeconds();
						if (remaining < 0.f) remaining = 0.f;
						spectate << NetworkEvent::Spectate << m_players[m_currentDrawer].getName() << remaining;
						socket->send(spectate);
					} else if (m_mode == Wait && m_players.size() < m_config.getMinPlayers()) {
						sendWaitForPlayers(socket, m_config.getMinPlayers());
					}
					break;
				}
				case NetworkEvent::SetReady: {
					if (m_players.find(socket) == m_players.end()) break;
					if (event.readyValue)
						m_readyPlayers.insert(socket);
					else
						m_readyPlayers.erase(socket);
					sendReadyStates();
					break;
				}
				case NetworkEvent::HostStart: {
					if (socket == m_hostSocket && m_mode == Wait && m_readyPlayers.size() >= m_config.getMinPlayers()) {
						const Player& drawer = getNextDrawer();
						startRound(drawer, getNextWord(), m_config.getRoundDuration());
					} else if (socket == m_hostSocket) {
						sendWaitForPlayers(socket, m_config.getMinPlayers());
					}
					break;
				}
				case NetworkEvent::Text: {
					NetworkEvent::eventToPacket(event, packetSend);
					if (m_mode != Play)
						break;
					std::string word = event.text.value.toAnsiString();
					std::transform(word.begin(), word.end(), word.begin(), ::tolower);
					if (word.compare(m_currentWord) == 0) {
						std::cout << event.text.name << " won!" << std::endl;
						packetSend << NetworkEvent::RoundWord << word << NetworkEvent::RoundWin << event.text.name << 0.f;
						for (auto& player : m_players) {
							if (player.second.getName().compare(event.text.name) == 0)
								player.second.incrementScore();
							if (player.first == m_currentDrawer)
								player.second.incrementScore();
						}
						packetSend << NetworkEvent::RoundCountdown << 0.f;
						m_roundDuration = 0.f;
						m_roundClock.restart();
						m_roundPlayers.clear();
						m_mode = Wait;
					}
					break;
				}
				case NetworkEvent::DrawMove:
				case NetworkEvent::DrawEndline:
					m_drawDataPacket << event.type << event.draw.x << event.draw.y;
					NetworkEvent::eventToPacket(event, packetSend);
					break;
				case NetworkEvent::DrawClear:
					clearDrawData();
					NetworkEvent::eventToPacket(event, packetSend);
					break;
				case NetworkEvent::DrawUndo:
					m_drawDataPacket << event.type;
					NetworkEvent::eventToPacket(event, packetSend);
					break;
				case NetworkEvent::DrawColor:
					m_drawDataPacket << event.type << event.color;
					NetworkEvent::eventToPacket(event, packetSend);
					break;
				case NetworkEvent::RoundPass:
					packetSend << NetworkEvent::RoundWord << m_currentWord;
					NetworkEvent::eventToPacket(event, packetSend);
					packetSend << NetworkEvent::RoundCountdown << 0.f;
					m_roundDuration = 0.f;
					m_roundClock.restart();
					m_roundPlayers.clear();
					m_mode = Wait;
					break;
				case NetworkEvent::Ping:
					m_pingResponses[socket] = true;
					break;
				default:
					break;
			}
		}
		if (!packetSend.endOfPacket())
			sendToAllSockets(packetSend);

	} else if (status == cpp3ds::Socket::Disconnected || status == cpp3ds::Socket::Error) {
		removeSocket(socket);
	}
}


bool Server::validateEvent(cpp3ds::TcpSocket* socket, const NetworkEvent &event)
{
	switch (event.type) {
		case NetworkEvent::PlayerConnected:
		case NetworkEvent::SetReady:
		case NetworkEvent::HostStart:
			return true;
		case NetworkEvent::Text: {
			auto player = m_players.find(socket);
			return m_mode == Play && m_roundPlayers.count(socket) && socket != m_currentDrawer &&
			       player != m_players.end() && player->second.getName() == event.text.name;
		}
		case NetworkEvent::RoundPass:
		case NetworkEvent::DrawMove:
		case NetworkEvent::DrawEndline:
		case NetworkEvent::DrawUndo:
		case NetworkEvent::DrawClear:
		case NetworkEvent::DrawColor:
			return (m_currentDrawer == socket && m_mode == Play && m_roundPlayers.count(socket));
		case NetworkEvent::Reserved23:
		case NetworkEvent::Reserved24:
			return false;
		default:
			return true;
	}
}

void Server::startRound(const Player &drawer, std::string word, float duration)
{
	if (m_readyPlayers.size() < m_config.getMinPlayers()) return;
	m_roundPlayers = m_readyPlayers;
	m_readyPlayers.clear();
	sendReadyStates();
	std::cout << "Starting round. Drawer: " << drawer.getName() << " Word: " << word << std::endl;
	m_roundDuration = duration;
	m_currentWord = word;
	m_mode = Play;

	// Clear the previous round for existing spectators as well as participants.
	cpp3ds::Packet clearBoard;
	clearBoard << NetworkEvent::DrawData;
	sendToAllSockets(clearBoard);

	for (auto& player : m_players) {
		cpp3ds::Packet packet;
		if (m_roundPlayers.count(player.first))
			packet << NetworkEvent::RoundStart << drawer.getName() << duration;
		else
			packet << NetworkEvent::Spectate << drawer.getName() << duration;
		player.first->send(packet);
	}

	cpp3ds::Packet packet;
	packet << NetworkEvent::RoundWord << word;
	m_currentDrawer->send(packet);
	m_roundClock.restart();
	clearDrawData();
}

void Server::sendDrawData(cpp3ds::TcpSocket *socket)
{

}


void Server::clearDrawData()
{
	m_drawDataPacket.clear();
	m_drawDataPacket << NetworkEvent::DrawData;
}


void Server::removeSocket(cpp3ds::TcpSocket *socket)
{
	cpp3ds::Packet packet;
	std::string name;
	const bool wasHost = (m_hostSocket == socket);
	const bool wasDrawer = (m_currentDrawer == socket);
	const bool wasRoundPlayer = (m_roundPlayers.count(socket) != 0);
	m_selector.remove(*socket);
	auto player = m_players.find(socket);
	if (player != m_players.end()) {
		name = player->second.getName();
		m_players.erase(player);
	}
	m_readyPlayers.erase(socket);
	m_roundPlayers.erase(socket);
	for (auto i = m_sockets.begin(); i != m_sockets.end(); ++i) {
		if (*i == socket) {
			m_sockets.erase(i);
			break;
		}
	}
	delete socket;

	if (!name.empty()) {
		std::cout << "Player disconnected: " << name << std::endl;
		packet << NetworkEvent::PlayerDisconnected << name;
		if (m_mode == Play && (wasDrawer || (wasRoundPlayer && m_roundPlayers.size() < m_config.getMinPlayers()))) {
			packet << NetworkEvent::RoundWord << m_currentWord << NetworkEvent::RoundFail << NetworkEvent::RoundCountdown << 0.f;
			m_roundDuration = 0.f;
			m_roundPlayers.clear();
			m_mode = Wait;
		}
		if (wasDrawer)
			m_currentDrawer = nullptr;
		if (wasHost) {
			m_hostSocket = m_players.empty() ? nullptr : m_players.begin()->first;
		}
		sendToAllSockets(packet);
		if (wasHost)
			sendHostStatuses();
		sendReadyStates();
	}
}

void Server::sendWaitForPlayers(cpp3ds::TcpSocket *socket, float playersNeeded)
{
	cpp3ds::Packet packet;
	packet << NetworkEvent::WaitForPlayers << playersNeeded;
	socket->send(packet);
}


const Player& Server::getNextDrawer()
{
	if (m_readyPlayers.empty())
		return m_players.begin()->second;
	auto next = m_readyPlayers.begin();
	if (m_currentDrawer) {
		auto candidate = m_readyPlayers.upper_bound(m_currentDrawer);
		if (candidate != m_readyPlayers.end())
			next = candidate;
	}
	m_currentDrawer = *next;
	return m_players.find(m_currentDrawer)->second;
}


void Server::sendReadyStates()
{
	cpp3ds::Uint8 readyCount = static_cast<cpp3ds::Uint8>(std::min<std::size_t>(m_readyPlayers.size(), 255));
	cpp3ds::Packet packet;
	for (const auto& player : m_players) {
		packet << NetworkEvent::ReadyState << player.second.getName()
		       << static_cast<cpp3ds::Uint8>(m_readyPlayers.count(player.first) ? 1 : 0)
		       << readyCount;
	}
	if (!m_players.empty()) sendToAllSockets(packet);
}


void Server::sendHostStatuses()
{
	for (const auto& player : m_players) {
		cpp3ds::Packet packet;
		packet << NetworkEvent::HostStatus
		       << static_cast<cpp3ds::Uint8>(player.first == m_hostSocket ? 1 : 0)
		       << static_cast<cpp3ds::Uint8>(0);
		player.first->send(packet);
	}
}


void Server::endRound(NetworkEvent::EventType result)
{
	cpp3ds::Packet packet;
	packet << NetworkEvent::RoundWord << m_currentWord << result
	       << NetworkEvent::RoundCountdown << 0.f;
	sendToAllSockets(packet);
	m_roundPlayers.clear();
	m_roundDuration = 0.f;
	m_roundClock.restart();
	m_mode = Wait;
}

std::string Server::getNextWord()
{
	if (m_wordList.empty()) {
		if (m_wordListUsed.empty())
			return "Error: No word list";
		m_wordList = m_wordListUsed;
		m_wordListUsed.clear();
	}
	auto iterator = m_wordList.begin();
	std::advance(iterator, std::rand() % m_wordList.size());
	std::string nextWord = *iterator;

	m_wordListUsed.push_back(nextWord);
	m_wordList.erase(iterator);

	return nextWord;
}

} // namespace DrawAttack
