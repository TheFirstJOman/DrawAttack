const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const root = path.resolve(__dirname, '..');
const publicDir = path.join(root, 'worker', 'public');
const home = fs.readFileSync(path.join(publicDir, 'index.html'), 'utf8');
const guide = fs.readFileSync(path.join(publicDir, 'self-hosted.html'), 'utf8');
const client = fs.readFileSync(path.join(publicDir, 'webapp', 'client.js'), 'utf8');
const appIndex = fs.readFileSync(path.join(publicDir, 'webapp', 'index.html'), 'utf8');
const sourceZip = path.join(publicDir, 'downloads', 'DrawAttack-Server-Source-v0.4.0.zip');
const bridgeZip = path.join(publicDir, 'downloads', 'DrawAttack-SelfHosted-WebSocket-Bridge-v0.2.0.zip');

for (const [id, label] of [
  ['os-macos', 'macOS'],
  ['os-windows', 'Windows 10 / 11'],
  ['os-linux', 'Linux'],
]) {
  assert.match(guide, new RegExp(`id="${id}"`), `${label} tab exists`);
}
for (const panel of ['panel-macos', 'panel-windows', 'panel-linux']) {
  assert.match(guide, new RegExp(`id="${panel}"`), `${panel} exists`);
}
for (const url of [
  'https://brew.sh/',
  'https://formulae.brew.sh/formula/sfml%402',
  'https://www.sfml-dev.org/download/sfml/2.6.2/',
  'https://cmake.org/download/',
  'https://learn.microsoft.com/en-us/visualstudio/releases/2022/release-history',
  'https://packages.debian.org/stable/libsfml-dev',
  'https://packages.ubuntu.com/noble/libsfml-dev',
  'https://packages.fedoraproject.org/pkgs/SFML/SFML-devel/',
  'https://nodejs.org/en/download/',
  'https://developers.cloudflare.com/cloudflare-one/connections/connect-networks/downloads/',
  'https://developers.cloudflare.com/tunnel/get-started/quick-tunnels/',
  'https://www.npmjs.com/package/ws',
]) {
  assert.ok(guide.includes(url), `external tool/dependency link exists: ${url}`);
}

const browserUrl = 'https://online.drawattack.programsbyjosh.ca/';
assert.ok(guide.includes(browserUrl), 'guide links to the live browser app root');
assert.ok(home.includes(browserUrl), 'homepage links to the live browser app root');
assert.doesNotMatch(guide, /online\.drawattack\.programsbyjosh\.ca\/play\//, 'guide contains no obsolete /play/ destination');
assert.doesNotMatch(home, /online\.drawattack\.programsbyjosh\.ca\/play\//, 'homepage contains no obsolete /play/ destination');
assert.ok(home.includes('href="/servers.txt"'), 'homepage community directory points to the live text endpoint');
assert.ok(home.includes('href="/self-hosted"'), 'homepage self-hosting link points to the live guide');
assert.ok(home.includes('href="/health"'), 'homepage status link points to the live health endpoint');
assert.ok(guide.includes('raw TCP') && /not<\/strong> a WebSocket server/.test(guide), 'transport boundary is explicit');
assert.ok(guide.includes('wss://online.drawattack.programsbyjosh.ca/game'), 'global WebSocket endpoint is documented');
assert.ok(fs.existsSync(sourceZip), 'cross-platform source kit is published as a static asset');
assert.ok(fs.existsSync(bridgeZip), 'standalone bridge ZIP is published as a static asset');
assert.ok(guide.includes('Let the browser join your self-hosted room'), 'browser bridge instructions are published');
assert.ok(guide.includes('/downloads/DrawAttack-SelfHosted-WebSocket-Bridge-v0.2.0.zip'), 'guide links to the standalone bridge package');
assert.ok(guide.includes('/downloads/DrawAttack-Server-Source-v0.4.0.zip'), 'guide links to the cross-platform source kit');

const packagesAt = guide.indexOf('id="packages-title"');
const installAt = guide.indexOf('Install and run the server');
assert.ok(packagesAt >= 0 && installAt > packagesAt, 'package/download section appears before OS installation instructions');
assert.equal((guide.match(/<!-- SERVER_DOWNLOAD_LINK -->/g) || []).length, 1, 'dynamic package insertion marker is retained once near the top');
assert.ok(guide.indexOf('<!-- SERVER_DOWNLOAD_LINK -->') < guide.indexOf('Install and run the server'), 'package insertion marker appears near the top');
assert.ok(guide.includes('SELF-HOSTING GUIDE / VERSION 0.5.1'), 'self-hosting guide version reflects the refreshed content');
assert.ok(guide.includes('No precompiled native server binary is published yet'), 'native binary availability is described truthfully');
assert.ok(guide.includes('Node.js 26 is the current LTS release'), 'current Node recommendation is clear');
assert.ok(guide.includes('Node.js 20 as its compatibility floor'), 'existing bridge engine floor is preserved accurately');
assert.match(guide, /Node\.js 26 LTS downloads/, 'current Node LTS download recommendation is visible');

assert.ok(client.includes('connectFromSelector(ui.url.value.trim())'), 'manual browser form passes the entered WebSocket URL through the selector connection flow');
assert.doesNotMatch(client, /connect\(ui\.name\.value\.trim\(\),ui\.globalSocketUrl\)/, 'browser form no longer reads the undefined ui.globalSocketUrl property');
assert.ok(appIndex.includes('content="#202536"'), 'browser app theme chrome uses the DS navy ink');

for (const [file, label] of [[sourceZip, 'source kit'], [bridgeZip, 'bridge kit']]) {
  assert.equal(fs.readFileSync(file).subarray(0, 2).toString('ascii'), 'PK', `${label} is a valid ZIP container`);
}

console.log('DrawAttack web refresh smoke test passed: current browser route, working socket binding, package placement, honest binary status, external dependencies, and static download assets.');
