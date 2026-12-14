// Notepad: one Win32 window hosting one WebView2 that shows src/ui.html (resource 2 in res/app.rc).
// The page is the whole editor. This file makes the window, keeps the view behaving like an app
// rather than a browser, and does what a page can't do on its own:
// - read and write files in their encoding (src/textio.h), and show the open and save dialogs;
// - keep the session between runs in %LOCALAPPDATA%\Notepad: state.json (written by the page),
//   buffers\<tab id>.txt (each tab's unsaved text) and window.bin (the window's place, colors and
//   language);
// - say its own words (dialogs, errors) in the page's language, and tell the page Windows' choice;
// - keep to one window: a second launch hands its files to the first and exits;
// - pass on files from the command line or dropped on the window, and the clipboard for the menu;
// - open web links from the Markdown preview in the default browser.
// Every request from the page is handled through kRequestMsg, outside the WebView2 callback, since a
// modal dialog inside that callback can hang the view; this also keeps requests in order.
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl.h>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "WebView2.h"
#include "WebView2EnvironmentOptions.h"
#include "textio.h"
#include "version.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

namespace {

constexpr wchar_t kClass[] = L"Weili920.Notepad";        // a second launch finds the window by it
constexpr wchar_t kMutex[] = L"Local\\Weili920.Notepad";  // held by the copy that owns the window
constexpr ULONG_PTR kCopyFiles = 0x4E50;                   // WM_COPYDATA from a second launch
constexpr int kUiResource = 2;                             // res/app.rc
// The page's --chrome color in each theme (src/ui.html), shown before the page first paints.
constexpr COLORREF kDarkChrome = RGB(0x17, 0x19, 0x1e), kLightChrome = RGB(0xee, 0xf0, 0xf3);
// Client sizes in CSS pixels: on first opening, and the smallest allowed.
constexpr int kStartW = 980, kStartH = 680, kMinW = 460, kMinH = 300;
constexpr ULONGLONG kAskSize = 50ull << 20;   // ask before opening a file bigger than this
constexpr ULONGLONG kMaxSize = 256ull << 20;  // and refuse one bigger than this
constexpr UINT kRequestMsg = WM_APP + 1;      // lParam: new std::wstring, a message from the page
constexpr UINT kFilesMsg = WM_APP + 2;        // lParam: new std::wstring, "\n"-joined paths

// What this file says itself, in each UI language (src/ui.html's WORDS has the page's). {1}, {2}:
// what Fill puts in.
struct Words {
  const wchar_t* lang;  // as the page names it
  LANGID langId;        // for Windows' own error messages
  const wchar_t *appName, *needRuntime, *noWebView, *folder, *tooBig, *askBig, *error;
  const wchar_t *autoDetect, *utf8Bom, *encodingBox, *allFiles, *textFiles;
};
constexpr Words kEnglish{
    L"en", MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), L"Notepad",
    L"Notepad needs the Microsoft Edge WebView2 Runtime (built into Windows 11). Install it, then open Notepad again.",
    L"WebView2 couldn't start.", L"This is a folder, not a file.", L"The file is too big to open ({1} MB).",
    L"\"{1}\" is {2} MB: opening and editing it may be slow.\n\nOpen it anyway?", L"Error {1}",
    L"Auto-detect", L"UTF-8 with BOM", L"&Encoding:", L"All files (*.*)", L"Text documents (*.txt)"};
constexpr Words kChinese{
    L"zh-TW", MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL), L"記事本",  // 0x0404
    L"這個程式需要 Microsoft Edge WebView2 Runtime（Windows 11 已內建）。請先安裝，再重新開啟。",
    L"WebView2 無法啟動。", L"這是資料夾，不是檔案。", L"檔案太大（{1} MB），無法開啟。",
    L"「{1}」有 {2} MB，開啟和編輯可能會很慢。\n\n仍要開啟嗎？", L"錯誤 {1}",
    L"自動偵測", L"含 BOM 的 UTF-8", L"編碼(&E)：", L"所有檔案 (*.*)", L"文字文件 (*.txt)"};

struct Saved {  // window.bin
  WINDOWPLACEMENT place;
  COLORREF chrome;
  BOOL dark;
  wchar_t lang[8];  // the page's language setting: auto, en or zh-TW. Files from before it end here.
};

HWND g_hwnd = nullptr;
HANDLE g_mutex = nullptr;
HBRUSH g_brush = nullptr;
ComPtr<ICoreWebView2Controller> g_ctl;
ComPtr<ICoreWebView2> g_view;
std::wstring g_dir;          // DataDir()
bool g_loaded = false;       // the page has loaded: no navigation after that
bool g_ready = false;        // the page said "ready" and was sent "init"
bool g_quitting = false;     // the page said "quit"
std::vector<std::wstring> g_pending;  // files to open once the page is ready
bool g_pendingNewTab = false;         // a second launch without files asked for a new tab
Saved g_saved{};
const Words* g_words = &kEnglish;     // the UI language's: WordsFor(g_saved.lang)

// The UI language Windows asks for: the top of the user's preferred languages (Settings › Time &
// language › Language & region; GlobalizationPreferences.Languages reads the same list), not the
// display language, which can be English with Chinese preferred. Traditional Chinese for zh-Hant,
// zh-TW, zh-HK and zh-MO; English for anything else, Simplified Chinese too.
const Words& WindowsWords() {
  constexpr wchar_t kKey[] = L"Control Panel\\International\\User Profile";
  std::wstring top;
  DWORD size = 0;
  if (RegGetValueW(HKEY_CURRENT_USER, kKey, L"Languages", RRF_RT_REG_MULTI_SZ, nullptr, nullptr, &size) == ERROR_SUCCESS &&
      size) {
    std::wstring list(size / sizeof(wchar_t) + 1, L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, L"Languages", RRF_RT_REG_MULTI_SZ, nullptr, list.data(), &size) ==
        ERROR_SUCCESS)
      top = list.c_str();  // the first of the list
  }
  if (top.empty()) {  // no list: the display language
    wchar_t name[LOCALE_NAME_MAX_LENGTH];
    if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0)) top = name;
  }
  const auto has = [&](const wchar_t* part) { return top.find(part) != std::wstring::npos; };
  const bool zh = top.rfind(L"zh", 0) == 0 && (top.size() == 2 || top[2] == L'-');
  return zh && !has(L"Hans") && (has(L"Hant") || has(L"-TW") || has(L"-HK") || has(L"-MO")) ? kChinese : kEnglish;
}

