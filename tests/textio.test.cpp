// Checks src/textio.h: detecting encodings, reading and writing each one, and line ends.
// Built and run by: powershell -ExecutionPolicy Bypass -File build.ps1 -Test
#include "../src/textio.h"

#include <cstdio>

using namespace textio;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failed;
  }
}

std::wstring DetectId(const std::string& b, UINT acp = 950) { return Id(Detect(b, acp)); }

void TestDetect() {
  Check(DetectId("") == L"utf8", "empty file is UTF-8");
  Check(DetectId("hello\r\nworld") == L"utf8", "ASCII is UTF-8");
  Check(DetectId("\xE4\xB8\xAD\xE6\x96\x87") == L"utf8", "valid UTF-8 Chinese");
  Check(DetectId("\xEF\xBB\xBFhi") == L"utf8bom", "UTF-8 BOM");
  Check(DetectId(std::string("\xFF\xFEh\0i\0", 6)) == L"utf16le", "UTF-16 LE BOM");
  Check(DetectId(std::string("\xFE\xFF\0h\0i", 6)) == L"utf16be", "UTF-16 BE BOM");
  Check(DetectId(std::string("h\0e\0l\0l\0o\0", 10)) == L"utf16le", "UTF-16 LE without BOM");
  Check(DetectId(std::string("\0h\0e\0l\0l\0o", 10)) == L"utf16be", "UTF-16 BE without BOM");
  // "中文" in Big5 is not valid UTF-8, so it falls to the ANSI code page.
  Check(DetectId("\xA4\xA4\xA4\xE5") == L"cp950", "Big5 falls to ANSI");
  Check(DetectId("\xA4\xA4\xA4\xE5", 1252) == L"cp1252", "ANSI follows the code page given");
  Check(DetectId("\xA4\xA4", CP_UTF8) == L"utf8", "an ANSI code page of UTF-8 stays UTF-8");
}

void TestParse() {
  Encoding e;
  Check(Parse(L"utf8bom", &e) && e.kind == Kind::Utf8Bom, "parse utf8bom");
  Check(Parse(L"cp950", &e) && e.kind == Kind::CodePage && e.cp == 950, "parse cp950");
  Check(Parse(L"cp65001", &e) && e.kind == Kind::Utf8, "cp65001 is UTF-8");
  Check(!Parse(L"auto", &e), "auto is not an encoding");
  Check(!Parse(L"cp", &e) && !Parse(L"cpx1", &e) && !Parse(L"cp99999", &e), "bad code pages refused");
}

void RoundTrip(const std::wstring& text, const wchar_t* id) {
  Encoding e;
  Parse(id, &e);
  bool lossy = true;
  const std::string bytes = Encode(text, e, &lossy);
  char what[80];
  std::snprintf(what, sizeof what, "round trip %ls", id);
  Check(!lossy && Decode(bytes, e) == text, what);
  std::snprintf(what, sizeof what, "detect after writing %ls", id);
  // UTF-8 without a BOM reads back as UTF-8; the others carry their mark.
  Check(Id(Detect(bytes, 950)) == (std::wstring(id) == L"cp950" ? L"cp950" : id), what);
}

void TestEncodings() {
  const std::wstring text = L"Hello 中文 é\U0001F600 end";
  for (const wchar_t* id : {L"utf8", L"utf8bom", L"utf16le", L"utf16be"}) RoundTrip(text, id);
  RoundTrip(L"中文測試 ABC", L"cp950");

  Encoding big5{Kind::CodePage, 950};
  bool lossy = false;
  Check(Encode(L"中文 \U0001F600!", big5, &lossy) == "\xA4\xA4\xA4\xE5 ?!" && lossy, "emoji can't be Big5: one ?, not two");
  Encode(L"\U0001F600", big5, &lossy);
  Check(lossy, "an emoji alone is lossy too");
  Check(Encode(L"a\xD800" "b", big5, &lossy) == "a?b" && lossy, "a lone surrogate is one ?");
  Encode(L"é", big5, &lossy);
  Check(lossy, "no best-fit: e-acute isn't written as e");

  Encoding utf8{Kind::Utf8};
  Check(Decode("\xEF\xBB\xBFhi", utf8) == L"hi", "a BOM is dropped even when read as plain UTF-8");
  Check(Decode("a\xFF" "b", utf8) == L"a\xFFFD" "b", "invalid UTF-8 becomes U+FFFD");
  Check(Decode(std::string("\xFF\xFEh\0i\0x", 7), {Kind::Utf16Le}) == L"hi", "odd trailing byte dropped");
  Check(Encode(L"", utf8, &lossy).empty() && Encode(L"", big5, &lossy).empty(), "empty text, no bytes");
  Check(Encode(L"", {Kind::Utf8Bom}, &lossy) == "\xEF\xBB\xBF", "empty UTF-8 BOM file keeps its mark");
}

void TestEol() {
  Eol eol;
  bool mixed;
  Check(ToLf(L"a\r\nb\r\nc", &eol, &mixed) == L"a\nb\nc" && eol == Eol::Crlf && !mixed, "CRLF");
  Check(ToLf(L"a\nb\n", &eol, &mixed) == L"a\nb\n" && eol == Eol::Lf && !mixed, "LF");
  Check(ToLf(L"a\rb", &eol, &mixed) == L"a\nb" && eol == Eol::Cr && !mixed, "CR");
  Check(ToLf(L"abc", &eol, &mixed) == L"abc" && eol == Eol::None && !mixed, "no line ends");
  Check(ToLf(L"a\r\nb\nc\nd", &eol, &mixed) == L"a\nb\nc\nd" && eol == Eol::Lf && mixed, "mixed: most wins");
  Check(ToLf(L"a\r\nb\n", &eol, &mixed) == L"a\nb\n" && eol == Eol::Crlf && mixed, "tie goes to CRLF");
  Check(ToLf(L"a\r", &eol, &mixed) == L"a\n" && eol == Eol::Cr, "CR at the very end");
  Check(FromLf(L"a\nb\n", Eol::Crlf) == L"a\r\nb\r\n", "to CRLF");
  Check(FromLf(L"a\nb", Eol::Cr) == L"a\rb", "to CR");
  Check(FromLf(L"a\nb", Eol::Lf) == L"a\nb", "LF unchanged");
  Check(ParseEol(L"lf") == Eol::Lf && ParseEol(L"cr") == Eol::Cr && ParseEol(L"crlf") == Eol::Crlf &&
            ParseEol(L"?") == Eol::Crlf,
        "parse line ends");
}

}  // namespace

int main() {
  TestDetect();
  TestParse();
  TestEncodings();
  TestEol();
  if (g_failed) {
    std::printf("%d failed\n", g_failed);
    return 1;
  }
  std::printf("textio: all passed\n");
  return 0;
}
