# 記事本

取代 Windows 記事本：分頁、可開檔也可隨手記（未存內容關掉也會留著）。功能與規則見 [docs/PLAN.md](docs/PLAN.md)。

## 結構
- `src/main.cpp`：讀寫檔案（含編碼、換行）、開啟／儲存對話框、工作階段存放、單一視窗（第二次啟動把檔案交給第一個）、拖放、剪貼簿
  - 頁面的訊息一律先 `PostMessage(kRequestMsg)` 再在 `Handle()` 處理，所以照順序：`quit` 一定在前面的 `buffer`／`state` 寫完後
  - 訊息格式見 PLAN.md 的 App shell；新增動詞兩邊（`Handle()` 和頁面的 `send`／`call`）都要改
- `src/textio.h`：編碼偵測、解碼、編碼、換行轉換。純函式、不碰檔案，`tests/textio.test.cpp` 測它
- `src/ui.html`：整個編輯器
  - 純函式區是 `// ---------- core (pure: no DOM) ----------` 到 `// ---------- page ----------`，`tests/core.test.js` 測它
  - 每個分頁一個 textarea（各自的復原紀錄）；切換時隱藏的 textarea 會忘記捲動位置，靠 `captureView` 記
  - 尋找的標記畫在 textarea 後面的 `#backdrop`：字型、padding、換行規則必須和 `.editor` 一致（同一條 CSS 規則），改其中一邊會對不齊
  - 行號和預覽的捲動同步靠 `#mirror`（隱藏、同一條 CSS 規則）：放進目前分頁的全文，用 Range 量每行第一個字元的位置（換行字元也有自己那一列，空行一樣量得到）
  - Markdown 預覽的轉換是 core 的 `renderMarkdown`（自己寫的，不用外部函式庫）。標題 id 一律加 `md-` 前綴：不加的話標題「status」會蓋掉頁面的 `#status`，`$()` 拿錯元素
  - `--chrome` 色要和 main.cpp 的 `kDarkChrome`／`kLightChrome` 一致（頁面還沒畫出來前視窗先顯示這個色）
  - 版本號在 `src/version.h`（app.rc 和 main.cpp 都讀它）
  - 程式名稱跟著介面語言：Notepad／記事本（ui.html `WORDS` 的 `appName`、main.cpp 的 `kEnglish`／`kChinese`）。app.rc 的 FileDescription／ProductName（工作管理員、「開啟檔案」清單顯示這個）和 `<title>` 固定是 Notepad，2026-12-14 使用者決定
- `res/app.ico`：琥珀色底、三行白線
- 資料都在 `%LOCALAPPDATA%\Notepad`：`state.json`（頁面寫）、`buffers\<分頁 id>.txt`（未存內容）、`window.bin`、`EBWebView\`

## 建置與驗證
- 建置 → `out\notepad.exe`（約 450 KB）；視窗類別 `Weili920.Notepad`
- 測試：`node tests/core.test.js`、`build.ps1 -Test`（`tests/textio.test.cpp`，不需要 WebView2 SDK）
  - `core.test.js` 裡從 vm context 拿到的陣列不是同一個 realm，比較用 `same()`（先 JSON 來回一次），`assert.deepEqual` 會失敗
- headless 截圖：沒有 `chrome.webview` 時頁面用 `fakeHost` 回應，副本可以注入 `<script>` 用 `openFileData`／`makeTab` 造分頁
  - 要截選單：副本拿掉 `if (editorsSize) closeMenus();`（headless 最後調整視窗大小會觸發它）
  - textarea 只在有焦點時 `setSelectionRange` 才會捲到選取處、失焦時不畫反白（已用 headless Edge 驗證過），所以尋找用 `#backdrop` 畫標記並自己算捲動
- 實際 exe 不送鍵也能測：命令列帶檔案、第二次啟動、`PostMessage` WM_CLOSE／WM_ACTIVATE（觸發外部修改檢查），再看 `state.json`、`buffers\`、截圖

## 慣例
- 介面語言：英文和繁體中文（預設跟隨 Windows）。介面文字一律不寫死：
  - 頁面的字放 ui.html core 的 `WORDS`（兩種語言都要加，`core.test.js` 會檢查兩邊的鍵一致），用 `tr(key, ...)` 取；指令名稱在 `WORDS.*.cmd`，用 `cmdLabel(id)`。HTML 標記裡的字用 `data-t`（內文）、`data-ph`（placeholder）、`data-tip`（tooltip），`applyLanguage()` 換語言時重填
  - 換語言時已經畫好的東西要重畫：新加會顯示文字的地方，若不是每次開啟時重建（選單、對話框），要加進 `applyLanguage()`
  - main.cpp 自己說的字（對話框、錯誤、大檔詢問）放 `Words`（`kEnglish`／`kChinese`），用 `g_words`；頁面用 `lang` 動詞告訴它設定，設定也存在 `window.bin`，頁面載入前就用對的語言
- 快捷鍵：預設值在 ui.html core 的 `DEFAULT_KEYS`，使用者改的存在 `settings.keys`（只存改過的指令）。新指令要同時加進 `COMMANDS` 和 `DEFAULT_KEYS`（沒有預設鍵就給 `[]`）；`COMMANDS` 的 `key` 只給固定鍵（復原、剪下等）
  - 預設值要避開輸入法會攔的組合（Ctrl+, Ctrl+. 等全形標點）和顯示卡軟體的全域快捷鍵（AMD Software 攔 Ctrl+Shift+S，所以另存新檔另給 F12）。被攔走的鍵頁面完全收不到