// The words for the page's language setting: "en", "zh-TW", or "auto" (or none yet) for Windows' choice.
const Words& WordsFor(const std::wstring& setting) {
  if (setting == kEnglish.lang) return kEnglish;
  if (setting == kChinese.lang) return kChinese;
  return WindowsWords();
}

// `pattern` with {1}, {2}... replaced by `args`.
std::wstring Fill(const wchar_t* pattern, std::initializer_list<std::wstring> args) {
  std::wstring s = pattern;
  int i = 0;
  for (const auto& a : args) {
    const std::wstring mark = L"{" + std::to_wstring(++i) + L"}";
    if (const size_t at = s.find(mark); at != std::wstring::npos) s.replace(at, mark.size(), a);
  }
  return s;
}

void Fatal(const wchar_t* msg) { MessageBoxW(g_hwnd, msg, g_words->appName, MB_ICONERROR); }

int Scale(int css, UINT dpi) { return MulDiv(css, dpi, 96); }

std::wstring Wide(const std::string& s) { return textio::FromCodePage(CP_UTF8, s.data(), s.size()); }

std::string Utf8(const std::wstring& w) {
  bool lossy;
  return textio::Encode(w, {textio::Kind::Utf8}, &lossy);
}

// A JSON string literal.
std::wstring Json(const std::wstring& s) {
  std::wstring o;
  o.reserve(s.size() + s.size() / 8 + 2);
  o += L'"';
  for (const wchar_t c : s) {
    switch (c) {
      case L'"': o += L"\\\""; break;
      case L'\\': o += L"\\\\"; break;
      case L'\n': o += L"\\n"; break;
      case L'\r': o += L"\\r"; break;
      case L'\t': o += L"\\t"; break;
      default:
        if (c < 0x20) {
          wchar_t b[8];
          swprintf_s(b, L"\\u%04x", c);
          o += b;
        } else {
          o += c;
        }
    }
  }
  o += L'"';
  return o;
}

void Post(const std::wstring& json) {
  if (g_view) g_view->PostWebMessageAsJson(json.c_str());
}

// An answer to a request the page numbered `req`.
void Reply(const std::wstring& req, const std::wstring& fields) { Post(L"{\"re\":" + Json(req) + L"," + fields + L"}"); }

// `s` cut at its first n - 1 line breaks: always n parts, empty where `s` ran out.
std::vector<std::wstring> Split(const std::wstring& s, size_t n) {
  std::vector<std::wstring> parts;
  size_t at = 0;
  while (parts.size() + 1 < n) {
    const size_t nl = s.find(L'\n', at);
    if (nl == std::wstring::npos) break;
    parts.push_back(s.substr(at, nl - at));
    at = nl + 1;
  }
  parts.push_back(at <= s.size() ? s.substr(at) : L"");
  parts.resize(n);
  return parts;
}

std::vector<std::wstring> Lines(const std::wstring& s) {
  std::vector<std::wstring> lines;
  size_t at = 0;
  while (at < s.size()) {
    size_t nl = s.find(L'\n', at);
    if (nl == std::wstring::npos) nl = s.size();
    if (nl > at) lines.push_back(s.substr(at, nl - at));
    at = nl + 1;
  }
  return lines;
}

// Windows' own words for an error code: in the UI language if Windows has that language, else in its own.
std::wstring ErrorText(DWORD err) {
  wchar_t* buf = nullptr;
  for (const DWORD lang : {(DWORD)g_words->langId, 0ul}) {
    if (FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, err, lang, (LPWSTR)&buf, 0, nullptr))
      break;
  }
  std::wstring s = buf ? buf : Fill(g_words->error, {std::to_wstring(err)});
  LocalFree(buf);
  while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L' ')) s.pop_back();
  return s;
}

std::wstring FullPath(const std::wstring& p) {
  const DWORD n = GetFullPathNameW(p.c_str(), 0, nullptr, nullptr);
  if (!n) return p;
  std::wstring full(n, L'\0');
  full.resize(GetFullPathNameW(p.c_str(), n, full.data(), nullptr));
  return full;
}

std::wstring FileName(const std::wstring& path) {
  const size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// Changes whenever the file is written: its last write time and size. The page only compares it.
std::wstring StampOf(FILETIME t, ULONGLONG size) {
  wchar_t b[48];
  swprintf_s(b, L"%llx-%llx", (ULONGLONG)t.dwHighDateTime << 32 | t.dwLowDateTime, size);
  return b;
}

// Empty when the file is gone (or is a folder).
std::wstring Stamp(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA a;
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
    return {};
  return StampOf(a.ftLastWriteTime, (ULONGLONG)a.nFileSizeHigh << 32 | a.nFileSizeLow);
}

// ---------- our own data: %LOCALAPPDATA%\Notepad ----------

// Where WebView2 keeps its cache and this file the session: away from the exe, so the exe can sit
// anywhere on its own. Empty if Windows can't say (then nothing is remembered).
std::wstring DataDir() {
  PWSTR base = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) dir = std::wstring(base) + L"\\Notepad";
  CoTaskMemFree(base);
  return dir;
}

