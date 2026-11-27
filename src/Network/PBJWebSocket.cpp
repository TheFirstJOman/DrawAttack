#include "PBJWebSocket.hpp"
#include "../ShutdownDiagnostics.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <sstream>
#include <vector>

#ifdef EMULATION
#include <cpp3ds/Network/TcpSocket.hpp>
#include <cpp3ds/System/Clock.hpp>
#include <cpp3ds/System/Sleep.hpp>
#else
#include <3ds.h>
#include "PBJRootCAs.hpp"
#include <mbedtls/base64.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/sha1.h>
#include <mbedtls/ssl.h>
#include <mbedtls/error.h>
#include <cpp3ds/System/Err.hpp>
#include <mbedtls/x509_crt.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace DrawAttack {

namespace {
const std::size_t MAX_FRAME_SIZE = 1024 * 1024;
const char* WEBSOCKET_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

// PBJWS_SD_TRACE_V1
#ifndef EMULATION
static void pbjWriteDiagnostic(const std::string& message)
{
    std::FILE* file = std::fopen("sdmc:/drawattack-netdiag.txt", "a");
    if (!file)
        return;

    std::fputs(message.c_str(), file);
    std::fclose(file);
}
#endif

std::string lowerAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string trimAscii(const std::string& value)
{
    const std::string::size_type first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return std::string();
    const std::string::size_type last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

bool hasHeaderValue(const std::string& headers, const std::string& name,
                    const std::string& expected, bool commaSeparated)
{
    std::istringstream stream(headers);
    std::string line;
    std::getline(stream, line);
    while (std::getline(stream, line)) {
        const std::string::size_type colon = line.find(':');
        if (colon == std::string::npos || lowerAscii(trimAscii(line.substr(0, colon))) != lowerAscii(name))
            continue;
        const std::string value = line.substr(colon + 1);
        if (!commaSeparated)
            return trimAscii(value) == expected;
        std::istringstream tokens(value);
        std::string token;
        while (std::getline(tokens, token, ','))
            if (lowerAscii(trimAscii(token)) == lowerAscii(expected))
                return true;
    }
    return false;
}


// PBJWS_DIAGNOSTICS_V1
#ifndef EMULATION
static void pbjLogMbedTls(const char* stage, int code)
{
    char message[192] = {};
    mbedtls_strerror(code, message, sizeof(message));
    cpp3ds::err() << "[PBJWS] " << stage
                  << " code=" << static_cast<unsigned int>(code)
                  << " (" << message << ")" << std::endl;
}

static void pbjLogVerifyFlags(mbedtls_ssl_context* ssl)
{
    const u32 flags = mbedtls_ssl_get_verify_result(ssl);
    char details[512] = {};

    mbedtls_x509_crt_verify_info(
        details, sizeof(details), "  ", flags
    );

    cpp3ds::err() << "[PBJWS] Certificate verification flags=0x"
                  << std::hex << flags << std::dec
                  << "\n" << details << std::endl;
}
#endif

bool validateHandshake(const std::string& headers, const std::string& expectedAccept)
{
    const std::string::size_type lineEnd = headers.find("\r\n");
    if (lineEnd == std::string::npos)
        return false;
    const std::string statusLine = headers.substr(0, lineEnd);
    if (statusLine.find("HTTP/1.1 101 ") != 0 && statusLine.find("HTTP/1.0 101 ") != 0)
        return false;
    return hasHeaderValue(headers, "Upgrade", "websocket", true) &&
           hasHeaderValue(headers, "Connection", "Upgrade", true) &&
           hasHeaderValue(headers, "Sec-WebSocket-Accept", expectedAccept, false);
}

void appendFrame(std::vector<unsigned char>& output, unsigned char opcode,
                 const unsigned char* payload, std::size_t length,
                 const unsigned char mask[4])
{
    output.push_back(static_cast<unsigned char>(0x80 | (opcode & 0x0f)));
    if (length <= 125) {
        output.push_back(static_cast<unsigned char>(0x80 | length));
    } else if (length <= 65535) {
        output.push_back(0x80 | 126);
        output.push_back(static_cast<unsigned char>((length >> 8) & 0xff));
        output.push_back(static_cast<unsigned char>(length & 0xff));
    } else {
        output.push_back(0x80 | 127);
        for (int shift = 56; shift >= 0; shift -= 8)
            output.push_back(static_cast<unsigned char>((static_cast<unsigned long long>(length) >> shift) & 0xff));
    }
    for (int i = 0; i < 4; ++i)
        output.push_back(mask[i]);
    for (std::size_t i = 0; i < length; ++i)
        output.push_back(payload[i] ^ mask[i & 3]);
}

} // namespace

struct PBJWebSocket::Impl {
    bool connected;
    std::vector<unsigned char> receiveBuffer;
    std::vector<unsigned char> fragmentBuffer;
    unsigned char fragmentOpcode;
    std::deque<std::vector<unsigned char> > messages;
    std::string lastError;

