#include <TweenEngine/Tween.h>
#include "ServerListItem.hpp"
#include "ShutdownDiagnostics.hpp"
#include "Network/NetworkEvents.hpp"
#include "Network/PBJHttp.hpp"
#include <cstdlib>


namespace DrawAttack {


cpp3ds::Texture ServerListItem::m_texture;

void ServerListItem::releaseGraphicsResources()
{
	m_texture.destroy();
}


ServerListItem::ServerListItem(const char* ip, unsigned short port)
: m_thread(&ServerListItem::threadFunc, this)
, m_pinging(false)
{
	if (m_texture.getSize().x == 0)
		m_texture.loadFromFile("images/button.9.png");
	m_button.setTexture(&m_texture);
	m_host = ip;
	std::string shortHost = m_host.size() > 24 ? m_host.substr(0, 21) + "..." : m_host;
	m_button.setString(_("APPROVED  %s", shortHost.c_str()));
	m_button.getText().setCharacterSize(13);
	m_button.setSize(304.f, 38.f);
	m_button.setTextColor(cpp3ds::Color::Black);
	m_button.setTextActiveColor(cpp3ds::Color::Blue);
	// Port 443 PBJ entries use the HTTPS/WSS host directly. Avoid resolving
	// their DNS name in the constructor; that would block the UI thread.
	m_ip = (port == 443) ? cpp3ds::IpAddress::None : cpp3ds::IpAddress(ip);
	m_port = port;
	setActive(false);
}


ServerListItem::~ServerListItem()
{
	shutdownTrace("SERVERLIST_ITEM_DTOR_BEGIN");
	shutdownTrace("SERVERLIST_ITEM_THREAD_WAIT_BEGIN");
	m_thread.wait();
	shutdownTrace("SERVERLIST_ITEM_THREAD_WAIT_END");
}


void ServerListItem::ping(cpp3ds::Time timeout)
{
	m_pingTimeout = timeout;
	// Publish the loading state before the worker starts so the UI cannot
	// miss the entire directory-check interval due to a thread-start race.
	m_pinging.store(true);
	m_thread.launch();
}


cpp3ds::IpAddress ServerListItem::getIp() const
{
    return m_ip;
}


const std::string& ServerListItem::getHost() const
{
    return m_host;
}


unsigned short ServerListItem::getPort() const
{
	return m_port;
}


unsigned short ServerListItem::getPing() const
{
	return m_ping;
}


void ServerListItem::draw(cpp3ds::RenderTarget &target, cpp3ds::RenderStates states) const
{
	states.transform *= getTransform();

	target.draw(m_button, states);
}


void ServerListItem::setActive(bool active)
{
	m_active = active;
	// Match RoomHubState rows: white card, dark text, cyan touch/selection tint.
	m_button.setColor(active ? cpp3ds::Color(200, 255, 255) : cpp3ds::Color::White);
	m_button.setActiveColor(cpp3ds::Color(200, 255, 255));
	m_button.setTextColor(active ? cpp3ds::Color::Blue : cpp3ds::Color::Black);
	m_button.setTextActiveColor(cpp3ds::Color::Blue);
}


bool ServerListItem::getActive() const
{
	return m_active;
}


cpp3ds::FloatRect ServerListItem::getRect() const
{
	return cpp3ds::FloatRect(m_button.getPosition().x, m_button.getPosition().y, m_button.getSize().x, m_button.getSize().y);
}


void ServerListItem::threadFunc()
{
	shutdownTrace("SERVERLIST_WORKER_BEGIN");
	cpp3ds::Clock clock;
	cpp3ds::TcpSocket socket;
	NetworkEvent event;

    m_pinging.store(true);

    // PBJ global servers use WSS on port 443. Probe their metadata through
    // the PBJ HTTPS API instead of attempting an obsolete raw-TCP query.
    if (m_port == 443 && m_host == "online.drawattack.programsbyjosh.ca") {
        shutdownTrace("SERVERLIST_HTTP_BEGIN");
        const PBJHttpResult response = pbjHttpGet("/api/game/info");
        shutdownTrace("SERVERLIST_HTTP_END");
        if (response.isHttpSuccess()) {
            const std::string& body = response.body;
            const std::string nameKey = "\"name\":\"";
            const std::string playersKey = "\"playerCount\":";
            const std::string maxKey = "\"playerMax\":";
            std::string serverName = "PBJ Global";
            unsigned int players = 0;
            unsigned int maximum = 16;
            std::string::size_type position = body.find(nameKey);
            if (position != std::string::npos) {
                position += nameKey.size();
                const std::string::size_type end = body.find('\"', position);
                if (end != std::string::npos) serverName = body.substr(position, end - position);
            }
            position = body.find(playersKey);
            if (position != std::string::npos) players = static_cast<unsigned int>(std::strtoul(body.c_str() + position + playersKey.size(), NULL, 10));
            position = body.find(maxKey);
            if (position != std::string::npos) maximum = static_cast<unsigned int>(std::strtoul(body.c_str() + position + maxKey.size(), NULL, 10));
            const std::string shortName = serverName.size() > 18 ? serverName.substr(0, 18) : serverName;
            m_button.setTextColor(cpp3ds::Color::Black);
            m_button.setString(_("GLOBAL  %s  %d/%d", shortName.c_str(), players, maximum));
        } else {
            m_button.setTextColor(cpp3ds::Color(255, 178, 160));
            const std::string shortHost = m_host.size() > 20 ? m_host.substr(0, 20) : m_host;
            m_button.setString(_("OFFLINE  %s", shortHost.c_str()));
        }
        m_pinging.store(false);
        shutdownTrace("SERVERLIST_WORKER_END");
        TweenEngine::Tween::to(*this, POSITION_X, 1.f)
            .target(8)
            .ease(TweenEngine::TweenEquations::easeOutElastic)
            .start(m_tweenManager);
        return;
    }

    if (m_port == 443) {
        const std::string shortHost = m_host.size() > 20 ? m_host.substr(0, 20) : m_host;
        m_button.setTextColor(cpp3ds::Color::Black);
        m_button.setString(_("APPROVED  %s", shortHost.c_str()));
        m_pinging.store(false);
        shutdownTrace("SERVERLIST_WORKER_END");
        TweenEngine::Tween::to(*this, POSITION_X, 1.f)
            .target(8)
            .ease(TweenEngine::TweenEquations::easeOutElastic)
            .start(m_tweenManager);
        return;
    }

    socket.setBlocking(true);
	shutdownTrace("SERVERLIST_TCP_CONNECT_BEGIN");
	cpp3ds::Socket::Status status = socket.connect(m_ip, m_port);
	shutdownTrace("SERVERLIST_TCP_CONNECT_END");

	if (status != cpp3ds::Socket::Done)
	{
		m_button.setTextColor(cpp3ds::Color(255, 178, 160));
	}
	else
	{
		socket.setBlocking(false);
		cpp3ds::Packet packet;
		packet << NetworkEvent::ServerInfo;
		status = socket.send(packet);

		while (status != cpp3ds::Socket::Done) {
			if (status != cpp3ds::Socket::Partial) {
				cpp3ds::err() << "Failed to send packet: " << m_ip.toString() << std::endl;
				m_pinging.store(false);
				shutdownTrace("SERVERLIST_WORKER_END_SEND_ERROR");
				return;
			}
			cpp3ds::sleep(cpp3ds::milliseconds(20));
			status = socket.send(packet);
		}

		event.type = NetworkEvent::Count;
		clock.restart();
		packet.clear();

		while (event.type != NetworkEvent::ServerInfo && clock.getElapsedTime() <= m_pingTimeout) {
			while (!NetworkEvent::packetToEvent(packet, event) && clock.getElapsedTime() <= m_pingTimeout) {
				status = socket.receive(packet);
				while (status != cpp3ds::Socket::Done && clock.getElapsedTime() <= m_pingTimeout) {
					cpp3ds::sleep(cpp3ds::milliseconds(20));
					status = socket.receive(packet);
				}
			}
		}

		socket.disconnect();

		if (clock.getElapsedTime() > m_pingTimeout) {
			cpp3ds::err() << "Timed out pinging " << m_ip << ":" << m_port << std::endl;
			m_button.setTextColor(cpp3ds::Color(255, 178, 160));
		} else {
			const std::string shortName = event.serverInfo.name.size() > 18
			    ? event.serverInfo.name.substr(0, 18) : event.serverInfo.name;
			m_button.setTextColor(cpp3ds::Color::Black);
			m_button.setString(_("PUBLIC  %s  %d/%d", shortName.c_str(),
			                     event.serverInfo.playerCount, event.serverInfo.playerMax));
		}

	}

	m_pinging.store(false);
	shutdownTrace("SERVERLIST_WORKER_END");

	TweenEngine::Tween::to(*this, POSITION_X, 1.f)
			.target(8)
			.ease(TweenEngine::TweenEquations::easeOutElastic)
			.start(m_tweenManager);
}


void ServerListItem::update(float delta)
{
	m_tweenManager.update(delta);
}


bool ServerListItem::isPinging() const
{
	return m_pinging.load();
}

} // namespace DrawAttack
