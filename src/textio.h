// Text files as the editor sees them: what encoding a file is in, its text as UTF-16 with "\n"
// line ends, and back to bytes. No UI and no file access, so tests/textio.test.cpp can check it.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <string>

namespace textio {

enum class Kind { Utf8, Utf8Bom, Utf16Le, Utf16Be, CodePage };

struct Encoding {
  Kind kind = Kind::Utf8;
  UINT cp = 0;  // only for Kind::CodePage
};

// "utf8", "utf8bom", "utf16le", "utf16be" or "cp<number>": the ids the page uses.
inline std::wstring Id(Encoding e) {
  switch (e.kind) {
    case Kind::Utf8: return L"utf8";
    case Kind::Utf8Bom: return L"utf8bom";
    case Kind::Utf16Le: return L"utf16le";
    case Kind::Utf16Be: return L"utf16be";
    default: return L"cp" + std::to_wstring(e.cp);
  }
}

// False for anything else, "auto" included. A code page Windows doesn't have is refused too.
inline bool Parse(const std::wstring& id, Encoding* e) {
  if (id == L"utf8") *e = {Kind::Utf8};
  else if (id == L"utf8bom") *e = {Kind::Utf8Bom};
  else if (id == L"utf16le") *e = {Kind::Utf16Le};
  else if (id == L"utf16be") *e = {Kind::Utf16Be};
  else if (id.size() > 2 && id.size() < 8 && id.starts_with(L"cp") &&
           id.find_first_not_of(L"0123456789", 2) == std::wstring::npos) {
    const UINT cp = (UINT)std::stoul(id.substr(2));
    if (cp == CP_UTF8) *e = {Kind::Utf8};
    else if (IsValidCodePage(cp)) *e = {Kind::CodePage, cp};
    else return false;
  } else {
    return false;
  }
  return true;
}

inline bool Starts(const std::string& b, const char* bom, size_t n) {
  return b.size() >= n && std::memcmp(b.data(), bom, n) == 0;
}

inline bool IsUtf8(const std::string& b) {
  return b.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, b.data(), (int)b.size(), nullptr, 0) > 0;
}

// The encoding a file's bytes are most likely in: its byte order mark; UTF-16 without one when
// every other byte of the start is zero (as ASCII text in UTF-16 is); UTF-8 when the bytes are
// valid UTF-8 (plain ASCII included); otherwise the ANSI code page `acp` (Big5 on a Taiwanese
// Windows).
inline Encoding Detect(const std::string& b, UINT acp) {
  if (Starts(b, "\xEF\xBB\xBF", 3)) return {Kind::Utf8Bom};
  if (Starts(b, "\xFF\xFE", 2)) return {Kind::Utf16Le};
  if (Starts(b, "\xFE\xFF", 2)) return {Kind::Utf16Be};
  const size_t pairs = std::min<size_t>(b.size(), 4096) / 2;
  if (pairs >= 2) {
    size_t evenZero = 0, oddZero = 0;
    for (size_t i = 0; i < pairs; ++i) {
      evenZero += b[2 * i] == 0;
      oddZero += b[2 * i + 1] == 0;
    }
    if (oddZero * 10 >= pairs * 4 && evenZero * 20 <= pairs) return {Kind::Utf16Le};
    if (evenZero * 10 >= pairs * 4 && oddZero * 20 <= pairs) return {Kind::Utf16Be};
  }
  if (IsUtf8(b) || acp == CP_UTF8) return {Kind::Utf8};
  return {Kind::CodePage, acp};
}

inline std::wstring FromCodePage(UINT cp, const char* p, size_t n) {
  if (!n) return {};
  const int len = MultiByteToWideChar(cp, 0, p, (int)n, nullptr, 0);
  std::wstring w(len, L'\0');
  MultiByteToWideChar(cp, 0, p, (int)n, w.data(), len);
  return w;
}

// The text in `b`, read as `e`. A byte order mark is dropped (whichever encoding was asked for, if
// it is that encoding's mark). Bytes that aren't valid in `e` become U+FFFD.
inline std::wstring Decode(const std::string& b, Encoding e) {
  switch (e.kind) {
    case Kind::Utf8:
    case Kind::Utf8Bom: {
      const size_t skip = Starts(b, "\xEF\xBB\xBF", 3) ? 3 : 0;
      return FromCodePage(CP_UTF8, b.data() + skip, b.size() - skip);
    }
    case Kind::Utf16Le:
    case Kind::Utf16Be: {
      const bool le = e.kind == Kind::Utf16Le;
      const size_t skip = Starts(b, le ? "\xFF\xFE" : "\xFE\xFF", 2) ? 2 : 0;
      std::wstring w((b.size() - skip) / 2, L'\0');
      for (size_t i = 0; i < w.size(); ++i) {
        const unsigned char lo = b[skip + 2 * i + (le ? 0 : 1)], hi = b[skip + 2 * i + (le ? 1 : 0)];
        w[i] = (wchar_t)(lo | hi << 8);
      }
      return w;
    }
    default:
      return FromCodePage(e.cp, b.data(), b.size());
  }
}

