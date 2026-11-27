#include "PBJHttp.hpp"

#ifdef EMULATION
#include <cpp3ds/Network/Http.hpp>
#else
#include <3ds.h>
#include "PBJRootCAs.hpp"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace DrawAttack {

#ifdef EMULATION

#ifndef PBJ_EMULATOR_ORIGIN
#define PBJ_EMULATOR_ORIGIN "http://127.0.0.1:8787"
#endif

static PBJHttpResult emulatorRequest(const std::string& path,
                                     cpp3ds::Http::Request::Method method,
                                     const std::string& body)
{
    PBJHttpResult result;
    cpp3ds::Http http(PBJ_EMULATOR_ORIGIN);
    cpp3ds::Http::Request request(path, method, body);
    request.setField("Accept", "text/plain, application/json");
    if (method == cpp3ds::Http::Request::Post)
        request.setField("Content-Type", "application/json");

    const cpp3ds::Http::Response response = http.sendRequest(request, cpp3ds::seconds(10));
    result.transportOk = result.statusCode != 0;
    result.statusCode = static_cast<unsigned int>(response.getStatus());
    result.body = response.getBody();
    if (!result.transportOk)
        result.error = "Emulator HTTP request failed";
    return result;
}

PBJHttpResult pbjHttpGet(const std::string& path)
{
    return emulatorRequest(path, cpp3ds::Http::Request::Get, std::string());
}

PBJHttpResult pbjHttpPostJson(const std::string& path, const std::string& jsonBody)
{
    return emulatorRequest(path, cpp3ds::Http::Request::Post, jsonBody);
}

#else // !EMULATION