// The whole file, or empty if it can't be read.
std::string ReadAll(const std::wstring& path) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return {};
  std::string s;
  LARGE_INTEGER size;
  if (GetFileSizeEx(f, &size) && (ULONGLONG)size.QuadPart <= kMaxSize * 2) {
    s.resize((size_t)size.QuadPart);
    DWORD got = 0;
    if (!ReadFile(f, s.data(), (DWORD)s.size(), &got, nullptr) || got != s.size()) s.clear();
  }
  CloseHandle(f);
  return s;
}

// Writes through a temporary file, so the old file stays whole if this fails halfway.
bool WriteAll(const std::wstring& path, const std::string& data) {
  const std::wstring tmp = path + L".tmp";
  HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD put = 0;
  const bool ok = WriteFile(f, data.data(), (DWORD)data.size(), &put, nullptr) && put == data.size();
  CloseHandle(f);
  if (ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
  DeleteFileW(tmp.c_str());
  return false;
}

void SaveData(const std::wstring& name, const std::string& data) {
  if (g_dir.empty()) return;
  CreateDirectoryW(g_dir.c_str(), nullptr);
  WriteAll(g_dir + L"\\" + name, data);
}

void SaveWindow() {
  g_saved.place.length = sizeof g_saved.place;
  if (GetWindowPlacement(g_hwnd, &g_saved.place))
    SaveData(L"window.bin", std::string(reinterpret_cast<const char*>(&g_saved), sizeof g_saved));
}

// A tab id the page made, safe as a file name: letters, digits, '-' and '_'.
bool ValidId(const std::wstring& id) {
  return !id.empty() && id.size() <= 40 &&
         id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == std::wstring::npos;
}

std::wstring BufferPath(const std::wstring& id) { return g_dir + L"\\buffers\\" + id + L".txt"; }

// ---------- files the user edits ----------

// One file as JSON fields for the page: "path", then either "text", "enc", "eol", "stamp" (and
// "mixed" when its line ends were of more than one kind), or "missing", "cancelled" or "error".
// `encId` is an encoding to read it as, or "auto" to detect it.
std::wstring ReadForPage(const std::wstring& path, const std::wstring& encId) {
  const std::wstring j = L"\"path\":" + Json(path);
  const DWORD attrs = GetFileAttributesW(path.c_str());
  if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))
    return j + L",\"error\":" + Json(g_words->folder);
  // Share everything, so a log another program is still writing opens too.
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (f == INVALID_HANDLE_VALUE) {
    const DWORD err = GetLastError();
    if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) return j + L",\"missing\":true";
    return j + L",\"error\":" + Json(ErrorText(err));
  }
  BY_HANDLE_FILE_INFORMATION info{};
  GetFileInformationByHandle(f, &info);
  const ULONGLONG size = (ULONGLONG)info.nFileSizeHigh << 32 | info.nFileSizeLow;
  const std::wstring mb = std::to_wstring((size + (1 << 19)) >> 20);
  if (size > kMaxSize) {
    CloseHandle(f);
    return j + L",\"error\":" + Json(Fill(g_words->tooBig, {mb}));
  }
  if (size > kAskSize) {
    const std::wstring ask = Fill(g_words->askBig, {FileName(path), mb});
    if (MessageBoxW(g_hwnd, ask.c_str(), g_words->appName, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
      CloseHandle(f);
      return j + L",\"cancelled\":true";
    }
  }
  std::string bytes((size_t)size, '\0');
  size_t done = 0;
  DWORD err = 0;
  while (done < bytes.size()) {
    DWORD got = 0;
    if (!ReadFile(f, bytes.data() + done, (DWORD)(bytes.size() - done), &got, nullptr)) {
      err = GetLastError();
      break;
    }
    if (!got) break;  // it shrank while we read
    done += got;
  }
  CloseHandle(f);
  if (err) return j + L",\"error\":" + Json(ErrorText(err));
  bytes.resize(done);

  textio::Encoding enc;
  if (!textio::Parse(encId, &enc)) enc = textio::Detect(bytes, GetACP());
  textio::Eol eol;
  bool mixed = false;
  const std::wstring text = textio::ToLf(textio::Decode(bytes, enc), &eol, &mixed);
  bytes = std::string();
  SHAddToRecentDocs(SHARD_PATHW, path.c_str());  // the taskbar's jump list
  return j + L",\"text\":" + Json(text) + L",\"enc\":" + Json(textio::Id(enc)) + L",\"eol\":\"" + textio::EolId(eol) +
         L"\",\"stamp\":" + Json(StampOf(info.ftLastWriteTime, done)) + (mixed ? L",\"mixed\":true" : L"");
}

// Writes over the file in place, so it keeps its attributes, permissions and links; creates it if
// it isn't there. 0, or the error.
DWORD WriteUserFile(const std::wstring& path, const std::string& bytes) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return GetLastError();
  DWORD err = 0;
  size_t done = 0;
  while (done < bytes.size()) {
    DWORD put = 0;
    if (!WriteFile(f, bytes.data() + done, (DWORD)std::min<size_t>(bytes.size() - done, 1u << 30), &put, nullptr)) {
      err = GetLastError();
      break;
    }
    done += put;
  }
  if (!err && !SetEndOfFile(f)) err = GetLastError();
  CloseHandle(f);
  return err;
}

