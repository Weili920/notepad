# notepad

A Windows Notepad replacement with tabs and a session that survives closing the window. The
interface is in English or Traditional Chinese: it follows the top of your Windows preferred
languages, or the one you pick in Settings.

- **One exe, nothing installed.** About 450 KB, using the WebView2 that ships with Windows 11.
- **Notes that are never lost.** Close the window without saving: every tab, saved or not, is
  there next time, the way you left it. Unsaved text is written to disk half a second after you
  stop typing.
- **Reads what Notepad reads.** UTF-8 (with or without BOM), UTF-16, and Big5 or whatever your
  Windows' ANSI code page is, detected on opening; Windows, Unix and old Mac line ends, kept as
  they were when saving. It warns before saving characters an encoding can't hold.
- **Notepad's habits.** F5 for the time and date, `.LOG` files, Ctrl+G, word wrap, zoom, print,
  one window that every opened file joins as a tab.
- **A little more.** Line numbers, a Markdown preview beside the text, Ctrl+Shift+T to bring back
  a closed tab (unsaved text included), and shortcuts you can change.
- **Nothing goes online.** Links in the Markdown preview open in your browser.

## Use

1. Download `notepad.exe` from [Releases](../../releases) and put it where it will stay,
   such as `%LOCALAPPDATA%\Programs\Notepad\`.
2. Run it, or open text files with it: right-click a `.txt` file › Open with › Choose another app ›
   Choose an app on your PC, pick `notepad.exe`, then Always.

Windows SmartScreen may warn about an unknown publisher the first time, because the exe isn't
signed. Click "More info", then "Run anyway".

The settings are under ⚙ at the right of the menu bar. [docs/PLAN.md](docs/PLAN.md) describes
every feature and key.

To uninstall, delete the exe and the `%LOCALAPPDATA%\Notepad` folder (your session and settings).

**Requirements:** Windows 10 or 11 (x64) with the
[Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/).
Windows 11 already has it.

## Build

You need Visual Studio 2022 or later, or just the Build Tools, with the
**Desktop development with C++** workload. Then run:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

The script downloads the WebView2 SDK from nuget.org into `third_party\` the first time, then
builds `out\notepad.exe`. The whole editor is [`src/ui.html`](src/ui.html), embedded in the exe;
[`src/main.cpp`](src/main.cpp) is the window around it and does the file work, with the encodings
in [`src/textio.h`](src/textio.h).

Tests: `node tests/core.test.js` (the editor's logic) and
`powershell -ExecutionPolicy Bypass -File build.ps1 -Test` (encodings). GitHub runs both on every
push.
