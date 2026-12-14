# Notepad — plan

A replacement for Windows Notepad: open and edit text files in any common encoding, and keep quick
notes that survive closing the app without ever being saved to a file.

## v0.1 (2026-12-14)

### Tabs
- One window with tabs. A file opened from anywhere (the open dialog, Explorer, the command line, a drop) gets a tab, or the tab that already has it comes forward (paths compare without case).
- A file opened while the active tab is untitled and empty takes that tab's place.
- A file's tab is named after the file. An untitled tab is named after its first line with text (up to 32 characters), so notes are easy to tell apart; an empty one is Untitled.
- A dot replaces the close button while a tab has unsaved changes (the × still shows on hover). The window title is `<name> - Notepad`, with `*` in front when there are unsaved changes.
- New tab: Ctrl+N or Ctrl+T, the + button, or a double click on the empty part of the tab bar. New tabs go at the end.
- Close: Ctrl+W / Ctrl+F4, the ×, or a middle click. Unsaved changes ask Save / Don't save / Cancel. Closing the last tab closes the window, as in Notepad.
- Switch: Ctrl+Tab / Ctrl+Shift+Tab, Ctrl+PgDn / Ctrl+PgUp, Ctrl+1–8 (Ctrl+9: the last tab). Drag a tab to move it; the wheel scrolls the tab bar when tabs overflow.
- **Reopen a closed tab** (Ctrl+Shift+T, File or the tab menu): the last one closed comes back where it was, as it was: its text with any unsaved changes (also ones answered Don't save), still unsaved; the cursor, the scroll position, the preview. A file closed without changes is read again. Repeating goes further back, up to 20 tabs; the list lasts until the window closes. If the file is open again meanwhile, its tab comes forward instead. Empty untitled tabs and tabs replaced by an opened file aren't kept.
- Right-click a tab: close it, close the others, close those to its right, reopen a closed tab, copy its path, open its folder in Explorer (with the file selected), reload it.

### Files
- **Encodings** (detected on opening, in this order): a byte order mark (UTF-8, UTF-16 LE/BE); UTF-16 without one when every other byte of the start is zero; UTF-8 when the bytes are valid UTF-8 (plain ASCII included); otherwise the ANSI code page (Big5 on a Taiwanese Windows). The open dialog's Encoding box can force one instead of Auto-detect.
- The status bar's encoding opens a menu: Save with (UTF-8, UTF-8 with BOM, UTF-16 LE, UTF-16 BE, ANSI, and the file's own if it's another code page), and Reopen with encoding (those plus Big5, GBK, GB18030, Shift-JIS, Korean, Windows-1252). Choosing an encoding to save in marks the tab changed.
- **Saving in an encoding that can't hold every character** (ANSI and other code pages) asks first: Save as UTF-8 / Save anyway (each such character becomes one `?`, an emoji too) / Cancel. Unmappable characters are never written as a look-alike.
- **Line ends**: the editor works with `\n`. On opening, the kind the file uses most is kept for saving (CRLF, LF or CR; a tie goes to CRLF); a file that mixes them says so and is saved with that one kind. A file with no line end uses the default for new files. The status bar's line ends open a menu to change it (marks the tab changed).
- **New files** use the encoding and line ends set in Settings (default UTF-8, CRLF).
- **Save** (Ctrl+S) writes over the file in place, so it keeps its attributes, permissions and links. An untitled tab asks where, suggesting its first line as the name. **Save as** (Ctrl+Shift+S) asks always, with the Encoding box. **Save all** (Ctrl+Alt+S) saves every tab with changes, asking for untitled ones; cancelling one stops it.
- A save that fails (read-only file, no permission) says why, with Save as… to save elsewhere. The tab keeps its changes.
- **Big files**: over 50 MB asks before opening; over 256 MB is refused. Over 4 million characters a tab keeps no copy of its saved text, so it counts as changed after any edit, even one undone; "replace all" there can't be undone.
- **.LOG**: a file whose text starts with `.LOG` (upper case) gets a line with the time and date added at its end each time it is opened, with the cursor there, as in Notepad. Not when a session brings it back.
- **Recent files**: File › Recent files lists the last 15 opened or saved, with their folder; Clear list empties it. One that is gone is dropped from the list when chosen. Opened and saved files also go into Windows' recent items (the taskbar jump list).
- **Changed elsewhere**: when the window comes to the front, each tab's file is checked (its last write time and size). A tab without unsaved changes reloads quietly and says so. One with changes shows a bar: Reload / Keep my version. A file that is gone shows a bar (Save / Save as…), and the tab is marked changed so its text isn't lost.
- Reload (File menu, tab menu) reads the file again, asking first if that loses changes.
- **Command line**: `notepad.exe [file ...]` opens each file. A path that doesn't exist opens an empty tab for it; saving creates it. Arguments starting with `/` (Notepad's switches) are ignored.
- **One window**: a second launch passes its files (or, with none, a request for a new tab) to the running window, brings it forward and exits.
- **Drop** files on the window to open them.