// The encodings the open and save dialogs offer: id and label. The ANSI code page comes last, and
// `extra` (an encoding the file already has) is added when it isn't one of them.
std::vector<std::pair<std::wstring, std::wstring>> Encodings(bool withAuto, const std::wstring& extra) {
  std::vector<std::pair<std::wstring, std::wstring>> list;
  if (withAuto) list.push_back({L"auto", g_words->autoDetect});
  list.push_back({L"utf8", L"UTF-8"});
  list.push_back({L"utf8bom", g_words->utf8Bom});
  list.push_back({L"utf16le", L"UTF-16 LE"});
  list.push_back({L"utf16be", L"UTF-16 BE"});
  if (GetACP() != CP_UTF8) list.push_back({L"cp" + std::to_wstring(GetACP()), L"ANSI"});
  textio::Encoding e;
  const bool listed = std::any_of(list.begin(), list.end(), [&](const auto& p) { return p.first == extra; });
  if (!listed && textio::Parse(extra, &e) && e.kind == textio::Kind::CodePage) {
    CPINFOEXW info{};
    GetCPInfoExW(e.cp, 0, &info);
    list.push_back({extra, info.CodePageName[0] ? info.CodePageName : extra});
  }
  return list;
}

constexpr DWORD kEncGroup = 1, kEncCombo = 2;

// Adds the Encoding box to a dialog, with `selected` chosen.
void AddEncodingBox(IFileDialog* d, const std::vector<std::pair<std::wstring, std::wstring>>& list,
                    const std::wstring& selected) {
  ComPtr<IFileDialogCustomize> c;
  if (FAILED(d->QueryInterface(IID_PPV_ARGS(&c)))) return;
  c->StartVisualGroup(kEncGroup, g_words->encodingBox);
  c->AddComboBox(kEncCombo);
  c->EndVisualGroup();
  for (DWORD i = 0; i < list.size(); ++i) {
    c->AddControlItem(kEncCombo, i, list[i].second.c_str());
    if (list[i].first == selected) c->SetSelectedControlItem(kEncCombo, i);
  }
}

std::wstring ChosenEncoding(IFileDialog* d, const std::vector<std::pair<std::wstring, std::wstring>>& list) {
  ComPtr<IFileDialogCustomize> c;
  DWORD i = 0;
  if (SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&c))) && SUCCEEDED(c->GetSelectedControlItem(kEncCombo, &i)) &&
      i < list.size())
    return list[i].first;
  return list.front().first;
}

std::wstring ItemPath(IShellItem* item) {
  PWSTR p = nullptr;
  std::wstring path;
  if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) path = p;
  CoTaskMemFree(p);
  return path;
}

