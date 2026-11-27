#ifndef DRAWATTACK_SHUTDOWN_DIAGNOSTICS_HPP
#define DRAWATTACK_SHUTDOWN_DIAGNOSTICS_HPP

#ifndef EMULATION
#include <cstdio>
namespace DrawAttack {
inline void shutdownTrace(const char* marker) {
    std::FILE* file = std::fopen("sdmc:/drawattack-shutdown.log", "a");
    if (!file) return;
    std::fprintf(file, "%s\n", marker);
    std::fflush(file);
    std::fclose(file);
}
inline void resetShutdownTrace() {
    std::FILE* file = std::fopen("sdmc:/drawattack-shutdown.log", "w");
    if (!file) return;
    std::fputs("DRAWATTACK SHUTDOWN TRACE START\n", file);
    std::fflush(file);
    std::fclose(file);
}
}
#else
namespace DrawAttack {
inline void shutdownTrace(const char*) {}
inline void resetShutdownTrace() {}
}
#endif

namespace DrawAttack {
struct ShutdownTraceSentinel {
    ~ShutdownTraceSentinel() { shutdownTrace("DRAWATTACK_DERIVED_MEMBERS_DESTROYED"); }
};
}
#endif
