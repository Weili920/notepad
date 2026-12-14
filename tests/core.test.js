// Checks the pure functions of src/ui.html: the code between its "core" and "page" marker lines.
// Run: node tests/core.test.js
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const assert = require('assert/strict');

const html = fs.readFileSync(path.join(__dirname, '..', 'src', 'ui.html'), 'utf8');
const from = html.indexOf('// ---------- core (pure: no DOM) ----------');
const to = html.indexOf('// ---------- page ----------');
assert.ok(from > 0 && to > from, 'marker lines not found in src/ui.html');
const ctx = vm.createContext({});
vm.runInContext(html.slice(from, to), ctx);
const get = name => vm.runInContext(name, ctx);
// Arrays made in the context aren't this realm's: compare plain copies.
const plain = v => JSON.parse(JSON.stringify(v));
const same = (actual, expected, msg) => assert.deepEqual(plain(actual), expected, msg);

let failed = 0, passed = 0;
function test(name, fn) {
  try {
    fn();
    passed++;
  } catch (e) {
    failed++;
    console.log(`FAIL ${name}\n  ${e.message.split('\n').join('\n  ')}`);
  }
}

const encodingLabel = get('encodingLabel'), saveEncodings = get('saveEncodings'), reopenEncodings = get('reopenEncodings');
test('encoding labels', () => {
  assert.equal(encodingLabel('utf8', 950), 'UTF-8');
  assert.equal(encodingLabel('utf8bom', 950), '含 BOM 的 UTF-8');
  assert.equal(encodingLabel('cp950', 950), 'ANSI');
  assert.equal(encodingLabel('cp936', 950), '簡體中文 (GBK)');
  assert.equal(encodingLabel('cp1250', 950), '字碼頁 1250');
});
test('save encodings: ANSI last, the tab\'s own added', () => {
  same(saveEncodings(950, 'utf8').map(e => e[0]), ['utf8', 'utf8bom', 'utf16le', 'utf16be', 'cp950']);
  same(saveEncodings(950, 'cp936').map(e => e[0]).slice(-1), ['cp936']);
  assert.ok(!saveEncodings(65001, '').some(e => e[0] === 'cp65001'), 'no ANSI when ANSI is UTF-8');
});
test('reopen encodings name ANSI\'s code page and skip it among the others', () => {
  const list = reopenEncodings(950);
  assert.ok(list.some(([id, label]) => id === 'cp950' && label === 'ANSI：繁體中文 (Big5)'));
  assert.equal(list.filter(([id]) => id === 'cp950').length, 1);
});

const baseName = get('baseName'), dirName = get('dirName'), samePath = get('samePath');
test('paths', () => {
  assert.equal(baseName('C:\\a\\b.txt'), 'b.txt');
  assert.equal(baseName('b.txt'), 'b.txt');
  assert.equal(dirName('C:\\a\\b.txt'), 'C:\\a');
  assert.equal(dirName('b.txt'), '');
  assert.ok(samePath('C:\\A.txt', 'c:\\a.TXT'));
  assert.ok(!samePath('', ''));
});

const untitledName = get('untitledName'), suggestName = get('suggestName');
test('untitled tabs take their first line with text', () => {
  assert.equal(untitledName(''), '未命名');
  assert.equal(untitledName('  \n\n   '), '未命名');
  assert.equal(untitledName('\n  購物清單  \n牛奶'), '購物清單');
  assert.equal(untitledName('x'.repeat(40)), 'x'.repeat(32) + '…');
  assert.equal(untitledName('😀'.repeat(40)), '😀'.repeat(32) + '…', 'cut by characters, not halves of emoji');
});
test('suggested file names', () => {
  assert.equal(suggestName(''), '未命名.txt');
  assert.equal(suggestName('a/b: c?'), 'a b c.txt');
  assert.equal(suggestName('notes...'), 'notes.txt');
  assert.equal(suggestName('x'.repeat(60)), 'x'.repeat(40) + '.txt');
});

const cssString = get('cssString');
test('CSS strings for the printed page header', () => {
  assert.equal(cssString('notes.txt'), '"notes.txt"');
  assert.equal(cssString('a "b" \\c'), '"a \\"b\\" \\\\c"');
  assert.equal(cssString('x\ny\tz'), '"x y z"', 'control characters become spaces');
});

