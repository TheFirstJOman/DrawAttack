import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync, existsSync } from "node:fs";
import { resolve } from "node:path";
const root = resolve(import.meta.dirname, "..");
const html = readFileSync(resolve(root, "worker/public/webapp/index.html"), "utf8");
const client = readFileSync(resolve(root, "worker/public/webapp/client.js"), "utf8");
test("web app exposes an accessible local sound toggle", () => {
  assert.match(html, /id="soundToggle"/);
  assert.match(html, /aria-pressed="true"/);
});
test("audio is local playback and includes interaction, drawing and round cues", () => {
  assert.match(client, /function createAudioElement\(src\)/);
  assert.match(client, /typeof Audio!=="function"\)return null/);
  assert.match(client, /createAudioElement\("\/webapp\/audio\/background\.wav"\)/);
  assert.doesNotMatch(client, /music:new Audio/);
  assert.match(client, /localStorage\.setItem\("drawattack\.audio"/);
  assert.match(client, /playSfx\("ui-click"/);
  assert.match(client, /playSfx\("draw-tick"/);
  assert.match(client, /playSfx\("round-chime"/);
  assert.doesNotMatch(client, /getUserMedia|MediaRecorder|VOICE_DATA|VOICE_END/);
});
test("click sound delegation tolerates DOM shims without document.addEventListener", () => {
  assert.match(client, /if\(typeof document\.addEventListener==="function"\)document\.addEventListener\("click"/);
});

test("sound toggle tolerates lightweight DOM buttons without setAttribute", () => {
  assert.match(client, /if\(typeof ui\.soundToggle\.setAttribute==="function"\)ui\.soundToggle\.setAttribute\("aria-pressed"/);
});

test("browser audio assets are packaged", () => {
  for (const name of ["ui-click.wav", "draw-tick.wav", "round-chime.wav", "background.wav"])
    assert.ok(existsSync(resolve(root, "worker/public/webapp/audio", name)), name + " is present");
});

test("3DS build no longer contains voice capture or network voice relay", () => {
  const project = resolve(root, "..");
  const paths = [
    "src/main.cpp",
    "src/Network/Client.cpp",
    "src/Network/Client.hpp",
    "src/Network/NetworkEvents.cpp",
    "src/Network/NetworkEvents.hpp",
    "src/Network/Server.cpp",
    "src/States/PlayState.cpp",
    "src/States/PlayState.hpp",
    "CMakeLists.txt",
  ];
  for (const file of paths) {
    const source = readFileSync(resolve(project, file), "utf8");
    assert.doesNotMatch(source, /NetworkSoundRecorder|NetworkSoundStream|Microphone|VoiceData|VoiceEnd|VoiceEvent/, file);
  }
  for (const file of [
    "src/Network/NetworkSoundRecorder.cpp",
    "src/Network/NetworkSoundRecorder.hpp",
    "src/Network/NetworkSoundStream.cpp",
    "src/Network/NetworkSoundStream.hpp",
  ]) assert.equal(existsSync(resolve(project, file)), false, file + " is removed");
});
