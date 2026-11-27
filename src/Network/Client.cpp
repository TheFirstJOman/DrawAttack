#include "Client.hpp"
#include "../ShutdownDiagnostics.hpp"


namespace DrawAttack {


Client::Client()
: m_rateLimit(cpp3ds::milliseconds(50))
, m_useWebSocket(false)
{

}


Client::~Client()
{
    shutdownTrace("CLIENT_DTOR_BEGIN");
    shutdown();
    shutdownTrace("CLIENT_DTOR_END");
}


cpp3ds::Socket::Status Client::connect(cpp3ds::IpAddress ip, unsigned short port)
{
    return connect(ip.toString(), port);
}


cpp3ds::Socket::Status Client::connect(const std::string& host, unsigned short port)
{
    return connect(host, port, "/game");
}

cpp3ds::Socket::Status Client::connect(const std::string& host, unsigned short port, const std::string& path)
{
    disconnect();
    if (port == 443) {
#ifdef EMULATION
        // Local Wrangler dev uses ws://127.0.0.1:8787. The production target
        // always uses verified TLS on port 443.
        if (!m_webSocket.connect("127.0.0.1", 8787, path))
            return cpp3ds::Socket::Error;
#else
        if (!m_webSocket.connect(host, port, path))
            return cpp3ds::Socket::Error;
#endif
        m_useWebSocket = true;
        m_packet << NetworkEvent::Version << std::string(CLIENT_VERSION);
        return cpp3ds::Socket::Done;
    }

    cpp3ds::IpAddress ip(host);
    if (ip == cpp3ds::IpAddress::None)
        return cpp3ds::Socket::Error;

    m_socket.setBlocking(true);
    cpp3ds::Socket::Status status = m_socket.connect(ip, port);
    if (status == cpp3ds::Socket::Done) {
        m_useWebSocket = false;
        m_packet << NetworkEvent::Version << std::string(CLIENT_VERSION);
    } else {
        m_socket.disconnect();
    }
    m_socket.setBlocking(false);
    return status;
}

const std::string& Client::getConnectionError() const
{
    return m_webSocket.getLastError();
}

void Client::disconnect()
{
    if (m_useWebSocket)
        m_webSocket.disconnect();
    else
        m_socket.disconnect();
    m_useWebSocket = false;
    m_packet.clear();
}

void Client::shutdown()
{
    shutdownTrace("CLIENT_SHUTDOWN_ENTER");
    m_socket.disconnect();
    shutdownTrace("CLIENT_TCP_DISCONNECT_END");
    m_webSocket.abort();
    shutdownTrace("CLIENT_WEBSOCKET_ABORT_END");
    m_useWebSocket = false;
    m_packet.clear();
    shutdownTrace("CLIENT_SHUTDOWN_EXIT");
}


bool Client::pollPacket(cpp3ds::Packet& packet)
{
    if (m_useWebSocket)
        return m_webSocket.poll(packet);

	cpp3ds::Socket::Status status = m_socket.receive(packet);
	if (status == cpp3ds::Socket::Done) {
		return true;
	}
	if (status == cpp3ds::Socket::Disconnected || status == cpp3ds::Socket::Error) {
		m_socket.disconnect();
		return false;
	}
	return true;
}


void Client::flushPacket()
{
    if (!m_packet.endOfPacket() && m_rateClock.getElapsedTime() > m_rateLimit) {
        if (m_useWebSocket)
            m_webSocket.send(m_packet.getData(), m_packet.getDataSize());
        else
            m_socket.send(m_packet);
        m_packet.clear();
        m_rateClock.restart();
    }
}


void Client::sendText(std::string name, cpp3ds::String text)
{
	m_packet << NetworkEvent::Text << name << text;
}


void Client::sendDrawMove(int x, int y)
{
	m_packet << NetworkEvent::DrawMove << x << y;
}


void Client::sendDrawEndline(int x, int y)
{
	m_packet << NetworkEvent::DrawEndline << x << y;
}


void Client::sendPlayerConnected(cpp3ds::String name)
{
	m_packet << NetworkEvent::PlayerConnected << name.toAnsiString();
}


void Client::sendUndo()
{
	m_packet << NetworkEvent::DrawUndo;
}


void Client::sendClear()
{
	m_packet << NetworkEvent::DrawClear;
}


void Client::sendPing()
{
	m_packet << NetworkEvent::Ping;
}


void Client::sendRoundPass()
{
	m_packet << NetworkEvent::RoundPass;
}


void Client::sendReady(bool ready)
{
	m_packet << NetworkEvent::SetReady << static_cast<cpp3ds::Uint8>(ready ? 1 : 0);
}


void Client::sendHostStart()
{
	m_packet << NetworkEvent::HostStart;
}


void Client::sendColor(const cpp3ds::Color &color)
{
	m_packet << NetworkEvent::DrawColor << color;
}


void Client::setRateLimit(const cpp3ds::Time &time)
{
	m_rateLimit = time;
}


const cpp3ds::Time& Client::getRateLimit() const
{
	return m_rateLimit;
}


} // namespace DrawAttack
