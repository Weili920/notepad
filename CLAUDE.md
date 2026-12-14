# 記事本

取代 Windows 記事本：C++ Win32 視窗 + WebView2，介面寫在 HTML，架構照 `e:\Projects\Interest-Calculator`。分頁、可開檔也可隨手記（未存內容關掉也會留著）。功能與規則見 [docs/PLAN.md](docs/PLAN.md)。

## 結構
- `src/main.cpp`：開視窗、建 WebView2、載入頁面，關掉瀏覽器行為；也做頁面自己做不到的事：讀寫檔案（含編碼、換行）、開啟／儲存對話框、工作階段存放、單一視窗（第二次啟動把檔案交給第一個）、拖放、剪貼簿
  - 頁面的訊息一律先 `PostMessage(kRequestMsg)` 再在 `Handle()` 處理，不在 WebView2 回呼裡直接做（對話框會卡住），也因此訊息照順序處理：`quit` 一定在前面的 `buffer`／`state` 寫完後
  - 訊息格式見 PLAN.md 的 App shell；新增動詞兩邊（`Handle()` 和頁面的 `send`／`call`）都要改
- `src/textio.h`：編碼偵測、解碼、編碼、換行轉換。純函式、不碰檔案，`tests/textio.test.cpp` 測它
- `src/ui.html`：整個編輯器，CSS／JS 全內嵌；`res/app.rc` 以 RCDATA 嵌進 exe，用 `NavigateToString` 顯示（上限 2 MB）
  - `// ---------- core (pure: no DOM) ----------` 到 `// ---------- page ----------` 之間只放純函式，`tests/core.test.js` 靠這兩行切出程式碼，別改這兩行
  - 每個分頁一個 textarea（各自的復原紀錄）；切換時隱藏的 textarea 會忘記捲動位置，靠 `captureView` 記
  - 尋找的標記畫在 textarea 後面的 `#backdrop`：字型、padding、換行規則必須和 `.editor` 一致（同一條 CSS 規則），改其中一邊會對不齊
  - 行號和預覽的捲動同步靠 `#mirror`（隱藏、同一條 CSS 規則）：放進目前分頁的全文，用 Range 量每行第一個字元的位置（換行字元也有自己那一列，空行一樣量得到）
  - Markdown 預覽的轉換是 core 的 `renderMarkdown`（自己寫的，不用外部函式庫）。標題 id 一律加 `md-` 前綴：不加的話標題「status」會蓋掉頁面的 `#status`，`$()` 拿錯元素
  - `--chrome` 色要和 main.cpp 的 `kDarkChrome`／`kLightChrome` 一致（頁面還沒畫出來前視窗先顯示這個色）
  - 版本號在 `src/version.h`（app.rc 和 main.cpp 都讀它）
  - 程式名稱「記事本」出現在四處：ui.html 的 `APP_NAME` 和 `<title>`、main.cpp 的 `kAppName`、app.rc 的 FileDescription／ProductName（「開啟檔案」清單顯示這個）。刻意和 Windows 內建的同名：曾改叫「琥珀記事本」，2026-12-14 使用者決定改回
- `tools/make-icon.ps1`：產生 `res/app.ico`（琥珀色底、三行白線）
- 資料都在 `%LOCALAPPDATA%\Notepad`：`state.json`（頁面寫）、`buffers\<分頁 id>.txt`（未存內容）、`window.bin`、`EBWebView\`。exe 旁邊不產生任何檔案

## 建置與驗證
- 建置：`powershell -ExecutionPolicy Bypass -File build.ps1` → `out\notepad.exe`（約 430 KB）。改 `ui.html` 也要重建；exe 開著時會連結失敗（LNK1104），先關掉（`PostMessage(WM_CLOSE)` 給視窗類別 `Weili920.Notepad`）
- 測試：`node tests/core.test.js`；`build.ps1 -Test` 編譯並執行 `tests/textio.test.cpp`（不需要 WebView2 SDK）。GitHub 每次 push 都跑兩個
  - `core.test.js` 裡從 vm context 拿到的陣列不是同一個 realm，比較用 `same()`（先 JSON 來回一次），`assert.deepEqual` 會失敗
- 看介面不必開 exe：headless Edge 截 `src/ui.html` 的副本。沒有 `chrome.webview` 時頁面用 `fakeHost` 回應，副本可以注入 `<script>` 用 `openFileData`／`makeTab` 造分頁
  - 截圖時 headless 會在最後調整視窗大小，`ResizeObserver` 因此關掉選單：要截選單，副本拿掉 `if (editorsSize) closeMenus();`
  - 注入的 `setTimeout` 要加 `--virtual-time-budget=3000` 才會在截圖前跑完
  - 測流程（重開分頁等）：注入的 script 把檢查結果寫進 `<pre>`，用 `--dump-dom` 讀出來；PowerShell 直接接 msedge 輸出會是空的，要 `Start-Process -RedirectStandardOutput` 寫檔
  - textarea 只在有焦點時 `setSelectionRange` 才會捲到選取處、失焦時不畫反白（已用 headless Edge 驗證過），所以尋找用 `#backdrop` 畫標記並自己算捲動
- 實際 exe：`PrintWindow(hwnd, hdc, 2)` 拍得到 WebView2 內容；只拍自己的視窗，不要整個螢幕截圖（會拍到使用者其他視窗）
  - 不要用 SendKeys 送鍵：視窗不在前景時（`AppActivate` 常被 Windows 擋）按鍵會送進使用者正在用的程式。使用者的注音輸入法也會吃掉小寫字母和 Ctrl+,
  - 不送鍵也能測：命令列帶檔案、第二次啟動、`PostMessage` WM_CLOSE／WM_ACTIVATE（觸發外部修改檢查），再看 `state.json`、`buffers\`、截圖
  - 開啟／儲存對話框只能請使用者手動測

## 慣例
- 介面文字用繁體中文；code、註解、md 文件用英文
- `.ps1` 只用 ASCII（PowerShell 5.1 會把無 BOM 的檔案當 ANSI 讀）
- 快捷鍵：預設值在 ui.html core 的 `DEFAULT_KEYS`，使用者改的存在 `settings.keys`（只存改過的指令）。新指令要同時加進 `COMMANDS` 和 `DEFAULT_KEYS`（沒有預設鍵就給 `[]`）；`COMMANDS` 的 `key` 只給固定鍵（復原、剪下等）
  - 預設值要避開輸入法會攔的組合（Ctrl+, Ctrl+. 等全形標點）和顯示卡軟體的全域快捷鍵（AMD Software 攔 Ctrl+Shift+S，所以另存新檔另給 F12）。被攔走的鍵頁面完全收不到