    void setError(const std::string& message)
    {
        lastError = message;
#ifndef EMULATION
        pbjWriteDiagnostic(std::string("FAILURE: ") + message + "\\n");
#endif
    }

#ifndef EMULATION
    void setMbedTlsError(const std::string& stage, int code)
    {
        char message[160] = {};
        mbedtls_strerror(code, message, sizeof(message));
        std::ostringstream detail;
        detail << stage << ": " << message << " (0x"
               << std::hex << static_cast<unsigned int>(code) << ")";
        setError(detail.str());
    }

    void appendVerifyDetails(u32 flags)
    {
        if (!flags)
            return;
        char details[256] = {};
        mbedtls_x509_crt_verify_info(details, sizeof(details), "", flags);
        std::ostringstream detail;
        detail << lastError << " | verification flags=0x"
               << std::hex << flags;
        if (details[0])
            detail << " " << details;
        lastError = detail.str();
#ifndef EMULATION
        pbjWriteDiagnostic(std::string("VERIFY DETAILS: ") + lastError + "\\n");
#endif
    }
#endif

#ifdef EMULATION
    cpp3ds::TcpSocket socket;
#else
    int socketFd;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_x509_crt caChain;
#endif

    Impl()
    : connected(false)
    , fragmentOpcode(0)
#ifndef EMULATION
    , socketFd(-1)
#endif
    {
#ifndef EMULATION
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&drbg);
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&config);
        mbedtls_x509_crt_init(&caChain);
#endif
    }

    ~Impl() { shutdownTrace("WEBSOCKET_IMPL_DTOR_BEGIN"); close(false); shutdownTrace("WEBSOCKET_IMPL_DTOR_END"); }

    void close(bool sendTlsCloseNotify = true)
    {
        const bool wasConnected = connected;
        connected = false;
#ifdef EMULATION
        (void)sendTlsCloseNotify;
        socket.disconnect();
#else
        if (socketFd >= 0) {
            if (sendTlsCloseNotify && wasConnected)
                mbedtls_ssl_close_notify(&ssl);
            ::close(socketFd);
            socketFd = -1;
        }
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_free(&config);
        mbedtls_ssl_config_init(&config);
        mbedtls_x509_crt_free(&caChain);
        mbedtls_x509_crt_init(&caChain);
        mbedtls_ctr_drbg_free(&drbg);
        mbedtls_ctr_drbg_init(&drbg);
        mbedtls_entropy_free(&entropy);
        mbedtls_entropy_init(&entropy);
#endif
        receiveBuffer.clear();
        fragmentBuffer.clear();
        fragmentOpcode = 0;
        messages.clear();
    }

