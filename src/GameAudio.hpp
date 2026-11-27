#ifndef DRAWATTACK_GAMEAUDIO_HPP
#define DRAWATTACK_GAMEAUDIO_HPP
namespace DrawAttack {
class GameAudio {
public:
    static void initialize();
    static void shutdown();
    static void prepareForSuspend();
    static void requestResumeAfterSuspend();
    static void processLifecycle();
    static void startMusic();
    static void stopMusic();
    static bool isMusicEnabled();
    static bool toggleMusic();
    static bool isEffectsEnabled();
    static bool toggleEffects();
    static void playClick();
    static void playDrawing();
    static void playRoundStart();
};
}
#endif
