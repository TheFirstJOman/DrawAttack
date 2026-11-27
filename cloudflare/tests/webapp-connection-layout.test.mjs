import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import test from 'node:test';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../worker/public/webapp');
const html = await readFile(path.join(root, 'index.html'), 'utf8');
const css = await readFile(path.join(root, 'style.css'), 'utf8');
const client = await readFile(path.join(root, 'client.js'), 'utf8');

function rules(selector) {
  const escaped = selector.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
  return [...css.matchAll(new RegExp(`${escaped}\\s*\\{([^}]*)\\}`, 'g'))].map(match => match[1]);
}

function hasRule(selector, pattern) {
  const matches = rules(selector);
  assert.ok(matches.length, `missing CSS rule ${selector}`);
  assert.ok(matches.some(body => pattern.test(body)), `no ${selector} rule matches ${pattern}`);
}

test('Global and private choices occupy the same first-row grid', () => {
  const gridStart = html.indexOf('<div class="connection-choice-grid"');
  const gridEnd = html.indexOf('</div>', html.indexOf('<form id="privateJoinForm"', gridStart));
  assert.ok(gridStart >= 0 && gridEnd > gridStart, 'connection choice grid is present');
  const grid = html.slice(gridStart, html.indexOf('</div>', gridEnd + 6));
  assert.match(grid, /class="entry-option global-option"[\s\S]*?id="playerName"[\s\S]*?id="joinGlobalButton"/);
  assert.match(grid, /<form id="privateJoinForm" class="entry-option code-option">/);
  hasRule('.connection-choice-grid', /grid-template-columns\s*:\s*repeat\(2\s*,\s*minmax\(0\s*,\s*1fr\)\)/);
});

test('Manual server entry is a full-width third card in normal document flow', () => {
  const gridEnd = html.indexOf('</div>', html.indexOf('<div class="connection-choice-grid"'));
  const manualStart = html.indexOf('<section class="entry-option manual-option"', gridEnd);
  const manualEnd = html.indexOf('</section>', manualStart);
  const discovery = html.indexOf('<section class="room-discovery"', manualEnd);
  assert.ok(manualStart > gridEnd && manualEnd > manualStart && discovery > manualEnd);
  assert.match(html.slice(manualStart, manualEnd), /id="joinForm" class="manual-form"[\s\S]*?id="socketUrl"[\s\S]*?id="joinButtonLabel"/);
  assert.doesNotMatch(html.slice(manualStart, manualEnd), /<details|<summary/);
  hasRule('.manual-option', /width\s*:\s*100%/);
  hasRule('.manual-option', /position\s*:\s*static/);
  hasRule('.manual-form', /position\s*:\s*static/);
  assert.ok(rules('.manual-form').every(body => !/position\s*:\s*absolute|position\s*:\s*fixed/.test(body)));
  hasRule('.manual-form', /grid-template-areas\s*:/);
});

test('The stacked first row remains usable on narrow screens', () => {
  assert.match(css, /@media\s*\(max-width\s*:\s*560px\)[\s\S]*?\.connection-choice-grid\s*\{\s*grid-template-columns\s*:\s*1fr/);
  assert.match(css, /@media\s*\(max-width\s*:\s*560px\)[\s\S]*?\.manual-form\s*\{[^}]*grid-template-areas\s*:\s*"field"\s*"action"\s*"help"/);
});

test('All connection IDs and JavaScript event hooks are retained', () => {
  for (const id of ['playerName','joinGlobalButton','privateJoinForm','privateRoomCode','joinForm','socketUrl','joinButtonLabel','joinError','publicRoomList','refreshRoomsButton','createRoomForm']) {
    assert.match(html, new RegExp(`\\bid="${id}"`), `missing ${id}`);
  }
  for (const hook of ['joinGlobalButton','privateJoinForm','joinForm','socketUrl','joinButtonLabel']) {
    assert.ok(client.includes(`$("${hook}")`), `client.js no longer binds ${hook}`);
  }
});

test('No old floating-manual-popover styles remain', () => {
  assert.doesNotMatch(css, /v0\.4\.7: keep manual server entry as a compact anchored popover/);
  assert.doesNotMatch(css, /\.manual-form\s*\{[^}]*position\s*:\s*absolute/s);
});
