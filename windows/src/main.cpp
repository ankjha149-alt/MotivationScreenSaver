#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../resources/resource.h"

namespace {

constexpr wchar_t kRegPath[] = L"Software\\MotivationScreenSaver";
constexpr wchar_t kWndClass[] = L"MotivationScreenSaverWndClass";
constexpr UINT_PTR kTimerId = 1;
constexpr double kPi = 3.14159265358979323846;

enum class QuoteKind { Original, Movie, Anime, Custom };

struct Quote {
    QuoteKind kind = QuoteKind::Original;
    std::wstring text;
    std::wstring source;
};

enum class SketchTheme {
    Discipline = 0,
    Ambition,
    Loneliness,
    Success,
    Confidence,
    Philosophy,
    Resilience
};

enum class SketchPosition {
    LowerLeft = 0,
    LowerRight,
    MiddleLeft,
    MiddleRight,
    UpperLeft,
    UpperRight
};

struct Prefs {
    std::wstring fontFamily;       // Empty = use typography preset default
    bool randomFontPerQuote = false;
    int typographyIndex = 0;       // 0 = Minimal, 1 = Serif, 2 = Monospaced
    int backgroundIndex = 0;       // 0 = Black, 1 = Charcoal, 2 = Midnight blue
    int alignmentIndex = 1;        // 0 = Left, 1 = Center, 2 = Right
    int intervalSec = 12;          // 5..120
    int fontScalePct = 100;        // 50..160
    bool showOriginal = true;
    bool showMovie = true;
    bool showAnime = true;
    bool showCustom = true;
    bool showAttribution = true;
    bool shuffle = true;
    bool avoidRepeat = true;
    bool showSketch = true;
};

// ---------------- UTF-8 / UTF-16 helpers ----------------

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
    return out;
}

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &out[0], n, nullptr, nullptr);
    return out;
}

std::wstring trimWide(const std::wstring& s) {
    size_t start = 0;
    while (start < s.size() && std::iswspace(s[start])) ++start;
    size_t end = s.size();
    while (end > start && std::iswspace(s[end - 1])) --end;
    return s.substr(start, end - start);
}

std::wstring toLowerWide(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

// ---------------- Registry persistence ----------------

DWORD regReadDword(HKEY hKey, const wchar_t* name, DWORD defVal) {
    DWORD val = defVal;
    DWORD sz = sizeof(val);
    DWORD type = 0;
    if (RegQueryValueExW(hKey, name, nullptr, &type, reinterpret_cast<LPBYTE>(&val), &sz) == ERROR_SUCCESS &&
        type == REG_DWORD) {
        return val;
    }
    return defVal;
}

std::wstring regReadString(HKEY hKey, const wchar_t* name, const std::wstring& defVal) {
    DWORD type = 0;
    DWORD sz = 0;
    if (RegQueryValueExW(hKey, name, nullptr, &type, nullptr, &sz) == ERROR_SUCCESS &&
        type == REG_SZ && sz >= sizeof(wchar_t)) {
        std::wstring buf(sz / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(hKey, name, nullptr, &type, reinterpret_cast<LPBYTE>(&buf[0]), &sz) == ERROR_SUCCESS) {
            while (!buf.empty() && buf.back() == L'\0') buf.pop_back();
            return buf;
        }
    }
    return defVal;
}

Prefs loadPrefs() {
    Prefs p;
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegPath, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        p.fontFamily = regReadString(hKey, L"FontFamily", L"");
        p.randomFontPerQuote = regReadDword(hKey, L"RandomFontPerQuote", 0) != 0;
        p.typographyIndex = static_cast<int>(regReadDword(hKey, L"TypographyIndex", 0));
        p.backgroundIndex = static_cast<int>(regReadDword(hKey, L"BackgroundIndex", 0));
        p.alignmentIndex = static_cast<int>(regReadDword(hKey, L"AlignmentIndex", 1));
        p.intervalSec = static_cast<int>(regReadDword(hKey, L"IntervalSec", 12));
        p.fontScalePct = static_cast<int>(regReadDword(hKey, L"FontScalePct", 100));
        p.showOriginal = regReadDword(hKey, L"ShowOriginal", 1) != 0;
        p.showMovie = regReadDword(hKey, L"ShowMovie", 1) != 0;
        p.showAnime = regReadDword(hKey, L"ShowAnime", 1) != 0;
        p.showCustom = regReadDword(hKey, L"ShowCustom", 1) != 0;
        p.showAttribution = regReadDword(hKey, L"ShowAttribution", 1) != 0;
        p.shuffle = regReadDword(hKey, L"Shuffle", 1) != 0;
        p.avoidRepeat = regReadDword(hKey, L"AvoidRepeat", 1) != 0;
        p.showSketch = regReadDword(hKey, L"ShowSketch", 1) != 0;
        RegCloseKey(hKey);
    }
    p.typographyIndex = (std::max)(0, (std::min)(2, p.typographyIndex));
    p.backgroundIndex = (std::max)(0, (std::min)(2, p.backgroundIndex));
    p.alignmentIndex = (std::max)(0, (std::min)(2, p.alignmentIndex));
    p.intervalSec = (std::max)(5, (std::min)(120, p.intervalSec));
    p.fontScalePct = (std::max)(50, (std::min)(160, p.fontScalePct));
    return p;
}

void savePrefs(const Prefs& p) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegPath, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        auto writeDw = [&](const wchar_t* name, DWORD v) {
            RegSetValueExW(hKey, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
        };
        RegSetValueExW(hKey, L"FontFamily", 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(p.fontFamily.c_str()),
                       static_cast<DWORD>((p.fontFamily.size() + 1) * sizeof(wchar_t)));
        writeDw(L"RandomFontPerQuote", p.randomFontPerQuote ? 1 : 0);
        writeDw(L"TypographyIndex", static_cast<DWORD>(p.typographyIndex));
        writeDw(L"BackgroundIndex", static_cast<DWORD>(p.backgroundIndex));
        writeDw(L"AlignmentIndex", static_cast<DWORD>(p.alignmentIndex));
        writeDw(L"IntervalSec", static_cast<DWORD>(p.intervalSec));
        writeDw(L"FontScalePct", static_cast<DWORD>(p.fontScalePct));
        writeDw(L"ShowOriginal", p.showOriginal ? 1 : 0);
        writeDw(L"ShowMovie", p.showMovie ? 1 : 0);
        writeDw(L"ShowAnime", p.showAnime ? 1 : 0);
        writeDw(L"ShowCustom", p.showCustom ? 1 : 0);
        writeDw(L"ShowAttribution", p.showAttribution ? 1 : 0);
        writeDw(L"Shuffle", p.shuffle ? 1 : 0);
        writeDw(L"AvoidRepeat", p.avoidRepeat ? 1 : 0);
        writeDw(L"ShowSketch", p.showSketch ? 1 : 0);
        RegCloseKey(hKey);
    }
}

