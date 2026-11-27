#ifndef DRAWATTACK_PBJHTTP_HPP
#define DRAWATTACK_PBJHTTP_HPP

#include <string>

namespace DrawAttack {

struct PBJHttpResult {
    bool transportOk;
    unsigned int statusCode;
    std::string body;
    std::string error;
    unsigned int resultCode;

    PBJHttpResult() : transportOk(false), statusCode(0), body(), error(), resultCode(0) {}
    bool isHttpSuccess() const { return transportOk && statusCode >= 200 && statusCode < 300; }
};

// PBJ directory requests are HTTPS on a retail/physical 3DS. The emulator
// fallback exists for local development; it uses cpp3ds' HTTP transport.
PBJHttpResult pbjHttpGet(const std::string& path);
PBJHttpResult pbjHttpPostJson(const std::string& path, const std::string& jsonBody);

} // namespace DrawAttack

#endif // DRAWATTACK_PBJHTTP_HPP