const buildSearch = get('buildSearch'), findNext = get('findNext'), findPrev = get('findPrev');
const allMatches = get('allMatches'), replacementFor = get('replacementFor'), replacePattern = get('replacePattern');
const countReplacements = get('countReplacements'), matchIn = get('matchIn');
const opts = (o = {}) => ({ case: false, word: false, regex: false, ...o });
test('literal search escapes regex characters', () => {
  const re = buildSearch('a.b', opts());
  same(allMatches('a.b axb a.b', re, 100), [[0, 3], [8, 11]]);
  assert.equal(buildSearch('', opts()), null);
  assert.ok(buildSearch('(?<x', opts({ regex: true })).error);
  assert.ok(!buildSearch('(', opts()).error, 'a literal ( is fine');
});
test('match case and whole word', () => {
  assert.equal(allMatches('Cat cat CAT', buildSearch('cat', opts()), 100).length, 3);
  assert.equal(allMatches('Cat cat CAT', buildSearch('cat', opts({ case: true })), 100).length, 1);
  same(allMatches('cat concat cat_x cat.', buildSearch('cat', opts({ word: true })), 100), [[0, 3], [17, 20]]);
  same(allMatches('中文cat中文', buildSearch('cat', opts({ word: true })), 100), [[2, 5]], 'CJK next to a word is a boundary');
});
test('next and previous wrap round', () => {
  const re = buildSearch('ab', opts()), text = 'ab..ab..ab';
  assert.equal(findNext(text, re, 0).index, 0);
  assert.equal(findNext(text, re, 1).index, 4);
  assert.equal(findNext(text, re, 9).index, 0, 'wraps to the start');
  assert.equal(findPrev(text, re, 8).index, 4);
  assert.equal(findPrev(text, re, 0).index, 8, 'wraps to the end');
  assert.equal(findNext('xyz', re, 0), null);
  assert.equal(findPrev('xyz', re, 3), null);
});
test('empty regex matches are skipped, not looped on', () => {
  const re = buildSearch('x*', opts({ regex: true }));
  same(allMatches('ab xx c', re, 100), [[3, 5]]);
  assert.equal(findNext('ab xx c', re, 0).index, 3);
  assert.equal(findPrev('ab xx c', re, 7).index, 3);
  assert.equal(findNext('abc', buildSearch('^', opts({ regex: true })), 0), null);
});
test('allMatches stops at its limit', () => {
  assert.equal(allMatches('aaaaaaaaaa', buildSearch('a', opts()), 4).length, 4);
});
test('matchIn finds a match only where asked', () => {
  const re = buildSearch('b', opts());
  assert.equal(matchIn('abc', re, 1, 2).index, 1);
  assert.equal(matchIn('abc', re, 0, 1), null);
});
test('replacement text: literal $ and regex groups', () => {
  const lit = buildSearch('cat', opts()), text = 'a cat here';
  const m = findNext(text, lit, 0);
  assert.equal(replacementFor(text, lit, m, replacePattern('$1 $&', false)), '$1 $&');
  const re = buildSearch('(\\w+)@(?<host>\\w+)', opts({ regex: true })), t2 = 'mail bob@example now';
  const m2 = findNext(t2, re, 0);
  assert.equal(replacementFor(t2, re, m2, replacePattern('$2/$1 [$<host>] $$', true)), 'example/bob [example] $');
});
test('replacement respects lookbehind context', () => {
  const re = buildSearch('(?<=x)a', opts({ regex: true })), text = 'ya xa';
  const m = findNext(text, re, 0);
  assert.equal(m.index, 4);
  assert.equal(replacementFor(text, re, m, 'B'), 'B');
});
test('replace-all count agrees with String.replace', () => {
  const re = buildSearch('o', opts());
  assert.equal(countReplacements('foo boo', re), 4);
  assert.equal('foo boo'.replace(re, '0'), 'f00 b00');
  const empty = buildSearch('^', opts({ regex: true }));
  assert.equal(countReplacements('a\nb\nc', empty), 3);
  assert.equal('a\nb\nc'.replace(empty, '> '), '> a\n> b\n> c');
});

const lineCol = get('lineCol'), lineCount = get('lineCount'), lineStart = get('lineStart');
test('line and column', () => {
  same(lineCol('', 0), { line: 1, col: 1 });
  same(lineCol('\nabc', 0), { line: 1, col: 1 }, 'a line break at the very start');
  same(lineCol('\nabc', 1), { line: 2, col: 1 });
  same(lineCol('ab\ncd\nef', 7), { line: 3, col: 2 });
  same(lineCol('ab\n', 3), { line: 2, col: 1 });
});
test('line count and line starts', () => {
  assert.equal(lineCount(''), 1);
  assert.equal(lineCount('a\nb\n'), 3);
  assert.equal(lineStart('ab\ncd\nef', 1), 0);
  assert.equal(lineStart('ab\ncd\nef', 3), 6);
  assert.equal(lineStart('ab\ncd\nef', 4), -1);
});