// ---------------- Custom quotes file (%APPDATA%) ----------------

std::wstring getCustomQuotesPath() {
    wchar_t appData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
        std::wstring dir = std::wstring(appData) + L"\\MotivationScreenSaver";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\custom_quotes.txt";
    }
    return L"custom_quotes.txt";
}

void parseQuotesTsv(const std::string& content, std::vector<Quote>& out, bool forceCustom = false) {
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        std::string code = line.substr(0, t1);
        std::string rest = line.substr(t1 + 1);

        std::string textUtf8 = rest;
        std::string srcUtf8;
        size_t t2 = rest.find('\t');
        if (t2 != std::string::npos) {
            textUtf8 = rest.substr(0, t2);
            srcUtf8 = rest.substr(t2 + 1);
        }

        Quote q;
        if (forceCustom || code == "C") q.kind = QuoteKind::Custom;
        else if (code == "Q") q.kind = QuoteKind::Movie;
        else if (code == "A") q.kind = QuoteKind::Anime;
        else q.kind = QuoteKind::Original;

        q.text = trimWide(utf8ToWide(textUtf8));
        q.source = trimWide(utf8ToWide(srcUtf8));
        if (!q.text.empty()) out.push_back(std::move(q));
    }
}

std::vector<Quote> loadEmbeddedQuotes(HINSTANCE hInst) {
    std::vector<Quote> out;
    HRSRC hRes = FindResourceW(hInst, MAKEINTRESOURCEW(IDR_QUOTES_TXT), RT_RCDATA);
    if (hRes) {
        HGLOBAL hMem = LoadResource(hInst, hRes);
        if (hMem) {
            const char* data = static_cast<const char*>(LockResource(hMem));
            DWORD sz = SizeofResource(hInst, hRes);
            if (data && sz > 0) {
                parseQuotesTsv(std::string(data, sz), out, false);
            }
        }
    }
    if (out.empty()) {
        out.push_back({QuoteKind::Original, L"Keep going. Your next chapter is still yours to write.", L""});
    }
    return out;
}

std::vector<Quote> loadCustomQuotes() {
    std::vector<Quote> out;
    std::filesystem::path path(getCustomQuotesPath());
    std::ifstream f(path, std::ios::binary);
    if (!f) return out;
    std::ostringstream ss;
    ss << f.rdbuf();
    parseQuotesTsv(ss.str(), out, true);
    return out;
}

void saveCustomQuotes(const std::vector<Quote>& quotes) {
    std::filesystem::path path(getCustomQuotesPath());
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return;
    for (const auto& q : quotes) {
        f << "C\t" << wideToUtf8(q.text);
        if (!q.source.empty()) f << "\t" << wideToUtf8(q.source);
        f << "\n";
    }
}

std::vector<Quote> buildActiveQuoteList(HINSTANCE hInst, const Prefs& prefs) {
    auto builtIn = loadEmbeddedQuotes(hInst);
    auto custom = loadCustomQuotes();
    std::vector<Quote> active;
    for (const auto& q : builtIn) {
        if ((q.kind == QuoteKind::Original && prefs.showOriginal) ||
            (q.kind == QuoteKind::Movie && prefs.showMovie) ||
            (q.kind == QuoteKind::Anime && prefs.showAnime)) {
            active.push_back(q);
        }
    }
    if (prefs.showCustom) {
        for (const auto& q : custom) active.push_back(q);
    }
    if (active.empty()) {
        active.push_back({QuoteKind::Original, L"Keep going. Your next chapter is still yours to write.", L""});
    }
    return active;
}

// ---------------- System font catalog ----------------

bool isReadableEnglishFont(const std::wstring& name) {
    if (name.empty() || name[0] == L'@') return false;
    std::wstring low = toLowerWide(name);
    const wchar_t* skip[] = {
        L"wingdings", L"webdings", L"symbol", L"marlett", L"hololens",
        L"segoe mdl2", L"segoe fluent", L"segoe ui emoji", L"segoe ui symbol",
        L"mt extra", L"bookshelf symbol", L"ms reference specialty",
        L"yu gothic", L"yu mincho", L"ms gothic", L"ms mincho", L"simsun",
        L"nsimsun", L"simhei", L"mingliu", L"pmingliu", L"malgun", L"meiryo",
        L"batang", L"dotum", L"gulim", L"gungsuh", L"microsoft yahei",
        L"microsoft jhenghei", L"nirmala", L"mangal", L"vrinda", L"shruti",
        L"raavi", L"latha", L"tunga", L"gautami", L"kartika", L"iskoola",
        L"kalinga", L"leelawadee", L"ebrima", L"gadugi", L"javanese", L"myanmar",
        L"sylfaen", L"mongolian", L"phagspa", L"mv boli", L"estrangelo"
    };
    for (const wchar_t* s : skip) {
        if (low.find(s) != std::wstring::npos) return false;
    }
    return true;
}

int CALLBACK enumFontProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD fontType, LPARAM lParam) {
    if (fontType & TRUETYPE_FONTTYPE) {
        auto* setPtr = reinterpret_cast<std::set<std::wstring>*>(lParam);
        std::wstring name(lf->lfFaceName);
        if (isReadableEnglishFont(name)) {
            setPtr->insert(name);
        }
    }
    return 1;
}

std::vector<std::wstring> getInstalledEnglishFonts() {
    std::set<std::wstring> names;
    HDC hdc = GetDC(nullptr);
    if (hdc) {
        LOGFONTW lf = {};
        lf.lfCharSet = ANSI_CHARSET;
        EnumFontFamiliesExW(hdc, &lf, enumFontProc, reinterpret_cast<LPARAM>(&names), 0);
        ReleaseDC(nullptr, hdc);
    }
    std::vector<std::wstring> out(names.begin(), names.end());
    if (out.empty()) {
        out = {L"Segoe UI", L"Georgia", L"Consolas", L"Calibri", L"Cambria", L"Verdana"};
    }
    return out;
}