// "open": asks for files and sends each to the page as a "file" message.
void OpenDialog() {
  ComPtr<IFileOpenDialog> d;
  if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return;
  const COMDLG_FILTERSPEC types[] = {{g_words->allFiles, L"*.*"}, {g_words->textFiles, L"*.txt"}};
  d->SetFileTypes(2, types);
  FILEOPENDIALOGOPTIONS o = 0;
  d->GetOptions(&o);
  d->SetOptions(o | FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
  const auto list = Encodings(true, L"");
  AddEncodingBox(d.Get(), list, L"auto");
  ComPtr<IShellItemArray> items;
  if (d->Show(g_hwnd) != S_OK || FAILED(d->GetResults(&items))) return;
  const std::wstring enc = ChosenEncoding(d.Get(), list);
  DWORD n = 0;
  items->GetCount(&n);
  for (DWORD i = 0; i < n; ++i) {
    ComPtr<IShellItem> item;
    if (SUCCEEDED(items->GetItemAt(i, &item))) {
      const std::wstring path = ItemPath(item.Get());
      if (!path.empty()) Post(L"{\"type\":\"file\"," + ReadForPage(path, enc) + L"}");
    }
  }
}

// Asks where to save, starting at `current` (a path, or empty) or the name `suggested`. On OK, sets
// *path and *encId to what was chosen.
bool SaveDialog(const std::wstring& current, const std::wstring& suggested, std::wstring* path, std::wstring* encId) {
  ComPtr<IFileSaveDialog> d;
  if (FAILED(CoCreateInstance(__uuidof(FileSaveDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return false;
  const std::wstring name = current.empty() ? suggested : FileName(current);
  const COMDLG_FILTERSPEC types[] = {{g_words->textFiles, L"*.txt"}, {g_words->allFiles, L"*.*"}};
  d->SetFileTypes(2, types);
  const size_t dot = name.find_last_of(L'.');
  const bool txt = dot == std::wstring::npos || _wcsicmp(name.c_str() + dot, L".txt") == 0;
  d->SetFileTypeIndex(txt ? 1 : 2);  // so "data.json" doesn't become "data.json.txt"
  d->SetDefaultExtension(L"txt");
  d->SetFileName(name.c_str());
  if (!current.empty()) {
    ComPtr<IShellItem> folder;
    const std::wstring dir = current.substr(0, current.size() - FileName(current).size());
    if (SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr, IID_PPV_ARGS(&folder)))) d->SetFolder(folder.Get());
  }
  FILEOPENDIALOGOPTIONS o = 0;
  d->GetOptions(&o);
  d->SetOptions(o | FOS_OVERWRITEPROMPT | FOS_FORCEFILESYSTEM);
  const auto list = Encodings(false, *encId);
  AddEncodingBox(d.Get(), list, *encId);
  ComPtr<IShellItem> item;
  if (d->Show(g_hwnd) != S_OK || FAILED(d->GetResult(&item))) return false;
  *path = ItemPath(item.Get());
  *encId = ChosenEncoding(d.Get(), list);
  return !path->empty();
}

// "save\n<req>\n<path>\n<suggested name>\n<encoding>\n<eol>\n<flags>\n<text>": writes the text,
// asking where first when the path is empty or flags has "as". The reply has "ok" with the path,
// encoding and stamp; or "cancelled"; or "lossy" (with the path and encoding chosen) when some
// characters can't be written in that encoding and flags hasn't "force"; or "error".
void Save(const std::wstring& rest) {
  const auto f = Split(rest, 7);
  const std::wstring& req = f[0];
  std::wstring path = f[1], enc = f[3];
  const std::wstring& flags = f[5];
  if (path.empty() || flags.find(L"as") != std::wstring::npos) {
    if (!SaveDialog(path, f[2], &path, &enc)) return Reply(req, L"\"cancelled\":true");
  }
  textio::Encoding e;
  if (!textio::Parse(enc, &e)) {
    e = {textio::Kind::Utf8};
    enc = L"utf8";
  }
  bool lossy = false;
  const std::string bytes = textio::Encode(textio::FromLf(f[6], textio::ParseEol(f[4])), e, &lossy);
  const std::wstring where = L"\"path\":" + Json(path) + L",\"enc\":" + Json(enc);
  if (lossy && flags.find(L"force") == std::wstring::npos) return Reply(req, L"\"lossy\":true," + where);
  if (const DWORD err = WriteUserFile(path, bytes)) return Reply(req, where + L",\"error\":" + Json(ErrorText(err)));
  SHAddToRecentDocs(SHARD_PATHW, path.c_str());
  Reply(req, L"\"ok\":true," + where + L",\"stamp\":" + Json(Stamp(path)));
}

// ---------- the rest the page asks for ----------

void SetClipboard(const std::wstring& text) {
  if (!OpenClipboard(g_hwnd)) return;
  EmptyClipboard();
  // Other programs expect CRLF on the clipboard.
  const std::wstring t = textio::FromLf(text, textio::Eol::Crlf);
  const size_t bytes = (t.size() + 1) * sizeof(wchar_t);
  if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
    memcpy(GlobalLock(mem), t.c_str(), bytes);
    GlobalUnlock(mem);
    if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
  }
  CloseClipboard();
}

std::wstring ClipboardText() {
  std::wstring s;
  if (!OpenClipboard(g_hwnd)) return s;
  if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
    if (const auto* p = static_cast<const wchar_t*>(GlobalLock(h))) {
      s = p;
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  return s;
}

int CALLBACK OnFont(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM l) {
  if (lf->lfFaceName[0] != L'@') reinterpret_cast<std::vector<std::wstring>*>(l)->push_back(lf->lfFaceName);
  return 1;
}

// Every installed font family, as a JSON array.
std::wstring FontsJson() {
  std::vector<std::wstring> names;
  HDC dc = GetDC(nullptr);
  LOGFONTW lf{};
  lf.lfCharSet = DEFAULT_CHARSET;
  EnumFontFamiliesExW(dc, &lf, OnFont, (LPARAM)&names, 0);
  ReleaseDC(nullptr, dc);
  std::sort(names.begin(), names.end());
  names.erase(std::unique(names.begin(), names.end()), names.end());
  std::wstring j = L"[";
  for (const auto& n : names) j += (j.size() > 1 ? L"," : L"") + Json(n);
  return j + L"]";
}

// The title bar and the window behind the page take the page's theme and its --chrome color.
void ApplyTheme(BOOL dark, COLORREF chrome) {
  g_saved.dark = dark;
  g_saved.chrome = chrome;
  DwmSetWindowAttribute(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
  DwmSetWindowAttribute(g_hwnd, 35 /* DWMWA_CAPTION_COLOR, Windows 11 */, &chrome, sizeof chrome);
  HBRUSH old = g_brush;
  g_brush = CreateSolidBrush(chrome);
  SetClassLongPtrW(g_hwnd, GCLP_HBRBACKGROUND, (LONG_PTR)g_brush);
  if (old) DeleteObject(old);
  ComPtr<ICoreWebView2Controller2> c2;
  if (g_ctl && SUCCEEDED(g_ctl.As(&c2)))
    c2->put_DefaultBackgroundColor({255, GetRValue(chrome), GetGValue(chrome), GetBValue(chrome)});
}

void Reveal(const std::wstring& path) {
  if (PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(path.c_str())) {
    SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
    ILFree(pidl);
  }
}

// A link clicked in the Markdown preview: web and mail links only, to the default browser or mail app.
void OpenLink(const std::wstring& url) {
  const wchar_t* u = url.c_str();
  if (_wcsnicmp(u, L"https://", 8) && _wcsnicmp(u, L"http://", 7) && _wcsnicmp(u, L"mailto:", 7)) return;
  ShellExecuteW(g_hwnd, L"open", u, nullptr, nullptr, SW_SHOWNORMAL);
}

// Files from the command line, a second launch or a drop: to the page as "file" messages, or kept
// for "init" until it is ready. No paths asks for a new tab.
void OpenPaths(const std::vector<std::wstring>& paths) {
  if (paths.empty()) {
    if (g_ready) Post(L"{\"type\":\"new-tab\"}");
    else g_pendingNewTab = true;
  }
  for (const auto& p : paths) {
    if (g_ready) Post(L"{\"type\":\"file\"," + ReadForPage(p, L"auto") + L"}");
    else g_pending.push_back(p);
  }
}

// "init": the saved session, the unsaved text of each tab, and the files waiting to be opened.
void SendInit() {
  std::wstring j = L"{\"type\":\"init\",\"version\":\"" APP_VERSION L"\",\"acp\":" + std::to_wstring(GetACP());
  j += L",\"winLang\":" + Json(WindowsWords().lang);
  j += L",\"state\":" + Json(g_dir.empty() ? L"" : Wide(ReadAll(g_dir + L"\\state.json")));
  j += L",\"buffers\":{";
  bool first = true;
  WIN32_FIND_DATAW fd;
  HANDLE find = g_dir.empty() ? INVALID_HANDLE_VALUE : FindFirstFileW((g_dir + L"\\buffers\\*.txt").c_str(), &fd);
  if (find != INVALID_HANDLE_VALUE) {
    do {
      const std::wstring name = fd.cFileName, id = name.substr(0, name.size() - 4);
      if (!ValidId(id)) continue;
      j += (first ? L"" : L",") + Json(id) + L":" + Json(Wide(ReadAll(BufferPath(id))));
      first = false;
    } while (FindNextFileW(find, &fd));
    FindClose(find);
  }
  j += L"},\"files\":[";
  for (size_t i = 0; i < g_pending.size(); ++i) j += (i ? L",{" : L"{") + ReadForPage(g_pending[i], L"auto") + L"}";
  j += L"],\"newTab\":" + std::wstring(g_pendingNewTab ? L"true" : L"false") + L"}";
  g_pending.clear();
  g_pendingNewTab = false;
  Post(j);
}

// One message from the page: a verb on the first line, then its fields, one per line, the last of
// which may run over many lines. Those with a reply carry a request number first.
void Handle(const std::wstring& m) {
  const size_t nl = m.find(L'\n');
  const std::wstring verb = m.substr(0, nl);
  const std::wstring rest = nl == std::wstring::npos ? L"" : m.substr(nl + 1);
  if (verb == L"ready") {
    g_ready = true;
    SendInit();
  } else if (verb == L"state") {
    SaveData(L"state.json", Utf8(rest));
  } else if (verb == L"buffer") {  // buffer\n<tab id>\n<text>
    const auto f = Split(rest, 2);
    if (ValidId(f[0]) && !g_dir.empty()) {
      CreateDirectoryW(g_dir.c_str(), nullptr);
      CreateDirectoryW((g_dir + L"\\buffers").c_str(), nullptr);
      WriteAll(BufferPath(f[0]), Utf8(f[1]));
    }
  } else if (verb == L"drop-buffer") {  // drop-buffer\n<tab id>
    if (ValidId(rest) && !g_dir.empty()) DeleteFileW(BufferPath(rest).c_str());
  } else if (verb == L"open") {
    OpenDialog();
  } else if (verb == L"read") {  // read\n<req>\n<path>\n<encoding or auto>
    const auto f = Split(rest, 3);
    Reply(f[0], ReadForPage(f[1], f[2]));
  } else if (verb == L"save") {
    Save(rest);
  } else if (verb == L"stat") {  // stat\n<req>\n<path>\n<path>...: their stamps, "" if gone
    const auto f = Split(rest, 2);
    std::wstring j = L"\"stamps\":[";
    const auto paths = Lines(f[1]);
    for (size_t i = 0; i < paths.size(); ++i) j += (i ? L"," : L"") + Json(Stamp(paths[i]));
    Reply(f[0], j + L"]");
  } else if (verb == L"fonts") {  // fonts\n<req>
    Reply(rest, L"\"fonts\":" + FontsJson());
  } else if (verb == L"copy") {  // copy\n<text>
    SetClipboard(rest);
  } else if (verb == L"paste") {  // paste\n<req>
    Reply(rest, L"\"text\":" + Json(ClipboardText()));
  } else if (verb == L"title") {
    SetWindowTextW(g_hwnd, rest.c_str());
  } else if (verb == L"lang") {  // lang\n<auto|en|zh-TW>: the page's setting, kept for the next start too
    wcsncpy_s(g_saved.lang, rest.c_str(), _TRUNCATE);
    g_words = &WordsFor(g_saved.lang);
  } else if (verb == L"theme") {  // theme\n<dark|light>\n#rrggbb
    const auto f = Split(rest, 2);
    if (f[1].size() == 7 && f[1][0] == L'#') {
      const unsigned long c = wcstoul(f[1].c_str() + 1, nullptr, 16);
      ApplyTheme(f[0] == L"dark", RGB(c >> 16 & 0xFF, c >> 8 & 0xFF, c & 0xFF));
    }
  } else if (verb == L"reveal") {
    Reveal(rest);
  } else if (verb == L"link") {  // link\n<url>
    OpenLink(rest);
  } else if (verb == L"drop") {  // drop\n<path>...: filled in by OnPageMessage
    OpenPaths(Lines(rest));
  } else if (verb == L"quit") {
    g_quitting = true;
    DestroyWindow(g_hwnd);
  }
}

// ---------- the view ----------

HRESULT OnPageMessage(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* e) {
  LPWSTR raw = nullptr;
  if (FAILED(e->TryGetWebMessageAsString(&raw)) || !raw) return S_OK;
  auto m = std::make_unique<std::wstring>(raw);
  CoTaskMemFree(raw);
  if (*m == L"drop") {  // the page passed the dropped File objects along: their paths
    ComPtr<ICoreWebView2WebMessageReceivedEventArgs2> e2;
    ComPtr<ICoreWebView2ObjectCollectionView> objects;
    UINT32 n = 0;
    if (SUCCEEDED(e->QueryInterface(IID_PPV_ARGS(&e2))) && SUCCEEDED(e2->get_AdditionalObjects(&objects)) && objects)
      objects->get_Count(&n);
    for (UINT32 i = 0; i < n; ++i) {
      ComPtr<IUnknown> o;
      ComPtr<ICoreWebView2File> file;
      LPWSTR path = nullptr;
      if (SUCCEEDED(objects->GetValueAtIndex(i, &o)) && SUCCEEDED(o.As(&file)) && SUCCEEDED(file->get_Path(&path))) {
        *m += L'\n';
        *m += path;
      }
      CoTaskMemFree(path);
    }
  }
  if (PostMessageW(g_hwnd, kRequestMsg, 0, (LPARAM)m.get())) m.release();
  return S_OK;
}

// Only text fields get a context menu; a right click elsewhere does nothing, as in a native app.
HRESULT OnContextMenu(ICoreWebView2*, ICoreWebView2ContextMenuRequestedEventArgs* e) {
  ComPtr<ICoreWebView2ContextMenuTarget> target;
  BOOL editable = FALSE;
  if (SUCCEEDED(e->get_ContextMenuTarget(&target))) target->get_IsEditable(&editable);
  if (!editable) e->put_Handled(TRUE);
  return S_OK;
}

std::wstring LoadUi() {
  HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(kUiResource), RT_RCDATA);
  HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
  const char* p = mem ? static_cast<const char*>(LockResource(mem)) : nullptr;
  if (!p) return {};
  std::string page(p, SizeofResource(nullptr, res));
  if (page.starts_with("\xEF\xBB\xBF")) page.erase(0, 3);
  return Wide(page);
}

void Navigate() {
  g_loaded = g_ready = false;
  g_view->NavigateToString(LoadUi().c_str());
}

HRESULT OnController(HRESULT hr, ICoreWebView2Controller* raw) {
  if (SUCCEEDED(hr) && raw) {
    g_ctl = raw;
    g_ctl->get_CoreWebView2(&g_view);
  }
  if (!g_view) {
    Fatal(g_words->noWebView);
    PostQuitMessage(1);
    return S_OK;
  }
  ApplyTheme(g_saved.dark, g_saved.chrome);

  ComPtr<ICoreWebView2Settings> s;
  if (SUCCEEDED(g_view->get_Settings(&s))) {
    s->put_AreDevToolsEnabled(FALSE);
    s->put_IsStatusBarEnabled(FALSE);
    s->put_IsZoomControlEnabled(FALSE);
    ComPtr<ICoreWebView2Settings3> s3;  // no browser F5, Ctrl+F, Ctrl+P...: the page handles them
    if (SUCCEEDED(s.As(&s3))) s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
    ComPtr<ICoreWebView2Settings4> s4;  // no autofill suggestions under the find box
    if (SUCCEEDED(s.As(&s4))) {
      s4->put_IsGeneralAutofillEnabled(FALSE);
      s4->put_IsPasswordAutosaveEnabled(FALSE);
    }
    ComPtr<ICoreWebView2Settings5> s5;  // a touchpad pinch zooms the text, not the page
    if (SUCCEEDED(s.As(&s5))) s5->put_IsPinchZoomEnabled(FALSE);
    ComPtr<ICoreWebView2Settings6> s6;
    if (SUCCEEDED(s.As(&s6))) s6->put_IsSwipeNavigationEnabled(FALSE);
  }
  EventRegistrationToken token;
  ComPtr<ICoreWebView2_11> v11;
  if (SUCCEEDED(g_view.As(&v11)))
    v11->add_ContextMenuRequested(Callback<ICoreWebView2ContextMenuRequestedEventHandler>(OnContextMenu).Get(), &token);
  g_view->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(OnPageMessage).Get(), &token);
  // Once the page is up nothing may replace it: a file dropped where the page didn't catch it
  // would otherwise be opened as a web page, and the tabs lost.
  g_view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                                     [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) {
                                       if (g_loaded) a->put_Cancel(TRUE);
                                       return S_OK;
                                     }).Get(),
                                 &token);
  g_view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                      [](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) {
                                        g_loaded = true;
                                        return S_OK;
                                      }).Get(),
                                  &token);
  g_view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                     [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) {
                                       a->put_Handled(TRUE);
                                       return S_OK;
                                     }).Get(),
                                 &token);
  // If the page's process dies, load it again: it comes back from the saved session.
  g_view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
                                [](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* a) {
                                  COREWEBVIEW2_PROCESS_FAILED_KIND kind;
                                  if (SUCCEEDED(a->get_ProcessFailedKind(&kind)) &&
                                      kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED && !g_quitting)
                                    Navigate();
                                  return S_OK;
                                }).Get(),
                            &token);

  RECT rc;
  GetClientRect(g_hwnd, &rc);
  g_ctl->put_Bounds(rc);
  Navigate();
  g_ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
  return S_OK;
}