// Text as `e`'s bytes, with its byte order mark where it has one. *lossy is set when some
// character has no place in a code page and was written as "?" (one per character).
inline std::string Encode(const std::wstring& w, Encoding e, bool* lossy) {
  *lossy = false;
  std::string b;
  switch (e.kind) {
    case Kind::Utf8Bom:
      b = "\xEF\xBB\xBF";
      [[fallthrough]];
    case Kind::Utf8: {
      const int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
      const size_t at = b.size();
      b.resize(at + len);
      WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), b.data() + at, len, nullptr, nullptr);
      return b;
    }
    case Kind::Utf16Le:
    case Kind::Utf16Be: {
      const bool le = e.kind == Kind::Utf16Le;
      b.resize(2 + 2 * w.size());
      b[0] = le ? '\xFF' : '\xFE';
      b[1] = le ? '\xFE' : '\xFF';
      for (size_t i = 0; i < w.size(); ++i) {
        b[2 + 2 * i + (le ? 0 : 1)] = (char)(w[i] & 0xFF);
        b[2 + 2 * i + (le ? 1 : 0)] = (char)(w[i] >> 8);
      }
      return b;
    }
    default: {
      if (w.empty()) return b;
      // GB18030 and the like refuse these arguments; they can encode everything anyway.
      const bool check = e.cp != 54936 && e.cp < 50000;
      // None of those has characters beyond U+FFFF. Each is two UTF-16 units, which Windows would
      // write as two "?", so it becomes one "?" here first.
      std::wstring s;
      bool astral = false;
      if (check) {
        s.reserve(w.size());
        for (size_t i = 0; i < w.size(); ++i) {
          if (IS_HIGH_SURROGATE(w[i]) && i + 1 < w.size() && IS_LOW_SURROGATE(w[i + 1])) {
            s += L'?';
            astral = true;
            ++i;
          } else {
            s += w[i];
          }
        }
      }
      const std::wstring& in = check ? s : w;
      BOOL used = FALSE;
      const DWORD flags = check ? WC_NO_BEST_FIT_CHARS : 0;
      const int len = WideCharToMultiByte(e.cp, flags, in.data(), (int)in.size(), nullptr, 0, nullptr, nullptr);
      b.resize(len);
      WideCharToMultiByte(e.cp, flags, in.data(), (int)in.size(), b.data(), len, nullptr, check ? &used : nullptr);
      *lossy = used != FALSE || astral;
      return b;
    }
  }
}

enum class Eol { None, Crlf, Lf, Cr };

inline const wchar_t* EolId(Eol e) {
  switch (e) {
    case Eol::Crlf: return L"crlf";
    case Eol::Lf: return L"lf";
    case Eol::Cr: return L"cr";
    default: return L"";
  }
}

inline Eol ParseEol(const std::wstring& id) {
  return id == L"lf" ? Eol::Lf : id == L"cr" ? Eol::Cr : Eol::Crlf;
}

// The text with every line end made "\n", and the kind of line end it used most (None if it has
// none; a tie goes to CRLF, then LF). *mixed is set when it used more than one kind.
inline std::wstring ToLf(const std::wstring& w, Eol* eol, bool* mixed) {
  size_t crlf = 0, lf = 0, cr = 0;
  std::wstring out;
  out.reserve(w.size());
  for (size_t i = 0; i < w.size(); ++i) {
    if (w[i] == L'\r') {
      if (i + 1 < w.size() && w[i + 1] == L'\n') {
        ++crlf;
        ++i;
      } else {
        ++cr;
      }
      out += L'\n';
    } else {
      if (w[i] == L'\n') ++lf;
      out += w[i];
    }
  }
  *mixed = (crlf > 0) + (lf > 0) + (cr > 0) > 1;
  if (!crlf && !lf && !cr) *eol = Eol::None;
  else if (crlf >= lf && crlf >= cr) *eol = Eol::Crlf;
  else if (lf >= cr) *eol = Eol::Lf;
  else *eol = Eol::Cr;
  return out;
}

// The text with each "\n" made `eol` (a stray "\r" is left alone).
inline std::wstring FromLf(const std::wstring& w, Eol eol) {
  if (eol == Eol::Lf || eol == Eol::None) return w;
  std::wstring out;
  out.reserve(w.size() + w.size() / 16);
  for (const wchar_t c : w) {
    if (c != L'\n') out += c;
    else if (eol == Eol::Crlf) out += L"\r\n";
    else out += L'\r';
  }
  return out;
}

}  // namespace textio