std::vector<std::wstring> getCuratedRotationFonts(const std::vector<std::wstring>& installed) {
    std::set<std::wstring> avail(installed.begin(), installed.end());
    const wchar_t* preferred[] = {
        L"Segoe UI", L"Segoe UI Light", L"Georgia", L"Cambria", L"Garamond",
        L"Palatino Linotype", L"Calibri", L"Candara", L"Corbel", L"Constantia",
        L"Consolas", L"Cascadia Code", L"Trebuchet MS", L"Verdana", L"Bahnschrift",
        L"Sitka Text", L"Book Antiqua", L"Century Gothic", L"Franklin Gothic Medium"
    };
    std::vector<std::wstring> out;
    for (const wchar_t* f : preferred) {
        if (avail.count(f)) out.push_back(f);
    }
    if (out.size() < 4) return installed;
    return out;
}

// ---------------- Line Sketches (7 themes, progressive stroke reveal) ----------------

using Stroke = std::vector<Gdiplus::PointF>;

SketchTheme inferSketchTheme(const std::wstring& quoteText, uint32_t seed) {
    std::wstring low = toLowerWide(quoteText);
    auto hasAny = [&](std::initializer_list<const wchar_t*> words) {
        for (const wchar_t* w : words) {
            if (low.find(w) != std::wstring::npos) return true;
        }
        return false;
    };
    if (hasAny({L"discipline", L"habit", L"routine", L"daily", L"consistent", L"effort", L"craft", L"practice", L"focus"}))
        return SketchTheme::Discipline;
    if (hasAny({L"ambition", L"dream", L"future", L"chapter", L"climb", L"peak", L"star", L"king", L"beyond", L"ultra"}))
        return SketchTheme::Ambition;
    if (hasAny({L"quiet", L"alone", L"lonely", L"silence", L"audience", L"invisible", L"night", L"shadow", L"cruel"}))
        return SketchTheme::Loneliness;
    if (hasAny({L"success", L"result", L"win", L"achieve", L"finish", L"victory", L"reward", L"crown", L"gold"}))
        return SketchTheme::Success;
    if (hasAny({L"courage", L"confidence", L"believe", L"strong", L"bold", L"brave", L"force", L"here", L"ablaze"}))
        return SketchTheme::Confidence;
    if (hasAny({L"purpose", L"meaning", L"life", L"mind", L"truth", L"wisdom", L"carpe", L"time", L"direction"}))
        return SketchTheme::Philosophy;
    if (hasAny({L"resilience", L"difficult", L"hard", L"fail", L"fall", L"begin", L"patience", L"keep", L"survive", L"fight"}))
        return SketchTheme::Resilience;
    return static_cast<SketchTheme>(seed % 7);
}

Stroke makeArc(float cx, float cy, float rx, float ry, float a0, float a1, int steps = 28) {
    Stroke s;
    s.reserve(static_cast<size_t>(steps + 1));
    for (int i = 0; i <= steps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(steps);
        float a = a0 + (a1 - a0) * t;
        s.push_back(Gdiplus::PointF(cx + rx * std::cos(a), cy + ry * std::sin(a)));
    }
    return s;
}

std::vector<Stroke> buildSketchStrokes(SketchTheme theme) {
    // Normalized coordinates in [0, 1] x [0, 1]
    std::vector<Stroke> strokes;
    switch (theme) {
        case SketchTheme::Discipline:
            // Minimal hourglass + steady baseline
            strokes.push_back({{0.25f, 0.16f}, {0.75f, 0.16f}});
            strokes.push_back({{0.25f, 0.84f}, {0.75f, 0.84f}});
            strokes.push_back({{0.30f, 0.16f}, {0.30f, 0.28f}, {0.50f, 0.50f}, {0.70f, 0.72f}, {0.70f, 0.84f}});
            strokes.push_back({{0.70f, 0.16f}, {0.70f, 0.28f}, {0.50f, 0.50f}, {0.30f, 0.72f}, {0.30f, 0.84f}});
            strokes.push_back({{0.50f, 0.52f}, {0.50f, 0.76f}});
            break;

        case SketchTheme::Ambition:
            // Twin mountain peaks + guiding star
            strokes.push_back({{0.10f, 0.82f}, {0.38f, 0.34f}, {0.56f, 0.62f}, {0.72f, 0.42f}, {0.92f, 0.82f}});
            strokes.push_back({{0.31f, 0.46f}, {0.38f, 0.50f}, {0.45f, 0.46f}});
            strokes.push_back({{0.66f, 0.20f}, {0.66f, 0.32f}});
            strokes.push_back({{0.60f, 0.26f}, {0.72f, 0.26f}});
            break;

        case SketchTheme::Loneliness:
            // Crescent moon + calm horizon lines
            strokes.push_back(makeArc(0.52f, 0.40f, 0.22f, 0.22f, 0.55f, 5.25f, 32));
            strokes.push_back(makeArc(0.60f, 0.36f, 0.18f, 0.18f, 1.05f, 4.65f, 24));
            strokes.push_back({{0.14f, 0.76f}, {0.86f, 0.76f}});
            strokes.push_back({{0.28f, 0.84f}, {0.72f, 0.84f}});
            break;

        case SketchTheme::Success:
            // Rising sun over horizon + rays
            strokes.push_back({{0.12f, 0.72f}, {0.88f, 0.72f}});
            strokes.push_back(makeArc(0.50f, 0.72f, 0.22f, 0.22f, static_cast<float>(kPi), static_cast<float>(2.0 * kPi), 28));
            for (int i = 0; i < 5; ++i) {
                float a = static_cast<float>(kPi + (i + 1) * (kPi / 6.0));
                strokes.push_back({
                    {0.50f + 0.29f * std::cos(a), 0.72f + 0.29f * std::sin(a)},
                    {0.50f + 0.40f * std::cos(a), 0.72f + 0.40f * std::sin(a)}
                });
            }
            break;

        case SketchTheme::Confidence:
            // Minimal compass rose
            strokes.push_back(makeArc(0.50f, 0.50f, 0.34f, 0.34f, 0.0f, static_cast<float>(2.0 * kPi), 40));
            strokes.push_back({{0.50f, 0.22f}, {0.58f, 0.50f}, {0.50f, 0.78f}, {0.42f, 0.50f}, {0.50f, 0.22f}});
            strokes.push_back({{0.22f, 0.50f}, {0.78f, 0.50f}});
            break;

        case SketchTheme::Philosophy:
            // Continuous infinity / lemniscate curve
            {
                Stroke inf;
                const int N = 64;
                for (int i = 0; i <= N; ++i) {
                    float t = static_cast<float>(i) / static_cast<float>(N) * static_cast<float>(2.0 * kPi);
                    float denom = 1.0f + std::sin(t) * std::sin(t);
                    float x = 0.50f + 0.34f * std::cos(t) / denom;
                    float y = 0.50f + 0.30f * std::sin(t) * std::cos(t) / denom;
                    inf.push_back(Gdiplus::PointF(x, y));
                }
                strokes.push_back(std::move(inf));
                strokes.push_back({{0.22f, 0.76f}, {0.78f, 0.76f}});
            }
            break;

        case SketchTheme::Resilience:
            // Rising stem with two leaves + gentle ground arc
            strokes.push_back(makeArc(0.50f, 0.92f, 0.30f, 0.12f, static_cast<float>(kPi * 1.15), static_cast<float>(kPi * 1.85), 20));
            strokes.push_back({{0.50f, 0.80f}, {0.50f, 0.26f}});
            strokes.push_back({{0.50f, 0.56f}, {0.34f, 0.44f}, {0.28f, 0.34f}, {0.42f, 0.38f}, {0.50f, 0.50f}});
            strokes.push_back({{0.50f, 0.44f}, {0.66f, 0.32f}, {0.72f, 0.22f}, {0.58f, 0.26f}, {0.50f, 0.38f}});
            break;
    }
    return strokes;
}

