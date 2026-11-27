import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import test from 'node:test';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../worker/public/webapp');
const css = await readFile(path.join(root, 'style.css'), 'utf8');
const html = await readFile(path.join(root, 'index.html'), 'utf8');

function rules(selector) {
  const escaped = selector.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
  return [...css.matchAll(new RegExp(`${escaped}\\s*\\{([^}]*)\\}`, 'g'))].map(match => match[1]);
}

function hasRule(selector, pattern) {
  const matches = rules(selector);
  assert.ok(matches.length, `missing CSS rule ${selector}`);
  assert.ok(matches.some(body => pattern.test(body)), `no ${selector} rule matches ${pattern}`);
}

test('manual address is a full-width inline card below the Global and Private row', () => {
  const choiceGrid = html.indexOf('class="connection-choice-grid"');
  const manual = html.indexOf('class="entry-option manual-option"');
  const discovery = html.indexOf('class="room-discovery"');
  assert.ok(choiceGrid >= 0 && manual > choiceGrid && discovery > manual);
  assert.match(html.slice(manual, discovery), /id="joinForm" class="manual-form"/);
  assert.doesNotMatch(html.slice(manual, discovery), /<details|<summary/);
  hasRule('.manual-option', /width\s*:\s*100%/);
  hasRule('.manual-option', /position\s*:\s*static/);
});

test('manual form flows in document order without floating over the room list', () => {
  hasRule('.manual-form', /position\s*:\s*static/);
  assert.ok(rules('.manual-form').every(body => !/position\s*:\s*absolute|position\s*:\s*fixed/.test(body)));
  hasRule('.manual-form', /grid-template-areas\s*:/);
  assert.doesNotMatch(css, /v0\.4\.7: keep manual server entry as a compact anchored popover/);
});