const timeStamp = get('timeStamp'), logEntry = get('logEntry');
test('F5 time and date as a Taiwanese Windows writes them', () => {
  assert.equal(timeStamp(new Date(2026, 11, 4, 15, 5)), '下午 03:05 2026/12/4');
  assert.equal(timeStamp(new Date(2026, 0, 9, 0, 30)), '上午 12:30 2026/1/9');
  assert.equal(timeStamp(new Date(2026, 0, 9, 12, 0)), '下午 12:00 2026/1/9');
});
test('.LOG files get the time added', () => {
  assert.equal(logEntry('.LOG\nfirst', 'T'), '\nT\n');
  assert.equal(logEntry('.LOG\n', 'T'), 'T\n');
  assert.equal(logEntry('.log\n', 'T'), '', 'only upper case, as in Notepad');
  assert.equal(logEntry('hello', 'T'), '');
});

const shortcutOf = get('shortcutOf');
const key = (code, key, mods = {}) => ({ code, key, ctrlKey: false, altKey: false, shiftKey: false, ...mods });
test('shortcut names', () => {
  assert.equal(shortcutOf(key('KeyS', 's', { ctrlKey: true })), 'Ctrl+S');
  assert.equal(shortcutOf(key('KeyS', 'S', { ctrlKey: true, shiftKey: true })), 'Ctrl+Shift+S');
  assert.equal(shortcutOf(key('KeyS', 'ß', { ctrlKey: true, altKey: true })), 'Ctrl+Alt+S', 'by key position, not the character');
  assert.equal(shortcutOf(key('Equal', '=', { ctrlKey: true })), 'Ctrl+Plus');
  assert.equal(shortcutOf(key('NumpadSubtract', '-', { ctrlKey: true })), 'Ctrl+Minus');
  assert.equal(shortcutOf(key('Digit3', '3', { ctrlKey: true })), 'Ctrl+3');
  assert.equal(shortcutOf(key('F3', 'F3', { shiftKey: true })), 'Shift+F3');
  assert.equal(shortcutOf(key('Tab', 'Tab', { ctrlKey: true, shiftKey: true })), 'Ctrl+Shift+Tab');
  assert.equal(shortcutOf(key('Comma', ',', { ctrlKey: true })), 'Ctrl+,');
  assert.equal(shortcutOf(key('Space', ' ', { ctrlKey: true })), 'Ctrl+Space');
  assert.equal(shortcutOf(key('Semicolon', '+', { ctrlKey: true, shiftKey: true })), 'Ctrl+Shift+Plus', 'a + elsewhere is Plus too');
});