#ifdef EMULATION
    bool sendRaw(const unsigned char* data, std::size_t size)
    {
        cpp3ds::Clock timeout;
        std::size_t offset = 0;
        while (offset < size) {
            std::size_t sent = 0;
            const cpp3ds::Socket::Status status = socket.send(data + offset, size - offset, sent);
            offset += sent;
            if (status == cpp3ds::Socket::Error || status == cpp3ds::Socket::Disconnected)
                return false;
            if (sent == 0) {
                if (timeout.getElapsedTime() >= cpp3ds::seconds(8)) return false;
                cpp3ds::sleep(cpp3ds::milliseconds(2));
            }
        }
        return true;
    }

    bool receiveExact(unsigned char* data, std::size_t size)
    {
        cpp3ds::Clock timeout;
        std::size_t offset = 0;
        while (offset < size) {
            std::size_t received = 0;
            const cpp3ds::Socket::Status status = socket.receive(data + offset, size - offset, received);
            offset += received;
            if (status == cpp3ds::Socket::Error || status == cpp3ds::Socket::Disconnected)
                return false;
            if (received == 0) {
                if (timeout.getElapsedTime() >= cpp3ds::seconds(8)) return false;
                cpp3ds::sleep(cpp3ds::milliseconds(2));
            }
        }
        return true;
    }

    bool sendFrame(unsigned char opcode, const unsigned char* payload, std::size_t size)
    {
        if (!connected || size > MAX_FRAME_SIZE)
            return false;
        unsigned char mask[4] = {
            static_cast<unsigned char>(std::rand()), static_cast<unsigned char>(std::rand()),
            static_cast<unsigned char>(std::rand()), static_cast<unsigned char>(std::rand())
        };
        std::vector<unsigned char> frame;
        frame.reserve(size + 14);
        appendFrame(frame, opcode, payload, size, mask);
        return sendRaw(&frame[0], frame.size());
    }
#else
    static int bioSend(void* context, const unsigned char* data, std::size_t size)
    {
        const int fd = *static_cast<int*>(context);
        int flags = 0;
#ifdef MSG_NOSIGNAL
        flags |= MSG_NOSIGNAL;
#endif
        const ssize_t result = ::send(fd, data, size, flags);
        if (result >= 0) return static_cast<int>(result);
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return MBEDTLS_ERR_SSL_WANT_WRITE;
        return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }

    static int bioReceive(void* context, unsigned char* data, std::size_t size)
    {
        const int fd = *static_cast<int*>(context);
        const ssize_t result = ::recv(fd, data, size, 0);
        if (result > 0) return static_cast<int>(result);
        if (result == 0) return MBEDTLS_ERR_SSL_CONN_EOF;
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return MBEDTLS_ERR_SSL_WANT_READ;
        return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }

    unsigned long long nowMilliseconds() const
    {
        timeval now;
        gettimeofday(&now, NULL);
        return static_cast<unsigned long long>(now.tv_sec) * 1000ULL +
               static_cast<unsigned long long>(now.tv_usec / 1000);
    }

    bool waitSocket(bool write, unsigned int milliseconds)
    {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(socketFd, &set);
        timeval timeout;
        timeout.tv_sec = milliseconds / 1000;
        timeout.tv_usec = (milliseconds % 1000) * 1000;
        const int result = select(socketFd + 1, write ? NULL : &set, write ? &set : NULL, NULL, &timeout);
        return result > 0;
    }

    bool sslWriteAll(const unsigned char* data, std::size_t size)
    {
        std::size_t offset = 0;
        while (offset < size) {
            const std::size_t chunk = std::min<std::size_t>(size - offset, 4096);
            const int result = mbedtls_ssl_write(&ssl, data + offset, chunk);
            if (result > 0) offset += static_cast<std::size_t>(result);
            else if (result == MBEDTLS_ERR_SSL_WANT_WRITE) {
                if (!waitSocket(true, 5000)) return false;
            } else if (result == MBEDTLS_ERR_SSL_WANT_READ) {
                if (!waitSocket(false, 5000)) return false;
            } else return false;
        }
        return true;
    }

    bool sslReadHandshake(unsigned char& value, unsigned long long deadline)
    {
        while (true) {
            const int result = mbedtls_ssl_read(&ssl, &value, 1);
            if (result == 1) return true;
            if (result != MBEDTLS_ERR_SSL_WANT_READ && result != MBEDTLS_ERR_SSL_WANT_WRITE)
                return false;
            const unsigned long long now = nowMilliseconds();
            if (now >= deadline) return false;
            const unsigned int remaining = static_cast<unsigned int>(std::min<unsigned long long>(deadline - now, 8000ULL));
            if (!waitSocket(result == MBEDTLS_ERR_SSL_WANT_WRITE, remaining)) return false;
        }
    }

    bool sendFrame(unsigned char opcode, const unsigned char* payload, std::size_t size)
    {
        if (!connected || size > MAX_FRAME_SIZE)
            return false;
        unsigned char mask[4];
        if (mbedtls_ctr_drbg_random(&drbg, mask, sizeof(mask)) != 0)
            return false;
        std::vector<unsigned char> frame;
        frame.reserve(size + 14);
        appendFrame(frame, opcode, payload, size, mask);
        return sslWriteAll(&frame[0], frame.size());
    }
