#include "GameAudio.hpp"
#include "ShutdownDiagnostics.hpp"
#include <cpp3ds/Audio/Music.hpp>
#include <cpp3ds/Audio/Sound.hpp>
#include <cpp3ds/Audio/SoundBuffer.hpp>

namespace {
struct AudioState {
    cpp3ds::SoundBuffer clickBuffer, drawingBuffer, roundBuffer;
    cpp3ds::Sound click, drawing, round;
    cpp3ds::Music music;
    bool initialized = false;
    bool musicEnabled = true;
    bool effectsEnabled = true;
    bool musicStarted = false;
    bool resumeMusicAfterSuspend = false;
    bool resumeRequested = false;
    bool clickLoaded = false, drawingLoaded = false, roundLoaded = false, musicLoaded = false;
};

// Keep only a trivial pointer at static lifetime. The audio objects themselves
// are explicitly destroyed by GameAudio::shutdown() before cpp3ds unmounts ROMFS.
AudioState*& stateStorage() {
    static AudioState* audio = nullptr;
    return audio;
}

AudioState& state() {
    AudioState*& audio = stateStorage();
    if (!audio)
        audio = new AudioState;
    return *audio;
}

void play(cpp3ds::Sound& sound, bool loaded, bool enabled) {
    if (!loaded || !enabled) return;
    sound.stop();
    sound.play();
}
}

namespace DrawAttack {
void GameAudio::initialize() {
    AudioState& a = state();
    if (a.initialized) return;

    a.initialized = true;
    a.clickLoaded = a.clickBuffer.loadFromFile("audio/ui-click.wav");
    if (a.clickLoaded) { a.click.setBuffer(a.clickBuffer); a.click.setVolume(34.f); }
    a.drawingLoaded = a.drawingBuffer.loadFromFile("audio/draw-tick.wav");
    if (a.drawingLoaded) { a.drawing.setBuffer(a.drawingBuffer); a.drawing.setVolume(29.f); }
    a.roundLoaded = a.roundBuffer.loadFromFile("audio/round-chime.wav");
    if (a.roundLoaded) { a.round.setBuffer(a.roundBuffer); a.round.setVolume(38.f); }
    a.musicLoaded = a.music.openFromFile("audio/background.wav");
    if (a.musicLoaded) { a.music.setLoop(true); a.music.setVolume(22.f); }
}

void GameAudio::shutdown() {
    shutdownTrace("GAMEAUDIO_SHUTDOWN_ENTER");
    AudioState*& stored = stateStorage();
    AudioState* audio = stored;
    if (!audio) {
        shutdownTrace("GAMEAUDIO_NO_STATE");
        return;
    }
    // Safe even if HOME suspension already stopped the stream. cpp3ds stop()
    // is now idempotent and releases its worker/channel exactly once.
    shutdownTrace("MUSIC_FINAL_STOP_BEGIN");
    audio->music.stop();
    audio->musicStarted = false;
    shutdownTrace("MUSIC_FINAL_STOP_END");
    audio->resumeMusicAfterSuspend = false;
    audio->resumeRequested = false;
    stored = nullptr;
    shutdownTrace("AUDIOSTATE_DELETE_BEGIN");
    delete audio;
    shutdownTrace("AUDIOSTATE_DELETE_END");
    shutdownTrace("GAMEAUDIO_SHUTDOWN_EXIT");
}

void GameAudio::prepareForSuspend() {
    shutdownTrace("AUDIO_SUSPEND_PREPARE_ENTER");
    AudioState* audio = stateStorage();
    if (!audio || !audio->initialized) {
        shutdownTrace("AUDIO_SUSPEND_NO_STATE");
        return;
    }
    audio->resumeMusicAfterSuspend = audio->musicStarted && audio->musicEnabled;
    if (audio->musicStarted) {
        shutdownTrace("AUDIO_SUSPEND_MUSIC_STOP_BEGIN");
        audio->music.stop();
        shutdownTrace("AUDIO_SUSPEND_MUSIC_STOP_END");
        audio->musicStarted = false;
    }
    audio->click.stop();
    audio->drawing.stop();
    audio->round.stop();
    shutdownTrace("AUDIO_SUSPEND_PREPARE_EXIT");
}

void GameAudio::requestResumeAfterSuspend() {
    AudioState* audio = stateStorage();
    if (audio)
        audio->resumeRequested = true;
}

void GameAudio::processLifecycle() {
    AudioState* audio = stateStorage();
    if (!audio || !audio->resumeRequested)
        return;

    audio->resumeRequested = false;
    if (audio->resumeMusicAfterSuspend && audio->initialized &&
        audio->musicEnabled && audio->musicLoaded) {
        audio->music.play();
        audio->musicStarted = true;
    }
    audio->resumeMusicAfterSuspend = false;
}

void GameAudio::startMusic() {
    AudioState& a = state();
    if (a.initialized && a.musicEnabled && a.musicLoaded && !a.musicStarted) {
        a.music.play();
        a.musicStarted = true;
    }
}

void GameAudio::stopMusic() {
    AudioState* audio = stateStorage();
    if (audio) {
        audio->resumeMusicAfterSuspend = false;
        if (audio->musicStarted) {
            audio->music.stop();
            audio->musicStarted = false;
        }
    }
}

bool GameAudio::isMusicEnabled() {
    return state().musicEnabled;
}

bool GameAudio::toggleMusic() {
    AudioState& a = state();
    a.musicEnabled = !a.musicEnabled;
    if (a.musicEnabled) {
        if (a.initialized && a.musicLoaded && !a.musicStarted) {
            a.music.play();
            a.musicStarted = true;
        }
    } else {
        a.resumeMusicAfterSuspend = false;
        if (a.musicStarted) {
            a.music.stop();
            a.musicStarted = false;
        }
    }
    return a.musicEnabled;
}

bool GameAudio::isEffectsEnabled() {
    return state().effectsEnabled;
}

bool GameAudio::toggleEffects() {
    AudioState& a = state();
    a.effectsEnabled = !a.effectsEnabled;
    if (!a.effectsEnabled) {
        a.click.stop();
        a.drawing.stop();
        a.round.stop();
    }
    return a.effectsEnabled;
}

void GameAudio::playClick() {
    AudioState& a = state();
    play(a.click, a.clickLoaded, a.effectsEnabled);
}

void GameAudio::playDrawing() {
    AudioState& a = state();
    play(a.drawing, a.drawingLoaded, a.effectsEnabled);
}

void GameAudio::playRoundStart() {
    AudioState& a = state();
    play(a.round, a.roundLoaded, a.effectsEnabled);
}
}
