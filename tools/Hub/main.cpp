// ZENIGH Hub : petit lanceur Windows (Win32 pur, sans dépendance).
// V0.1 : affiche l'état du moteur et crée des projets. L'éditeur n'est pas encore inclus.
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <cstring>
#include <filesystem>
#include <string>
#include "ai/ProjectGenerator.h"
#include "core/Engine.h"

namespace {
enum { ID_NAME = 101, ID_DIR, ID_BROWSE, ID_CREATE, ID_OPENDOCS };
HWND g_name, g_dir, g_status;
bool g_engineOk = false;

std::wstring GetText(HWND h) {
    const int n = GetWindowTextLengthW(h);
    std::wstring s(static_cast<size_t>(n) + 1, L'\0');
    GetWindowTextW(h, s.data(), n + 1);
    s.resize(static_cast<size_t>(n));
    return s;
}
std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring DefaultProjectsDir() {
    wchar_t docs[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs)))
        return (std::filesystem::path(docs) / L"ZENIGH Projects").wstring();
    return L"C:\\ZENIGH Projects";
}
HWND Label(HWND p, const wchar_t* t, int x, int y, int w, int h, HFONT f) {
    HWND c = CreateWindowW(L"STATIC", t, WS_CHILD | WS_VISIBLE, x, y, w, h, p, nullptr, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
    return c;
}

void BrowseFolder(HWND owner) {
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = L"Dossier où créer le projet";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    if (PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi)) {
        wchar_t path[MAX_PATH] = {};
        if (SHGetPathFromIDListW(pidl, path)) SetWindowTextW(g_dir, path);
        CoTaskMemFree(pidl);
    }
}

void CreateProject(HWND owner) {
    const std::wstring name = GetText(g_name), dir = GetText(g_dir);
    const std::string nameUtf8 = ToUtf8(name);
    if (!zenigh::ProjectGenerator::IsValidName(nameUtf8)) {
        MessageBoxW(owner, L"Nom de projet invalide (lettres, chiffres, espaces, - et _ uniquement).",
                    L"ZENIGH Hub", MB_ICONWARNING);
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (!zenigh::ProjectGenerator::Generate(std::filesystem::path(dir), nameUtf8)) {
        MessageBoxW(owner, L"Échec : le projet existe peut-être déjà, ou le dossier n'est pas accessible.",
                    L"ZENIGH Hub", MB_ICONERROR);
        return;
    }
    SetWindowTextW(g_status, (L"Projet « " + name + L" » créé.").c_str());
    ShellExecuteW(owner, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        HFONT f = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        HFONT big = CreateFontW(-28, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        HWND title = Label(h, L"ZENIGH ENGINE", 100, 22, 360, 36, big);
        (void)title;
        const std::wstring ver = L"Version " + std::wstring(zenigh::Engine::Version(), zenigh::Engine::Version() + strlen(zenigh::Engine::Version()));
        Label(h, ver.c_str(), 100, 60, 360, 22, f);
        Label(h, g_engineOk ? L"Moteur : initialisé ✔" : L"Moteur : échec d'initialisation ✘", 100, 82, 360, 22, f);

        Label(h, L"Nouveau projet", 24, 130, 200, 22, f);
        Label(h, L"Nom :", 24, 162, 60, 22, f);
        g_name = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"MonJeu", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                 90, 158, 380, 26, h, (HMENU)ID_NAME, nullptr, nullptr);
        Label(h, L"Dossier :", 24, 198, 66, 22, f);
        g_dir = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", DefaultProjectsDir().c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                90, 194, 290, 26, h, (HMENU)ID_DIR, nullptr, nullptr);
        HWND b1 = CreateWindowW(L"BUTTON", L"Parcourir…", WS_CHILD | WS_VISIBLE, 388, 193, 82, 28, h, (HMENU)ID_BROWSE, nullptr, nullptr);
        HWND b2 = CreateWindowW(L"BUTTON", L"Créer le projet", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 90, 236, 160, 34, h, (HMENU)ID_CREATE, nullptr, nullptr);
        HWND b3 = CreateWindowW(L"BUTTON", L"Documentation", WS_CHILD | WS_VISIBLE, 262, 236, 130, 34, h, (HMENU)ID_OPENDOCS, nullptr, nullptr);
        g_status = Label(h, L"", 24, 288, 450, 22, f);
        Label(h, L"L'éditeur graphique et le rendu arrivent dans une prochaine version.", 24, 318, 460, 22, f);
        for (HWND c : {g_name, g_dir, b1, b2, b3}) SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        HICON icon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, 64, 64, LR_DEFAULTCOLOR);
        if (icon) { DrawIconEx(dc, 24, 18, icon, 64, 64, 0, nullptr, DI_NORMAL); DestroyIcon(icon); }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_BROWSE: BrowseFolder(h); break;
        case ID_CREATE: CreateProject(h); break;
        case ID_OPENDOCS: ShellExecuteW(h, L"open", L"https://github.com/nxfrz/ZENIGT", nullptr, nullptr, SW_SHOWNORMAL); break;
        }
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    zenigh::Engine engine;
    g_engineOk = engine.Initialize();

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"ZenighHub";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);

    RECT r{0, 0, 500, 360};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    HWND win = CreateWindowW(wc.lpszClassName, L"ZENIGH ENGINE", style, CW_USEDEFAULT, CW_USEDEFAULT,
                             r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
    ShowWindow(win, show);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(win, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    engine.Shutdown();
    CoUninitialize();
    return 0;
}