#endif

    bool parseFrames()
    {
        std::size_t offset = 0;
        while (receiveBuffer.size() - offset >= 2) {
            const unsigned char first = receiveBuffer[offset];
            const unsigned char second = receiveBuffer[offset + 1];
            const unsigned char opcode = first & 0x0f;
            const bool finalFrame = (first & 0x80) != 0;
            const bool masked = (second & 0x80) != 0;
            unsigned long long length = second & 0x7f;
            std::size_t headerSize = 2;
            if (length == 126) {
                if (receiveBuffer.size() - offset < 4) break;
                length = (static_cast<unsigned long long>(receiveBuffer[offset + 2]) << 8) |
                         receiveBuffer[offset + 3];
                headerSize = 4;
            } else if (length == 127) {
                if (receiveBuffer.size() - offset < 10) break;
                length = 0;
                for (int i = 0; i < 8; ++i)
                    length = (length << 8) | receiveBuffer[offset + 2 + i];
                headerSize = 10;
            }
            if (length > MAX_FRAME_SIZE) return false;
            unsigned char mask[4] = {0, 0, 0, 0};
            if (masked) {
                if (receiveBuffer.size() - offset < headerSize + 4) break;
                for (int i = 0; i < 4; ++i) mask[i] = receiveBuffer[offset + headerSize + i];
                headerSize += 4;
            }
            if (receiveBuffer.size() - offset < headerSize + static_cast<std::size_t>(length)) break;
            std::vector<unsigned char> payload(static_cast<std::size_t>(length));
            for (std::size_t i = 0; i < payload.size(); ++i) {
                unsigned char value = receiveBuffer[offset + headerSize + i];
                if (masked) value ^= mask[i & 3];
                payload[i] = value;
            }
            offset += headerSize + payload.size();

            if ((first & 0x70) != 0)
                return false;
            if (opcode >= 0x8 && (!finalFrame || length > 125))
                return false;
            if (opcode == 0x8) {
                std::ostringstream detail;
                if (payload.size() >= 2) {
                    const unsigned int closeCode =
                        (static_cast<unsigned int>(payload[0]) << 8) |
                        static_cast<unsigned int>(payload[1]);
                    detail << "WebSocket closed by server (code " << closeCode << ")";
                    if (payload.size() > 2)
                        detail << ": " << std::string(payload.begin() + 2, payload.end());
                } else {
                    detail << "WebSocket closed by server without a close code or reason";
                }
                setError(detail.str());
                connected = false;
                return false;
            }
            if (opcode == 0x9) {
                if (!sendFrame(0xA, payload.empty() ? NULL : &payload[0], payload.size()))
                    return false;
            } else if (opcode == 0xA) {
                // Pong frames are transport-level keepalives.
            } else if (opcode == 0x2 || opcode == 0x1) {
                if (fragmentOpcode != 0) return false;
                if (finalFrame) {
                    if (opcode == 0x2) {
                        if (messages.size() >= 8) return false;
                        messages.push_back(payload);
                    }
                } else {
                    fragmentOpcode = opcode;
                    fragmentBuffer.swap(payload);
                }
            } else if (opcode == 0x0) {
                if (fragmentOpcode == 0) return false;
                if (fragmentBuffer.size() + payload.size() > MAX_FRAME_SIZE)
                    return false;
                fragmentBuffer.insert(fragmentBuffer.end(), payload.begin(), payload.end());
                if (finalFrame) {
                    if (fragmentOpcode == 0x2) {
                        if (messages.size() >= 8) return false;
                        messages.push_back(fragmentBuffer);
                    }
                    fragmentBuffer.clear();
                    fragmentOpcode = 0;
                }
            } else {
                return false;
            }
        }
        if (offset) receiveBuffer.erase(receiveBuffer.begin(), receiveBuffer.begin() + offset);
        return true;
    }

    bool pollFrames()
    {
#ifdef EMULATION
        unsigned char buffer[4096];
        while (connected) {
            std::size_t received = 0;
            const cpp3ds::Socket::Status status = socket.receive(buffer, sizeof(buffer), received);
            if (received) receiveBuffer.insert(receiveBuffer.end(), buffer, buffer + received);
            if (status == cpp3ds::Socket::Disconnected || status == cpp3ds::Socket::Error) {
                if (lastError.empty())
                    setError("TCP peer disconnected without a WebSocket close frame");
                connected = false;
                return false;
            }
            if (!received || status == cpp3ds::Socket::NotReady) break;
        }
#else
        unsigned char buffer[4096];
        while (connected) {
            const int result = mbedtls_ssl_read(&ssl, buffer, sizeof(buffer));
            if (result > 0) {
                receiveBuffer.insert(receiveBuffer.end(), buffer, buffer + result);
                continue;
            }
            if (result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE)
                break;
            if (result == 0 || result == MBEDTLS_ERR_SSL_CONN_EOF) {
                if (lastError.empty())
                    setError("TLS connection ended without a WebSocket close frame");
                connected = false;
                return false;
            }
            if (lastError.empty())
                setMbedTlsError("WebSocket read", result);
            connected = false;
            return false;
        }
#endif
        return parseFrames();
    }

    bool connect(const std::string& host, unsigned short port, const std::string& path)
    {
        close();
        lastError.clear();
        if (host.empty() || path.empty() || path[0] != '/') {
            setError("Invalid hostname or WebSocket path");
            return false;
        }

#ifdef EMULATION
        socket.setBlocking(true);
        const cpp3ds::IpAddress address(host);
        if (address == cpp3ds::IpAddress::None || socket.connect(address, port) != cpp3ds::Socket::Done)
            return false;
        socket.setBlocking(false);
        const std::string key = "dGhlIHNhbXBsZSBub25jZQ==";
        std::ostringstream request;
        request << "GET " << path << " HTTP/1.1\r\n"
                << "Host: " << host << ":" << port << "\r\n"
                << "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                << "Sec-WebSocket-Key: " << key << "\r\n"
                << "Sec-WebSocket-Version: 13\r\n"
                << "Origin: http://127.0.0.1:8787\r\n\r\n";
        const std::string wire = request.str();
        if (!sendRaw(reinterpret_cast<const unsigned char*>(wire.data()), wire.size())) {
            socket.disconnect();
            return false;
        }
        std::string headers;
        while (headers.size() < 8192 && headers.find("\r\n\r\n") == std::string::npos) {
            unsigned char value;
            if (!receiveExact(&value, 1)) {
                socket.disconnect();
                return false;
            }
            headers.push_back(static_cast<char>(value));
        }
        if (!validateHandshake(headers, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=")) {
            socket.disconnect();
            return false;
        }
        socket.setBlocking(false);
        connected = true;
        return true;
#else
        cpp3ds::err() << "[PBJWS] Resolving " << host << std::endl;
        hostent* entry = gethostbyname(host.c_str());
        if (!entry || entry->h_addrtype != AF_INET || entry->h_length < static_cast<int>(sizeof(in_addr))) {
            std::ostringstream detail;
            detail << "DNS resolution failed (h_errno=" << h_errno << ")";
            setError(detail.str());
            cpp3ds::err() << "[PBJWS] " << lastError << std::endl;
            return false;
        }
        socketFd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (socketFd < 0) {
            std::ostringstream detail;
            detail << "Socket creation failed (errno=" << errno << ")";
            setError(detail.str());
            return false;
        }

        const int socketFlags = fcntl(socketFd, F_GETFL, 0);
        if (socketFlags < 0 || fcntl(socketFd, F_SETFL, socketFlags | O_NONBLOCK) < 0) {
            const int saved = errno;
            std::ostringstream detail;
            detail << "Socket configuration failed (errno=" << saved << ")";
            setError(detail.str());
            close();
            return false;
        }

        sockaddr_in address;
        std::memset(&address, 0, sizeof(address));
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        std::memcpy(&address.sin_addr, entry->h_addr, sizeof(address.sin_addr));
        const int connectResult = ::connect(socketFd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
        if (connectResult != 0) {
            if (errno != EINPROGRESS && errno != EWOULDBLOCK && errno != EINTR) {
                const int saved = errno;
                std::ostringstream detail;
                detail << "TCP connection failed (errno=" << saved << ")";
                setError(detail.str());
                close();
                return false;
            }
            if (!waitSocket(true, 8000)) {
                setError("TCP connection timed out");
                close();
                return false;
            }
            int socketError = 0;
            socklen_t socketErrorLength = sizeof(socketError);

            if (getsockopt(socketFd, SOL_SOCKET, SO_ERROR,
                           &socketError, &socketErrorLength) != 0) {
                const int saved = errno;
                std::ostringstream detail;
                detail << "TCP SO_ERROR query failed (errno=" << saved << ")";
                setError(detail.str());
                close();
                return false;
            }

            if (socketErrorLength != sizeof(socketError)) {
                setError("TCP SO_ERROR returned an unexpected value length");
                close();
                return false;
            }

            // libctru bug: SO_ERROR can return its internal -26
            // (EINPROGRESS) even after select() reports the connection
            // writable and the TCP connection has completed.
            // A second connect() distinguishes EISCONN from real failure.
            if (socketError == -26) {
                const int retryResult = ::connect(
                    socketFd,
                    reinterpret_cast<sockaddr*>(&address),
                    sizeof(address)
                );

                if (retryResult < 0) {
                    const int retryError = errno;

                    if (retryError != EISCONN) {
                        std::ostringstream detail;
                        detail << "TCP completion retry failed (errno="
                               << retryError << ")";
                        setError(detail.str());
                        close();
                        return false;
                    }
                }

                socketError = 0;
            }

            if (socketError != 0) {
                std::ostringstream detail;
                detail << "TCP connection failed (SO_ERROR="
                       << socketError << ")";
                setError(detail.str());
                close();
                return false;
            }
        }

        static const unsigned char personalization[] = "PBJ DrawAttack WebSocket";
        int tlsRc = mbedtls_ctr_drbg_seed(
            &drbg, mbedtls_entropy_func, &entropy,
            personalization, sizeof(personalization) - 1
        );
        if (tlsRc != 0) {
            setMbedTlsError("DRBG_SEED", tlsRc);
            pbjLogMbedTls("DRBG_SEED", tlsRc);
            close();
            return false;
        }

        tlsRc = mbedtls_ssl_config_defaults(
            &config, MBEDTLS_SSL_IS_CLIENT,
            MBEDTLS_SSL_TRANSPORT_STREAM,
            MBEDTLS_SSL_PRESET_DEFAULT
        );
        if (tlsRc != 0) {
            setMbedTlsError("SSL_CONFIG", tlsRc);
            pbjLogMbedTls("SSL_CONFIG", tlsRc);
            close();
            return false;
        }
        mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &drbg);
        mbedtls_ssl_conf_min_version(&config, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
        for (u32 i = 0; i < PBJRootCAs::CERTIFICATE_COUNT; ++i) {
            tlsRc = mbedtls_x509_crt_parse_der(
                &caChain, PBJRootCAs::CERTIFICATES[i].data,
                PBJRootCAs::CERTIFICATES[i].size
            );
            if (tlsRc != 0) {
                std::ostringstream stage;
                stage << "CA certificate parsing failed at index " << i;
                setMbedTlsError(stage.str(), tlsRc);
                pbjLogMbedTls("CA_PARSE", tlsRc);
                close();
                return false;
            }
        }
        mbedtls_ssl_conf_ca_chain(&config, &caChain, NULL);
        tlsRc = mbedtls_ssl_setup(&ssl, &config);
        if (tlsRc != 0) {
            setMbedTlsError("SSL_SETUP", tlsRc);
            pbjLogMbedTls("SSL_SETUP", tlsRc);
            close();
            return false;
        }

        tlsRc = mbedtls_ssl_set_hostname(&ssl, host.c_str());
        if (tlsRc != 0) {
            setMbedTlsError("SET_HOSTNAME", tlsRc);
            pbjLogMbedTls("SET_HOSTNAME", tlsRc);
            close();
            return false;
        }

        cpp3ds::err() << "[PBJWS] TLS starting host=" << host
                      << " port=" << port
                      << " min=TLS1.2" << std::endl;
        mbedtls_ssl_set_bio(&ssl, &socketFd, bioSend, bioReceive, NULL);
        const unsigned long long tlsDeadline = nowMilliseconds() + 15000ULL;
        int handshakeResult = 0;
        do {
            handshakeResult = mbedtls_ssl_handshake(&ssl);
            if (handshakeResult == MBEDTLS_ERR_SSL_WANT_READ || handshakeResult == MBEDTLS_ERR_SSL_WANT_WRITE) {
                const unsigned long long now = nowMilliseconds();
                if (now >= tlsDeadline) {
                    setError("TLS handshake timed out");
                    appendVerifyDetails(mbedtls_ssl_get_verify_result(&ssl));
                    pbjLogVerifyFlags(&ssl);
                    close();
                    return false;
                }
                const unsigned int remaining = static_cast<unsigned int>(
                    std::min<unsigned long long>(tlsDeadline - now, 8000ULL)
                );
                if (!waitSocket(handshakeResult == MBEDTLS_ERR_SSL_WANT_WRITE, remaining)) {
                    setError("TLS socket wait failed");
                    appendVerifyDetails(mbedtls_ssl_get_verify_result(&ssl));
                    pbjLogVerifyFlags(&ssl);
                    close();
                    return false;
                }
            } else if (handshakeResult != 0) {
                setMbedTlsError("TLS handshake", handshakeResult);
                appendVerifyDetails(mbedtls_ssl_get_verify_result(&ssl));
                pbjLogMbedTls("TLS_HANDSHAKE", handshakeResult);
                pbjLogVerifyFlags(&ssl);
                close();
                return false;
            }
        } while (handshakeResult != 0);
        const u32 verifyFlags = mbedtls_ssl_get_verify_result(&ssl);
        if (verifyFlags != 0) {
            setError("Certificate verification failed");
            appendVerifyDetails(verifyFlags);
            pbjLogVerifyFlags(&ssl);
            close();
            return false;
        }

        cpp3ds::err() << "[PBJWS] TLS HANDSHAKE SUCCESS cipher="
                      << mbedtls_ssl_get_ciphersuite(&ssl) << std::endl;

        unsigned char nonce[16];
        unsigned char keyBuffer[32];
        size_t keyLength = 0;
        if (mbedtls_ctr_drbg_random(&drbg, nonce, sizeof(nonce)) != 0 ||
            mbedtls_base64_encode(keyBuffer, sizeof(keyBuffer), &keyLength, nonce, sizeof(nonce)) != 0) {
            close();
            return false;
        }
        const std::string key(reinterpret_cast<char*>(keyBuffer), keyLength);
        unsigned char digest[20];
        const std::string acceptSource = key + WEBSOCKET_GUID;
        if (mbedtls_sha1_ret(reinterpret_cast<const unsigned char*>(acceptSource.data()),
                             acceptSource.size(), digest) != 0) {
            close();
            return false;
        }
        unsigned char acceptBuffer[64];
        size_t acceptLength = 0;
        if (mbedtls_base64_encode(acceptBuffer, sizeof(acceptBuffer), &acceptLength,
                                  digest, sizeof(digest)) != 0) {
            close();
            return false;
        }
        const std::string expectedAccept(reinterpret_cast<char*>(acceptBuffer), acceptLength);
        std::ostringstream request;
        request << "GET " << path << " HTTP/1.1\r\n"
                << "Host: " << host << ":" << port << "\r\n"
                << "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                << "Sec-WebSocket-Key: " << key << "\r\n"
                << "Sec-WebSocket-Version: 13\r\n"
                << "Origin: https://drawattack.programsbyjosh.ca\r\n\r\n";
        const std::string wire = request.str();
        cpp3ds::err() << "[PBJWS] Sending WebSocket upgrade; Origin="
                      << "https://drawattack.programsbyjosh.ca" << std::endl;

        if (!sslWriteAll(reinterpret_cast<const unsigned char*>(wire.data()), wire.size())) {
            setError("TLS succeeded, but WebSocket request write failed");
            close();
            return false;
        }
        std::string headers;
        const unsigned long long headerDeadline = nowMilliseconds() + 10000ULL;
        while (headers.size() < 8192 && headers.find("\r\n\r\n") == std::string::npos) {
            unsigned char value;
            if (!sslReadHandshake(value, headerDeadline)) {
                std::ostringstream detail;
                detail << "TLS succeeded, but WebSocket response read failed ("
                       << headers.size() << " header bytes received)";
                setError(detail.str());
                close();
                return false;
            }
            headers.push_back(static_cast<char>(value));
        }
        if (!validateHandshake(headers, expectedAccept)) {
            const std::string::size_type lineEnd = headers.find("\r\n");
            const std::string statusLine =
                lineEnd == std::string::npos ? headers.substr(0, 120)
                                             : headers.substr(0, lineEnd);
            setError("WebSocket upgrade rejected: " + statusLine);
            close();
            return false;
        }

        cpp3ds::err() << "[PBJWS] WEBSOCKET UPGRADE SUCCESS" << std::endl;
        connected = true;
        return true;
#endif
    }
};

PBJWebSocket::PBJWebSocket() : m_impl(new Impl) {}
PBJWebSocket::~PBJWebSocket() { shutdownTrace("WEBSOCKET_DTOR_BEGIN"); shutdownTrace("WEBSOCKET_DTOR_END"); }

bool PBJWebSocket::connect(const std::string& host, unsigned short port, const std::string& path)
{
#ifndef EMULATION
    std::ostringstream start;
    start << "\\n=== PBJWS_SD_TRACE_V1 CONNECT ===\\n"
          << "Host: " << host << "\\n"
          << "Port: " << port << "\\n"
          << "Path: " << path << "\\n";
    pbjWriteDiagnostic(start.str());
#endif

    const bool result = m_impl->connect(host, port, path);

#ifndef EMULATION
    if (result) {
        pbjWriteDiagnostic("FINAL RESULT: WEBSOCKET CONNECTED SUCCESSFULLY\\n");
    } else {
        if (m_impl->lastError.empty()) {
            m_impl->setError(
                "Connection returned false without a stage-specific diagnostic"
            );
        }
        pbjWriteDiagnostic(
            std::string("FINAL RESULT: CONNECTION FAILED: ") +
            m_impl->lastError + "\\n"
        );
    }
#endif

    return result;
}

const std::string& PBJWebSocket::getLastError() const
{
    return m_impl->lastError;
}

bool PBJWebSocket::send(const void* data, std::size_t size)
{
    if (!m_impl->connected || (size && !data)) return false;
    return m_impl->sendFrame(0x2, static_cast<const unsigned char*>(data), size);
}

bool PBJWebSocket::poll(cpp3ds::Packet& packet)
{
    // A final binary ServerShutdown packet can arrive immediately before the
    // WebSocket close frame. Drain every queued application packet before
    // reporting the transport as closed, otherwise the useful server reason
    // (or other final events) can be lost.
    bool framesUsable = false;
    if (m_impl->connected)
        framesUsable = m_impl->pollFrames();

    if (!m_impl->messages.empty()) {
        std::vector<unsigned char> payload = m_impl->messages.front();
        m_impl->messages.pop_front();
        packet.clear();
        if (!payload.empty()) packet.append(&payload[0], payload.size());
        return true;
    }

    packet.clear();
    return framesUsable && m_impl->connected;
}

void PBJWebSocket::disconnect()
{
    if (m_impl->connected)
        m_impl->sendFrame(0x8, NULL, 0);
    m_impl->close();
}

void PBJWebSocket::abort()
{
    shutdownTrace("WEBSOCKET_ABORT_BEGIN");
    m_impl->close(false);
    shutdownTrace("WEBSOCKET_ABORT_END");
}

bool PBJWebSocket::isConnected() const
{
    return m_impl->connected;
}

} // namespace DrawAttack