### Session (Settings › Continue where I left off, on by default)
- Closing the window asks nothing. Every tab comes back next time: files are read again (in the encoding they had), and tabs with unsaved changes come back with those changes, still unsaved, along with the active tab, each tab's selection and scroll position.
- Unsaved text is written to `buffers\<tab id>.txt` half a second after typing stops, so a crash or a power cut loses at most that.
- A restored tab whose file changed on disk meanwhile shows the Reload / Keep my version bar. A restored file that is gone: a tab without changes is dropped with a note, one with changes shows the "gone" bar.
- With the option off: closing the window asks about each tab with unsaved changes, and the next start begins with one empty tab.
- After a restart for Windows updates the app reopens on its own (RegisterApplicationRestart).

### Editing
- The text box is the browser's: undo/redo (Ctrl+Z, Ctrl+Y), the IME, the right-click menu (with spelling suggestions when spell check is on). Each tab has its own undo history.
- Tab inserts a tab character. Edit › Cut/Copy/Paste/Delete/Select all act on the text, through the Windows clipboard (CRLF line ends on the way out).
- **F5** inserts the time and date as Windows writes them in the UI language: `3:25 PM 12/4/2026` (English), `下午 03:25 2026/12/4` (Traditional Chinese). `.LOG` uses the same.
- **Go to line** (Ctrl+G): a line number between 1 and the last line; anything else says what's wrong.
- **Print** (Ctrl+P): Edge's print dialog with the tab's text only, in the editor's font at 10.5 pt, wrapped; the page header carries the tab's name and the footer the page number (`1 / 3`). Edge's own header and footer (date, page address) don't show.

