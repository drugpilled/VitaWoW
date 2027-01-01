#ifndef W3D_CONVERTER_BUILD_NUM
#define W3D_CONVERTER_BUILD_NUM 0
#endif
// w3dvita.exe - the WoWVita converter with a window: drop your WoW 1.12.1 "Data" folder on it (or on the .exe), press a button.
// It runs w3dconv.exe / w3docc.exe (next to it) with the same steps as the .cmd scripts (gui/vita_core.h).
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <deque>
#include <string>
#include <vector>

#include "vita_core.h"

namespace {

enum { ID_DATA = 100, ID_DATA_BROWSE, ID_OUT, ID_OUT_BROWSE, ID_OPEN, ID_HORIZON, ID_PVS, ID_CANCEL, ID_LANG, ID_LOG, ID_STATUS, ID_BAR, ID_CHECK, ID_PRESET0 = 200, ID_WHAT0 = 300, ID_T_TITLE = 400, ID_T_HINT, ID_T_DATA, ID_T_OUT, ID_UNCAPPED_PLAYERS, ID_UNCAPPED_ANIMATIONS };
constexpr UINT_PTR kTimer = 1;
constexpr size_t kLogLines = 500;
constexpr int kW = 700, kM = 14;

HWND g_wnd = nullptr;
HFONT g_font = nullptr, g_bold = nullptr, g_big = nullptr;
HANDLE g_thread = nullptr, g_child = nullptr;
volatile LONG g_cancel = 0;
CRITICAL_SECTION g_cs;
std::wstring g_exeDir, g_ini;
std::deque<std::wstring> g_lines;
bool g_dirty = false, g_finished = false, g_statusDirty = false;
int g_failed = 0;
std::wstring g_status;
int g_lang = 0;   // the chosen language (index into w3vita::languages()): this window AND the conversion (--locale)
ULONGLONG g_start = 0;
w3vita::Preset g_preset = w3vita::Preset::All;   // the running/last preset, for its completion message

std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
std::string narrow(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
// The window's text in the chosen language (the English text is the key, see gui_text.h).
std::string TS(const char* en) { return w3vita::tr(en, g_lang); }
std::wstring T(const char* en) { return widen(TS(en)); }
std::wstring TF(const char* en, const std::vector<std::string>& a) { return widen(w3vita::fmt(TS(en), a)); }
bool fileExists(const std::string& p) { return GetFileAttributesW(widen(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
bool dirExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
std::wstring getText(int id) {
    HWND h = GetDlgItem(g_wnd, id);
    int n = GetWindowTextLengthW(h);
    std::wstring s((size_t)n + 1, L'\0');
    GetWindowTextW(h, &s[0], n + 1);
    s.resize((size_t)n);
    return s;
}
void setText(int id, const std::wstring& s) { SetWindowTextW(GetDlgItem(g_wnd, id), s.c_str()); }

void addLine(const std::wstring& s) {
    EnterCriticalSection(&g_cs);
    g_lines.push_back(s);
    while (g_lines.size() > kLogLines) g_lines.pop_front();
    g_dirty = true;
    LeaveCriticalSection(&g_cs);
}
void setStatus(const std::wstring& s) {
    EnterCriticalSection(&g_cs);
    g_status = s;
    g_statusDirty = true;
    LeaveCriticalSection(&g_cs);
}

// ---- the language button (bottom right): one choice for the window's language and the conversion's game
// language - start() passes w3vita::gameLocale(g_lang) into steps(), which puts --locale on every w3dconv step
void showLanguage() {
    const auto& L = w3vita::languages()[(size_t)g_lang];
    setText(ID_LANG, widen(std::string(L.word) + ": " + L.label));
}
// every text of the window in the chosen language (the log lines and the status already written stay as they were)
void applyLanguage() {
    SetWindowTextW(g_wnd, (T("WoWVita converter") + L"  |  Build " + std::to_wstring(W3D_CONVERTER_BUILD_NUM)).c_str());
    setText(ID_T_TITLE, T("WoWVita converter") + L"  |  Build " + std::to_wstring(W3D_CONVERTER_BUILD_NUM));
    setText(ID_T_HINT, T("Drop your WoW 1.12.1 \"Data\" folder on this window, then press a button."));
    setText(ID_T_DATA, T("WoW Data folder"));
    setText(ID_T_OUT, T("Output folder (what you copy to the Vita)"));
    setText(ID_DATA_BROWSE, T("Browse..."));
    setText(ID_OUT_BROWSE, T("Browse..."));
    setText(ID_OPEN, T("Open folder"));
    setText(ID_CANCEL, T("Cancel"));
    setText(ID_HORIZON, T("Also make the horizon meshes after \"Whole game\" (far buildings, a few minutes)"));
    setText(ID_PVS, T("Also make the visibility lists (capitals, dungeons and raids; slow)"));
    for (size_t i = 0; i < w3vita::presets().size(); ++i) {
        setText(ID_PRESET0 + (int)i, T(w3vita::presets()[i].button));
        setText(ID_WHAT0 + (int)i, T(w3vita::presets()[i].what));
    }
    showLanguage();
}

// ---- settings: w3dvita.ini next to the exe
void saveSettings() {
    std::string t = "data=" + narrow(getText(ID_DATA)) + "\nout=" + narrow(getText(ID_OUT)) + "\nhorizon=" +
                    (SendDlgItemMessageW(g_wnd, ID_HORIZON, BM_GETCHECK, 0, 0) == BST_CHECKED ? "1" : "0") + "\npvs=" +
                    (SendDlgItemMessageW(g_wnd, ID_PVS, BM_GETCHECK, 0, 0) == BST_CHECKED ? "1" : "0") + "\nlang=" + w3vita::languages()[(size_t)g_lang].code + "\n";
    HANDLE f = CreateFileW(g_ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(f, t.data(), (DWORD)t.size(), &w, nullptr);
    CloseHandle(f);
}
void loadSettings() {
    std::string text;
    HANDLE f = CreateFileW(g_ini.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD n = GetFileSize(f, nullptr), got = 0;
        if (n > 0 && n < (1u << 16)) { text.resize(n); ReadFile(f, &text[0], n, &got, nullptr); text.resize(got); }
        CloseHandle(f);
    }
    std::string data, out, hz = "1", pv = "0";
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(at, e - at);
        at = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, 5, "data=") == 0) data = line.substr(5);
        else if (line.compare(0, 4, "out=") == 0) out = line.substr(4);
        else if (line.compare(0, 8, "horizon=") == 0) hz = line.substr(8);
        else if (line.compare(0, 4, "pvs=") == 0) pv = line.substr(4);
        else if (line.compare(0, 5, "lang=") == 0) {
            const std::string code = line.substr(5);
            for (size_t i = 0; i < w3vita::languages().size(); ++i) if (code == w3vita::languages()[i].code) g_lang = (int)i;
        }
    }
    out = w3vita::migrateSavedOutput(out);   // pre-version-folders default "...\\wowvita" -> "...\\classic"
    if (out.empty()) out = narrow(g_exeDir) + "classic";   // drop-in folder: copy it into ux0:data/wowvita/ as-is
    setText(ID_DATA, widen(data));
    setText(ID_OUT, widen(out));
    SendDlgItemMessageW(g_wnd, ID_HORIZON, BM_SETCHECK, hz == "1" ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageW(g_wnd, ID_PVS, BM_SETCHECK, pv == "1" ? BST_CHECKED : BST_UNCHECKED, 0);
    applyLanguage();
}

// ---- the Data folder: whatever was dropped, typed or browsed is turned into the real one
void showDataCheck() {
    const std::string d = narrow(getText(ID_DATA));
    if (d.empty()) { setText(ID_CHECK, T("Drop your WoW 1.12.1 Data folder here (or on the program's icon).")); return; }
    const std::string found = w3vita::findDataDir(d, fileExists);
    if (found.empty()) setText(ID_CHECK, T("No terrain.MPQ there: choose the Data folder of a full WoW 1.12.1 client."));
    else {
        if (found != w3vita::stripSlash(d)) setText(ID_DATA, widen(found));
        setText(ID_CHECK, T("Game data found."));
    }
}
void takeDrop(const std::wstring& path, bool toOutput) {
    if (toOutput) { setText(ID_OUT, path); return; }
    setText(ID_DATA, path);
    showDataCheck();
}

std::wstring browse(const wchar_t* title) {
    BROWSEINFOW bi{};
    bi.hwndOwner = g_wnd;
    bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return L"";
    wchar_t p[MAX_PATH] = {};
    SHGetPathFromIDListW(pidl, p);
    CoTaskMemFree(pidl);
    return p;
}

// ---- running the steps (as w3dgui: one process per step, its output into the window and the step's log file)
bool g_barCounting = false;
volatile long long g_progDone = 0, g_progTotal = 0;   // the running step's progress ("@progress done total" lines of w3dconv / w3docc)
volatile long g_stepNo = 0;   // the running step: the bar starts over when it changes
long g_barStep = 0;

int runStep(const std::wstring& exe, const w3gui::Step& st, const std::wstring& outDir) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 1 << 16)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = wr;
    si.hStdInput = nul;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = widen(w3gui::commandLine(narrow(exe), st));
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr,
                             g_exeDir.c_str(), &si, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { CloseHandle(rd); return -1; }
    EnterCriticalSection(&g_cs);
    g_child = pi.hProcess;
    LeaveCriticalSection(&g_cs);
    HANDLE logf = CreateFileW((outDir + L"\\" + widen(st.logFile)).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    std::string pending;
    char chunk[8192];
    auto take = [&](DWORD n) {
        if (logf != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(logf, chunk, n, &w, nullptr); }
        pending.append(chunk, n);
        size_t at;
        while ((at = pending.find_first_of("\r\n")) != std::string::npos) {
            std::string line = pending.substr(0, at);
            pending.erase(0, at + 1);
            if (line.compare(0, 10, "@progress ") == 0) {   // the converter's progress lines feed the bar and stay out of the window
                long long d = 0, t = 0;
                if (std::sscanf(line.c_str() + 10, "%lld %lld", &d, &t) == 2 && t > 0) { g_progDone = d; g_progTotal = t; }
            } else if (!line.empty()) addLine(widen(line));
        }
    };
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) break;
        if (avail) {
            DWORD n = 0;
            if (!ReadFile(rd, chunk, std::min<DWORD>(avail, sizeof chunk), &n, nullptr) || !n) break;
            take(n);
            continue;
        }
        if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
            while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail) {
                DWORD n = 0;
                if (!ReadFile(rd, chunk, std::min<DWORD>(avail, sizeof chunk), &n, nullptr) || !n) break;
                take(n);
            }
            break;
        }
    }
    if (!pending.empty()) addLine(widen(pending));
    CloseHandle(rd);
    if (logf != INVALID_HANDLE_VALUE) CloseHandle(logf);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    EnterCriticalSection(&g_cs);
    g_child = nullptr;
    LeaveCriticalSection(&g_cs);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
}