void drawLineSketch(Gdiplus::Graphics& g, const Gdiplus::RectF& box, SketchTheme theme, float progress, float opacity) {
    if (progress <= 0.001f || opacity <= 0.001f) return;
    auto strokes = buildSketchStrokes(theme);
    if (strokes.empty()) return;

    float totalLen = 0.0f;
    std::vector<float> strokeLens;
    strokeLens.reserve(strokes.size());
    for (const auto& st : strokes) {
        float len = 0.0f;
        for (size_t i = 1; i < st.size(); ++i) {
            float dx = (st[i].X - st[i - 1].X) * box.Width;
            float dy = (st[i].Y - st[i - 1].Y) * box.Height;
            len += std::sqrt(dx * dx + dy * dy);
        }
        strokeLens.push_back(len);
        totalLen += len;
    }
    if (totalLen <= 0.0f) return;

    float remaining = totalLen * (std::max)(0.0f, (std::min)(1.0f, progress));
    BYTE alpha = static_cast<BYTE>((std::max)(0.0f, (std::min)(1.0f, opacity * 0.42f)) * 255.0f);
    float penW = (std::max)(1.3f, box.Width * 0.015f);
    Gdiplus::Pen pen(Gdiplus::Color(alpha, 235, 238, 245), penW);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);

    for (size_t s = 0; s < strokes.size() && remaining > 0.0f; ++s) {
        const auto& st = strokes[s];
        if (st.size() < 2) continue;
        Gdiplus::GraphicsPath path;
        for (size_t i = 1; i < st.size() && remaining > 0.0f; ++i) {
            float x0 = box.X + st[i - 1].X * box.Width;
            float y0 = box.Y + st[i - 1].Y * box.Height;
            float x1 = box.X + st[i].X * box.Width;
            float y1 = box.Y + st[i].Y * box.Height;
            float segLen = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
            if (segLen <= 0.0001f) continue;
            if (remaining >= segLen) {
                path.AddLine(x0, y0, x1, y1);
                remaining -= segLen;
            } else {
                float frac = remaining / segLen;
                path.AddLine(x0, y0, x0 + (x1 - x0) * frac, y0 + (y1 - y0) * frac);
                remaining = 0.0f;
            }
        }
        g.DrawPath(&pen, &path);
    }
}

// ---------------- Shared Screen Saver Engine ----------------

struct SaverState {
    HINSTANCE hInst = nullptr;
    Prefs prefs;
    bool isPreview = false;
    std::vector<Quote> quotes;
    std::vector<size_t> deck;
    size_t deckIdx = 0;
    std::deque<size_t> recentIndices;

    std::vector<std::wstring> rotationFonts;
    size_t fontDeckIdx = 0;
    std::wstring currentFont;

    Quote currentQuote;
    SketchTheme currentTheme = SketchTheme::Discipline;
    SketchPosition currentPos = SketchPosition::LowerRight;
    uint32_t currentSeed = 1;

    ULONGLONG quoteStartMs = 0;
    std::mt19937 rng{std::random_device{}()};

    POINT initialMouse = {-99999, -99999};
    bool hasMousePos = false;
    std::vector<HWND> windows;

    void init(HINSTANCE inst, bool preview) {
        hInst = inst;
        isPreview = preview;
        prefs = loadPrefs();
        quotes = buildActiveQuoteList(hInst, prefs);
        auto installed = getInstalledEnglishFonts();
        rotationFonts = getCuratedRotationFonts(installed);
        std::shuffle(rotationFonts.begin(), rotationFonts.end(), rng);
        rebuildDeck();
        advanceQuote();
    }

    void rebuildDeck() {
        deck.clear();
        deck.reserve(quotes.size());
        for (size_t i = 0; i < quotes.size(); ++i) deck.push_back(i);
        if (prefs.shuffle) {
            std::shuffle(deck.begin(), deck.end(), rng);
        }
        deckIdx = 0;
    }

    std::wstring resolveDefaultFont() const {
        if (!prefs.fontFamily.empty()) return prefs.fontFamily;
        switch (prefs.typographyIndex) {
            case 1:  return L"Georgia";
            case 2:  return L"Consolas";
            default: return L"Segoe UI Light";
        }
    }

    std::wstring nextRotationFont() {
        if (rotationFonts.empty()) return resolveDefaultFont();
        if (fontDeckIdx >= rotationFonts.size()) {
            std::shuffle(rotationFonts.begin(), rotationFonts.end(), rng);
            fontDeckIdx = 0;
        }
        return rotationFonts[fontDeckIdx++];
    }

