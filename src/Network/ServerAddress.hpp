#ifndef DRAWATTACK_SERVERADDRESS_HPP
#define DRAWATTACK_SERVERADDRESS_HPP

#include <cctype>
#include <cstdlib>
#include <string>

namespace DrawAttack {

struct ServerAddress {
    std::string host;
    unsigned short port;
};

// Parse the directory's HOST:PORT format. A default port may be supplied for
// manual entry, but directory entries always include an explicit port.
inline bool parseServerAddress(const std::string& input, ServerAddress& output,
                               unsigned short defaultPort = 0)
{
    std::string value = input;
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value[0])))
        value.erase(value.begin());
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value[value.size() - 1])))
        value.erase(value.end() - 1);

    if (value.empty() || value[0] == '#')
        return false;

    std::string host;
    std::string portText;
    std::string::size_type colon = value.find(':');
    if (colon == std::string::npos) {
        if (defaultPort == 0)
            return false;
        host = value;
        output.port = defaultPort;
    } else {
        if (value.find(':', colon + 1) != std::string::npos)
            return false; // cpp3ds IpAddress supports IPv4/DNS, not IPv6 literals.
        host = value.substr(0, colon);
        portText = value.substr(colon + 1);
        if (portText.empty() || portText.size() > 5)
            return false;
        for (std::string::const_iterator it = portText.begin(); it != portText.end(); ++it) {
            if (!std::isdigit(static_cast<unsigned char>(*it)))
                return false;
        }
        const unsigned long port = std::strtoul(portText.c_str(), NULL, 10);
        if (port == 0 || port > 65535)
            return false;
        output.port = static_cast<unsigned short>(port);
    }

    if (host.empty() || host.size() > 253)
        return false;

    // Accept DNS names and dotted IPv4 addresses. Reject whitespace, URL
    // schemes, paths, and other characters that the socket layer cannot use.
    std::string::size_type labelStart = 0;
    while (labelStart < host.size()) {
        std::string::size_type dot = host.find('.', labelStart);
        std::string::size_type labelEnd = dot == std::string::npos ? host.size() : dot;
        const std::string::size_type labelLength = labelEnd - labelStart;
        if (labelLength == 0 || labelLength > 63 || host[labelStart] == '-' || host[labelEnd - 1] == '-')
            return false;
        for (std::string::size_type i = labelStart; i < labelEnd; ++i) {
            const unsigned char c = static_cast<unsigned char>(host[i]);
            if (!std::isalnum(c) && c != '-')
                return false;
        }
        if (dot == std::string::npos)
            break;
        labelStart = dot + 1;
        if (labelStart == host.size())
            return false;
    }

    output.host = host;
    return true;
}

} // namespace DrawAttack

#endif // DRAWATTACK_SERVERADDRESS_HPP
