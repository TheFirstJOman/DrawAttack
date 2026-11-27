const fs = require('node:fs');
const path = require('node:path');
const web = path.join(__dirname, '..', 'worker', 'public', 'webapp');
const html = fs.readFileSync(path.join(web, 'index.html'), 'utf8');
const client = fs.readFileSync(path.join(web, 'client.js'), 'utf8');
const connection = fs.readFileSync(path.join(web, 'connection.js'), 'utf8');
const bridge = path.join(__dirname, '..', 'self-hosted-bridge', 'server.mjs');

if (!html.includes('id="socketUrl"') || !html.includes('WebSocket bridge')) {
  throw new Error('Manual WebSocket address and self-hosted bridge guidance are missing.');
}
if (!client.includes('globalSocketUrl:"wss://online.drawattack.programsbyjosh.ca/game"')) {
  throw new Error('Canonical PBJ Global socket URL changed.');
}
if (!client.includes('ui.joinGlobal.addEventListener("click",()=>connectFromSelector(s.globalSocketUrl))')) {
  throw new Error('PBJ Global join is not wired from the pre-game selector.');
}
if (!client.includes('ui.form.addEventListener("submit",e=>{e.preventDefault();connectFromSelector(ui.url.value.trim())})')) {
  throw new Error('Manual server form is not wired to its entered WebSocket address.');
}
if (!client.includes('ui.privateJoinForm.addEventListener("submit"')) {
  throw new Error('Private-code joining is not wired from the pre-game selector.');
}
if (!html.includes('id="publicRoomList"') || !html.includes('id="createRoomForm"')) {
  throw new Error('Public-room discovery or room creation is missing from the selector.');
}
if (html.includes('ROOMS / CREATE') || html.includes('RETURN TO GLOBAL')) {
  throw new Error('Room switching controls have leaked back into the in-match UI.');
}
if (!connection.includes('Browsers cannot connect to TCP directly')) {
  throw new Error('Raw TCP diagnostic is missing.');
}
if (!connection.includes('url.pathname === "/bridge"')) {
  throw new Error('Bridge endpoint classification is missing.');
}
if (!fs.existsSync(bridge)) {
  throw new Error('Self-hosted bridge package is missing.');
}
console.log('Webapp TCP bridge smoke test passed: Global, private and manual joins are wired; raw TCP guidance and bridge classification are present; in-match room switching remains removed.');