    void advanceQuote() {
        if (deck.empty()) rebuildDeck();
        size_t chosen = deck[deckIdx];
        size_t attempts = 0;
        const size_t recentCap = (std::min)(static_cast<size_t>(40), quotes.size() / 2);

        while (prefs.avoidRepeat && recentCap > 0 && attempts < deck.size()) {
            chosen = deck[deckIdx];
            ++deckIdx;
            if (deckIdx >= deck.size()) rebuildDeck();
            bool isRecent = std::find(recentIndices.begin(), recentIndices.end(), chosen) != recentIndices.end();
            if (!isRecent) break;
            ++attempts;
        }
        if (!prefs.avoidRepeat || recentCap == 0) {
            chosen = deck[deckIdx];
            ++deckIdx;
            if (deckIdx >= deck.size()) rebuildDeck();
        }

        recentIndices.push_back(chosen);
        while (recentIndices.size() > recentCap && recentCap > 0) recentIndices.pop_front();

        currentQuote = quotes[chosen];
        currentSeed = rng();
        currentTheme = inferSketchTheme(currentQuote.text, currentSeed);
        currentPos = static_cast<SketchPosition>(currentSeed % 6);
        currentFont = prefs.randomFontPerQuote ? nextRotationFont() : resolveDefaultFont();
        quoteStartMs = GetTickCount64();
    }
};

SaverState g_state;

Gdiplus::Color getBackgroundColor(int idx) {
    switch (idx) {
        case 1:  return Gdiplus::Color(255, 20, 20, 22);   // Charcoal
        case 2:  return Gdiplus::Color(255, 11, 19, 36);   // Midnight blue
        default: return Gdiplus::Color(255, 0, 0, 0);      // Black
    }
}