### Find and replace
- Ctrl+F opens the find box at the top right, with the selection in it when it is one line of up to 200 characters. Ctrl+H opens it with the replace row. The chevron on its left toggles the replace row.
- Finds as you type (not while the IME is composing), from where the selection starts. Enter / F3 next, Shift+Enter / Shift+F3 previous; both wrap round. F3 with the box closed repeats the last search, or opens the box.
- Options: Match case (Aa), Match whole word (ab: letters, digits and `_` count as word characters, so CJK text next to a word is a boundary), Use regular expressions (.*, JavaScript syntax, multiline: `^`/`$` match at line ends; `\n` matches a line break). A bad pattern turns the box red.
- Every match is highlighted behind the text and the current one more strongly; the box shows `3/12` (or `12 matches` when the selection isn't a match, No results, up to 20,000+). Highlighting is skipped above 3 million characters; finding still works.
- Replace replaces the selected match and moves to the next; Replace all replaces all as one undoable edit and says how many. In regex mode the replacement takes `$1`, `$<name>`, `$&`, `$$`; otherwise `$` is literal. Enter in the replace box = Replace, Ctrl+Alt+Enter = Replace all.
- Esc closes the box and returns to the text with the match selected.

### View
- **Zoom**: Ctrl+wheel, Ctrl+plus / Ctrl+minus (10% steps, 10–500%), Ctrl+0 back to 100%; clicking the zoom in the status bar also resets it. One zoom for all tabs.
- **Word wrap**: Alt+Z or View › Word wrap (on by default). Off, long lines scroll sideways.
- **Line numbers**: View › Line numbers or Settings (off by default). A wrapped line has its number on its first row only; the cursor's line number stands out. The wheel over the numbers scrolls the text. In a text over 500,000 characters they catch up when typing pauses.
- **Status bar** (View › Status bar): line and column of the cursor; the character count, or with a selection how many are selected of how many; zoom; line ends; encoding.
- **Theme**: Use system setting (default), Light, Dark. The title bar follows (its color matches the tab bar on Windows 11).
- **Font**: any installed font family, Regular/Bold/Italic/Bold italic, 8–72 pt (default Consolas 11 pt). Chinese text falls back to Microsoft JhengHei.

### Markdown preview
- Alt+P, View › Markdown preview, or the button left of ⚙ (shown for `.md`, `.markdown`, `.mdown`, `.mkd`, `.mkdn` files, and wherever the preview is on) opens the preview beside the text, each half of the width; again closes it. It works on any tab; each tab keeps its own, in the session too.
- It follows the text as it is typed (a moment after typing stops). Scrolling either side scrolls the other to the same place: the side last scrolled, clicked or typed in leads. Text and size follow the editor's zoom and font size; Ctrl+wheel zooms there too.
- What it shows: headings, paragraphs, emphasis, code (inline, fenced, indented), quotes, lists (nested, numbered, task lists with their boxes), tables with alignment, rules, links (inline, reference, `<…>`, bare `http://`/`www.`), ~~strikethrough~~, hard line breaks. HTML in the text shows as text, except comments (hidden) and a few plain inline tags (`<b>`, `<kbd>`, `<sub>`, `<br>`…).
- Images show only when they are in the text (`data:image/…`); others are a box with their alt text and, on hover, their address: the app reads no other files for it and doesn't go online.
- Links: `#heading` scrolls the preview to it; `http(s):` and `mailto:` open in the default browser or mail app; anything else is a file relative to this one, opened in a tab. `javascript:` and other kinds aren't links.
- Over 1,000,000 characters it says so instead of drawing.

### Settings (⚙ at the right of the menu bar, or View › Settings…/Font…)
- Changes apply as they are made and are kept: theme; language; font, style and size with a preview; word wrap; line numbers; spell check (off by default); tab width 2/4/8 (default 4); the encoding and line ends of new files; Continue where I left off; shortcuts (below). The version is at the bottom.

### Keys
The defaults below. Those in the first part of the table can be changed in Settings › Keyboard shortcuts, which also offers commands with no default key (Reload, Exit, Line numbers, Status bar, Settings…):
- Each command lists its keys; × removes one, + records a new one (up to 4), ↺ (shown on changed commands) goes back to its defaults; Reset all resets them all.
- Recording takes the next key pressed. It needs Ctrl or Alt, except F1–F24. Refused, with the reason, and still recording: plain or Shift+ typing keys, the fixed keys below, Alt+F4, Ctrl+Space (the IME's), and arrows, Home/End, Backspace/Delete, Insert, Enter, Esc, Space with any modifier. Esc stops recording.
- A key another command has asks Use it here / Cancel; taking it removes it from that command.
- Keys the IME or another program takes first (e.g. Ctrl+, or AMD Software's Ctrl+Shift+S) never reach the page, so recording shows nothing for them; the dialog says so.
- Only changed commands are kept (`settings.keys`, each with its whole list), so the others follow the defaults when those change. Menus and button tooltips show each command's first key.

| Keys | Does |
|---|---|
| Ctrl+N, Ctrl+T | New tab |
| Ctrl+O | Open |
| Ctrl+S / Ctrl+Shift+S, F12 / Ctrl+Alt+S | Save / Save as / Save all |
| Ctrl+P | Print |
| Ctrl+W, Ctrl+F4 | Close tab |
| Ctrl+Shift+T | Reopen a closed tab |
| Ctrl+Tab, Ctrl+Shift+Tab, Ctrl+PgDn, Ctrl+PgUp | Next / previous tab |
| Ctrl+F / Ctrl+H | Find / Replace |
| F3 / Shift+F3 | Next / previous match |
| Ctrl+G | Go to line |
| F5 | Time and date |
| Ctrl+plus, Ctrl+minus, Ctrl+0 | Zoom |
| Alt+Z | Word wrap |
| Alt+P | Markdown preview |
| **Fixed** | |
| Ctrl+Z, Ctrl+Y (Ctrl+Shift+Z), Ctrl+X, Ctrl+C, Ctrl+V (Ctrl+Shift+V), Ctrl+A | Undo, redo, cut, copy, paste, select all |
| Ctrl+1–8, Ctrl+9 | Go to that tab, the last tab |
| Ctrl+wheel | Zoom |
| Alt+F / Alt+E / Alt+V | Open the File / Edit / View menu (then arrows, Enter, Esc) |

Ctrl+, is not a default: the Bopomofo IME takes it for a full-width comma. F12 is there for Save as because AMD Software takes Ctrl+Shift+S on its own. The preview is Alt+P (as Explorer's preview pane), not VS Code's Ctrl+Shift+V, which pastes here.

## v0.2 (2026-12-14)

### Language
- English or Traditional Chinese (繁體中文): everything the app says, the page's words and the app's own (open and save dialogs, errors, the big-file question). Settings › Language: Use system setting (default), English, 繁體中文. A change applies at once, the settings dialog included.
- Use system setting takes the top of Windows' preferred languages (Settings › Time & language › Language & region), not the display language, which can be English with Chinese preferred: Traditional Chinese for zh-Hant, zh-TW, zh-HK, zh-MO; English for anything else, Simplified Chinese too. Without that list, the display language.
- Windows' error messages come in the UI language when Windows has it installed, else in Windows' own.
- The app remembers the setting in `window.bin` too, so its words are right before the page loads (a file opened at start that is too big, say).
- The exe's name (Task Manager, Explorer's "Open with") is always Notepad.

### App shell
- Browser behavior is off: no browser shortcuts (F5, Ctrl+F… go to the page), no DevTools, no page zoom or pinch zoom, no swipe navigation, no autofill. Nothing may navigate away from the page once loaded (a stray drop would otherwise replace it). Right-click opens a menu only in text fields.
- If the page's process dies, the page is loaded again and comes back from the saved session.
- The first launch opens the window centered at 980×680 CSS px; later launches where it was closed (maximized too). Minimum 460×300. Windows 11 style overlay scrollbars.
- Nothing goes online. A web link clicked in the Markdown preview opens in the default browser.
- Data in `%LOCALAPPDATA%\Notepad`: `state.json` (settings, recent files, the tabs and which have the preview on), `buffers\` (unsaved text), `window.bin` (window place, the title bar's colors and the language setting, so the next start opens in them), and WebView2's own folder `EBWebView\`.
- The page talks to the app in strings: a verb, then its fields on separate lines (the last may span lines). Those with an answer carry a request number, and the answer is JSON `{ re: <number>, ... }`.
  - `ready`; `state\n<json>`; `buffer\n<id>\n<text>`; `drop-buffer\n<id>`; `open`; `read\n<req>\n<path>\n<encoding|auto>`; `save\n<req>\n<path>\n<suggested name>\n<encoding>\n<eol>\n<flags: as, force>\n<text>`; `stat\n<req>\n<path>\n<path>...`; `fonts\n<req>`; `copy\n<text>`; `paste\n<req>`; `title\n<text>`; `lang\n<auto|en|zh-TW>`; `theme\n<dark|light>\n#rrggbb`; `reveal\n<path>`; `link\n<http(s) or mailto URL>`; `drop` (with the dropped File objects); `quit`.
  - From the app: `{type: 'init', version, acp, winLang, state, buffers, files, newTab}` (`winLang`: `en` or `zh-TW`, Windows' choice), `{type: 'file', path, text, enc, eol, stamp}` (or `missing`, `cancelled`, `error`), `{type: 'new-tab'}`, `{type: 'close'}`, `{type: 'activate'}`.