struct Job { std::vector<w3gui::Step> steps; std::wstring out; };


DWORD WINAPI worker(LPVOID p) {
    Job* job = (Job*)p;
    SHCreateDirectoryExW(nullptr, job->out.c_str(), nullptr);
    int failed = 0, failedCore = 0;   // failedCore: a step the packs come from (an optional extra failing does not stop the next ones)
    for (size_t i = 0; i < job->steps.size() && !g_cancel; ++i) {
        const w3gui::Step& st = job->steps[i];
        const std::wstring head = TF("Step %1 of %2: %3", {std::to_string(i + 1), std::to_string(job->steps.size()), w3vita::trTitle(st.title, g_lang)});
        addLine(L"");
        addLine(L"=== " + head + L" ===");
        setStatus(head);
        g_progDone = 0; g_progTotal = 0;   // (a step that reports nothing keeps the moving bar)
        InterlockedIncrement(&g_stepNo);
        if (st.needsPack && failedCore) { addLine(T("Skipped: an earlier step failed.")); continue; }
        const std::wstring exe = g_exeDir + (st.exe.empty() ? L"w3dconv.exe" : widen(st.exe));
        if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
            ++failed;
            if (!st.optional) ++failedCore;
            addLine(TF("!!! %1 is missing: keep all the program files together.", {narrow(exe)}));
            continue;
        }
        int rc = runStep(exe, st, job->out);
        if (g_cancel) break;
        if (rc != 0 && !st.retryArg.empty()) {   // e.g. the graphics card failed: once more on the processor alone
            addLine(widen("The step ended with code " + std::to_string(rc) + "; trying again with " + st.retryArg + " (first log kept as " + st.logFile + ")."));
            w3gui::Step again = st;
            again.args.push_back(st.retryArg);
            again.logFile = st.logFile + ".retry.txt";
            rc = runStep(exe, again, job->out);
            if (g_cancel) break;
        }
        if (rc != 0) {
            ++failed;
            if (!st.optional) ++failedCore;
            addLine(TF("!!! The step ended with code %1. The LAST lines of %2 in the output folder say what went wrong.", {std::to_string(rc), st.logFile}));
        } else addLine(T("Step done."));
    }
    EnterCriticalSection(&g_cs);
    g_failed = g_cancel ? -1 : failed;
    g_finished = true;
    LeaveCriticalSection(&g_cs);
    delete job;
    return 0;
}

