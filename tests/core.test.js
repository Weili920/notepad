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

// The words: English unless a test says otherwise (inLang puts it back).
const WORDS = get('WORDS'), LANGS = get('LANGS'), setLanguage = get('setLanguage'), tr = get('tr');
function inLang(lang, fn) {
  setLanguage(lang);
  try { fn(); } finally { setLanguage('en'); }
}
test('every language has the words English has, of the same kind', () => {
  const shape = v => typeof v === 'object' ? Object.fromEntries(Object.entries(v).map(([k, x]) => [k, shape(x)])) : typeof v;
  for (const lang of Object.keys(WORDS)) same(shape(WORDS[lang]), shape(WORDS.en), lang);
  same(Object.keys(LANGS), Object.keys(WORDS));
});
test('words with something in them', () => {
  assert.equal(tr('chars', '1', 1), '1 character');
  assert.equal(tr('chars', '1,234', 1234), '1,234 characters');
  assert.equal(tr('notFound', 'cat'), 'Couldn\'t find "cat"');
  inLang('zh-TW', () => assert.equal(tr('notFound', 'cat'), '找不到「cat」'));
});
test('an unknown language is English', () => {
  inLang('fr', () => assert.equal(tr('untitled'), 'Untitled'));
  inLang('constructor', () => assert.equal(tr('untitled'), 'Untitled'));
});

const encodingLabel = get('encodingLabel'), saveEncodings = get('saveEncodings'), reopenEncodings = get('reopenEncodings');
test('encoding labels', () => {
  assert.equal(encodingLabel('utf8', 950), 'UTF-8');
  assert.equal(encodingLabel('utf8bom', 950), 'UTF-8 with BOM');
  assert.equal(encodingLabel('cp950', 950), 'ANSI');
  assert.equal(encodingLabel('cp936', 950), 'Simplified Chinese (GBK)');
  assert.equal(encodingLabel('cp1250', 950), 'Code page 1250');
  inLang('zh-TW', () => {
    assert.equal(encodingLabel('utf8bom', 950), '含 BOM 的 UTF-8');
    assert.equal(encodingLabel('cp936', 950), '簡體中文 (GBK)');
    assert.equal(encodingLabel('cp1250', 950), '字碼頁 1250');
  });
});
test('save encodings: ANSI last, the tab\'s own added', () => {
  same(saveEncodings(950, 'utf8').map(e => e[0]), ['utf8', 'utf8bom', 'utf16le', 'utf16be', 'cp950']);
  same(saveEncodings(950, 'cp936').map(e => e[0]).slice(-1), ['cp936']);
  assert.ok(!saveEncodings(65001, '').some(e => e[0] === 'cp65001'), 'no ANSI when ANSI is UTF-8');
});
test('reopen encodings name ANSI\'s code page and skip it among the others', () => {
  const list = reopenEncodings(950);
  assert.ok(list.some(([id, label]) => id === 'cp950' && label === 'ANSI: Traditional Chinese (Big5)'));
  inLang('zh-TW', () => assert.ok(reopenEncodings(950).some(([id, label]) => id === 'cp950' && label === 'ANSI：繁體中文 (Big5)')));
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
  assert.equal(untitledName(''), 'Untitled');
  assert.equal(untitledName('  \n\n   '), 'Untitled');
  inLang('zh-TW', () => assert.equal(untitledName(''), '未命名'));
  assert.equal(untitledName('\n  購物清單  \n牛奶'), '購物清單');
  assert.equal(untitledName('x'.repeat(40)), 'x'.repeat(32) + '…');
  assert.equal(untitledName('😀'.repeat(40)), '😀'.repeat(32) + '…', 'cut by characters, not halves of emoji');
});
test('suggested file names', () => {
  assert.equal(suggestName(''), 'Untitled.txt');
  inLang('zh-TW', () => assert.equal(suggestName(''), '未命名.txt'));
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
test('F5 time and date as an American Windows writes them', () => {
  assert.equal(timeStamp(new Date(2026, 11, 4, 15, 5)), '3:05 PM 12/4/2026');
  assert.equal(timeStamp(new Date(2026, 0, 9, 0, 30)), '12:30 AM 1/9/2026');
  assert.equal(timeStamp(new Date(2026, 0, 9, 12, 0)), '12:00 PM 1/9/2026');
});
test('F5 time and date as a Taiwanese Windows writes them', () => inLang('zh-TW', () => {
  assert.equal(timeStamp(new Date(2026, 11, 4, 15, 5)), '下午 03:05 2026/12/4');
  assert.equal(timeStamp(new Date(2026, 0, 9, 0, 30)), '上午 12:30 2026/1/9');
  assert.equal(timeStamp(new Date(2026, 0, 9, 12, 0)), '下午 12:00 2026/1/9');
}));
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
  assert.equal(keyProblem('Ctrl+Z'), 'Reserved for Undo');
  inLang('zh-TW', () => assert.equal(keyProblem('Ctrl+Z'), '固定用來復原'));
});
test('every command with keys has a name', () => {
  for (const id of [...Object.keys(DEFAULT_KEYS), ...Object.values(get('FIXED_KEYS'))]) assert.ok(WORDS.en.cmd[id], id);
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
    keys: { saveAs: ['F11', 'Q'], bogus: ['F9'] }, lang: 'constructor',
  } }));
  same(st.settings.keys, { saveAs: ['F11'] });
  assert.equal(st.settings.theme, 'system');
  assert.equal(st.settings.lang, 'auto');
  assert.equal(loadState(JSON.stringify({ settings: { lang: 'zh-TW' } })).settings.lang, 'zh-TW');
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

