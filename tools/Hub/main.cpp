// ZENIGH Hub : lanceur Windows (Win32 pur, sans dépendance).
// Il crée les projets ET ouvre l'éditeur du moteur : zenigh_editor_web, livré à
// côté du Hub, démarre un serveur local et le navigateur s'ouvre dessus. Le Hub
// garde le processus et l'arrête à la fermeture.
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include "ai/ProjectGenerator.h"
#include "core/Engine.h"

namespace {
enum { ID_NAME = 101, ID_DIR, ID_BROWSE, ID_CREATE, ID_OPENDOCS, ID_OPENEDITOR };
HWND g_name, g_dir, g_status;
bool g_engineOk = false;
PROCESS_INFORMATION g_editor{};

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

// Dossier de l'exécutable : l'éditeur est livré à côté du Hub.
std::filesystem::path ExeDir() {
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return std::filesystem::path(exe).parent_path();
}

// L'éditeur peut se trouver à côté du Hub (installation), dans bin/ (arbre
// d'installation Unix) ou dans le dossier de build (développement).
std::filesystem::path FindEditor() {
    const std::filesystem::path dir = ExeDir();
    const std::filesystem::path candidates[] = {
        dir / L"zenigh_editor_web.exe",
        dir / L"bin" / L"zenigh_editor_web.exe",
        dir.parent_path() / L"bin" / L"zenigh_editor_web.exe",
        dir.parent_path() / L"zenigh_editor_web.exe",
    };
    std::error_code ec;
    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate, ec)) return candidate;
    }
    return {};
}

void StopEditor() {
    if (g_editor.hProcess) {
        TerminateProcess(g_editor.hProcess, 0);
        CloseHandle(g_editor.hProcess);
        CloseHandle(g_editor.hThread);
        g_editor = PROCESS_INFORMATION{};
    }
}

// Démarre l'éditeur (serveur local) et ouvre son URL. `projectDir` peut être
// vide : l'éditeur part alors sur sa page d'accueil. `quiet` évite une boîte de
// dialogue au démarrage automatique, pour ne pas bloquer l'utilisateur.
void LaunchEditor(HWND owner, const std::wstring& projectDir, bool quiet = false) {
    const std::filesystem::path editor = FindEditor();
    if (editor.empty()) {
        if (quiet) {
            SetWindowTextW(g_status, L"Éditeur introuvable : installez ZENIGH ENGINE avec l'éditeur.");
            return;
        }
        MessageBoxW(owner,
                    L"zenigh_editor_web.exe est introuvable à côté du Hub.\n"
                    L"Réinstallez ZENIGH ENGINE (l'éditeur est livré avec), ou compilez la\n"
                    L"cible zenigh_editor_web : cmake --build build --target zenigh_editor_web",
                    L"ZENIGH Hub", MB_ICONERROR);
        return;
    }
    StopEditor();

    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    const std::filesystem::path urlFile = std::filesystem::path(tmp) / L"zenigh_editor_url.txt";
    std::error_code ec;
    std::filesystem::remove(urlFile, ec);

    std::wstring cmd = L"\"" + editor.wstring() + L"\" --port 0 --url-file \"" +
                       urlFile.wstring() + L"\"";
    if (!projectDir.empty()) {
        cmd += L" --open-project \"" + projectDir + L"\"";
        // Le Hub liste les projets du dossier parent.
        cmd += L" --projects-dir \"" + std::filesystem::path(projectDir).parent_path().wstring() + L"\"";
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        editor.parent_path().c_str(), &si, &g_editor)) {
        if (!quiet) {
            MessageBoxW(owner, L"Impossible de démarrer l'éditeur.", L"ZENIGH Hub", MB_ICONERROR);
        }
        return;
    }

    // L'éditeur écrit son URL dès que le serveur écoute (port choisi par l'OS).
    // Au démarrage automatique on attend moins : la fenêtre du Hub ne doit pas
    // rester figée si l'éditeur ne répond pas.
    const int attempts = quiet ? 60 : 200;
    for (int i = 0; i < attempts; ++i) {
        if (std::filesystem::exists(urlFile, ec)) break;
        Sleep(50);
    }
    std::string url;
    if (std::filesystem::exists(urlFile, ec)) {
        std::ifstream in(urlFile, std::ios::binary);
        url.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        std::filesystem::remove(urlFile, ec);
    }
    if (url.empty()) {
        if (!quiet) {
            MessageBoxW(owner, L"L'éditeur n'a pas démarré (pas d'URL écrite).", L"ZENIGH Hub",
                        MB_ICONERROR);
        }
        return;
    }
    const std::wstring wideUrl(url.begin(), url.end());
    ShellExecuteW(nullptr, L"open", wideUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    SetWindowTextW(g_status, L"Éditeur ouvert dans le navigateur.");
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
    SetWindowTextW(g_status, (L"Projet « " + name + L" » créé. Ouverture de l'éditeur…").c_str());
    UpdateWindow(g_status);
    // Accès direct au moteur : on entre dans l'éditeur sans étape intermédiaire.
    LaunchEditor(owner, dir);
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
        g_status = Label(h, L"", 24, 286, 450, 22, f);
        HWND b4 = CreateWindowW(L"BUTTON", L"Ouvrir l'éditeur", WS_CHILD | WS_VISIBLE, 90, 312, 160, 32, h,
                               (HMENU)ID_OPENEDITOR, nullptr, nullptr);
        for (HWND c : {g_name, g_dir, b1, b2, b3, b4}) SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
        // Premier lancement : on ouvre directement le moteur (page d'accueil de
        // l'éditeur, où l'on crée ou reprend un projet). Le formulaire ci-dessous
        // reste disponible si l'éditeur ne démarre pas.
        PostMessageW(h, WM_APP + 1, 0, 0);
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
        case ID_OPENEDITOR: {
            const std::wstring dir = GetText(g_dir);
            LaunchEditor(h, dir);
            break;
        }
        }
        return 0;
    case WM_APP + 1:            // ouverture automatique de l'éditeur
        LaunchEditor(h, L"", true);
        return 0;
    case WM_DESTROY: StopEditor(); PostQuitMessage(0); return 0;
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

    RECT r{0, 0, 500, 372};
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
