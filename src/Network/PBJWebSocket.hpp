#ifndef DRAWATTACK_PBJWEBSOCKET_HPP
#define DRAWATTACK_PBJWEBSOCKET_HPP

#include <cpp3ds/Network/Packet.hpp>
#include <memory>
#include <string>
#include <cstddef>

namespace DrawAttack {

class PBJWebSocket {
public:
    PBJWebSocket();
    ~PBJWebSocket();

    bool connect(const std::string& host, unsigned short port, const std::string& path);
    const std::string& getLastError() const;
    bool send(const void* data, std::size_t size);
    // Returns false only when the connection is no longer usable. An empty
    // packet with a true return value means that no complete message arrived.
    bool poll(cpp3ds::Packet& packet);
    void disconnect();
    void abort(); // Immediate teardown for app shutdown; skips the TLS close handshake.
    bool isConnected() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace DrawAttack

#endif // DRAWATTACK_PBJWEBSOCKET_HPP