namespace {

// This hostname is the same endpoint whose TLS chain and SNI behavior are
// already proven by PBJWebSocket on physical 3DS hardware.
static const char* PBJ_HTTPS_HOST = "online.drawattack.programsbyjosh.ca";
static const unsigned short PBJ_HTTPS_PORT = 443;
static const char* PBJ_HTTP_ORIGIN = "https://drawattack.programsbyjosh.ca";
static const std::size_t MAX_HTTP_HEADER_BYTES = 8192;
static const std::size_t MAX_HTTP_BODY_BYTES = 16384;

static std::string lowerAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

static std::string trimAscii(const std::string& value)
{
    const std::string::size_type first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return std::string();
    const std::string::size_type last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

static bool isValidPath(const std::string& path)
{
    return !path.empty() && path[0] == '/' &&
           path.find('\r') == std::string::npos &&
           path.find('\n') == std::string::npos &&
           path.find(' ') == std::string::npos;
}

static unsigned long long nowMilliseconds()
{
    timeval now;
    gettimeofday(&now, NULL);
    return static_cast<unsigned long long>(now.tv_sec) * 1000ULL +
           static_cast<unsigned long long>(now.tv_usec / 1000);
}

static int tlsSocketSend(void* context, const unsigned char* data, size_t size)
{
    const int fd = *static_cast<int*>(context);
    const ssize_t sent = ::send(fd, data, size, 0);
    if (sent >= 0)
        return static_cast<int>(sent);
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int tlsSocketReceive(void* context, unsigned char* data, size_t size)
{
    const int fd = *static_cast<int*>(context);
    const ssize_t received = ::recv(fd, data, size, 0);
    if (received >= 0)
        return static_cast<int>(received);
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
        return MBEDTLS_ERR_SSL_WANT_READ;
    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

class VerifiedHttpsClient
{
public:
    VerifiedHttpsClient()
    : m_socketFd(-1)
    , m_initialized(true)
    {
        mbedtls_entropy_init(&m_entropy);
        mbedtls_ctr_drbg_init(&m_drbg);
        mbedtls_ssl_init(&m_ssl);
        mbedtls_ssl_config_init(&m_config);
        mbedtls_x509_crt_init(&m_caChain);
    }

    ~VerifiedHttpsClient()
    {
        close();
        if (m_initialized) {
            mbedtls_ssl_free(&m_ssl);
            mbedtls_ssl_config_free(&m_config);
            mbedtls_x509_crt_free(&m_caChain);
            mbedtls_ctr_drbg_free(&m_drbg);
            mbedtls_entropy_free(&m_entropy);
        }
    }

    bool perform(const std::string& method, const std::string& path,
                 const std::string& body, PBJHttpResult& result)
    {
        if (!isValidPath(path)) {
            result.error = "Invalid HTTP path";
            return false;
        }
        if (!openTcp()) {
            result.error = m_error.empty() ? "TCP connection failed" : m_error;
            return false;
        }
        if (!openTls()) {
            result.error = m_error.empty() ? "TLS setup failed" : m_error;
            return false;
        }

        std::ostringstream request;
        request << method << " " << path << " HTTP/1.1\r\n"
                << "Host: " << PBJ_HTTPS_HOST << "\r\n"
                << "User-Agent: PBJ-DrawAttack/1.4\r\n"
                << "Origin: " << PBJ_HTTP_ORIGIN << "\r\n"
                << "Accept: text/plain, application/json\r\n"
                << "Accept-Encoding: identity\r\n"
                << "Connection: close\r\n";
        if (method == "POST")
            request << "Content-Type: application/json\r\n"
                    << "Content-Length: " << body.size() << "\r\n";
        request << "\r\n";
        if (method == "POST")
            request << body;

        const std::string wire = request.str();
        if (!sslWriteAll(reinterpret_cast<const unsigned char*>(wire.data()), wire.size())) {
            result.error = m_error.empty() ? "TLS request write failed" : m_error;
            return false;
        }

        std::string response;
        if (!readHttpResponse(response)) {
            result.error = m_error.empty() ? "HTTPS response read failed" : m_error;
            return false;
        }
        if (!parseHttpResponse(response, result)) {
            if (result.error.empty())
                result.error = "Malformed HTTP response";
            return false;
        }
        return true;
    }

private:
    int m_socketFd;
    bool m_initialized;
    std::string m_error;
    mbedtls_entropy_context m_entropy;
    mbedtls_ctr_drbg_context m_drbg;
    mbedtls_ssl_context m_ssl;
    mbedtls_ssl_config m_config;
    mbedtls_x509_crt m_caChain;

    void close()
    {
        if (m_socketFd >= 0) {
            ::close(m_socketFd);
            m_socketFd = -1;
        }
    }

    bool waitSocket(bool write, unsigned int milliseconds)
    {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(m_socketFd, &set);
        timeval timeout;
        timeout.tv_sec = milliseconds / 1000;
        timeout.tv_usec = (milliseconds % 1000) * 1000;
        const int ready = select(m_socketFd + 1,
                                 write ? NULL : &set,
                                 write ? &set : NULL,
                                 NULL, &timeout);
        return ready > 0;
    }

    bool openTcp()
    {
        hostent* entry = gethostbyname(PBJ_HTTPS_HOST);
        if (!entry || entry->h_addrtype != AF_INET ||
            entry->h_length < static_cast<int>(sizeof(in_addr))) {
            std::ostringstream detail;
            detail << "DNS resolution failed (h_errno=" << h_errno << ")";
            m_error = detail.str();
            return false;
        }

        in_addr resolvedAddress;
        std::memcpy(&resolvedAddress, entry->h_addr, sizeof(resolvedAddress));

        m_socketFd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (m_socketFd < 0) {
            std::ostringstream detail;
            detail << "Socket creation failed (errno=" << errno << ")";
            m_error = detail.str();
            return false;
        }

        const int flags = fcntl(m_socketFd, F_GETFL, 0);
        if (flags < 0 || fcntl(m_socketFd, F_SETFL, flags | O_NONBLOCK) < 0) {
            const int saved = errno;
            std::ostringstream detail;
            detail << "Socket configuration failed (errno=" << saved << ")";
            m_error = detail.str();
            close();
            return false;
        }

        sockaddr_in address;
        std::memset(&address, 0, sizeof(address));
        address.sin_family = AF_INET;
        address.sin_port = htons(PBJ_HTTPS_PORT);
        std::memcpy(&address.sin_addr, &resolvedAddress, sizeof(address.sin_addr));

        const int connectResult = ::connect(m_socketFd,
                                             reinterpret_cast<sockaddr*>(&address),
                                             sizeof(address));
        if (connectResult == 0)
            return true;

        const int initialError = errno;
        if (initialError != EINPROGRESS && initialError != EWOULDBLOCK && initialError != EINTR) {
            std::ostringstream detail;
            detail << "TCP connect failed (errno=" << initialError << ")";
            m_error = detail.str();
            close();
            return false;
        }

        if (!waitSocket(true, 8000)) {
            m_error = "TCP connection timed out";
            close();
            return false;
        }

        int socketError = 0;
        socklen_t socketErrorLength = sizeof(socketError);
        if (getsockopt(m_socketFd, SOL_SOCKET, SO_ERROR,
                       &socketError, &socketErrorLength) != 0) {
            const int saved = errno;
            std::ostringstream detail;
            detail << "TCP completion check failed (errno=" << saved << ")";
            m_error = detail.str();
            close();
            return false;
        }

        // On this libctru 3DS socket stack, select() can report the socket
        // writable while SO_ERROR still contains -26 (EINPROGRESS). Retrying
        // connect() is the completion probe; EISCONN means it is connected.
        if (socketError == -26) {
            const int retryResult = ::connect(m_socketFd,
                                               reinterpret_cast<sockaddr*>(&address),
                                               sizeof(address));
            if (retryResult != 0 && errno != EISCONN) {
                const int saved = errno;
                std::ostringstream detail;
                detail << "TCP connect retry failed (SO_ERROR=" << socketError
                       << ", errno=" << saved << ")";
                m_error = detail.str();
                close();
                return false;
            }
        } else if (socketError != 0) {
            std::ostringstream detail;
            detail << "TCP connection error (SO_ERROR=" << socketError << ")";
            m_error = detail.str();
            close();
            return false;
        }

        return true;
    }

    void setTlsError(const char* stage, int code)
    {
        char message[160] = {};
        mbedtls_strerror(code, message, sizeof(message));
        std::ostringstream detail;
        detail << stage << ": " << message << " (0x"
               << std::hex << static_cast<unsigned int>(code) << ")";
        m_error = detail.str();
    }

    void appendVerifyDetails(u32 flags)
    {
        if (!flags)
            return;
        char details[256] = {};
        mbedtls_x509_crt_verify_info(details, sizeof(details), "", flags);
        std::ostringstream detail;
        detail << m_error << " | verification flags=0x" << std::hex << flags;
        if (details[0])
            detail << " " << details;
        m_error = detail.str();
    }

    bool openTls()
    {
        static const unsigned char personalization[] = "PBJ DrawAttack HTTPS";
        int rc = mbedtls_ctr_drbg_seed(&m_drbg, mbedtls_entropy_func, &m_entropy,
                                       personalization, sizeof(personalization) - 1);
        if (rc != 0) {
            setTlsError("TLS DRBG seed", rc);
            close();
            return false;
        }

        rc = mbedtls_ssl_config_defaults(&m_config, MBEDTLS_SSL_IS_CLIENT,
                                         MBEDTLS_SSL_TRANSPORT_STREAM,
                                         MBEDTLS_SSL_PRESET_DEFAULT);
        if (rc != 0) {
            setTlsError("TLS configuration", rc);
            close();
            return false;
        }

        mbedtls_ssl_conf_authmode(&m_config, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_rng(&m_config, mbedtls_ctr_drbg_random, &m_drbg);
        mbedtls_ssl_conf_min_version(&m_config, MBEDTLS_SSL_MAJOR_VERSION_3,
                                     MBEDTLS_SSL_MINOR_VERSION_3);

        for (u32 i = 0; i < PBJRootCAs::CERTIFICATE_COUNT; ++i) {
            rc = mbedtls_x509_crt_parse_der(&m_caChain,
                                             PBJRootCAs::CERTIFICATES[i].data,
                                             PBJRootCAs::CERTIFICATES[i].size);
            if (rc != 0) {
                std::ostringstream stage;
                stage << "CA certificate parse at index " << i;
                setTlsError(stage.str().c_str(), rc);
                close();
                return false;
            }
        }

        mbedtls_ssl_conf_ca_chain(&m_config, &m_caChain, NULL);
        rc = mbedtls_ssl_setup(&m_ssl, &m_config);
        if (rc != 0) {
            setTlsError("TLS setup", rc);
            close();
            return false;
        }
        rc = mbedtls_ssl_set_hostname(&m_ssl, PBJ_HTTPS_HOST);
        if (rc != 0) {
            setTlsError("TLS hostname", rc);
            close();
            return false;
        }

        mbedtls_ssl_set_bio(&m_ssl, &m_socketFd,
                            tlsSocketSend, tlsSocketReceive, NULL);

        const unsigned long long deadline = nowMilliseconds() + 15000ULL;
        do {
            rc = mbedtls_ssl_handshake(&m_ssl);
            if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
                const unsigned long long now = nowMilliseconds();
                if (now >= deadline) {
                    m_error = "TLS handshake timed out";
                    appendVerifyDetails(mbedtls_ssl_get_verify_result(&m_ssl));
                    close();
                    return false;
                }
                const unsigned int remaining = static_cast<unsigned int>(
                    std::min<unsigned long long>(deadline - now, 8000ULL));
                if (!waitSocket(rc == MBEDTLS_ERR_SSL_WANT_WRITE, remaining)) {
                    m_error = "TLS handshake socket wait failed";
                    appendVerifyDetails(mbedtls_ssl_get_verify_result(&m_ssl));
                    close();
                    return false;
                }
            } else if (rc != 0) {
                setTlsError("TLS handshake", rc);
                appendVerifyDetails(mbedtls_ssl_get_verify_result(&m_ssl));
                close();
                return false;
            }
        } while (rc != 0);

        const u32 verifyFlags = mbedtls_ssl_get_verify_result(&m_ssl);
        if (verifyFlags != 0) {
            m_error = "TLS certificate verification failed";
            appendVerifyDetails(verifyFlags);
            close();
            return false;
        }
        return true;
    }

    bool sslWriteAll(const unsigned char* data, std::size_t size)
    {
        std::size_t offset = 0;
        const unsigned long long deadline = nowMilliseconds() + 12000ULL;
        while (offset < size) {
            const std::size_t chunk = std::min<std::size_t>(size - offset, 4096);
            const int rc = mbedtls_ssl_write(&m_ssl, data + offset, chunk);
            if (rc > 0) {
                offset += static_cast<std::size_t>(rc);
                continue;
            }
            if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) {
                setTlsError("TLS write", rc);
                return false;
            }
            const unsigned long long now = nowMilliseconds();
            if (now >= deadline) {
                m_error = "TLS write timed out";
                return false;
            }
            const unsigned int remaining = static_cast<unsigned int>(
                std::min<unsigned long long>(deadline - now, 5000ULL));
            if (!waitSocket(rc == MBEDTLS_ERR_SSL_WANT_WRITE, remaining)) {
                m_error = "TLS write socket wait failed";
                return false;
            }
        }
        return true;
    }

    int sslReadSome(unsigned char* buffer, std::size_t capacity,
                    unsigned long long deadline)
    {
        while (true) {
            const int rc = mbedtls_ssl_read(&m_ssl, buffer, capacity);
            if (rc > 0)
                return rc;
            if (rc == 0 || rc == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ||
                rc == MBEDTLS_ERR_SSL_CONN_EOF)
                return 0;
            if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) {
                setTlsError("TLS read", rc);
                return -1;
            }
            const unsigned long long now = nowMilliseconds();
            if (now >= deadline) {
                m_error = "HTTPS response timed out";
                return -1;
            }
            const unsigned int remaining = static_cast<unsigned int>(
                std::min<unsigned long long>(deadline - now, 5000ULL));
            if (!waitSocket(rc == MBEDTLS_ERR_SSL_WANT_WRITE, remaining)) {
                m_error = "HTTPS response socket wait failed";
                return -1;
            }
        }
    }

    bool readHttpResponse(std::string& response)
    {
        const unsigned long long deadline = nowMilliseconds() + 15000ULL;
        std::size_t headerEnd = std::string::npos;
        unsigned char buffer[1024];

        // Read the status line and headers first so Content-Length can bound
        // the body read. Cloudflare's responses are small; reject oversized
        // headers/bodies instead of allowing unbounded allocation on 3DS.
        while (headerEnd == std::string::npos) {
            if (response.size() >= MAX_HTTP_HEADER_BYTES) {
                m_error = "HTTP response headers exceeded 8 KiB";
                return false;
            }
            const int count = sslReadSome(buffer, sizeof(buffer), deadline);
            if (count <= 0) {
                if (count == 0)
                    m_error = "Connection closed before HTTP headers completed";
                return false;
            }
            response.append(reinterpret_cast<const char*>(buffer), static_cast<std::size_t>(count));
            headerEnd = response.find("\r\n\r\n");
            if (headerEnd != std::string::npos && headerEnd + 4 > MAX_HTTP_HEADER_BYTES) {
                m_error = "HTTP response headers exceeded 8 KiB";
                return false;
            }
        }

        const std::string headers = response.substr(0, headerEnd + 2);
        long contentLength = -1;
        bool chunked = false;
        std::istringstream lines(headers);
        std::string line;
        std::getline(lines, line); // status line
        while (std::getline(lines, line)) {
            if (!line.empty() && line[line.size() - 1] == '\r')
                line.erase(line.size() - 1);
            const std::string::size_type colon = line.find(':');
            if (colon == std::string::npos)
                continue;
            const std::string name = lowerAscii(trimAscii(line.substr(0, colon)));
            const std::string value = lowerAscii(trimAscii(line.substr(colon + 1)));
            if (name == "content-length") {
                char* end = NULL;
                const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
                if (!end || *end != '\0' || parsed > MAX_HTTP_BODY_BYTES) {
                    m_error = "Invalid or oversized HTTP Content-Length";
                    return false;
                }
                contentLength = static_cast<long>(parsed);
            } else if (name == "transfer-encoding" && value.find("chunked") != std::string::npos) {
                chunked = true;
            }
        }

        std::size_t bodyStart = headerEnd + 4;
        std::size_t bodyBytes = response.size() - bodyStart;
        if (contentLength >= 0) {
            if (bodyBytes > static_cast<std::size_t>(contentLength)) {
                response.erase(bodyStart + static_cast<std::size_t>(contentLength));
                return true;
            }
            while (bodyBytes < static_cast<std::size_t>(contentLength)) {
                const int count = sslReadSome(buffer, sizeof(buffer), deadline);
                if (count <= 0) {
                    if (count == 0)
                        m_error = "HTTP response body ended before Content-Length bytes arrived";
                    return false;
                }
                const std::size_t remaining = static_cast<std::size_t>(contentLength) - bodyBytes;
                const std::size_t take = std::min<std::size_t>(remaining, static_cast<std::size_t>(count));
                response.append(reinterpret_cast<const char*>(buffer), take);
                bodyBytes += take;
            }
            return true;
        }

        // Transfer-Encoding: chunked and close-delimited responses are read
        // until the peer closes the connection. The request explicitly asks
        // for Connection: close and Accept-Encoding: identity.
        (void)chunked;
        while (true) {
            if (bodyBytes >= MAX_HTTP_BODY_BYTES) {
                m_error = "HTTP response body exceeded 16 KiB";
                return false;
            }
            const int count = sslReadSome(buffer, sizeof(buffer), deadline);
            if (count == 0)
                return true;
            if (count < 0)
                return false;
            if (bodyBytes + static_cast<std::size_t>(count) > MAX_HTTP_BODY_BYTES) {
                m_error = "HTTP response body exceeded 16 KiB";
                return false;
            }
            response.append(reinterpret_cast<const char*>(buffer), static_cast<std::size_t>(count));
            bodyBytes += static_cast<std::size_t>(count);
        }
    }

    bool decodeChunkedBody(const std::string& encoded, std::string& decoded)
    {
        std::size_t offset = 0;
        while (true) {
            const std::string::size_type lineEnd = encoded.find("\r\n", offset);
            if (lineEnd == std::string::npos)
                return false;
            std::string sizeText = encoded.substr(offset, lineEnd - offset);
            const std::string::size_type extension = sizeText.find(';');
            if (extension != std::string::npos)
                sizeText.erase(extension);
            sizeText = trimAscii(sizeText);
            if (sizeText.empty())
                return false;
            char* end = NULL;
            const unsigned long chunkSize = std::strtoul(sizeText.c_str(), &end, 16);
            if (!end || *end != '\0' || chunkSize > MAX_HTTP_BODY_BYTES)
                return false;
            offset = lineEnd + 2;
            if (chunkSize == 0)
                return true;
            if (offset + chunkSize + 2 > encoded.size())
                return false;
            decoded.append(encoded, offset, chunkSize);
            if (decoded.size() > MAX_HTTP_BODY_BYTES ||
                encoded.compare(offset + chunkSize, 2, "\r\n") != 0)
                return false;
            offset += chunkSize + 2;
        }
    }

    bool parseHttpResponse(const std::string& response, PBJHttpResult& result)
    {
        const std::string::size_type headerEnd = response.find("\r\n\r\n");
        if (headerEnd == std::string::npos) {
            result.error = "HTTP response had no header terminator";
            return false;
        }

        const std::string headers = response.substr(0, headerEnd);
        const std::string::size_type statusEnd = headers.find("\r\n");
        const std::string statusLine = headers.substr(0, statusEnd);
        const std::string::size_type firstSpace = statusLine.find(' ');
        if (firstSpace == std::string::npos) {
            result.error = "Malformed HTTP status line";
            return false;
        }
        char* end = NULL;
        const long status = std::strtol(statusLine.c_str() + firstSpace + 1, &end, 10);
        if (!end || status < 100 || status > 599) {
            result.error = "Invalid HTTP status code";
            return false;
        }

        result.statusCode = static_cast<unsigned int>(status);
        result.transportOk = true;
        const std::string encodedBody = response.substr(headerEnd + 4);

        std::string lowerHeaders = lowerAscii(headers);
        if (lowerHeaders.find("transfer-encoding: chunked") != std::string::npos) {
            if (!decodeChunkedBody(encodedBody, result.body)) {
                result.transportOk = false;
                result.error = "Malformed chunked HTTP response body";
                return false;
            }
        } else {
            result.body = encodedBody;
        }
        return true;
    }
};

static PBJHttpResult nativeRequest(const std::string& path, const std::string& method,
                                   const std::string& body)
{
    PBJHttpResult result;
    VerifiedHttpsClient client;
    client.perform(method, path, body, result);
    if (!result.transportOk && result.error.empty())
        result.error = "HTTPS request failed";
    return result;
}

} // namespace

PBJHttpResult pbjHttpGet(const std::string& path)
{
    return nativeRequest(path, "GET", std::string());
}

PBJHttpResult pbjHttpPostJson(const std::string& path, const std::string& jsonBody)
{
    return nativeRequest(path, "POST", jsonBody);
}

#endif // EMULATION

} // namespace DrawAttack
