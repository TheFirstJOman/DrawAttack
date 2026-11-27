import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {fileURLToPath, pathToFileURL} from 'node:url';
import path from 'node:path';
import test from 'node:test';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../worker/public/webapp');
const html = await readFile(path.join(root, 'index.html'), 'utf8');
const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(match => match[1]);

class FakeClassList {
  values = new Set();
  add(value) { this.values.add(value); }
  remove(value) { this.values.delete(value); }
  toggle(value, force) {
    if (force === undefined) force = !this.values.has(value);
    if (force) this.values.add(value); else this.values.delete(value);
    return force;
  }
  contains(value) { return this.values.has(value); }
}

class FakeElement {
  constructor(id = '') {
    this.id = id;
    this.classList = new FakeClassList();
    this.listeners = new Map();
    this.children = [];
    this.value = '';
    this.textContent = '';
    this.style = {};
    this.dataset = {};
    this.scrollHeight = 0;
    this.scrollTop = 0;
    this.disabled = false;
    this.className = '';
  }
  addEventListener(type, callback) {
    const list = this.listeners.get(type) || [];
    list.push(callback);
    this.listeners.set(type, list);
  }
  async emit(type, event = {}) {
    event.preventDefault ||= () => {};
    let result;
    for (const callback of this.listeners.get(type) || []) result = await callback(event);
    return result;
  }
  append(...nodes) { this.children.push(...nodes); }
  appendChild(node) { this.children.push(node); return node; }
  replaceChildren(...nodes) { this.children = [...nodes]; }
  remove() {}
  querySelector(selector) {
    if (selector.includes('button')) {
      if (!this.button) this.button = new FakeElement(`${this.id}-button`);
      return this.button;
    }
    return null;
  }
  querySelectorAll(selector) { return []; }
  getContext() {
    return {
      setTransform(){}, fillRect(){}, save(){}, restore(){}, beginPath(){}, arc(){}, fill(){},
      moveTo(){}, lineTo(){}, stroke(){}, set fillStyle(value){}, set strokeStyle(value){},
      set lineWidth(value){}, set lineCap(value){}, set lineJoin(value){}
    };
  }
  getBoundingClientRect() { return {left:0, top:0, width:960, height:720}; }
  setPointerCapture() {}
  setCustomValidity() {}
  reportValidity() { return true; }
  closest() { return null; }
}

const elements = new Map(ids.map(id => [id, new FakeElement(id)]));
elements.get('playerName').value = 'WebPlayer';
globalThis.document = {
  getElementById(id) { return elements.get(id) || null; },
  createElement(tag) { return new FakeElement(tag); },
  createTextNode(text) { return {textContent:text}; },
  querySelectorAll() { return []; }
};
globalThis.window = {addEventListener(){}};
globalThis.location = {origin:'https://online.drawattack.programsbyjosh.ca', protocol:'https:'};
Object.defineProperty(globalThis, 'navigator', {configurable:true, value:{clipboard:{async writeText(){}}}});
globalThis.performance = {now:()=>100};
globalThis.setInterval = ()=>1;
globalThis.clearInterval = ()=>{};
globalThis.setTimeout = fn=>{fn();return 1};
globalThis.fetch = async (url, options={}) => ({
  ok:true,
  async json(){
    if (String(url).includes('/api/rooms/join')) return {room:{id:'123e4567-e89b-12d3-a456-426614174000',name:'Private room',visibility:'private'},wsPath:'/rooms/123e4567-e89b-12d3-a456-426614174000/game'};
    if (String(url).includes('/api/rooms')) return {rooms:[]};
    return {};
  }
});

class FakeWebSocket {
  static OPEN = 1;
  static CLOSING = 2;
  static CLOSED = 3;
  static instances = [];
  constructor(url) { this.url=String(url); this.readyState=0; this.listeners=new Map(); this.sent=[]; FakeWebSocket.instances.push(this); }
  addEventListener(type, callback) { const list=this.listeners.get(type)||[]; list.push(callback); this.listeners.set(type,list); }
  dispatch(type, event={}) { for (const fn of this.listeners.get(type)||[]) fn(event); }
  send(packet) { this.sent.push(packet); }
  close(code=1000, reason='') { this.readyState=FakeWebSocket.CLOSED; this.dispatch('close',{code,reason}); }
  open() { this.readyState=FakeWebSocket.OPEN; this.dispatch('open'); }
}
globalThis.WebSocket = FakeWebSocket;

await import(pathToFileURL(path.join(root, 'client.js')).href + `?test=${Date.now()}`);

await test('Global join enters the match and Leave returns to the chooser', async () => {
  await elements.get('joinGlobalButton').emit('click');
  const ws = FakeWebSocket.instances.at(-1);
  assert.equal(ws.url, 'wss://online.drawattack.programsbyjosh.ca/game');
  ws.open();
  assert.equal(elements.get('intro').classList.contains('hidden'), true);
  assert.equal(elements.get('game').classList.contains('hidden'), false);
  await elements.get('leaveButton').emit('click');
  assert.equal(elements.get('intro').classList.contains('hidden'), false);
  assert.equal(elements.get('game').classList.contains('hidden'), true);
});

await test('Private-code join happens from the pre-game selector', async () => {
  elements.get('privateRoomCode').value = '1234';
  await elements.get('privateJoinForm').emit('submit');
  const ws = FakeWebSocket.instances.at(-1);
  assert.equal(ws.url, 'wss://online.drawattack.programsbyjosh.ca/rooms/123e4567-e89b-12d3-a456-426614174000/game');
  ws.open();
  assert.equal(elements.get('game').classList.contains('hidden'), false);
});

await test('Manual server entry uses the address entered in the selector', async () => {
  elements.get('leaveButton').emit('click');
  elements.get('socketUrl').value = 'wss://custom.example.test/game';
  await elements.get('joinForm').emit('submit');
  const ws = FakeWebSocket.instances.at(-1);
  assert.equal(ws.url, 'wss://custom.example.test/game');
});
