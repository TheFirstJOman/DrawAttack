import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import test from 'node:test';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../worker/public/webapp');
const html = await readFile(path.join(root, 'index.html'), 'utf8');
const css = await readFile(path.join(root, 'style.css'), 'utf8');

function lastRule(selector) {
  const escaped = selector.replaceAll('.', '\\.');
  const matches = [...css.matchAll(new RegExp(`${escaped}\\s*\\{([^}]*)\\}`, 'g'))];
  assert.ok(matches.length, `missing CSS rule ${selector}`);
  return matches.at(-1)[1];
}

test('Private room code entry is a single full-width column', () => {
  const entry = lastRule('.code-option .code-entry');
  assert.match(entry, /grid-template-columns\s*:\s*minmax\(0\s*,\s*1fr\)/);
  assert.match(entry, /margin-top\s*:\s*14px/);
});

test('Private room code input spans the whole card', () => {
  const input = lastRule('.code-option .code-entry input');
  assert.match(input, /width\s*:\s*100%/);
  assert.match(input, /min-height\s*:\s*54px/);
});

test('Join button is a full-width row beneath the code input', () => {
  const button = lastRule('.code-option .room-action');
  assert.match(button, /display\s*:\s*block/);
  assert.match(button, /width\s*:\s*100%/);
  assert.match(button, /min-width\s*:\s*0/);
  const start = html.indexOf('<form id="privateJoinForm"');
  const form = html.slice(start, html.indexOf('</form>', start) + 7);
  assert.match(form, /<input id="privateRoomCode"/);
  assert.match(form, /<button class="room-action" type="submit">JOIN/);
});