test('saved tabs keep their preview', () => {
  const st = loadState(JSON.stringify({ tabs: [{ id: 't1', preview: true }, { id: 't2', preview: 'yes' }] }));
  same(st.tabs.map(t => t.preview), [true, false]);
  assert.equal(loadState('').settings.lineNumbers, false);
});

const lineStarts = get('lineStarts'), lineIndex = get('lineIndex');
test('line starts and the line a position is on', () => {
  same(lineStarts(''), [0]);
  same(lineStarts('a\n\nbc\n'), [0, 2, 3, 6]);
  const s = lineStarts('a\n\nbc\n');
  same([0, 1, 2, 3, 4, 5, 6].map(p => lineIndex(s, p)), [0, 0, 1, 2, 2, 2, 3]);
});

const mapScroll = get('mapScroll');
test('scroll mapping goes in proportion between points, and stops at the ends', () => {
  const pts = [[0, 0], [10, 100], [20, 400]];
  assert.equal(mapScroll(pts, 5), 50);
  assert.equal(mapScroll(pts, 15), 250);
  assert.equal(mapScroll(pts, -3), 0);
  assert.equal(mapScroll(pts, 99), 400);
  assert.equal(mapScroll([[3, 7], [3, 9]], 3), 7);
  assert.equal(mapScroll([], 3), 0);
});

const resolvePath = get('resolvePath'), isMarkdown = get('isMarkdown');
test('links resolve from the file\'s folder', () => {
  assert.equal(resolvePath('C:\\a\\b', 'c.md'), 'C:\\a\\b\\c.md');
  assert.equal(resolvePath('C:\\a\\b', './docs/PLAN.md'), 'C:\\a\\b\\docs\\PLAN.md');
  assert.equal(resolvePath('C:\\a\\b', '../../../x.md'), 'C:\\x.md');
  assert.equal(resolvePath('C:\\a', 'D:/y.md'), 'D:\\y.md');
  assert.equal(resolvePath('\\\\srv\\share\\d', '../e.md'), '\\\\srv\\share\\e.md');
  assert.ok(isMarkdown('C:\\x\\README.md') && isMarkdown('a.MARKDOWN') && !isMarkdown('a.txt') && !isMarkdown(''));
});

