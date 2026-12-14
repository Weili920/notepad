# Amber Notepad (琥珀記事本)

A Windows Notepad replacement with tabs and a session that survives closing the window. The
interface is in Traditional Chinese.

- **One exe, nothing installed.** About 390 KB, using the WebView2 that ships with Windows 11.
- **Notes that are never lost.** Close the window without saving: every tab, saved or not, is
  there next time, the way you left it. Unsaved text is written to disk half a second after you
  stop typing.
- **Reads what Notepad reads.** UTF-8 (with or without BOM), UTF-16, and Big5 or whatever your
  Windows' ANSI code page is, detected on opening; Windows, Unix and old Mac line ends, kept as
  they were when saving. It warns before saving characters an encoding can't hold.
- **Notepad's habits.** F5 for the time and date, `.LOG` files, Ctrl+G, word wrap, zoom, print,
  one window that every opened file joins as a tab.
- **Nothing goes online.**

## Use

1. Download `amber-notepad.exe` from [Releases](../../releases) and put it where it will stay,
   such as `%LOCALAPPDATA%\Programs\AmberNotepad\`.
2. Run it, or open text files with it: right-click a `.txt` file › 開啟檔案 › 選擇其他應用程式 ›
   在您的電腦上選擇應用程式, pick `amber-notepad.exe`, then 一律. From then on it is listed as
   琥珀記事本.

Windows SmartScreen may warn about an unknown publisher the first time, because the exe isn't
signed. Click "More info", then "Run anyway".

The settings are under ⚙ at the right of the menu bar. [docs/PLAN.md](docs/PLAN.md) describes
every feature and key.

To uninstall, delete the exe and the `%LOCALAPPDATA%\AmberNotepad` folder (your session and settings).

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
builds `out\amber-notepad.exe`. The whole editor is [`src/ui.html`](src/ui.html), embedded in the exe;
[`src/main.cpp`](src/main.cpp) is the window around it and does the file work, with the encodings
in [`src/textio.h`](src/textio.h).

Tests: `node tests/core.test.js` (the editor's logic) and
`powershell -ExecutionPolicy Bypass -File build.ps1 -Test` (encodings). GitHub runs both on every
push.