HRESULT OnEnvironment(HRESULT hr, ICoreWebView2Environment* env) {
  if (SUCCEEDED(hr) && env)
    hr = env->CreateCoreWebView2Controller(
        g_hwnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(OnController).Get());
  if (FAILED(hr) || !env) {
    Fatal(g_words->needRuntime);
    PostQuitMessage(1);
  }
  return S_OK;
}

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case kRequestMsg: {
      std::unique_ptr<std::wstring> msg(reinterpret_cast<std::wstring*>(l));
      Handle(*msg);
      return 0;
    }
    case kFilesMsg: {
      std::unique_ptr<std::wstring> paths(reinterpret_cast<std::wstring*>(l));
      OpenPaths(Lines(*paths));
      return 0;
    }
    case WM_COPYDATA: {  // a second launch: its files, or none for a new tab
      const auto* cd = reinterpret_cast<const COPYDATASTRUCT*>(l);
      if (cd->dwData != kCopyFiles || g_quitting) return FALSE;
      auto paths = std::make_unique<std::wstring>();
      if (cd->cbData && cd->lpData) paths->assign(static_cast<const wchar_t*>(cd->lpData), cd->cbData / sizeof(wchar_t));
      if (PostMessageW(h, kFilesMsg, 0, (LPARAM)paths.get())) paths.release();
      if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
      SetForegroundWindow(h);
      return TRUE;
    }
    case WM_CLOSE:  // the page decides: it saves the session, or asks about unsaved tabs, then says "quit"
      if (g_ready && !g_quitting) {
        Post(L"{\"type\":\"close\"}");
        return 0;
      }
      break;
    case WM_ACTIVATE:  // the page then checks whether its files changed on disk meanwhile
      if (LOWORD(w) != WA_INACTIVE && g_ready) Post(L"{\"type\":\"activate\"}");
      break;
    case WM_SIZE:
      if (g_ctl) {
        RECT rc;
        GetClientRect(h, &rc);
        g_ctl->put_Bounds(rc);
      }
      return 0;
    case WM_MOVE:  // keeps the page's popups (such as the context menu) by the window
      if (g_ctl) g_ctl->NotifyParentWindowPositionChanged();
      return 0;
    case WM_SETFOCUS:
      if (g_ctl) g_ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
      return 0;
    case WM_GETMINMAXINFO: {
      const UINT dpi = GetDpiForWindow(h);
      RECT r{0, 0, Scale(kMinW, dpi), Scale(kMinH, dpi)};
      AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
      reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
      return 0;
    }
    case WM_DPICHANGED: {
      const RECT* r = reinterpret_cast<const RECT*>(l);
      SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_ENDSESSION:  // Windows is signing out: WM_DESTROY may not come. The page saved as it went.
      if (w) SaveWindow();
      return 0;
    case WM_DESTROY:
      SaveWindow();
      if (g_ctl) g_ctl->Close();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(h, m, w, l);
}