void setRunning(bool run) {
    for (int id = ID_PRESET0; id < ID_PRESET0 + (int)w3vita::presets().size(); ++id) EnableWindow(GetDlgItem(g_wnd, id), !run);
    for (int id : {ID_DATA, ID_DATA_BROWSE, ID_OUT, ID_OUT_BROWSE, ID_HORIZON, ID_PVS, ID_UNCAPPED_PLAYERS, ID_UNCAPPED_ANIMATIONS, ID_LANG}) EnableWindow(GetDlgItem(g_wnd, id), !run);
    EnableWindow(GetDlgItem(g_wnd, ID_CANCEL), run);
    g_barCounting = false;
    HWND bar = GetDlgItem(g_wnd, ID_BAR);
    LONG_PTR st = GetWindowLongPtrW(bar, GWL_STYLE);
    SetWindowLongPtrW(bar, GWL_STYLE, run ? (st | PBS_MARQUEE) : (st & ~(LONG_PTR)PBS_MARQUEE));
    SendMessageW(bar, PBM_SETMARQUEE, run ? TRUE : FALSE, 30);
    if (!run) SendMessageW(bar, PBM_SETPOS, 0, 0);
}

std::wstring elapsed() {
    const ULONGLONG s = (GetTickCount64() - g_start) / 1000;
    wchar_t b[32];
    if (s >= 3600) std::swprintf(b, 32, L"%llu:%02llu:%02llu", s / 3600, s / 60 % 60, s % 60);
    else std::swprintf(b, 32, L"%llu:%02llu", s / 60, s % 60);
    return b;
}