const keyProblem = get('keyProblem'), keyLabel = get('keyLabel'), keyMap = get('keyMap');
const withKeys = get('withKeys'), cleanKeys = get('cleanKeys'), DEFAULT_KEYS = get('DEFAULT_KEYS');
test('which keys can be shortcuts', () => {
  for (const k of ['Ctrl+Shift+S', 'F12', 'Shift+F3', 'Alt+Z', 'Ctrl+Alt+F', 'Ctrl+PageDown', 'Ctrl+Tab', 'Ctrl+Shift+3', 'Ctrl+,']) {
    assert.equal(keyProblem(k), '', k);
  }
  for (const k of ['S', 'Shift+S', '5', 'Tab', 'Alt+F4', 'Ctrl+C', 'Ctrl+Z', 'Ctrl+3', 'Alt+F', 'Alt+Shift+E',
    'Ctrl+Space', 'Ctrl+ArrowLeft', 'Ctrl+Shift+End', 'Ctrl+Backspace', 'Ctrl+Enter', 'Ctrl+Escape', '', 'Ctrl+']) {
    assert.ok(keyProblem(k), k);
  }
  for (const keys of Object.values(DEFAULT_KEYS)) for (const k of keys) assert.equal(keyProblem(k), '', `default ${k}`);
});
test('key labels', () => {
  assert.equal(keyLabel('Ctrl+Plus'), 'Ctrl++');
  assert.equal(keyLabel('Ctrl+Minus'), 'Ctrl+-');
  assert.equal(keyLabel('Ctrl+PageDown'), 'Ctrl+PgDn');
  assert.equal(keyLabel('Ctrl+Shift+S'), 'Ctrl+Shift+S');
});
test('key map: defaults, and a changed command wins its keys', () => {
  const d = keyMap({});
  assert.equal(d.byKey['Ctrl+Shift+S'], 'saveAs');
  assert.equal(d.byKey['F12'], 'saveAs');
  same(d.byCmd.newTab, ['Ctrl+N', 'Ctrl+T']);
  const keys = new Set();
  for (const list of Object.values(DEFAULT_KEYS)) for (const k of list) { assert.ok(!keys.has(k), `${k} twice`); keys.add(k); }
  const m = keyMap({ print: ['Ctrl+P', 'Ctrl+S'] });
  assert.equal(m.byKey['Ctrl+S'], 'print');
  same(m.byCmd.save, [], 'save lost Ctrl+S to the changed print');
});
test('giving a command keys moves them from others and drops defaults', () => {
  const a = withKeys({}, 'print', ['Ctrl+P', 'Ctrl+S']);
  same(a, { print: ['Ctrl+P', 'Ctrl+S'], save: [] });
  const b = withKeys(a, 'save', ['Ctrl+S']);
  same(b, {}, 'Ctrl+S back to save: both at their defaults again');
  same(withKeys({}, 'saveAs', ['Ctrl+Shift+S', 'F12']), {}, 'unchanged is not stored');
  same(withKeys({}, 'saveAs', ['Ctrl+Shift+S']), { saveAs: ['Ctrl+Shift+S'] });
  same(withKeys({}, 'reload', ['Ctrl+N', 'Ctrl+T']), { reload: ['Ctrl+N', 'Ctrl+T'], newTab: [] }, 'two keys of one command');
  same(withKeys({}, 'reload', ['Ctrl+T']), { reload: ['Ctrl+T'], newTab: ['Ctrl+N'] });
});
test('saved keys are checked', () => {
  for (const raw of [null, 5, 'x', [], undefined]) same(cleanKeys(raw), {});
  same(cleanKeys({ saveAs: ['F11', 'F11', 'S', 5, 'Ctrl+C'], nope: ['F9'], print: 'Ctrl+P', save: [] }), { saveAs: ['F11'], save: [] });
  same(cleanKeys({ reload: ['F6', 'F7', 'F8', 'F9', 'F10'] }).reload, ['F6', 'F7', 'F8', 'F9']);
});

const loadState = get('loadState'), DEFAULTS = get('DEFAULTS');
test('a missing or damaged state starts fresh', () => {
  for (const raw of ['', '{', 'null', '[]', '42']) {
    const st = loadState(raw);
    same(st.settings, plain(DEFAULTS));
    assert.equal(st.tabs.length, 0);
    assert.equal(st.nextId, 1);
  }
});
test('odd settings fall back one by one', () => {
  const st = loadState(JSON.stringify({ settings: {
    theme: 'pink', font: '  ', size: 500, zoom: 333, tabSize: 3, newEnc: 'latin1', newEol: 'lf', wrap: 'yes', restore: false,
    keys: { saveAs: ['F11', 'Q'], bogus: ['F9'] },
  } }));
  same(st.settings.keys, { saveAs: ['F11'] });
  assert.equal(st.settings.theme, 'system');
  assert.equal(st.settings.font, 'Consolas');
  assert.equal(st.settings.size, 72);
  assert.equal(st.settings.zoom, 330);
  assert.equal(st.settings.tabSize, 4);
  assert.equal(st.settings.newEnc, 'utf8');
  assert.equal(st.settings.newEol, 'lf');
  assert.equal(st.settings.wrap, true);
  assert.equal(st.settings.restore, false);
});
test('saved tabs are checked and next id is past them', () => {
  const st = loadState(JSON.stringify({
    nextId: 2, active: 't7',
    tabs: [
      { id: 't7', path: 'C:\\a.txt', enc: 'cp950', eol: 'lf', stamp: 'x', sel: [1, 2], scroll: [3, 4] },
      { id: 't7', path: 'dup' }, { id: '../x' }, null, { id: 't9', enc: 'bad', eol: '?', sel: [-1, 2], changed: true },
    ],
    recent: ['C:\\a.txt', 5, ''],
  }));
  same(st.tabs.map(t => t.id), ['t7', 't9']);
  assert.equal(st.tabs[0].enc, 'cp950');
  same(st.tabs[0].sel, [1, 2]);
  assert.equal(st.tabs[1].enc, 'utf8');
  assert.equal(st.tabs[1].eol, 'crlf');
  same(st.tabs[1].sel, [0, 0]);
  assert.equal(st.tabs[1].changed, true);
  assert.equal(st.nextId, 10);
  assert.equal(st.active, 't7');
  same(st.recent, ['C:\\a.txt']);
});

console.log(failed ? `${failed} failed, ${passed} passed` : `core: all ${passed} passed`);
process.exit(failed ? 1 : 0);
