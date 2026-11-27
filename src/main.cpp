#include <iostream>
#ifndef EMULATION
#include <3ds.h>
#endif
#include "GameAudio.hpp"
#include "ShutdownDiagnostics.hpp"
#include <cpp3ds/Graphics.hpp>
#include "DrawAttack.hpp"

using namespace cpp3ds;

#ifndef EMULATION
namespace {
aptHookCookie g_appletLifecycleCookie = {};

void handleAppletLifecycle(APT_HookType hook, void*) {
    switch (hook) {
        case APTHOOK_ONSUSPEND:
            DrawAttack::shutdownTrace("APT_SUSPEND_BEGIN");
            DrawAttack::GameAudio::prepareForSuspend();
            DrawAttack::shutdownTrace("APT_SUSPEND_END");
            break;
        case APTHOOK_ONRESTORE:
            DrawAttack::shutdownTrace("APT_RESTORE_CALLBACK");
            DrawAttack::GameAudio::requestResumeAfterSuspend();
            break;
        case APTHOOK_ONEXIT:
            DrawAttack::shutdownTrace("APT_EXIT_CALLBACK");
            break;
        default:
            DrawAttack::shutdownTrace("APT_OTHER_CALLBACK");
            break;
    }
}
}
#endif

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
#ifndef EMULATION
    DrawAttack::resetShutdownTrace();
    DrawAttack::shutdownTrace("MAIN_ENTER");
    aptHook(&g_appletLifecycleCookie, &handleAppletLifecycle, NULL);
    DrawAttack::shutdownTrace("APT_HOOK_REGISTERED");
#endif
    if (!Service::enable(Network))
        std::cout << "SERVICE FAILURE!" << std::endl;
    DrawAttack::shutdownTrace("NETWORK_SERVICE_READY");
    if (!Service::enable(Audio))
        std::cout << "NO AUDIO!" << std::endl;
    DrawAttack::shutdownTrace("AUDIO_SERVICE_READY");

    DrawAttack::DrawAttack* game = new DrawAttack::DrawAttack();
    DrawAttack::shutdownTrace("GAME_OBJECT_CREATED");
    game->run();
    DrawAttack::shutdownTrace("GAME_RUN_RETURNED");
#ifndef EMULATION
    aptUnhook(&g_appletLifecycleCookie);
    DrawAttack::shutdownTrace("APT_HOOK_UNREGISTERED");
#endif
    delete game;
    DrawAttack::shutdownTrace("GAME_OBJECT_DELETED");
    return 0;
}