const md = get('renderMarkdown');
// The HTML without the data-line attributes, for the tests that aren't about them.
const mdh = text => md(text).replace(/ data-line="\d+"/g, '');
test('markdown blocks', () => {
  assert.equal(mdh('# Title #\n\nText'), '<h1 id="md-title">Title</h1><p>Text</p>');
  assert.equal(mdh('Big\n===\nSmall\n---'), '<h1 id="md-big">Big</h1><h2 id="md-small">Small</h2>');
  assert.equal(mdh('#tag'), '<p>#tag</p>');
  assert.equal(mdh('a\nb\n\nc'), '<p>a\nb</p><p>c</p>');
  assert.equal(mdh('***'), '<hr>');
  assert.equal(mdh('> q\nlazy\n\nafter'), '<blockquote><p>q\nlazy</p></blockquote><p>after</p>');
  assert.equal(mdh('```js\nx < 1\n\n```'), '<pre><code class="language-js">x &lt; 1\n</code></pre>');
  assert.equal(mdh('~~~\nunclosed'), '<pre><code>unclosed</code></pre>');
  assert.equal(mdh('    code\n\n    more\n\ntext'), '<pre><code>code\n\nmore</code></pre><p>text</p>');
  assert.equal(mdh('<!-- note -->\ntext'), '<p>text</p>');
});
test('markdown lists', () => {
  assert.equal(mdh('- a\n- b\n  - c\n- d'), '<ul><li>a</li><li>b<ul><li>c</li></ul></li><li>d</li></ul>');
  assert.equal(mdh('1. a\n\n2. b'), '<ol><li><p>a</p></li><li><p>b</p></li></ol>');
  assert.equal(mdh('3) a\n4) b'), '<ol start="3"><li>a</li><li>b</li></ol>');
  assert.equal(mdh('- a\n+ b'), '<ul><li>a</li></ul><ul><li>b</li></ul>');
  assert.equal(mdh('- [x] done\n- [ ] todo'),
    '<ul><li class="task"><input type="checkbox" disabled checked>done</li><li class="task"><input type="checkbox" disabled>todo</li></ul>');
  assert.equal(mdh('- a\nlazy'), '<ul><li>a\nlazy</li></ul>');
  assert.equal(mdh('text\n- item'), '<p>text</p><ul><li>item</li></ul>');
  assert.equal(mdh('* * *'), '<hr>');
});
test('markdown tables', () => {
  assert.equal(mdh('| a | b |\n|:--|--:|\n| 1 | x \\| y |'),
    '<table><thead><tr><th style="text-align:left">a</th><th style="text-align:right">b</th></tr></thead>' +
    '<tbody><tr><td style="text-align:left">1</td><td style="text-align:right">x | y</td></tr></tbody></table>');
  assert.equal(mdh('a | b\n---'), '<h2 id="md-a--b">a | b</h2>');
});
test('markdown inline', () => {
  assert.equal(mdh('*em* **strong** ***both*** ~~del~~ `a<b`'),
    '<p><em>em</em> <strong>strong</strong> <em><strong>both</strong></em> <del>del</del> <code>a&lt;b</code></p>');
  assert.equal(mdh('snake_case_word and 2 * 3 * 4'), '<p>snake_case_word and 2 * 3 * 4</p>');
  assert.equal(mdh('``a ` b``'), '<p><code>a ` b</code></p>');
  assert.equal(mdh('\\*not\\* <b>b</b> <script>x</script> &copy; & <'), '<p>*not* <b>b</b> &lt;script&gt;x&lt;/script&gt; &copy; &amp; &lt;</p>');
  assert.equal(mdh('a  \nb\\\nc'), '<p>a<br>\nb<br>\nc</p>');
});
test('markdown links and images', () => {
  assert.equal(mdh('[x](https://a.b/c_(d) "T")'), '<p><a href="https://a.b/c_(d)" title="T">x</a></p>');
  assert.equal(mdh('[x][r] [r]\n\n[r]: <docs/a b.md> \'T\''),
    '<p><a href="docs/a b.md" title="T">x</a> <a href="docs/a b.md" title="T">r</a></p>');
  assert.equal(mdh('[x][missing]'), '<p>[x][missing]</p>');
  assert.equal(mdh('[bad](javascript:alert(1)) <file:///c:/x>'), '<p>bad file:///c:/x</p>');
  assert.equal(mdh('see (http://a.b/c) or www.x.y.'),
    '<p>see (<a href="http://a.b/c" title="http://a.b/c">http://a.b/c</a>) or <a href="http://www.x.y" title="http://www.x.y">www.x.y</a>.</p>');
  assert.equal(mdh('<https://a.b> <me@x.y>'),
    '<p><a href="https://a.b" title="https://a.b">https://a.b</a> <a href="mailto:me@x.y" title="mailto:me@x.y">me@x.y</a></p>');
  assert.match(mdh('![pic](a.png)'), /class="md-img" title="a.png">.*pic<\/span>/);
  assert.match(mdh('![p](data:image/png;base64,AAA)'), /<img src="data:image\/png;base64,AAA" alt="p">/);
  assert.equal(mdh('[![b](x.svg)](https://a.b)').includes('<a href="https://a.b"'), true);
});
test('markdown heading ids are unique and kept apart from the page\'s', () => {
  assert.equal(mdh('# A b\n# A b\n# 中文 標題!'), '<h1 id="md-a-b">A b</h1><h1 id="md-a-b-1">A b</h1><h1 id="md-中文-標題">中文 標題!</h1>');
});
test('markdown blocks know their lines', () => {
  assert.equal(md('# T\n\npara\ngraph\n\n- a\n\n  b\n- c'),
    '<h1 data-line="0" id="md-t">T</h1><p data-line="2">para\ngraph</p>' +
    '<ul data-line="5"><li data-line="5"><p data-line="5">a</p><p data-line="7">b</p></li><li data-line="8"><p data-line="8">c</p></li></ul>');
  assert.ok(!md('\uE0000\uE001').includes('\uE000'), 'placeholders in the text can\'t pull in held pieces');
});

console.log(failed ? `${failed} failed, ${passed} passed` : `core: all ${passed} passed`);
process.exit(failed ? 1 : 0);
