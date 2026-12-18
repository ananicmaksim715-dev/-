// Native Windows interface. All mathematical evaluation is delegated to calculator.hpp.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <windowsx.h>

#include "calculator.hpp"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <iomanip>
#include <iterator>
#include <locale>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr COLORREF Background = RGB(245, 247, 251);
constexpr COLORREF White = RGB(255, 255, 255);
constexpr COLORREF Ink = RGB(26, 36, 54);
constexpr COLORREF Muted = RGB(100, 112, 132);
constexpr COLORREF Border = RGB(219, 225, 235);
constexpr COLORREF Accent = RGB(48, 86, 176);
constexpr COLORREF AccentLight = RGB(231, 238, 253);
constexpr COLORREF KeyBackground = RGB(235, 239, 246);
constexpr COLORREF ErrorColor = RGB(173, 45, 50);
constexpr UINT GraphReady = WM_APP + 1;
constexpr UINT StartPlot = WM_APP + 2;
constexpr UINT StartSmoke = WM_APP + 3;
constexpr UINT_PTR SmokeTimer = 71;
constexpr UINT_PTR SmokeGuardTimer = 72;
constexpr int EditLimit = 4096;
constexpr int GraphLimit = 512;
constexpr int GraphSamples = 801;

enum Id : int {
    ModeScientific = 101, ModeProgrammer, ModeGraph,
    SciExpression = 201, SciAngle, SciResult, HistoryList, HistoryRecall,
    HistoryInsert, HistoryClear, MemoryLabel,
    ProgExpression = 301, ProgBase, ProgWord, ProgHex, ProgDecimal,
    ProgSigned, ProgOctal, ProgBinary,
    GraphExpression = 401, GraphXMin, GraphXMax, GraphYMin, GraphYMax,
    GraphAngle, GraphBuild, GraphPlot, GraphHint,
    SciKeyFirst = 1000, ProgKeyFirst = 2000
};

enum class Mode { Scientific, Programmer, Graph };

struct Key {
    const wchar_t* caption;
    const wchar_t* insertion;
    int action = 0;
};

enum Action { Insert, Clear, Backspace, Calculate, MemoryClear, MemoryRecall,
              MemoryAdd, MemorySubtract, Negate };

const Key ScientificKeys[] = {
    {L"MC", L"", MemoryClear}, {L"MR", L"", MemoryRecall},
    {L"M+", L"", MemoryAdd}, {L"M−", L"", MemorySubtract},
    {L"C", L"", Clear}, {L"⌫", L"", Backspace},
    {L"sin", L"sin("}, {L"cos", L"cos("}, {L"tan", L"tan("},
    {L"(", L"("}, {L")", L")"}, {L"÷", L"/"},
    {L"asin", L"asin("}, {L"acos", L"acos("}, {L"atan", L"atan("},
    {L"√", L"sqrt("}, {L"xʸ", L"^"}, {L"×", L"*"},
    {L"7", L"7"}, {L"8", L"8"}, {L"9", L"9"},
    {L"ln", L"ln("}, {L"log", L"log("}, {L"−", L"-"},
    {L"4", L"4"}, {L"5", L"5"}, {L"6", L"6"},
    {L"abs", L"abs("}, {L"exp", L"exp("}, {L"+", L"+"},
    {L"1", L"1"}, {L"2", L"2"}, {L"3", L"3"},
    {L"π", L"pi"}, {L"e", L"e"}, {L"x!", L"!"},
    {L"0", L"0"}, {L".", L"."}, {L"ans", L"ans"},
    {L"1/x", L"1/("}, {L"+/−", L"", Negate},
    {L"=", L"", Calculate}
};

const Key ProgrammerKeys[] = {
    {L"A", L"A"}, {L"B", L"B"}, {L"C", L"C"}, {L"D", L"D"},
    {L"E", L"E"}, {L"F", L"F"}, {L"⌫", L"", Backspace}, {L"AC", L"", Clear},
    {L"7", L"7"}, {L"8", L"8"}, {L"9", L"9"}, {L"(", L"("},
    {L")", L")"}, {L"AND", L" & "}, {L"OR", L" | "}, {L"XOR", L" ^ "},
    {L"4", L"4"}, {L"5", L"5"}, {L"6", L"6"}, {L"+", L"+"},
    {L"−", L"-"}, {L"NOT", L"~"}, {L"<<", L" << "}, {L">>", L" >> "},
    {L"1", L"1"}, {L"2", L"2"}, {L"3", L"3"}, {L"×", L"*"},
    {L"÷", L"/"}, {L"%", L"%"}, {L"0", L"0"}, {L"=", L"", Calculate}
};

std::wstring Wide(const std::string& value) {
    if (value.empty()) return {};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (!count) return L"Не удалось прочитать сообщение об ошибке.";
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), &result[0], count);
    return result;
}

std::string Utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
        value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (!count) throw calc::CalcError("Некорректный символ Unicode");
    std::string result(static_cast<std::size_t>(count), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), &result[0], count, nullptr, nullptr);
    return result;
}

std::wstring GetText(HWND control) {
    const int count = GetWindowTextLengthW(control);
    std::wstring text(static_cast<std::size_t>(count) + 1, L'\0');
    GetWindowTextW(control, &text[0], count + 1);
    text.resize(static_cast<std::size_t>(count));
    return text;
}

void SetText(HWND control, const std::wstring& value) {
    SetWindowTextW(control, value.c_str());
}

void Fill(HDC dc, const RECT& rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void Line(HDC dc, int x1, int y1, int x2, int y2, COLORREF color, int width = 1) {
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, x1, y1, nullptr);
    LineTo(dc, x2, y2);
    SelectObject(dc, old);
    DeleteObject(pen);
}

std::wstring Compact(double number) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(4) << number;
    return Wide(stream.str());
}

std::wstring ExactNumber(double number) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(std::numeric_limits<double>::max_digits10) << number;
    return Wide(stream.str());
}

struct HistoryEntry {
    std::wstring expression;
    std::wstring result;
    calc::AngleUnit angle = calc::AngleUnit::Degrees;
    double value = 0.0;
};

struct PlotPoint { double x = 0; double y = 0; bool valid = false; };

struct GraphData {
    double xmin = -10, xmax = 10, ymin = -2, ymax = 2;
    std::wstring expression;
    std::vector<PlotPoint> points;
    std::size_t invalid = 0;
    std::wstring firstError;
};