void renderFrame(HDC hdc, const RECT& rc) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    Gdiplus::Bitmap backbuf(w, h, PixelFormat32bppARGB);
    Gdiplus::Graphics g(&backbuf);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

    g.Clear(getBackgroundColor(g_state.prefs.backgroundIndex));

    double intervalSec = static_cast<double>(g_state.prefs.intervalSec);
    double fadeSec = (std::min)(1.2, intervalSec * 0.22);
    double elapsedSec = static_cast<double>(GetTickCount64() - g_state.quoteStartMs) / 1000.0;

    float opacity = 1.0f;
    if (elapsedSec < fadeSec) {
        float t = static_cast<float>(elapsedSec / fadeSec);
        opacity = t * t * (3.0f - 2.0f * t);
    } else if (elapsedSec > intervalSec - fadeSec) {
        float t = static_cast<float>((std::max)(0.0, (intervalSec - elapsedSec) / fadeSec));
        opacity = t * t * (3.0f - 2.0f * t);
    }
    opacity = (std::max)(0.0f, (std::min)(1.0f, opacity));

    // Draw line sketch
    if (g_state.prefs.showSketch) {
        float sketchSize = (std::min)(static_cast<float>(w), static_cast<float>(h)) * (g_state.isPreview ? 0.24f : 0.16f);
        float marginX = static_cast<float>(w) * 0.08f;
        float marginY = static_cast<float>(h) * 0.10f;
        float sx = marginX, sy = marginY;
        switch (g_state.currentPos) {
            case SketchPosition::LowerLeft:   sx = marginX; sy = h - marginY - sketchSize; break;
            case SketchPosition::LowerRight:  sx = w - marginX - sketchSize; sy = h - marginY - sketchSize; break;
            case SketchPosition::MiddleLeft:  sx = marginX; sy = (h - sketchSize) * 0.5f; break;
            case SketchPosition::MiddleRight: sx = w - marginX - sketchSize; sy = (h - sketchSize) * 0.5f; break;
            case SketchPosition::UpperLeft:   sx = marginX; sy = marginY; break;
            case SketchPosition::UpperRight:  sx = w - marginX - sketchSize; sy = marginY; break;
        }
        double revealDur = (std::max)(1.8, (std::min)(4.0, intervalSec * 0.35));
        float progress = static_cast<float>((std::min)(1.0, elapsedSec / revealDur));
        drawLineSketch(g, Gdiplus::RectF(sx, sy, sketchSize, sketchSize), g_state.currentTheme, progress, opacity);
    }

    // Typography
    float basePx = static_cast<float>(h) * (g_state.isPreview ? 0.075f : 0.052f);
    float fontPx = basePx * (static_cast<float>(g_state.prefs.fontScalePct) / 100.0f);
    fontPx = (std::max)(g_state.isPreview ? 9.0f : 18.0f, (std::min)(fontPx, static_cast<float>(h) * 0.14f));

    Gdiplus::FontFamily family(g_state.currentFont.c_str());
    Gdiplus::FontFamily fallback(L"Segoe UI");
    const Gdiplus::FontFamily* useFam = family.IsAvailable() ? &family : &fallback;

    int fontStyle = (g_state.prefs.typographyIndex == 1) ? Gdiplus::FontStyleItalic : Gdiplus::FontStyleRegular;
    Gdiplus::Font quoteFont(useFam, fontPx, fontStyle, Gdiplus::UnitPixel);
    Gdiplus::Font attrFont(useFam, (std::max)(8.0f, fontPx * 0.42f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::StringFormat fmt;
    if (g_state.prefs.alignmentIndex == 0) fmt.SetAlignment(Gdiplus::StringAlignmentNear);
    else if (g_state.prefs.alignmentIndex == 2) fmt.SetAlignment(Gdiplus::StringAlignmentFar);
    else fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
    fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    float padX = static_cast<float>(w) * 0.14f;
    float boxW = static_cast<float>(w) - padX * 2.0f;
    float boxH = static_cast<float>(h) * 0.60f;
    float boxY = (static_cast<float>(h) - boxH) * 0.5f;

    bool showAttr = g_state.prefs.showAttribution && !g_state.currentQuote.source.empty();
    Gdiplus::RectF quoteRect(padX, showAttr ? boxY - fontPx * 0.35f : boxY, boxW, boxH);

    BYTE textAlpha = static_cast<BYTE>(opacity * 245.0f);
    Gdiplus::SolidBrush textBrush(Gdiplus::Color(textAlpha, 245, 246, 248));
    g.DrawString(g_state.currentQuote.text.c_str(), -1, &quoteFont, quoteRect, &fmt, &textBrush);

    if (showAttr) {
        Gdiplus::RectF measured;
        g.MeasureString(g_state.currentQuote.text.c_str(), -1, &quoteFont, quoteRect, &fmt, &measured);
        std::wstring attr = L"\u2014 " + g_state.currentQuote.source;
        BYTE attrAlpha = static_cast<BYTE>(opacity * 155.0f);
        Gdiplus::SolidBrush attrBrush(Gdiplus::Color(attrAlpha, 195, 202, 214));
        Gdiplus::RectF attrRect(padX, measured.Y + measured.Height + fontPx * 0.35f, boxW, fontPx * 1.1f);
        Gdiplus::StringFormat attrFmt;
        attrFmt.SetAlignment(fmt.GetAlignment());
        attrFmt.SetLineAlignment(Gdiplus::StringAlignmentNear);
        g.DrawString(attr.c_str(), -1, &attrFont, attrRect, &attrFmt, &attrBrush);
    }

    Gdiplus::Graphics screenG(hdc);
    screenG.DrawImage(&backbuf, 0, 0);
}

// ---------------- Screen Saver Window Proc ----------------

LRESULT CALLBACK saverWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            if (!g_state.isPreview) {
                ShowCursor(FALSE);
            }
            if (g_state.windows.empty() || g_state.windows[0] == hwnd) {
                SetTimer(hwnd, kTimerId, 16, nullptr);
            }
            return 0;

        case WM_TIMER:
            if (wParam == kTimerId) {
                double elapsedSec = static_cast<double>(GetTickCount64() - g_state.quoteStartMs) / 1000.0;
                if (elapsedSec >= static_cast<double>(g_state.prefs.intervalSec)) {
                    g_state.advanceQuote();
                }
                for (HWND w : g_state.windows) {
                    InvalidateRect(w, nullptr, FALSE);
                }
            }
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            renderFrame(hdc, rc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_MOUSEMOVE:
            if (!g_state.isPreview) {
                POINT pt;
                GetCursorPos(&pt);
                if (!g_state.hasMousePos) {
                    g_state.initialMouse = pt;
                    g_state.hasMousePos = true;
                } else if (std::abs(pt.x - g_state.initialMouse.x) > 8 ||
                           std::abs(pt.y - g_state.initialMouse.y) > 8) {
                    PostQuitMessage(0);
                }
            }
            return 0;

        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (!g_state.isPreview) {
                PostQuitMessage(0);
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerId);
            if (!g_state.isPreview) {
                ShowCursor(TRUE);
            }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

BOOL CALLBACK monitorEnumProc(HMONITOR, HDC, LPRECT lprcMonitor, LPARAM lParam) {
    auto* rects = reinterpret_cast<std::vector<RECT>*>(lParam);
    rects->push_back(*lprcMonitor);
    return TRUE;
}

int runScreenSaver(HINSTANCE hInst, HWND previewParent) {
    g_state.init(hInst, previewParent != nullptr);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = saverWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kWndClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&wc);

    if (previewParent) {
        RECT rc;
        GetClientRect(previewParent, &rc);
        HWND hwnd = CreateWindowExW(0, kWndClass, L"Motivation ScreenSaver",
                                    WS_CHILD | WS_VISIBLE,
                                    0, 0, rc.right - rc.left, rc.bottom - rc.top,
                                    previewParent, nullptr, hInst, nullptr);
        if (!hwnd) return 1;
        g_state.windows.push_back(hwnd);
        SetTimer(hwnd, kTimerId, 33, nullptr);
    } else {
        std::vector<RECT> monitors;
        EnumDisplayMonitors(nullptr, nullptr, monitorEnumProc, reinterpret_cast<LPARAM>(&monitors));
        if (monitors.empty()) {
            monitors.push_back({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
        }
        for (const auto& m : monitors) {
            HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, kWndClass, L"Motivation ScreenSaver",
                                        WS_POPUP | WS_VISIBLE,
                                        m.left, m.top, m.right - m.left, m.bottom - m.top,
                                        nullptr, nullptr, hInst, nullptr);
            if (hwnd) g_state.windows.push_back(hwnd);
        }
        if (!g_state.windows.empty()) {
            SetTimer(g_state.windows[0], kTimerId, 16, nullptr);
            SetForegroundWindow(g_state.windows[0]);
        }
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

// ---------------- Native Windows Settings Dialog ----------------

struct SettingsDialogCtx {
    HINSTANCE hInst = nullptr;
    Prefs prefs;
    std::vector<Quote> customQuotes;
};

void updateSettingsLabels(HWND hDlg, SettingsDialogCtx* ctx) {
    int interval = static_cast<int>(SendDlgItemMessageW(hDlg, IDC_SLIDER_INTERVAL, TBM_GETPOS, 0, 0));
    int scale = static_cast<int>(SendDlgItemMessageW(hDlg, IDC_SLIDER_SCALE, TBM_GETPOS, 0, 0));
    std::wstring iv = std::to_wstring(interval) + L" sec";
    std::wstring sc = std::to_wstring(scale) + L"%";
    SetDlgItemTextW(hDlg, IDC_LABEL_INTERVAL, iv.c_str());
    SetDlgItemTextW(hDlg, IDC_LABEL_SCALE, sc.c_str());

    Prefs tmp = ctx->prefs;
    tmp.showOriginal = IsDlgButtonChecked(hDlg, IDC_CHECK_ORIGINAL) == BST_CHECKED;
    tmp.showMovie = IsDlgButtonChecked(hDlg, IDC_CHECK_MOVIE) == BST_CHECKED;
    tmp.showAnime = IsDlgButtonChecked(hDlg, IDC_CHECK_ANIME) == BST_CHECKED;
    tmp.showCustom = IsDlgButtonChecked(hDlg, IDC_CHECK_CUSTOM) == BST_CHECKED;

    size_t count = 0;
    auto builtIn = loadEmbeddedQuotes(ctx->hInst);
    for (const auto& q : builtIn) {
        if ((q.kind == QuoteKind::Original && tmp.showOriginal) ||
            (q.kind == QuoteKind::Movie && tmp.showMovie) ||
            (q.kind == QuoteKind::Anime && tmp.showAnime)) {
            ++count;
        }
    }
    if (tmp.showCustom) count += ctx->customQuotes.size();
    std::wstring cntText = std::to_wstring(count) + L" quotes in rotation";
    SetDlgItemTextW(hDlg, IDC_LABEL_COUNT, cntText.c_str());
}

void refreshCustomList(HWND hDlg, SettingsDialogCtx* ctx) {
    HWND hList = GetDlgItem(hDlg, IDC_LIST_CUSTOM);
    SendMessageW(hList, LB_RESETCONTENT, 0, 0);
    for (const auto& q : ctx->customQuotes) {
        std::wstring entry = q.text;
        if (!q.source.empty()) entry += L"  \u2014 " + q.source;
        SendMessageW(hList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(entry.c_str()));
    }
}

void populateSettingsControls(HWND hDlg, SettingsDialogCtx* ctx) {
    // Font list
    HWND hFont = GetDlgItem(hDlg, IDC_COMBO_FONT);
    SendMessageW(hFont, CB_RESETCONTENT, 0, 0);
    SendMessageW(hFont, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(Preset default)"));
    auto fonts = getInstalledEnglishFonts();
    for (const auto& f : fonts) {
        SendMessageW(hFont, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(f.c_str()));
    }
    if (ctx->prefs.fontFamily.empty()) {
        SendMessageW(hFont, CB_SETCURSEL, 0, 0);
    } else {
        LRESULT idx = SendMessageW(hFont, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                   reinterpret_cast<LPARAM>(ctx->prefs.fontFamily.c_str()));
        SendMessageW(hFont, CB_SETCURSEL, (idx != CB_ERR) ? static_cast<WPARAM>(idx) : 0, 0);
    }

    // Typography
    HWND hTypo = GetDlgItem(hDlg, IDC_COMBO_TYPOGRAPHY);
    SendMessageW(hTypo, CB_RESETCONTENT, 0, 0);
    SendMessageW(hTypo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Minimal"));
    SendMessageW(hTypo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Serif"));
    SendMessageW(hTypo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Monospaced"));
    SendMessageW(hTypo, CB_SETCURSEL, static_cast<WPARAM>(ctx->prefs.typographyIndex), 0);

    // Background
    HWND hBg = GetDlgItem(hDlg, IDC_COMBO_BACKGROUND);
    SendMessageW(hBg, CB_RESETCONTENT, 0, 0);
    SendMessageW(hBg, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Black"));
    SendMessageW(hBg, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Charcoal"));
    SendMessageW(hBg, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Midnight blue"));
    SendMessageW(hBg, CB_SETCURSEL, static_cast<WPARAM>(ctx->prefs.backgroundIndex), 0);

    // Alignment
    HWND hAlign = GetDlgItem(hDlg, IDC_COMBO_ALIGNMENT);
    SendMessageW(hAlign, CB_RESETCONTENT, 0, 0);
    SendMessageW(hAlign, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Left"));
    SendMessageW(hAlign, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Center"));
    SendMessageW(hAlign, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Right"));
    SendMessageW(hAlign, CB_SETCURSEL, static_cast<WPARAM>(ctx->prefs.alignmentIndex), 0);

    // Sliders
    SendDlgItemMessageW(hDlg, IDC_SLIDER_INTERVAL, TBM_SETRANGE, TRUE, MAKELPARAM(5, 120));
    SendDlgItemMessageW(hDlg, IDC_SLIDER_INTERVAL, TBM_SETTICFREQ, 15, 0);
    SendDlgItemMessageW(hDlg, IDC_SLIDER_INTERVAL, TBM_SETPOS, TRUE, ctx->prefs.intervalSec);

    SendDlgItemMessageW(hDlg, IDC_SLIDER_SCALE, TBM_SETRANGE, TRUE, MAKELPARAM(50, 160));
    SendDlgItemMessageW(hDlg, IDC_SLIDER_SCALE, TBM_SETTICFREQ, 10, 0);
    SendDlgItemMessageW(hDlg, IDC_SLIDER_SCALE, TBM_SETPOS, TRUE, ctx->prefs.fontScalePct);

    // Checkboxes
    CheckDlgButton(hDlg, IDC_CHECK_RANDOM_FONT, ctx->prefs.randomFontPerQuote ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHECK_SKETCH, ctx->prefs.showSketch ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHECK_ORIGINAL, ctx->prefs.showOriginal ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHECK_MOVIE, ctx->prefs.showMovie ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHECK_ANIME, ctx->prefs.showAnime ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHECK_CUSTOM, ctx->prefs.showCustom ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHECK_ATTRIBUTION, ctx->prefs.showAttribution ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHECK_SHUFFLE, ctx->prefs.shuffle ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHECK_AVOID_REPEAT, ctx->prefs.avoidRepeat ? BST_CHECKED : BST_UNCHECKED);

    // Cue banners on custom quote fields
    SendDlgItemMessageW(hDlg, IDC_EDIT_CUSTOM_QUOTE, EM_SETCUEBANNER, FALSE,
                        reinterpret_cast<LPARAM>(L"Add your own quote..."));
    SendDlgItemMessageW(hDlg, IDC_EDIT_CUSTOM_SOURCE, EM_SETCUEBANNER, FALSE,
                        reinterpret_cast<LPARAM>(L"Source (optional)"));

    refreshCustomList(hDlg, ctx);
    updateSettingsLabels(hDlg, ctx);
}

INT_PTR CALLBACK settingsDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = reinterpret_cast<SettingsDialogCtx*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    switch (msg) {
        case WM_INITDIALOG: {
            ctx = reinterpret_cast<SettingsDialogCtx*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
            populateSettingsControls(hDlg, ctx);
            return TRUE;
        }

        case WM_HSCROLL:
            if (ctx) updateSettingsLabels(hDlg, ctx);
            return TRUE;

        case WM_COMMAND:
            if (!ctx) return FALSE;
            switch (LOWORD(wParam)) {
                case IDC_CHECK_ORIGINAL:
                case IDC_CHECK_MOVIE:
                case IDC_CHECK_ANIME:
                case IDC_CHECK_CUSTOM:
                    updateSettingsLabels(hDlg, ctx);
                    return TRUE;

                case IDC_BTN_ADD_QUOTE: {
                    wchar_t qBuf[512] = {};
                    wchar_t sBuf[128] = {};
                    GetDlgItemTextW(hDlg, IDC_EDIT_CUSTOM_QUOTE, qBuf, 512);
                    GetDlgItemTextW(hDlg, IDC_EDIT_CUSTOM_SOURCE, sBuf, 128);
                    std::wstring qt = trimWide(qBuf);
                    std::wstring sr = trimWide(sBuf);
                    if (qt.empty()) {
                        MessageBoxW(hDlg, L"Type a quote first.", L"Motivation ScreenSaver", MB_OK | MB_ICONINFORMATION);
                        return TRUE;
                    }
                    ctx->customQuotes.push_back({QuoteKind::Custom, qt, sr});
                    SetDlgItemTextW(hDlg, IDC_EDIT_CUSTOM_QUOTE, L"");
                    SetDlgItemTextW(hDlg, IDC_EDIT_CUSTOM_SOURCE, L"");
                    refreshCustomList(hDlg, ctx);
                    updateSettingsLabels(hDlg, ctx);
                    return TRUE;
                }

                case IDC_BTN_DEL_QUOTE: {
                    LRESULT sel = SendDlgItemMessageW(hDlg, IDC_LIST_CUSTOM, LB_GETCURSEL, 0, 0);
                    if (sel != LB_ERR && static_cast<size_t>(sel) < ctx->customQuotes.size()) {
                        ctx->customQuotes.erase(ctx->customQuotes.begin() + sel);
                        refreshCustomList(hDlg, ctx);
                        updateSettingsLabels(hDlg, ctx);
                    }
                    return TRUE;
                }

                case IDC_BTN_RESET:
                    ctx->prefs = Prefs{};
                    populateSettingsControls(hDlg, ctx);
                    return TRUE;

                case IDOK: {
                    HWND hFont = GetDlgItem(hDlg, IDC_COMBO_FONT);
                    LRESULT fIdx = SendMessageW(hFont, CB_GETCURSEL, 0, 0);
                    if (fIdx <= 0) {
                        ctx->prefs.fontFamily.clear();
                    } else {
                        wchar_t fBuf[128] = {};
                        SendMessageW(hFont, CB_GETLBTEXT, static_cast<WPARAM>(fIdx), reinterpret_cast<LPARAM>(fBuf));
                        ctx->prefs.fontFamily = fBuf;
                    }
                    ctx->prefs.randomFontPerQuote = IsDlgButtonChecked(hDlg, IDC_CHECK_RANDOM_FONT) == BST_CHECKED;
                    ctx->prefs.typographyIndex = static_cast<int>(SendDlgItemMessageW(hDlg, IDC_COMBO_TYPOGRAPHY, CB_GETCURSEL, 0, 0));
                    ctx->prefs.backgroundIndex = static_cast<int>(SendDlgItemMessageW(hDlg, IDC_COMBO_BACKGROUND, CB_GETCURSEL, 0, 0));
                    ctx->prefs.alignmentIndex = static_cast<int>(SendDlgItemMessageW(hDlg, IDC_COMBO_ALIGNMENT, CB_GETCURSEL, 0, 0));
                    ctx->prefs.intervalSec = static_cast<int>(SendDlgItemMessageW(hDlg, IDC_SLIDER_INTERVAL, TBM_GETPOS, 0, 0));
                    ctx->prefs.fontScalePct = static_cast<int>(SendDlgItemMessageW(hDlg, IDC_SLIDER_SCALE, TBM_GETPOS, 0, 0));
                    ctx->prefs.showSketch = IsDlgButtonChecked(hDlg, IDC_CHECK_SKETCH) == BST_CHECKED;
                    ctx->prefs.showOriginal = IsDlgButtonChecked(hDlg, IDC_CHECK_ORIGINAL) == BST_CHECKED;
                    ctx->prefs.showMovie = IsDlgButtonChecked(hDlg, IDC_CHECK_MOVIE) == BST_CHECKED;
                    ctx->prefs.showAnime = IsDlgButtonChecked(hDlg, IDC_CHECK_ANIME) == BST_CHECKED;
                    ctx->prefs.showCustom = IsDlgButtonChecked(hDlg, IDC_CHECK_CUSTOM) == BST_CHECKED;
                    ctx->prefs.showAttribution = IsDlgButtonChecked(hDlg, IDC_CHECK_ATTRIBUTION) == BST_CHECKED;
                    ctx->prefs.shuffle = IsDlgButtonChecked(hDlg, IDC_CHECK_SHUFFLE) == BST_CHECKED;
                    ctx->prefs.avoidRepeat = IsDlgButtonChecked(hDlg, IDC_CHECK_AVOID_REPEAT) == BST_CHECKED;

                    savePrefs(ctx->prefs);
                    saveCustomQuotes(ctx->customQuotes);
                    EndDialog(hDlg, IDOK);
                    return TRUE;
                }

                case IDCANCEL:
                    EndDialog(hDlg, IDCANCEL);
                    return TRUE;
            }
            break;
    }
    return FALSE;
}

int runSettingsDialog(HINSTANCE hInst, HWND parent) {
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    SettingsDialogCtx ctx;
    ctx.hInst = hInst;
    ctx.prefs = loadPrefs();
    ctx.customQuotes = loadCustomQuotes();

    DialogBoxParamW(hInst, MAKEINTRESOURCEW(IDD_SETTINGS), parent, settingsDlgProc, reinterpret_cast<LPARAM>(&ctx));
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int) {
    SetProcessDPIAware();

    Gdiplus::GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr);

    std::wstring cmd = lpCmdLine ? trimWide(lpCmdLine) : L"";
    std::wstring low = toLowerWide(cmd);

    int exitCode = 0;
    if (low.empty() || low.rfind(L"/s", 0) == 0 || low.rfind(L"-s", 0) == 0) {
        exitCode = runScreenSaver(hInstance, nullptr);
    } else if (low.rfind(L"/p", 0) == 0 || low.rfind(L"-p", 0) == 0) {
        size_t pos = 2;
        while (pos < cmd.size() && (cmd[pos] == L' ' || cmd[pos] == L':')) ++pos;
        HWND parent = nullptr;
        if (pos < cmd.size()) {
            parent = reinterpret_cast<HWND>(static_cast<uintptr_t>(std::stoull(cmd.substr(pos))));
        }
        if (parent) {
            exitCode = runScreenSaver(hInstance, parent);
        }
    } else if (low.rfind(L"/c", 0) == 0 || low.rfind(L"-c", 0) == 0) {
        HWND parent = nullptr;
        size_t colon = cmd.find(L':');
        if (colon != std::wstring::npos && colon + 1 < cmd.size()) {
            try {
                parent = reinterpret_cast<HWND>(static_cast<uintptr_t>(std::stoull(cmd.substr(colon + 1))));
            } catch (...) {
                parent = nullptr;
            }
        }
        exitCode = runSettingsDialog(hInstance, parent);
    } else {
        exitCode = runScreenSaver(hInstance, nullptr);
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return exitCode;
}