// The files named on the command line, as full paths joined by "\n". Notepad's own switches (/p
// and the like) are skipped.
std::wstring ArgPaths() {
  int n = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &n);
  std::wstring out;
  for (int i = 1; argv && i < n; ++i) {
    if (!argv[i][0] || argv[i][0] == L'/') continue;
    if (!out.empty()) out += L'\n';
    out += FullPath(argv[i]);
  }
  LocalFree(argv);
  return out;
}

// Another copy owns the window: gives it our files and says so. Waits while a copy that is closing
// lets go; false once this copy holds the mutex and should run on its own.
bool HandOff(const std::wstring& paths) {
  for (int i = 0; i < 100; ++i) {
    if (HWND other = FindWindowW(kClass, nullptr)) {
      DWORD pid = 0;
      GetWindowThreadProcessId(other, &pid);
      AllowSetForegroundWindow(pid);
      COPYDATASTRUCT cd{kCopyFiles, (DWORD)(paths.size() * sizeof(wchar_t)), (PVOID)paths.data()};
      DWORD_PTR result = 0;
      if (SendMessageTimeoutW(other, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 5000, &result) && result) return true;
    }
    const DWORD wait = WaitForSingleObject(g_mutex, 100);
    if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) return false;
  }
  return false;
}

bool SystemUsesDark() {
  DWORD light = 1, size = sizeof light;
  RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
               L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
  return light == 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  const std::wstring paths = ArgPaths();
  g_mutex = CreateMutexW(nullptr, TRUE, kMutex);
  if (GetLastError() == ERROR_ALREADY_EXISTS && HandOff(paths)) return 0;

  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
  // After a restart for Windows updates, come back (with the session).
  RegisterApplicationRestart(L"", RESTART_NO_CRASH | RESTART_NO_HANG);

  g_dir = DataDir();
  const std::string saved = g_dir.empty() ? std::string() : ReadAll(g_dir + L"\\window.bin");
  if (saved.size() == sizeof g_saved || saved.size() == offsetof(Saved, lang))  // older ones have no lang
    memcpy(&g_saved, saved.data(), saved.size());
  if (g_saved.place.length != sizeof g_saved.place) {
    g_saved = {};
    g_saved.dark = SystemUsesDark();
    g_saved.chrome = g_saved.dark ? kDarkChrome : kLightChrome;
  }
  g_saved.lang[std::size(g_saved.lang) - 1] = 0;
  g_words = &WordsFor(g_saved.lang);
  g_brush = CreateSolidBrush(g_saved.chrome);

  WNDCLASSEXW wc{sizeof wc};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));  // res/app.rc
  wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                 GetSystemMetrics(SM_CYSMICON), 0);
  wc.hbrBackground = g_brush;
  wc.lpszClassName = kClass;
  RegisterClassExW(&wc);

  // Centered in the primary monitor's work area, shrunk to fit it.
  const UINT dpi = GetDpiForSystem();
  RECT r{0, 0, Scale(kStartW, dpi), Scale(kStartH, dpi)};
  AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
  RECT work{0, 0, r.right - r.left, r.bottom - r.top};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  const int w = std::min<int>(r.right - r.left, work.right - work.left);
  const int h = std::min<int>(r.bottom - r.top, work.bottom - work.top);
  g_hwnd = CreateWindowExW(0, kClass, g_words->appName, WS_OVERLAPPEDWINDOW, work.left + (work.right - work.left - w) / 2,
                           work.top + (work.bottom - work.top - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
  if (!g_hwnd) return 1;
  ApplyTheme(g_saved.dark, g_saved.chrome);
  if (!paths.empty()) OpenPaths(Lines(paths));  // a plain start just restores the session

  // Back where it was last closed (Windows pulls it onto a screen if that one is gone), and
  // maximized again if it was, unless the shortcut asks for something else.
  if (g_saved.place.length == sizeof g_saved.place) {
    WINDOWPLACEMENT wp = g_saved.place;
    if (wp.showCmd == SW_SHOWMAXIMIZED && (show == SW_SHOWNORMAL || show == SW_SHOWDEFAULT)) show = SW_SHOWMAXIMIZED;
    wp.showCmd = SW_HIDE;
    wp.flags = 0;
    SetWindowPlacement(g_hwnd, &wp);
  }
  ShowWindow(g_hwnd, show);
  UpdateWindow(g_hwnd);

  // Windows 11 style scrollbars that float over the text.
  auto options = Make<CoreWebView2EnvironmentOptions>();
  ComPtr<ICoreWebView2EnvironmentOptions8> o8;
  if (SUCCEEDED(options.As(&o8))) o8->put_ScrollBarStyle(COREWEBVIEW2_SCROLLBAR_STYLE_FLUENT_OVERLAY);
  HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
      nullptr, g_dir.empty() ? nullptr : g_dir.c_str(), options.Get(),
      Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(OnEnvironment).Get());
  if (FAILED(hr)) {
    Fatal(g_words->needRuntime);
    return 1;
  }

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return (int)msg.wParam;
}