class Application;
LRESULT CALLBACK WindowProcedure(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK PlotProcedure(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK EditProcedure(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

class Application {
public:
    HINSTANCE instance = nullptr;
    HWND window = nullptr;
    HWND plotWindow = nullptr;
    int dpi = 96;
    int clientWidth = 1100, clientHeight = 730, actualClientHeight = 730;
    Mode mode = Mode::Scientific;
    HFONT font = nullptr, smallFont = nullptr, titleFont = nullptr;
    HFONT resultFont = nullptr, monoFont = nullptr, strongFont = nullptr;
    HBRUSH whiteBrush = nullptr, backgroundBrush = nullptr;
    std::vector<HWND> scientificControls, programmerControls, graphControls;
    std::vector<HistoryEntry> history;
    calc::ScientificCalculator scientific;
    calc::ProgrammerCalculator programmer;
    double answer = 0.0, displayedValue = 0.0, memory = 0.0;
    unsigned inputBase = 10, wordBits = 64;
    std::uint64_t programmerValue = 0;
    bool replaceScientific = false, replaceProgrammer = false;
    bool errorStatus = false, graphBusy = false, creating = false;
    std::wstring status = L"Enter — вычислить. Esc — очистить. Десятичный разделитель — точка.";
    std::unique_ptr<GraphData> graph;
    std::unique_ptr<GraphData> pendingGraph;
    std::mutex graphMutex;
    std::thread graphThread;
    std::atomic<bool> closing{false};
    bool smoke = false, keepOpen = false;
    int smokeStep = 0, smokeFailures = 0;
    std::string smokeLog;
    std::wstring screenshotsDirectory;

    ~Application() {
        closing = true;
        if (graphThread.joinable()) graphThread.join();
        for (HFONT item : {font, smallFont, titleFont, resultFont, monoFont, strongFont})
            if (item) DeleteObject(item);
        if (whiteBrush) DeleteObject(whiteBrush);
        if (backgroundBrush) DeleteObject(backgroundBrush);
    }

    int S(int value) const { return MulDiv(value, dpi, 96); }
    int Y(int value) const { return MulDiv(S(value), actualClientHeight, clientHeight); }
    HWND Control(int id) const { return GetDlgItem(window, id); }

    HWND Add(const wchar_t* type, const wchar_t* caption, DWORD style, int id,
             std::vector<HWND>* group = nullptr, DWORD extended = 0) {
        HWND child = CreateWindowExW(extended, type, caption,
            WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        if (group) group->push_back(child);
        return child;
    }

    HWND Button(const wchar_t* caption, int id, std::vector<HWND>* group = nullptr) {
        return Add(L"BUTTON", caption, WS_TABSTOP | BS_OWNERDRAW, id, group);
    }

    HWND Edit(const wchar_t* text, int id, std::vector<HWND>& group,
              bool readonly = false) {
        HWND edit = Add(L"EDIT", text, WS_TABSTOP | ES_AUTOHSCROLL |
            (readonly ? ES_READONLY : 0), id, &group, WS_EX_CLIENTEDGE);
        SendMessageW(edit, EM_SETLIMITTEXT, EditLimit, 0);
        SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
            MAKELPARAM(S(10), S(10)));
        if (!readonly) SetWindowSubclass(edit, EditProcedure, 1,
            reinterpret_cast<DWORD_PTR>(this));
        return edit;
    }

    HWND Combo(int id, std::vector<HWND>& group,
               const std::vector<std::wstring>& values, int selection) {
        HWND combo = Add(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST |
            WS_VSCROLL, id, &group);
        for (const auto& value : values)
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value.c_str()));
        SendMessageW(combo, CB_SETCURSEL, selection, 0);
        return combo;
    }

    void MakeFonts() {
        auto create = [&](int points, int weight, const wchar_t* face) {
            return CreateFontW(-MulDiv(points, dpi, 72), 0, 0, 0, weight,
                FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_DONTCARE, face);
        };
        font = create(11, FW_NORMAL, L"Segoe UI");
        smallFont = create(9, FW_NORMAL, L"Segoe UI");
        titleFont = create(23, FW_SEMIBOLD, L"Segoe UI");
        resultFont = create(27, FW_NORMAL, L"Segoe UI");
        monoFont = create(11, FW_NORMAL, L"Consolas");
        strongFont = create(12, FW_SEMIBOLD, L"Segoe UI");
    }

    void RefreshFonts() {
        const HFONT oldFonts[] = {font, smallFont, titleFont, resultFont, monoFont, strongFont};
        MakeFonts();
        for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        SendMessageW(Control(SciResult), WM_SETFONT, reinterpret_cast<WPARAM>(resultFont), TRUE);
        for (int id : {ProgHex, ProgDecimal, ProgSigned, ProgOctal, ProgBinary})
            SendMessageW(Control(id), WM_SETFONT, reinterpret_cast<WPARAM>(monoFont), TRUE);
        SendMessageW(Control(HistoryList), LB_SETITEMHEIGHT, 0, S(57));
        for (HFONT item : oldFonts) if (item) DeleteObject(item);
    }

    void CreateControls() {
        creating = true;
        MakeFonts();
        whiteBrush = CreateSolidBrush(White);
        backgroundBrush = CreateSolidBrush(Background);
        Button(L"Инженерный", ModeScientific);
        Button(L"Программист", ModeProgrammer);
        Button(L"График функции", ModeGraph);

        Edit(L"", SciExpression, scientificControls);
        Combo(SciAngle, scientificControls, {L"DEG · градусы", L"RAD · радианы"}, 0);
        HWND result = Edit(L"0", SciResult, scientificControls, true);
        SendMessageW(result, WM_SETFONT, reinterpret_cast<WPARAM>(resultFont), FALSE);
        for (int i = 0; i < static_cast<int>(std::size(ScientificKeys)); ++i)
            Button(ScientificKeys[i].caption, SciKeyFirst + i, &scientificControls);
        HWND historyList = Add(L"LISTBOX", L"", WS_TABSTOP | WS_VSCROLL |
            LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
            HistoryList, &scientificControls, WS_EX_CLIENTEDGE);
        SendMessageW(historyList, LB_SETITEMHEIGHT, 0, S(57));
        Button(L"Вернуть выражение", HistoryRecall, &scientificControls);
        Button(L"Вставить результат", HistoryInsert, &scientificControls);
        Button(L"Очистить историю", HistoryClear, &scientificControls);
        Add(L"STATIC", L"Память: 0", SS_LEFT | SS_NOPREFIX,
            MemoryLabel, &scientificControls);

        Edit(L"0", ProgExpression, programmerControls);
        Combo(ProgBase, programmerControls,
            {L"BIN · 2", L"OCT · 8", L"DEC · 10", L"HEX · 16"}, 2);
        Combo(ProgWord, programmerControls,
            {L"8 бит", L"16 бит", L"32 бита", L"64 бита"}, 3);
        for (int id : {ProgHex, ProgDecimal, ProgSigned, ProgOctal, ProgBinary}) {
            HWND edit = Edit(L"0", id, programmerControls, true);
            SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(monoFont), FALSE);
        }
        for (int i = 0; i < static_cast<int>(std::size(ProgrammerKeys)); ++i)
            Button(ProgrammerKeys[i].caption, ProgKeyFirst + i, &programmerControls);

        Edit(L"sin(x)", GraphExpression, graphControls);
        Edit(L"-10", GraphXMin, graphControls);
        Edit(L"10", GraphXMax, graphControls);
        Edit(L"-2", GraphYMin, graphControls);
        Edit(L"2", GraphYMax, graphControls);
        Combo(GraphAngle, graphControls, {L"DEG", L"RAD"}, 1);
        Button(L"Построить", GraphBuild, &graphControls);
        Add(L"STATIC", L"Пример: sin(x), x^2, 1/x, sqrt(x). Умножение записывается через *.",
            SS_LEFT | SS_NOPREFIX, GraphHint, &graphControls);
        plotWindow = CreateWindowExW(0, L"CalculatorPlotWindow", L"",
            WS_CHILD | WS_VISIBLE, 0, 0, 100, 100, window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(GraphPlot)), instance, this);
        graphControls.push_back(plotWindow);
        UpdateProgrammerValues();
        creating = false;
        ShowMode(mode);
    }

    void Position(int id, int x, int y, int width, int height) {
        MoveWindow(Control(id), S(x), Y(y), S(std::max(width, 1)),
            Y(std::max(height, 1)), TRUE);
    }

    int LeftWidth() const {
        const int right = std::max(270, std::min(340, clientWidth / 3));
        return clientWidth - 72 - right;
    }

    void Layout() {
        if (!Control(ModeScientific)) return;
        RECT rect{};
        GetClientRect(window, &rect);
        clientWidth = MulDiv(rect.right, 96, dpi);
        actualClientHeight = std::max(1, MulDiv(rect.bottom, 96, dpi));
        // Compact vertical layout remains usable on a laptop with a high display scale.
        clientHeight = std::max(680, actualClientHeight);
        const int total = clientWidth - 48;
        const int tab = std::min(220, (total - 20) / 3);
        Position(ModeScientific, 24, 83, tab, 42);
        Position(ModeProgrammer, 34 + tab, 83, tab, 42);
        Position(ModeGraph, 44 + 2 * tab, 83, tab, 42);

        const int left = LeftWidth();
        const int rightX = left + 48;
        const int rightWidth = clientWidth - rightX - 24;
        Position(SciAngle, left - 132, 145, 156, 140);
        Position(SciExpression, 24, 184, left, 42);
        Position(SciResult, 24, 258, left, 54);
        const int keyTop = 328;
        const int keyHeight = std::max(29, (clientHeight - keyTop - 43 - 6 * 6) / 7);
        const int keyWidth = (left - 5 * 7) / 6;
        for (int i = 0; i < static_cast<int>(std::size(ScientificKeys)); ++i)
            Position(SciKeyFirst + i, 24 + (i % 6) * (keyWidth + 7),
                keyTop + (i / 6) * (keyHeight + 6),
                i % 6 == 5 ? left - 5 * (keyWidth + 7) : keyWidth, keyHeight);
        Position(MemoryLabel, rightX, 182, rightWidth, 24);
        const int historyBottom = clientHeight - 185;
        Position(HistoryList, rightX, 215, rightWidth, std::max(100, historyBottom - 215));
        Position(HistoryRecall, rightX, historyBottom + 10, rightWidth, 34);
        Position(HistoryInsert, rightX, historyBottom + 51, rightWidth, 34);
        Position(HistoryClear, rightX, historyBottom + 92, rightWidth, 34);

        Position(ProgBase, clientWidth - 318, 145, 146, 180);
        Position(ProgWord, clientWidth - 160, 145, 136, 180);
        Position(ProgExpression, 24, 184, total, 42);
        const int valuesTop = 248;
        for (int i = 0; i < 5; ++i)
            Position(ProgHex + i, 190, valuesTop + i * 42, clientWidth - 214, 34);
        const int programKeyTop = 472;
        const int programKeyHeight = std::max(29,
            (clientHeight - programKeyTop - 43 - 3 * 7) / 4);
        const int programKeyWidth = (total - 7 * 7) / 8;
        for (int i = 0; i < static_cast<int>(std::size(ProgrammerKeys)); ++i)
            Position(ProgKeyFirst + i, 24 + (i % 8) * (programKeyWidth + 7),
                programKeyTop + (i / 8) * (programKeyHeight + 7),
                i % 8 == 7 ? total - 7 * (programKeyWidth + 7) : programKeyWidth,
                programKeyHeight);

        Position(GraphExpression, 24, 181, total - 154, 42);
        Position(GraphBuild, clientWidth - 163, 181, 139, 42);
        const int rangeWidth = 130;
        Position(GraphXMin, 24, 258, rangeWidth, 34);
        Position(GraphXMax, 170, 258, rangeWidth, 34);
        Position(GraphYMin, 316, 258, rangeWidth, 34);
        Position(GraphYMax, 462, 258, rangeWidth, 34);
        Position(GraphAngle, 608, 258, 104, 120);
        Position(GraphHint, 24, 307, total, 23);
        Position(GraphPlot, 24, 341, total, std::max(180, clientHeight - 385));
        InvalidateRect(window, nullptr, TRUE);
    }

    void ShowMode(Mode next) {
        mode = next;
        for (HWND item : scientificControls) ShowWindow(item, mode == Mode::Scientific ? SW_SHOW : SW_HIDE);
        for (HWND item : programmerControls) ShowWindow(item, mode == Mode::Programmer ? SW_SHOW : SW_HIDE);
        for (HWND item : graphControls) ShowWindow(item, mode == Mode::Graph ? SW_SHOW : SW_HIDE);
        SetStatus(mode == Mode::Scientific
            ? L"Enter — вычислить. Esc — очистить. Десятичный разделитель — точка."
            : mode == Mode::Programmer
            ? L"Целые числа. Сдвиги логические. Переполнение обрезается до выбранной разрядности."
            : L"Enter — построить. Недопустимые точки и резкие скачки пропускаются.");
        Layout();
        SetFocus(Control(mode == Mode::Scientific ? SciExpression :
            mode == Mode::Programmer ? ProgExpression : GraphExpression));
    }

    void SetStatus(const std::wstring& text, bool error = false) {
        status = text;
        errorStatus = error;
        RECT rect{};
        GetClientRect(window, &rect);
        rect.top = std::max(0L, rect.bottom - static_cast<LONG>(S(35)));
        InvalidateRect(window, &rect, TRUE);
    }

    void Error(const calc::CalcError& error, HWND edit) {
        const auto text = GetText(edit);
        std::size_t position = error.position();
        // The parser reports an UTF-8 byte position; EDIT selects UTF-16 code units.
        std::size_t widePosition = 0;
        try {
            const auto bytes = Utf8(text);
            position = std::min(position, bytes.size());
            const int count = MultiByteToWideChar(CP_UTF8, 0, bytes.data(),
                static_cast<int>(position), nullptr, 0);
            widePosition = count > 0 ? static_cast<std::size_t>(count) : 0;
        } catch (...) { widePosition = std::min(position, text.size()); }
        std::wstring message = Wide(error.what()) + L" · позиция " + std::to_wstring(widePosition + 1);
        SetStatus(message, true);
        SetFocus(edit);
        SendMessageW(edit, EM_SETSEL, static_cast<WPARAM>(widePosition),
            static_cast<LPARAM>(std::min(widePosition + 1, text.size())));
        SendMessageW(edit, EM_SCROLLCARET, 0, 0);
    }

    void InsertText(HWND edit, const std::wstring& token, bool& replace) {
        std::wstring current = GetText(edit);
        const bool continuation = token == L"+" || token == L"-" || token == L"*" ||
            token == L"/" || token == L"^" || token == L"!" || token == L"%" ||
            token == L" & " || token == L" | " || token == L" ^ " ||
            token == L" << " || token == L" >> ";
        if (replace) {
            if (continuation) {
                SetText(edit, edit == Control(SciExpression) ? L"(" + ExactNumber(answer) + L")" :
                    Wide(calc::ProgrammerCalculator::format(programmerValue, inputBase, wordBits)));
                SendMessageW(edit, EM_SETSEL, -1, -1);
            } else SetText(edit, L"");
            replace = false;
            current = GetText(edit);
        }
        DWORD start = 0, end = 0;
        SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
        if (current.size() - (end - start) + token.size() > EditLimit) {
            SetStatus(L"Выражение не должно превышать 4096 символов.", true);
            return;
        }
        SendMessageW(edit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(token.c_str()));
        SetFocus(edit);
    }

    void Back(HWND edit, bool& replace) {
        replace = false;
        DWORD start = 0, end = 0;
        SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
        if (start == end && start > 0) --start;
        SendMessageW(edit, EM_SETSEL, start, end);
        SendMessageW(edit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
        SetFocus(edit);
    }

    bool EvaluateScientific(bool saveHistory = true) {
        const auto expression = GetText(Control(SciExpression));
        try {
            scientific.setAngleUnit(SendMessageW(Control(SciAngle), CB_GETCURSEL, 0, 0) == 0
                ? calc::AngleUnit::Degrees : calc::AngleUnit::Radians);
            const double value = scientific.evaluate(Utf8(expression), 0.0, answer);
            answer = value;
            displayedValue = value;
            const std::wstring result = Wide(calc::formatNumber(value));
            SetText(Control(SciResult), result);
            replaceScientific = true;
            if (saveHistory) {
                if (history.size() >= 100) {
                    history.erase(history.begin());
                    SendMessageW(Control(HistoryList), LB_DELETESTRING, 0, 0);
                }
                history.push_back({expression, result, scientific.angleUnit(), value});
                SendMessageW(Control(HistoryList), LB_ADDSTRING, 0,
                    reinterpret_cast<LPARAM>(expression.c_str()));
                SendMessageW(Control(HistoryList), LB_SETCURSEL, history.size() - 1, 0);
                InvalidateRect(Control(HistoryList), nullptr, TRUE);
            }
            SetStatus(L"Вычислено. ans хранит последний результат; значение можно скопировать из поля результата.");
            return true;
        } catch (const calc::CalcError& error) { Error(error, Control(SciExpression)); }
          catch (const std::exception& error) { SetStatus(Wide(error.what()), true); }
        return false;
    }

    bool EvaluateProgrammer() {
        try {
            programmerValue = programmer.evaluate(Utf8(GetText(Control(ProgExpression))), wordBits, inputBase);
            UpdateProgrammerValues();
            replaceProgrammer = true;
            SetStatus(L"Вычислено. DEC со знаком использует дополнительный код выбранной разрядности.");
            return true;
        } catch (const calc::CalcError& error) { Error(error, Control(ProgExpression)); }
          catch (const std::exception& error) { SetStatus(Wide(error.what()), true); }
        return false;
    }

    void UpdateProgrammerValues() {
        if (wordBits < 64) programmerValue &= (std::uint64_t{1} << wordBits) - 1;
        SetText(Control(ProgHex), Wide(calc::ProgrammerCalculator::format(programmerValue, 16, wordBits)));
        SetText(Control(ProgDecimal), Wide(calc::ProgrammerCalculator::format(programmerValue, 10, wordBits)));
        SetText(Control(ProgSigned), Wide(calc::ProgrammerCalculator::signedDecimal(programmerValue, wordBits)));
        SetText(Control(ProgOctal), Wide(calc::ProgrammerCalculator::format(programmerValue, 8, wordBits)));
        SetText(Control(ProgBinary), Wide(calc::ProgrammerCalculator::format(programmerValue, 2, wordBits)));
        for (int i = 0; i < static_cast<int>(std::size(ProgrammerKeys)); ++i) {
            const wchar_t* token = ProgrammerKeys[i].insertion;
            if (token[0] && token[1] == L'\0') {
                int digit = -1;
                if (token[0] >= L'0' && token[0] <= L'9') digit = token[0] - L'0';
                else if (token[0] >= L'A' && token[0] <= L'F') digit = token[0] - L'A' + 10;
                if (digit >= 0) EnableWindow(Control(ProgKeyFirst + i),
                    static_cast<unsigned>(digit) < inputBase);
            }
        }
    }

    void ChangeProgrammerFormat(bool baseChanged) {
        const unsigned bases[] = {2, 8, 10, 16};
        const unsigned widths[] = {8, 16, 32, 64};
        const auto baseSelection = SendMessageW(Control(ProgBase), CB_GETCURSEL, 0, 0);
        const auto wordSelection = SendMessageW(Control(ProgWord), CB_GETCURSEL, 0, 0);
        if (baseSelection < 0 || wordSelection < 0) return;
        try {
            if (!GetText(Control(ProgExpression)).empty())
                programmerValue = programmer.evaluate(Utf8(GetText(Control(ProgExpression))), wordBits, inputBase);
            inputBase = bases[baseSelection];
            wordBits = widths[wordSelection];
            UpdateProgrammerValues();
            SetText(Control(ProgExpression), Wide(calc::ProgrammerCalculator::format(programmerValue, inputBase, wordBits)));
            replaceProgrammer = true;
            SetStatus(baseChanged ? L"Значение переведено в выбранную систему счисления."
                : L"Разрядность изменена; сохранены младшие биты значения.");
        } catch (const calc::CalcError& error) {
            for (int i = 0; i < 4; ++i) {
                if (bases[i] == inputBase) SendMessageW(Control(ProgBase), CB_SETCURSEL, i, 0);
                if (widths[i] == wordBits) SendMessageW(Control(ProgWord), CB_SETCURSEL, i, 0);
            }
            Error(error, Control(ProgExpression));
        }
    }

    void ScientificKey(int index) {
        if (index < 0 || index >= static_cast<int>(std::size(ScientificKeys))) return;
        const auto& key = ScientificKeys[index];
        HWND edit = Control(SciExpression);
        switch (key.action) {
        case Calculate: EvaluateScientific(); break;
        case Clear: SetText(edit, L""); SetText(Control(SciResult), L"0"); displayedValue = 0.0;
            replaceScientific = false; SetFocus(edit); SetStatus(L"Выражение очищено. ans, память и история сохранены."); break;
        case Backspace: Back(edit, replaceScientific); break;
        case MemoryClear: memory = 0; UpdateMemory(); break;
        case MemoryRecall: InsertText(edit, L"(" + ExactNumber(memory) + L")", replaceScientific); break;
        case MemoryAdd: case MemorySubtract:
            if (replaceScientific || GetText(edit).empty() || EvaluateScientific(false)) {
                const double next = key.action == MemoryAdd ? memory + displayedValue : memory - displayedValue;
                if (!calc::Math::isFinite(next)) { SetStatus(L"Переполнение памяти калькулятора.", true); break; }
                memory = next;
                UpdateMemory();
            }
            break;
        case Negate: {
            std::wstring text = replaceScientific ? ExactNumber(answer) : GetText(edit);
            if (text.empty()) text = L"0";
            if (text.size() + 3 <= EditLimit) {
                SetText(edit, L"-(" + text + L")");
                SendMessageW(edit, EM_SETSEL, -1, -1);
                replaceScientific = false;
                SetFocus(edit);
            }
            break;
        }
        default: InsertText(edit, key.insertion, replaceScientific); break;
        }
    }

    void UpdateMemory() {
        SetText(Control(MemoryLabel), L"Память: " + Wide(calc::formatNumber(memory)));
        SetStatus(L"Память обновлена: " + Wide(calc::formatNumber(memory)));
    }

    void ProgrammerKey(int index) {
        if (index < 0 || index >= static_cast<int>(std::size(ProgrammerKeys))) return;
        const auto& key = ProgrammerKeys[index];
        switch (key.action) {
        case Calculate: EvaluateProgrammer(); break;
        case Clear: SetText(Control(ProgExpression), L""); programmerValue = 0;
            UpdateProgrammerValues(); replaceProgrammer = false; SetFocus(Control(ProgExpression)); break;
        case Backspace: Back(Control(ProgExpression), replaceProgrammer); break;
        default: InsertText(Control(ProgExpression), key.insertion, replaceProgrammer); break;
        }
    }

    void RecallHistory(bool resultOnly) {
        const LRESULT selection = SendMessageW(Control(HistoryList), LB_GETCURSEL, 0, 0);
        if (selection < 0 || static_cast<std::size_t>(selection) >= history.size()) {
            SetStatus(L"Сначала выберите запись в истории.");
            return;
        }
        const auto& item = history[static_cast<std::size_t>(selection)];
        if (resultOnly) InsertText(Control(SciExpression), L"(" + ExactNumber(item.value) + L")", replaceScientific);
        else {
            SetText(Control(SciExpression), item.expression);
            SendMessageW(Control(SciAngle), CB_SETCURSEL,
                item.angle == calc::AngleUnit::Degrees ? 0 : 1, 0);
            replaceScientific = false;
            SendMessageW(Control(SciExpression), EM_SETSEL, -1, -1);
            SetFocus(Control(SciExpression));
        }
    }

    void BuildGraph() {
        if (graphBusy) return;
        const std::wstring expression = GetText(Control(GraphExpression));
        if (expression.size() > GraphLimit) {
            SetStatus(L"Для графика допустимо не более 512 символов в выражении.", true);
            SetFocus(Control(GraphExpression));
            return;
        }
        auto data = std::make_unique<GraphData>();
        data->expression = expression;
        const auto angle = SendMessageW(Control(GraphAngle), CB_GETCURSEL, 0, 0) == 0
            ? calc::AngleUnit::Degrees : calc::AngleUnit::Radians;
        calc::ScientificCalculator rangeCalculator(calc::AngleUnit::Radians);
        const int ids[] = {GraphXMin, GraphXMax, GraphYMin, GraphYMax};
        double* values[] = {&data->xmin, &data->xmax, &data->ymin, &data->ymax};
        for (int i = 0; i < 4; ++i) {
            try {
                *values[i] = rangeCalculator.evaluate(Utf8(GetText(Control(ids[i]))));
                if (!calc::Math::isFinite(*values[i]) || calc::Math::abs(*values[i]) > 1e9)
                    throw calc::CalcError("Граница должна быть конечной и по модулю не превышать 1e9");
            } catch (const calc::CalcError& error) { Error(error, Control(ids[i])); return; }
        }
        if (!(data->xmin < data->xmax) || !(data->ymin < data->ymax) ||
            data->xmax - data->xmin < 1e-10 || data->ymax - data->ymin < 1e-10) {
            SetStatus(L"Минимум должен быть меньше максимума; ширина каждого диапазона — не менее 1e−10.", true);
            return;
        }
        std::string bytes;
        try { bytes = Utf8(expression); }
        catch (const calc::CalcError& error) { Error(error, Control(GraphExpression)); return; }
        if (bytes.empty()) { Error(calc::CalcError("Введите выражение f(x)"), Control(GraphExpression)); return; }
        if (graphThread.joinable()) graphThread.join();
        graphBusy = true;
        EnableWindow(Control(GraphBuild), FALSE);
        SetText(Control(GraphBuild), L"Вычисляю…");
        SetStatus(L"Построение графика: вычисляю 801 точку…");
        const HWND notify = window;
        const double lastAnswer = answer;
        graphThread = std::thread([this, notify, bytes, angle, lastAnswer, data = std::move(data)]() mutable {
            calc::ScientificCalculator calculator(angle);
            data->points.reserve(GraphSamples);
            for (int i = 0; i < GraphSamples && !closing; ++i) {
                const double x = data->xmin + (data->xmax - data->xmin) * i / (GraphSamples - 1);
                PlotPoint point{x, 0.0, false};
                try {
                    point.y = calculator.evaluate(bytes, x, lastAnswer);
                    point.valid = calc::Math::isFinite(point.y);
                } catch (const calc::CalcError& error) {
                    if (data->firstError.empty()) data->firstError = Wide(error.what()) +
                        L" · позиция " + std::to_wstring(error.position() + 1);
                } catch (const std::exception& error) {
                    if (data->firstError.empty()) data->firstError = Wide(error.what());
                }
                if (!point.valid) ++data->invalid;
                data->points.push_back(point);
            }
            if (closing) return;
            {
                std::lock_guard<std::mutex> lock(graphMutex);
                pendingGraph = std::move(data);
            }
            PostMessageW(notify, GraphReady, 0, 0);
        });
    }

    void AcceptGraph() {
        if (graphThread.joinable()) graphThread.join();
        {
            std::lock_guard<std::mutex> lock(graphMutex);
            graph = std::move(pendingGraph);
        }
        graphBusy = false;
        EnableWindow(Control(GraphBuild), TRUE);
        SetText(Control(GraphBuild), L"Построить");
        if (!graph) return;
        if (graph->invalid == graph->points.size())
            SetStatus(L"График не построен: " + graph->firstError, true);
        else if (graph->invalid > 0)
            SetStatus(L"Готово: 801 точка. Вне области определения: " +
                std::to_wstring(graph->invalid) + L". Такие участки пропущены.");
        else SetStatus(L"Готово: 801 точка. Масштаб и единицы углов задаются над графиком.");
        InvalidateRect(plotWindow, nullptr, TRUE);
        if (smoke && smokeStep == 3) {
            SmokeCheck(graph->invalid == 0 && graph->points.size() == GraphSamples,
                "graph sin(x) RAD: 801 valid samples");
            smokeStep = 4;
            SetTimer(window, SmokeTimer, 500, nullptr);
        }
    }

    void DrawTextAt(HDC dc, const std::wstring& text, int x, int y, int width, int height,
                    HFONT face, COLORREF color, UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS) {
        RECT rect{S(x), Y(y), S(x + width), Y(y + height)};
        HGDIOBJ old = SelectObject(dc, face);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, color);
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, flags | DT_NOPREFIX);
        SelectObject(dc, old);
    }

    void Paint() {
        PAINTSTRUCT paint{};
        HDC target = BeginPaint(window, &paint);
        RECT rect{}; GetClientRect(window, &rect);
        HDC dc = CreateCompatibleDC(target);
        HBITMAP buffer = CreateCompatibleBitmap(target, std::max(1L, rect.right), std::max(1L, rect.bottom));
        HGDIOBJ old = SelectObject(dc, buffer);
        Fill(dc, rect, Background);
        DrawTextAt(dc, L"Калькулятор", 24, 16, 510, 39, titleFont, Ink);
        DrawTextAt(dc, L"Вычисления • системы счисления • графики", 26, 55,
            clientWidth - 52, 18, smallFont, Muted);
        Line(dc, S(24), Y(137), S(clientWidth - 24), Y(137), Border);
        if (mode == Mode::Scientific) {
            const int left = LeftWidth();
            DrawTextAt(dc, L"ВЫРАЖЕНИЕ", 24, 149, 180, 24, smallFont, Muted);
            DrawTextAt(dc, L"РЕЗУЛЬТАТ", 24, 232, left, 24, smallFont, Muted);
            DrawTextAt(dc, L"История", left + 48, 149, clientWidth - left - 72,
                28, strongFont, Ink);
        } else if (mode == Mode::Programmer) {
            DrawTextAt(dc, L"ВЫРАЖЕНИЕ", 24, 149, 190, 24, smallFont, Muted);
            const wchar_t* labels[] = {L"HEX · 16", L"DEC · без знака", L"DEC · со знаком", L"OCT · 8", L"BIN · 2"};
            for (int i = 0; i < 5; ++i)
                DrawTextAt(dc, labels[i], 26, 248 + i * 42, 155, 34, font, Muted);
        } else {
            DrawTextAt(dc, L"ФУНКЦИЯ  f(x)", 24, 148, 260, 25, smallFont, Muted);
            const wchar_t* labels[] = {L"X минимум", L"X максимум", L"Y минимум", L"Y максимум", L"Углы"};
            const int xs[] = {24, 170, 316, 462, 608};
            for (int i = 0; i < 5; ++i)
                DrawTextAt(dc, labels[i], xs[i], 232, 134, 23, smallFont, Muted);
        }
        DrawTextAt(dc, status, 24, clientHeight - 31, clientWidth - 48, 23,
            smallFont, errorStatus ? ErrorColor : Muted);
        BitBlt(target, 0, 0, rect.right, rect.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old); DeleteObject(buffer); DeleteDC(dc);
        EndPaint(window, &paint);
    }

    void DrawButton(const DRAWITEMSTRUCT& item) {
        const int id = static_cast<int>(item.CtlID);
        const bool isMode = id >= ModeScientific && id <= ModeGraph;
        const bool selectedMode = isMode && id - ModeScientific == static_cast<int>(mode);
        const bool calculate = id == SciKeyFirst + 41 || id == ProgKeyFirst + 31 || id == GraphBuild;
        const bool active = selectedMode || calculate;
        const bool disabled = (item.itemState & ODS_DISABLED) != 0;
        const bool pressed = (item.itemState & ODS_SELECTED) != 0;
        COLORREF background = active ? Accent : KeyBackground;
        if (isMode && !selectedMode) background = White;
        if (pressed) background = active ? RGB(35, 65, 140) : RGB(215, 225, 244);
        if (disabled) background = RGB(236, 239, 244);
        Fill(item.hDC, item.rcItem, background);
        HBRUSH edge = CreateSolidBrush(active ? Accent : Border);
        FrameRect(item.hDC, &item.rcItem, edge); DeleteObject(edge);
        RECT textRect = item.rcItem; InflateRect(&textRect, -S(5), 0);
        HGDIOBJ old = SelectObject(item.hDC, isMode ? strongFont : font);
        SetBkMode(item.hDC, TRANSPARENT);
        SetTextColor(item.hDC, disabled ? RGB(170, 178, 191) : active ? White : Ink);
        const auto text = GetText(item.hwndItem);
        DrawTextW(item.hDC, text.c_str(), static_cast<int>(text.size()), &textRect,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
            RECT focus = item.rcItem; InflateRect(&focus, -S(4), -S(4));
            DrawFocusRect(item.hDC, &focus);
        }
        SelectObject(item.hDC, old);
    }

    void DrawHistory(const DRAWITEMSTRUCT& item) {
        Fill(item.hDC, item.rcItem, (item.itemState & ODS_SELECTED) ? AccentLight : White);
        if (item.itemID >= history.size()) return;
        const auto& entry = history[item.itemID];
        RECT expressionRect = item.rcItem;
        expressionRect.left += S(10); expressionRect.right -= S(10);
        expressionRect.top += S(5); expressionRect.bottom = expressionRect.top + S(21);
        SetBkMode(item.hDC, TRANSPARENT); SetTextColor(item.hDC, Muted);
        HGDIOBJ old = SelectObject(item.hDC, smallFont);
        const auto expression = entry.expression +
            (entry.angle == calc::AngleUnit::Degrees ? L"  · DEG" : L"  · RAD");
        DrawTextW(item.hDC, expression.c_str(), -1, &expressionRect,
            DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        RECT resultRect = expressionRect;
        resultRect.top += S(23); resultRect.bottom = resultRect.top + S(24);
        SelectObject(item.hDC, strongFont); SetTextColor(item.hDC, Ink);
        DrawTextW(item.hDC, entry.result.c_str(), -1, &resultRect,
            DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(item.hDC, old);
        if (item.itemState & ODS_FOCUS) DrawFocusRect(item.hDC, &item.rcItem);
    }

    void PaintPlot(HWND targetWindow) {
        PAINTSTRUCT paint{}; HDC target = BeginPaint(targetWindow, &paint);
        RECT rect{}; GetClientRect(targetWindow, &rect);
        HDC dc = CreateCompatibleDC(target);
        HBITMAP buffer = CreateCompatibleBitmap(target, std::max(1L, rect.right), std::max(1L, rect.bottom));
        HGDIOBJ previous = SelectObject(dc, buffer);
        Fill(dc, rect, White);
        HBRUSH edge = CreateSolidBrush(Border); FrameRect(dc, &rect, edge); DeleteObject(edge);
        if (!graph) {
            RECT message = rect; InflateRect(&message, -S(30), -S(30));
            HGDIOBJ old = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT); SetTextColor(dc, Muted);
            DrawTextW(dc, L"Введите функцию и нажмите «Построить»", -1, &message,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, old);
        } else {
            const int left = S(62), right = rect.right - S(24);
            const int top = S(25), bottom = rect.bottom - S(40);
            const int width = std::max(1, right - left), height = std::max(1, bottom - top);
            const double xrange = graph->xmax - graph->xmin;
            const double yrange = graph->ymax - graph->ymin;
            auto pixelX = [&](double x) { return left + static_cast<int>((x - graph->xmin) / xrange * width); };
            auto pixelY = [&](double y) { return bottom - static_cast<int>((y - graph->ymin) / yrange * height); };
            HGDIOBJ oldFont = SelectObject(dc, smallFont);
            SetBkMode(dc, TRANSPARENT); SetTextColor(dc, Muted);
            for (int i = 0; i <= 10; ++i) {
                const int x = left + width * i / 10;
                const int y = bottom - height * i / 10;
                Line(dc, x, top, x, bottom, RGB(232, 236, 243));
                Line(dc, left, y, right, y, RGB(232, 236, 243));
                if (i % 2 == 0) {
                    const auto xt = Compact(graph->xmin + xrange * i / 10);
                    RECT label{x - S(42), bottom + S(8), x + S(42), bottom + S(28)};
                    DrawTextW(dc, xt.c_str(), -1, &label, DT_CENTER | DT_SINGLELINE);
                    const auto yt = Compact(graph->ymin + yrange * i / 10);
                    RECT yLabel{S(3), y - S(9), left - S(9), y + S(12)};
                    DrawTextW(dc, yt.c_str(), -1, &yLabel, DT_RIGHT | DT_SINGLELINE);
                }
            }
            if (graph->xmin <= 0 && graph->xmax >= 0) {
                const int x = pixelX(0); Line(dc, x, top, x, bottom, RGB(127, 141, 162));
            }
            if (graph->ymin <= 0 && graph->ymax >= 0) {
                const int y = pixelY(0); Line(dc, left, y, right, y, RGB(127, 141, 162));
            }
            RECT label{right - S(15), bottom + S(6), right + S(20), bottom + S(27)};
            SetTextColor(dc, Ink); DrawTextW(dc, L"x", -1, &label, DT_RIGHT | DT_SINGLELINE);
            RECT yLabel{left - S(15), S(3), left + S(8), S(22)};
            DrawTextW(dc, L"y", -1, &yLabel, DT_LEFT | DT_SINGLELINE);
            const int saved = SaveDC(dc);
            IntersectClipRect(dc, left, top, right + 1, bottom + 1);
            HPEN curve = CreatePen(PS_SOLID, std::max(2, S(2)), Accent);
            HGDIOBJ previousPen = SelectObject(dc, curve);
            for (std::size_t i = 1; i < graph->points.size(); ++i) {
                const auto& a = graph->points[i - 1];
                const auto& b = graph->points[i];
                if (!a.valid || !b.valid) continue;
                // Large jumps and opposite off-screen branches indicate a likely pole.
                const double jump = b.y - a.y;
                if (!calc::Math::isFinite(jump) || calc::Math::abs(jump) > yrange * 0.7) continue;
                if ((a.y < graph->ymin && b.y > graph->ymax) ||
                    (b.y < graph->ymin && a.y > graph->ymax)) continue;
                if ((a.y < graph->ymin && b.y < graph->ymin) ||
                    (a.y > graph->ymax && b.y > graph->ymax)) continue;
                // Clipping before conversion keeps GDI coordinates inside integer range.
                const double ya = std::max(graph->ymin - yrange, std::min(graph->ymax + yrange, a.y));
                const double yb = std::max(graph->ymin - yrange, std::min(graph->ymax + yrange, b.y));
                MoveToEx(dc, pixelX(a.x), pixelY(ya), nullptr);
                LineTo(dc, pixelX(b.x), pixelY(yb));
            }
            SelectObject(dc, previousPen); DeleteObject(curve);
            RestoreDC(dc, saved);
            SelectObject(dc, oldFont);
        }
        BitBlt(target, 0, 0, rect.right, rect.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, previous); DeleteObject(buffer); DeleteDC(dc);
        EndPaint(targetWindow, &paint);
    }

    bool HandleCommand(int id, int notification) {
        if (creating) return false;
        if (id == ModeScientific || id == ModeProgrammer || id == ModeGraph) {
            ShowMode(static_cast<Mode>(id - ModeScientific)); return true;
        }
        if (id >= SciKeyFirst && id < SciKeyFirst + static_cast<int>(std::size(ScientificKeys))) {
            ScientificKey(id - SciKeyFirst); return true;
        }
        if (id >= ProgKeyFirst && id < ProgKeyFirst + static_cast<int>(std::size(ProgrammerKeys))) {
            ProgrammerKey(id - ProgKeyFirst); return true;
        }
        if (id == SciAngle && notification == CBN_SELCHANGE) {
            SetStatus(L"Единицы углов изменены. Нажмите Enter для пересчёта выражения."); return true;
        }
        if ((id == SciExpression || id == ProgExpression) && notification == EN_CHANGE) {
            if (id == SciExpression) replaceScientific = false;
            else replaceProgrammer = false;
            return true;
        }
        if (id == ProgBase && notification == CBN_SELCHANGE) { ChangeProgrammerFormat(true); return true; }
        if (id == ProgWord && notification == CBN_SELCHANGE) { ChangeProgrammerFormat(false); return true; }
        if (id == HistoryList && notification == LBN_DBLCLK) { RecallHistory(true); return true; }
        if (id == HistoryRecall) { RecallHistory(false); return true; }
        if (id == HistoryInsert) { RecallHistory(true); return true; }
        if (id == HistoryClear) {
            history.clear(); SendMessageW(Control(HistoryList), LB_RESETCONTENT, 0, 0); return true;
        }
        if (id == GraphBuild) { BuildGraph(); return true; }
        return false;
    }

    void Activate() {
        if (mode == Mode::Scientific) EvaluateScientific();
        else if (mode == Mode::Programmer) EvaluateProgrammer();
        else BuildGraph();
    }

    void SmokeCheck(bool success, const char* message) {
        smokeLog += success ? "PASS: " : "FAIL: ";
        smokeLog += message; smokeLog += "\r\n";
        if (!success) ++smokeFailures;
    }

    std::wstring ExecutableDirectory() {
        std::wstring path(32768, L'\0');
        DWORD length = GetModuleFileNameW(nullptr, &path[0], static_cast<DWORD>(path.size()));
        path.resize(length);
        const auto slash = path.find_last_of(L"\\/");
        return slash == std::wstring::npos ? L"." : path.substr(0, slash);
    }

    void WriteSmokeLog() {
        const auto path = ExecutableDirectory() + L"\\gui_smoke_test.log";
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(file, smokeLog.data(), static_cast<DWORD>(smokeLog.size()), &written, nullptr);
            CloseHandle(file);
        }
    }

    bool Screenshot(const wchar_t* name) {
        if (screenshotsDirectory.empty()) return true;
        CreateDirectoryW(screenshotsDirectory.c_str(), nullptr);
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        RECT rect{}; GetWindowRect(window, &rect);
        const int width = rect.right - rect.left, height = rect.bottom - rect.top;
        HDC source = GetWindowDC(window);
        HDC memoryDC = CreateCompatibleDC(source);
        HBITMAP bitmap = CreateCompatibleBitmap(source, width, height);
        HGDIOBJ old = SelectObject(memoryDC, bitmap);
        const BOOL captured = BitBlt(memoryDC, 0, 0, width, height, source, 0, 0, SRCCOPY | CAPTUREBLT);
        SelectObject(memoryDC, old);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width; info.bmiHeader.biHeight = height;
        info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        std::vector<unsigned char> bytes(static_cast<std::size_t>(width) * height * 4);
        const int rows = GetDIBits(memoryDC, bitmap, 0, height, bytes.data(), &info, DIB_RGB_COLORS);
        DeleteObject(bitmap); DeleteDC(memoryDC); ReleaseDC(window, source);
        if (!captured || rows != height) return false;
        BITMAPFILEHEADER header{};
        header.bfType = 0x4D42;
        header.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        header.bfSize = header.bfOffBits + static_cast<DWORD>(bytes.size());
        HANDLE file = CreateFileW((screenshotsDirectory + L"\\" + name + L".bmp").c_str(),
            GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        bool success = WriteFile(file, &header, sizeof(header), &written, nullptr) != FALSE;
        success = success && WriteFile(file, &info.bmiHeader, sizeof(info.bmiHeader), &written, nullptr);
        success = success && WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
        CloseHandle(file);
        return success;
    }

    void RunSmokeStep() {
        KillTimer(window, SmokeTimer);
        if (smokeStep == 0) {
            smokeLog = "Calculator native Win32 GUI smoke test\r\n";
            SetTimer(window, SmokeGuardTimer, 20000, nullptr);
            ShowMode(Mode::Scientific);
            SetText(Control(SciExpression), L"sin(30)+2^3");
            SendMessageW(Control(SciAngle), CB_SETCURSEL, 0, 0);
            const bool success = EvaluateScientific();
            SmokeCheck(success && calc::Math::abs(answer - 8.5) < 1e-10,
                "scientific sin(30)+2^3 DEG = 8.5");
            SetText(Control(SciExpression), L"-2");
            EvaluateScientific(false);
            ScientificKey(16); // Power button continues from the result.
            InsertText(Control(SciExpression), L"2", replaceScientific);
            SmokeCheck(EvaluateScientific(false) && answer == 4.0,
                "negative result continuation: (-2)^2 = 4");
            SetText(Control(SciExpression), L"-2");
            EvaluateScientific(false);
            ScientificKey(35); // Factorial must receive the negative result as a whole.
            SmokeCheck(!EvaluateScientific(false), "factorial rejects a negative previous result");
            SetText(Control(SciExpression), L"2");
            EvaluateScientific(false);
            SetText(Control(SciExpression), L"ans+1");
            EvaluateScientific(false);
            memory = 0.0;
            ScientificKey(2); // M+ must not evaluate ans+1 a second time.
            SmokeCheck(memory == 3.0 && answer == 3.0,
                "M+ uses the displayed result without reevaluating ans");
            ScientificKey(4); // C shows zero but preserves ans.
            ScientificKey(2);
            SmokeCheck(memory == 3.0 && answer == 3.0,
                "M+ after C adds displayed zero while preserving ans");
            ScientificKey(0);
            SetText(Control(SciExpression), L"sin(30)+2^3");
            EvaluateScientific(false);
            smokeStep = 1;
            SetTimer(window, SmokeTimer, 500, nullptr);
        } else if (smokeStep == 1) {
            if (!screenshotsDirectory.empty())
                SmokeCheck(Screenshot(L"01_scientific"), "scientific window screenshot");
            ShowMode(Mode::Programmer);
            inputBase = 16; wordBits = 8;
            SendMessageW(Control(ProgBase), CB_SETCURSEL, 3, 0);
            SendMessageW(Control(ProgWord), CB_SETCURSEL, 0, 0);
            SetText(Control(ProgExpression), L"0xFF+1");
            const bool success = EvaluateProgrammer();
            SmokeCheck(success && programmerValue == 0, "programmer 0xFF+1, 8 bits = 0");
            smokeStep = 2;
            SetTimer(window, SmokeTimer, 500, nullptr);
        } else if (smokeStep == 2) {
            if (!screenshotsDirectory.empty())
                SmokeCheck(Screenshot(L"02_programmer"), "programmer window screenshot");
            ShowMode(Mode::Scientific);
            SetText(Control(SciExpression), L"1/0");
            SmokeCheck(!EvaluateScientific() && errorStatus, "division by zero reports a Russian error");
            ShowMode(Mode::Graph);
            SetText(Control(GraphExpression), L"sin(x)");
            SendMessageW(Control(GraphAngle), CB_SETCURSEL, 1, 0);
            smokeStep = 3;
            BuildGraph();
        } else if (smokeStep == 4) {
            if (!screenshotsDirectory.empty())
                SmokeCheck(Screenshot(L"03_graph"), "graph window screenshot");
            KillTimer(window, SmokeGuardTimer);
            smokeLog += smokeFailures == 0 ? "RESULT: PASS\r\n" : "RESULT: FAIL\r\n";
            WriteSmokeLog();
            smokeStep = 5;
            if (!keepOpen) SetTimer(window, SmokeTimer, 700, nullptr);
            else SetStatus(smokeFailures == 0 ? L"Smoke test: PASS. Журнал записан рядом с программой."
                : L"Smoke test: FAIL. См. gui_smoke_test.log.", smokeFailures != 0);
        } else if (smokeStep == 5) DestroyWindow(window);
    }
};