void tick() {
    std::wstring text, status;
    bool dirty, sdirty, finished;
    int failed;
    EnterCriticalSection(&g_cs);
    dirty = g_dirty;
    if (dirty) { for (const auto& l : g_lines) { text += l; text += L"\r\n"; } g_dirty = false; }
    sdirty = g_statusDirty; g_statusDirty = false;
    status = g_status;
    finished = g_finished; failed = g_failed; g_finished = false;
    LeaveCriticalSection(&g_cs);
    if (dirty) {
        HWND h = GetDlgItem(g_wnd, ID_LOG);
        SendMessageW(h, WM_SETREDRAW, FALSE, 0);
        SetWindowTextW(h, text.c_str());
        SendMessageW(h, EM_SETSEL, (WPARAM)text.size(), (LPARAM)text.size());
        SendMessageW(h, EM_SCROLLCARET, 0, 0);
        SendMessageW(h, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(h, nullptr, TRUE);
    }
    if (g_thread && !finished) {   // the bar: counting while the step reports its progress (tiles), moving while it does not (sound, interface)
        const long long d = g_progDone, t = g_progTotal;
        HWND bar = GetDlgItem(g_wnd, ID_BAR);
        if (g_barStep != g_stepNo) {   // a new step: from empty
            g_barStep = g_stepNo;
            SendMessageW(bar, PBM_SETPOS, 0, 0);
        }
        if (t > 0 && !g_barCounting) {
            SendMessageW(bar, PBM_SETMARQUEE, FALSE, 0);
            SetWindowLongPtrW(bar, GWL_STYLE, GetWindowLongPtrW(bar, GWL_STYLE) & ~(LONG_PTR)PBS_MARQUEE);
            SendMessageW(bar, PBM_SETRANGE32, 0, 1000);
            g_barCounting = true;
        } else if (t <= 0 && g_barCounting) {
            SendMessageW(bar, PBM_SETPOS, 0, 0);   // (or the full bar of the step before stays painted)
            SetWindowLongPtrW(bar, GWL_STYLE, GetWindowLongPtrW(bar, GWL_STYLE) | PBS_MARQUEE);
            SendMessageW(bar, PBM_SETMARQUEE, TRUE, 30);
            g_barCounting = false;
        }
        if (t > 0) SendMessageW(bar, PBM_SETPOS, (WPARAM)std::min<long long>(1000, d * 1000 / t), 0);
        if (!status.empty()) {
            std::wstring s = status;
            if (t > 0) s += TF(" - %1% (%2 of %3)", {std::to_string(std::min<long long>(100, d * 100 / t)), std::to_string(d), std::to_string(t)});
            setText(ID_STATUS, s + L"   (" + elapsed() + L")");
        }
    }
    (void)sdirty;
    if (finished) {
        WaitForSingleObject(g_thread, 2000);
        CloseHandle(g_thread);
        g_thread = nullptr;
        setRunning(false);
        const std::wstring took = elapsed();
        if (failed < 0) { setText(ID_STATUS, TF("Cancelled after %1.", {narrow(took)})); addLine(T("Cancelled.")); }
        else if (failed == 0) {
            // Preset- and basename-aware (vita_core.h): this converter makes classic data, so
            // only a classic-named folder is copied as-is, a wrath-named one gets a rename
            // warning, and a partial update is merged into the existing classic folder.
            const std::wstring done = TF(w3vita::completionMessage(g_preset, narrow(getText(ID_OUT))), {narrow(took)});
            setText(ID_STATUS, done);
            addLine(done);   // the status line can clip it; the log keeps the whole instruction
        } else {
            setText(ID_STATUS, TF("Finished with errors after %1: see the log_*.txt files in the output folder.", {narrow(took)}));
            addLine(TF("Steps with errors: %1", {std::to_string(failed)}));
        }
        FlashWindow(g_wnd, TRUE);
        tick();
    }
}

void start(w3vita::Preset pr) {
    const std::string data = w3vita::findDataDir(narrow(getText(ID_DATA)), fileExists);
    const std::string out = w3vita::stripSlash(narrow(getText(ID_OUT)));
    std::string bad;
    if (out.empty()) bad = TS("Choose an output folder.");
    else if (w3vita::needsData(pr) && data.empty()) bad = TS("Drop your WoW 1.12.1 Data folder (the one with terrain.MPQ) on this window first.");
    else if (pr == w3vita::Preset::Horizon && !fileExists(w3gui::joinPath(out, "map0.w3dp"))) bad = TS("No map0.w3dp in the output folder: run \"Whole game\" first.");
    else if (pr == w3vita::Preset::Language && !w3vita::hasBaseConversion(out, fileExists)) bad = TS("No conversion in the output folder yet: run \"Whole game\" first, then add a language to it.");
    else if (GetFileAttributesW((g_exeDir + L"w3dconv.exe").c_str()) == INVALID_FILE_ATTRIBUTES) bad = TS("w3dconv.exe is not next to this program.");
    if (!bad.empty()) { MessageBoxW(g_wnd, widen(bad).c_str(), (T("WoWVita converter") + L"  |  Build " + std::to_wstring(W3D_CONVERTER_BUILD_NUM)).c_str(), MB_ICONWARNING); return; }
    if (pr == w3vita::Preset::Texts &&
        MessageBoxW(g_wnd, TF("Update texts re-makes your text files in %1. It must match the language your game was converted in, or your texts change language. Start?", {w3vita::languages()[(size_t)g_lang].label}).c_str(), (T("WoWVita converter") + L"  |  Build " + std::to_wstring(W3D_CONVERTER_BUILD_NUM)).c_str(),
                    MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    if (pr == w3vita::Preset::All &&
        MessageBoxW(g_wnd, T("This converts the whole game: it takes a while and about 5 GB of disk space. Start?").c_str(), (T("WoWVita converter") + L"  |  Build " + std::to_wstring(W3D_CONVERTER_BUILD_NUM)).c_str(),
                    MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    setText(ID_DATA, widen(data.empty() ? narrow(getText(ID_DATA)) : data));
    saveSettings();
    const bool horizon = SendDlgItemMessageW(g_wnd, ID_HORIZON, BM_GETCHECK, 0, 0) == BST_CHECKED;
    Job* job = new Job{w3vita::steps(pr, data, out, horizon, SendDlgItemMessageW(g_wnd, ID_PVS, BM_GETCHECK, 0, 0) == BST_CHECKED, fileExists, SendDlgItemMessageW(g_wnd, ID_UNCAPPED_PLAYERS, BM_GETCHECK, 0, 0) == BST_CHECKED, SendDlgItemMessageW(g_wnd, ID_UNCAPPED_ANIMATIONS, BM_GETCHECK, 0, 0) == BST_CHECKED, w3vita::gameLocale(g_lang), narrow(g_exeDir)), widen(out)};
    EnterCriticalSection(&g_cs);
    g_lines.clear(); g_dirty = true; g_finished = false;
    LeaveCriticalSection(&g_cs);
    g_cancel = 0;
    g_preset = pr;
    g_start = GetTickCount64();
    setRunning(true);
    g_thread = CreateThread(nullptr, 0, worker, job, 0, nullptr);
}

HWND mk(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, DWORD ex = 0, HFONT f = nullptr) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, g_wnd, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)(f ? f : g_font), TRUE);
    return c;
}

constexpr int kH = 842;   // nine preset rows; the log keeps the height it had with seven


// Player-authored wizard drawing, cropped and reduced to fit the existing header.
void drawWizard(HDC dc, int x, int y) {
    static const COLORREF palette[] = {RGB(255,255,255), RGB(254,255,255), RGB(255,255,252), RGB(251,254,254), RGB(254,254,238), RGB(250,248,240), RGB(253,251,191), RGB(249,243,211), RGB(252,248,134), RGB(233,245,251), RGB(233,231,220), RGB(192,231,240), RGB(160,220,236), RGB(214,208,230), RGB(190,202,227), RGB(139,209,229), RGB(116,204,238), RGB(116,203,220), RGB(95,196,234), RGB(128,186,227), RGB(58,182,228), RGB(55,172,223), RGB(21,169,229), RGB(29,145,198)};
    static const char* const pixels[] = {
        "000000000000000000000000000000000000000000000000000000000009b0000000000000000000",
        "00000000000000000000000000000000000000000000000000000000003ii3000000000000000000",
        "0000000000000000000000000000000000000000000000000000000000bgfb000000000000000000",
        "0000000000000000000000000000000000000000000000000000000000ccfi900000000000000000",
        "0000000000000000000000000000000000000000000000000000000001fgkfc00000000000000000",
        "0000000000000000000000000000000000000000000000000000000009gig9g90000000000000000",
        "000000000000000000000000000000000000000000000000000000000bfgi3cc0000000000000000",
        "000000000000000000000000000000000000000000000000000000000cckk33g9000000000000000",
        "000000000000000000000000000000000000000000000000000000003gfki39cg300000000000000",
        "00000000000000000111000000000000000000000000000000000000bfimkhgigc00000000000000",
        "00000000000000000068600000000000000000000000000000000000cclgclcf9g30000000000000",
        "00000000000000000888700000000000000000000000000000000003giifimbf3fb0000000000000",
        "0000000000000000088887000000000000000000000000000000000bgigkibgh8bf0000000000000",
        "0000000000000000022168100000000000000000000000000000000cgcim9bkc73g3000000000000",
        "0000000000000000000048400000000000000000000000000000003gfcli9kmgb0fb000000000000",
        "000000000000000000004810000000000000000000000000000000bffhh6gmhiicbf000000000000",
        "000000000000000000004864000000000000000000000000000000cckn8cmiffcmcgb00000000000",
        "000000078640000000000788000000000000000000000000000000gimmkkcggfbikcgc1000000000",
        "00000004668700000000012860000000000000000000000000000bliicmkgigigimgciic93300000",
        "0000000000782000000000048600000000000000000000000000cki9bgmmkffhmmifhfimmkif9000",
        "000000000008400000000000488200000000000000000000003cikehlkkg9788immkhiiikkgcic00",
        "0000000000287400000000000288210000000000000000000bgcciklgcc777aeacchkkkiic303gb0",
        "000000000006888000000000000884000000000000000009fgfkmmmhcbcccccccccchggimmgbbgg3",
        "0000000000000482000000000000882000000000000000biikigmmmigfcbbbbbbbbbbebbbbcccc92",
        "000000000000048400000178428600000000000000009fmkkmgghcb93000000005ad572000000002",
        "0000000000000288744468888044000000000000000bilkgcb957da0000000ajnnjj575011111001",
        "00000000000000168888862680000000000000000009930000272ennee0000ennd00075000000000",
        "00000000000000000440000680000022000000000000000000570aneje0000035130075000000000",
        "00000000000000000000000680000277100000000000000000550000003353003dd9055000000000",
        "0000000000000000000000068000027720000000000000000055000009ddda9dd93d975000000000",
        "046668866661000000000006800015775000000000000000005500939dd90jnnd003da2000000000",
        "288666666688400000000006800577727200000000000000005709dded002nnj3004ad3000000000",
        "02000000004886410000000760572577750000000000000000272d93dd95055109ada99000000000",
        "00000000000048887200000120575557775300000000000000077d3dedd945ddaded999000000000",
        "000000000000004688642010007766549ebkc000000000000002adddeeddadddd9dedd3000000000",
        "000000000000000004688874027576775eikmi90000000000009ddddddbdeddeddddd90000000000",
        "0000000000000000000246860272765afeigmmmgc9000039bcffffejjeeeeeefeefdb30000000000",
        "00000000000000000000010000777777efiglkmmmkg90bggcbfjffimjddeeeeddddbfgc900000000",
        "00000000000000000000000000257776eiiikmmkmkkkiib99hmlijimkedeeeedd99c99cic3000000",
        "000000000000000000000000000000257bgcimkmfcikmllmmmmleifjmjjeedejcfkkbfb9fg900000",
        "00000000000000000000000000000000009gikmk90immmmmmmllikjjlfkeeilimmmkkmki9bi90000",
        "000000000000000000000000000000000003cgmgbgmkmmmmmmnlmkhiijfflmiikmmmmkgmi9bi9000",
        "000000000000000000000000000000000000039bcggigkmnmmmimmlifjjmmjemmmmmmmlhlb0cc000",
        "00000000000000000000000000000000000000009i9gmmmmmiimmmmkjjjljjklhakmmlhhmg39g300",
        "0000000000000000000000000000000000000000bcbkfgiiigimkifgffb9kibf8fgfghlmmc13f300",
        "00000000000000000000000000000000000000003399000000cgb1000003f93ihf300bcgb0139200",
        "000000000000000000000000000000000000000000000001000000000011023cb000000221100000",
    };
    for (int row = 0; row < (int)(sizeof(pixels)/sizeof(pixels[0])); ++row) {
        for (int col = 0; pixels[row][col] && col < 80; ++col) {
            const char c = pixels[row][col];
            if (c == '0') continue;
            const int index = c <= '9' ? c - '0' : c - 'a' + 10;
            SetPixelV(dc, x + col, y + row + 6, palette[index]);
        }
    }
}

// an edit box that accepts a drop passes it to the window (which decides: Data folder or output folder by where it fell)
LRESULT CALLBACK dropForward(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_DROPFILES) return SendMessageW(g_wnd, WM_DROPFILES, w, l);
    return DefSubclassProc(h, m, w, l);
}

void createControls() {
    const int gw = kW - 2 * kM;
    int y = 10;
    mk(L"STATIC", (T("WoWVita converter") + L"  |  Build " + std::to_wstring(W3D_CONVERTER_BUILD_NUM)).c_str(), 0, kM, y, gw - 100, 26, ID_T_TITLE, 0, g_big);
    y += 30;
    mk(L"STATIC", T("Drop your WoW 1.12.1 \"Data\" folder on this window, then press a button.").c_str(), 0, kM, y, gw - 100, 18, ID_T_HINT);
    y += 26;
    mk(L"STATIC", T("WoW Data folder").c_str(), 0, kM, y, 200, 18, ID_T_DATA, 0, g_bold);
    mk(L"STATIC", L"", 0, kM + 200, y, gw - 200, 18, ID_CHECK);
    y += 20;
    mk(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER, kM, y, gw - 108, 24, ID_DATA, WS_EX_CLIENTEDGE | WS_EX_ACCEPTFILES);
    mk(L"BUTTON", T("Browse...").c_str(), WS_TABSTOP, kM + gw - 100, y, 100, 24, ID_DATA_BROWSE);
    y += 32;
    mk(L"STATIC", T("Output folder (what you copy to the Vita)").c_str(), 0, kM, y, gw, 18, ID_T_OUT, 0, g_bold);
    y += 20;
    mk(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER, kM, y, gw - 214, 24, ID_OUT, WS_EX_CLIENTEDGE | WS_EX_ACCEPTFILES);
    mk(L"BUTTON", T("Browse...").c_str(), WS_TABSTOP, kM + gw - 206, y, 100, 24, ID_OUT_BROWSE);
    mk(L"BUTTON", T("Open folder").c_str(), WS_TABSTOP, kM + gw - 100, y, 100, 24, ID_OPEN);
    y += 38;
    int i = 0;
    for (const auto& p : w3vita::presets()) {
        mk(L"BUTTON", T(p.button).c_str(), WS_TABSTOP | BS_PUSHBUTTON | BS_MULTILINE, kM, y, 190, 34, ID_PRESET0 + i, 0, g_bold);
        mk(L"STATIC", T(p.what).c_str(), 0, kM + 202, y + 1, gw - 202, 34, ID_WHAT0 + i);
        y += 42;
        ++i;
    }
    mk(L"BUTTON", T("Also make the horizon meshes after \"Whole game\" (far buildings, a few minutes)").c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, kM, y, gw, 20, ID_HORIZON);
    y += 24;
    mk(L"BUTTON", T("Also make the visibility lists (capitals, dungeons and raids; slow)").c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, kM, y, gw, 20, ID_PVS);
    y += 24;
    mk(L"BUTTON", L"Uncap player model triangle count (may reduce performance)", BS_AUTOCHECKBOX | WS_TABSTOP, kM, y, gw, 20, ID_UNCAPPED_PLAYERS);
    y += 24;
    mk(L"BUTTON", L"Uncap player model animation budget (uses more memory)", BS_AUTOCHECKBOX | WS_TABSTOP, kM, y, gw, 20, ID_UNCAPPED_ANIMATIONS);
    y += 28;
    mk(L"STATIC", L"", 0, kM, y, gw - 110, 18, ID_STATUS);
    mk(L"BUTTON", T("Cancel").c_str(), WS_TABSTOP | WS_DISABLED, kM + gw - 100, y - 4, 100, 26, ID_CANCEL);
    y += 24;
    mk(PROGRESS_CLASSW, L"", 0, kM, y, gw, 14, ID_BAR);
    y += 22;
    HWND log = mk(L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_BORDER, kM, y, gw, kH - y - kM - 34, ID_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(log, EM_SETLIMITTEXT, 0x7FFFFFFE, 0);
    mk(L"BUTTON", L"", WS_TABSTOP | BS_PUSHBUTTON, kM + gw - 260, kH - kM - 28, 260, 26, ID_LANG);
    for (int id : {ID_DATA, ID_OUT}) SetWindowSubclass(GetDlgItem(g_wnd, id), dropForward, 1, 0);
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_CREATE:
            g_wnd = h;
            DragAcceptFiles(h, TRUE);
            createControls();
            loadSettings();
            showDataCheck();
            SetTimer(h, kTimer, 250, nullptr);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            drawWizard(dc, kW - kM - 82, 4);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_DROPFILES: {
            HDROP d = (HDROP)w;
            wchar_t p[MAX_PATH * 2] = {};
            if (DragQueryFileW(d, 0, p, MAX_PATH * 2) && !g_thread) {
                POINT pt{};
                GetCursorPos(&pt);
                RECT r{};
                GetWindowRect(GetDlgItem(h, ID_OUT), &r);
                takeDrop(p, PtInRect(&r, pt) != 0);
            }
            DragFinish(d);
            return 0;
        }
        case WM_TIMER:
            if (w == kTimer) tick();
            return 0;
        case WM_COMMAND: {
            const int id = LOWORD(w);
            if (id >= ID_PRESET0 && id < ID_PRESET0 + (int)w3vita::presets().size()) { if (!g_thread) start(w3vita::presets()[(size_t)(id - ID_PRESET0)].id); return 0; }
            switch (id) {
                case ID_LANG:
                    if (!g_thread) { g_lang = (g_lang + 1) % (int)w3vita::languages().size(); applyLanguage(); showDataCheck(); saveSettings(); }
                    return 0;
                case ID_DATA_BROWSE: { auto p = browse(T("Data folder of the WoW 1.12.1 client").c_str()); if (!p.empty()) takeDrop(p, false); return 0; }
                case ID_OUT_BROWSE: { auto p = browse(T("Output folder").c_str()); if (!p.empty()) setText(ID_OUT, p); return 0; }
                case ID_OPEN: {
                    const std::wstring o = getText(ID_OUT);
                    if (!o.empty() && dirExists(o)) ShellExecuteW(h, L"open", o.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                case ID_CANCEL:
                    InterlockedExchange(&g_cancel, 1);
                    EnterCriticalSection(&g_cs);
                    if (g_child) TerminateProcess(g_child, 1);
                    LeaveCriticalSection(&g_cs);
                    return 0;
            }
            if (id == ID_DATA && HIWORD(w) == EN_KILLFOCUS) { showDataCheck(); return 0; }
            break;
        }
        case WM_CLOSE:
            if (g_thread) {
                if (MessageBoxW(h, T("A conversion is running. Cancel it and exit?").c_str(), (T("WoWVita converter") + L"  |  Build " + std::to_wstring(W3D_CONVERTER_BUILD_NUM)).c_str(), MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
                InterlockedExchange(&g_cancel, 1);
                EnterCriticalSection(&g_cs);
                if (g_child) TerminateProcess(g_child, 1);
                LeaveCriticalSection(&g_cs);
                WaitForSingleObject(g_thread, 5000);
            }
            saveSettings();
            KillTimer(h, kTimer);
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    InitializeCriticalSection(&g_cs);
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    g_exeDir = path;
    g_exeDir.resize(g_exeDir.find_last_of(L'\\') + 1);
    g_ini = g_exeDir + L"w3dvita.ini";
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{sizeof icc, ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof ncm;
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
    g_font = CreateFontIndirectW(&ncm.lfMessageFont);
    LOGFONTW b = ncm.lfMessageFont; b.lfWeight = FW_SEMIBOLD; g_bold = CreateFontIndirectW(&b);
    LOGFONTW big = ncm.lfMessageFont; big.lfWeight = FW_BOLD; big.lfHeight = big.lfHeight * 3 / 2; g_big = CreateFontIndirectW(&big);
    WNDCLASSW wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"w3dvita";
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassW(&wc);
    RECT r{0, 0, kW, kH};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    HWND win = CreateWindowExW(WS_EX_ACCEPTFILES, L"w3dvita", L"WoWVita converter", style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                               nullptr, nullptr, inst, nullptr);
    // a folder dropped on the .exe (or given on the command line): the Data folder; a second one: the output folder
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc >= 2) takeDrop(argv[1], false);
    if (argv && argc >= 3) takeDrop(argv[2], true);
    if (argv) LocalFree(argv);
    ShowWindow(win, show);
    UpdateWindow(win);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(win, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return (int)msg.wParam;
}