LRESULT CALLBACK EditProcedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp,
                              UINT_PTR, DWORD_PTR reference) {
    auto* app = reinterpret_cast<Application*>(reference);
    if (message == WM_GETDLGCODE) return DefSubclassProc(hwnd, message, wp, lp) | DLGC_WANTALLKEYS;
    if (message == WM_KEYDOWN && wp == VK_RETURN) { app->Activate(); return 0; }
    if (message == WM_KEYDOWN && wp == VK_ESCAPE) {
        SetWindowTextW(hwnd, L""); return 0;
    }
    if (message == WM_KEYDOWN && wp == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        SendMessageW(hwnd, EM_SETSEL, 0, -1); return 0;
    }
    if (message == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, EditProcedure, 1);
    return DefSubclassProc(hwnd, message, wp, lp);
}

LRESULT CALLBACK PlotProcedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<Application*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        app = static_cast<Application*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    if (app && message == WM_PAINT) { app->PaintPlot(hwnd); return 0; }
    if (message == WM_ERASEBKGND) return 1;
    return DefWindowProcW(hwnd, message, wp, lp);
}

LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<Application*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        app = static_cast<Application*>(create->lpCreateParams);
        app->window = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    if (!app) return DefWindowProcW(hwnd, message, wp, lp);
    switch (message) {
    case WM_CREATE:
        app->CreateControls();
        if (app->smoke) PostMessageW(hwnd, StartSmoke, 0, 0);
        else if (app->mode == Mode::Graph) PostMessageW(hwnd, StartPlot, 0, 0);
        return 0;
    case WM_SIZE: app->Layout(); return 0;
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lp);
        RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        info->ptMinTrackSize.x = std::min(app->S(980), static_cast<int>(work.right - work.left));
        info->ptMinTrackSize.y = std::min(app->S(710), static_cast<int>(work.bottom - work.top));
        return 0;
    }
    case WM_DPICHANGED: {
        app->dpi = HIWORD(wp);
        app->RefreshFonts();
        const RECT* suggested = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
            suggested->right - suggested->left, suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        app->Layout();
        return 0;
    }
    case WM_COMMAND:
        if (app->HandleCommand(LOWORD(wp), HIWORD(wp))) return 0;
        break;
    case WM_PAINT: app->Paint(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (item.CtlType == ODT_BUTTON) app->DrawButton(item);
        else if (item.CtlID == HistoryList) app->DrawHistory(item);
        return TRUE;
    }
    case WM_MEASUREITEM:
        if (reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->CtlID == HistoryList) {
            reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight = app->S(57); return TRUE;
        }
        break;
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX:
        SetTextColor(reinterpret_cast<HDC>(wp), Ink);
        SetBkColor(reinterpret_cast<HDC>(wp), White);
        return reinterpret_cast<LRESULT>(app->whiteBrush);
    case WM_CTLCOLORSTATIC: {
        wchar_t type[16]{}; GetClassNameW(reinterpret_cast<HWND>(lp), type, 16);
        const bool isEdit = lstrcmpiW(type, L"EDIT") == 0;
        SetTextColor(reinterpret_cast<HDC>(wp), isEdit ? Ink : Muted);
        SetBkColor(reinterpret_cast<HDC>(wp), isEdit ? White : Background);
        return reinterpret_cast<LRESULT>(isEdit ? app->whiteBrush : app->backgroundBrush);
    }
    case GraphReady: app->AcceptGraph(); return 0;
    case StartPlot: app->BuildGraph(); return 0;
    case StartSmoke: app->RunSmokeStep(); return 0;
    case WM_TIMER:
        if (wp == SmokeTimer) { app->RunSmokeStep(); return 0; }
        if (wp == SmokeGuardTimer) {
            app->SmokeCheck(false, "GUI smoke test timeout"); app->WriteSmokeLog();
            DestroyWindow(hwnd); return 0;
        }
        break;
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_DESTROY:
        app->closing = true;
        if (app->graphThread.joinable()) app->graphThread.join();
        PostQuitMessage(app->smokeFailures == 0 ? 0 : 1);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int show) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(INITCOMMONCONTROLSEX), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    Application app;
    app.instance = instance;
    HDC screen = GetDC(nullptr);
    app.dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    std::wistringstream arguments(commandLine ? commandLine : L"");
    std::wstring argument;
    while (arguments >> std::quoted(argument, L'"', L'\0')) {
        if (argument == L"--smoke-test") app.smoke = true;
        else if (argument == L"--keep-open") app.keepOpen = true;
        else if (argument == L"--mode=graph") app.mode = Mode::Graph;
        else if (argument == L"--mode=programmer") app.mode = Mode::Programmer;
        else if (argument == L"--screenshots-dir")
            arguments >> std::quoted(app.screenshotsDirectory, L'"', L'\0');
    }
    WNDCLASSEXW type{};
    type.cbSize = sizeof(WNDCLASSEXW);
    type.lpfnWndProc = WindowProcedure;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    if (!type.hIcon) type.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    type.hIconSm = type.hIcon;
    type.lpszClassName = L"CalculatorCourseworkWindow";
    if (!RegisterClassExW(&type)) return 1;
    type.lpfnWndProc = PlotProcedure;
    type.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    type.lpszClassName = L"CalculatorPlotWindow";
    if (!RegisterClassExW(&type)) return 1;
    RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int workWidth = static_cast<int>(work.right - work.left);
    const int workHeight = static_cast<int>(work.bottom - work.top);
    const int width = std::min(app.S(1140), workWidth);
    const int height = std::min(app.S(810), workHeight);
    HWND hwnd = CreateWindowExW(0, L"CalculatorCourseworkWindow",
        L"Калькулятор — инженерный, программист, график", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        work.left + std::max(0, (workWidth - width) / 2),
        work.top + std::max(0, (workHeight - height) / 2),
        width, height, nullptr, nullptr, instance, &app);
    if (!hwnd) {
        MessageBoxW(nullptr, L"Не удалось создать главное окно.", L"Калькулятор", MB_ICONERROR);
        return 1;
    }
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (message.message == WM_KEYDOWN && message.wParam == VK_TAB) {
            HWND next = GetNextDlgTabItem(hwnd, GetFocus(), (GetKeyState(VK_SHIFT) & 0x8000) != 0);
            if (next) SetFocus(next);
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
