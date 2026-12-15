// Lecteur de jeu ZENIGH : ouvre un projet et le fait tourner, sans éditeur.
//
//   monjeu.exe                 → joue le projet présent à côté de l'exécutable
//   monjeu.exe D:\MonJeu       → joue le projet indiqué
//
// Sur Windows, une vraie fenêtre affiche le rendu du moteur (rasteriseur
// logiciel) et reçoit le clavier. Ailleurs — et avec --headless — le même cœur
// tourne sans écran : c'est ainsi que la CI vérifie qu'un jeu se lance et que
// ses scripts s'exécutent, sans avoir besoin d'une carte graphique.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>

#include "core/Logger.h"
#include "PlayerCore.h"

#ifdef _WIN32
// Avant windows.h : `max`/`min` sont des macros GDI qui cassent std::max, et
// sans UNICODE IDC_ARROW reste une chaîne étroite face à LoadCursorW.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#include <windows.h>
#endif

namespace {

using zenigh::player::PlayerCore;

#ifdef _WIN32

// Traduit une touche Win32 vers les codes du moteur.
// Les constantes sont nommées en toutes lettres : windows.h déclare déjà
// Escape() et certains symboles voisins, une directive `using` créerait des
// ambiguïtés.
int MapKey(WPARAM vk) {
    namespace key = zenigh::key;
    if (vk >= 'A' && vk <= 'Z') return static_cast<int>(vk);
    if (vk >= '0' && vk <= '9') return static_cast<int>(vk);
    switch (vk) {
    case VK_SPACE: return key::Space;
    case VK_ESCAPE: return key::Escape;
    case VK_RETURN: return key::Enter;
    case VK_TAB: return key::Tab;
    case VK_BACK: return key::Backspace;
    case VK_SHIFT: return key::LeftShift;
    case VK_CONTROL: return key::LeftCtrl;
    case VK_UP: return key::Up;
    case VK_DOWN: return key::Down;
    case VK_LEFT: return key::Left;
    case VK_RIGHT: return key::Right;
    default: return key::Unknown;
    }
}

struct WindowState {
    PlayerCore* player = nullptr;
    HDC dc = nullptr;
    std::string title;
};

// Convertit RGBA (moteur) vers BGRA (attendu par GDI) et présente l'image.
void Blit(HDC dc, zenigh::Framebuffer& fb) {
    static std::string buffer;
    const std::size_t size = fb.pixels.size();
    buffer.resize(size);
    for (std::size_t i = 0; i + 3 < size; i += 4) {
        buffer[i + 0] = static_cast<char>(fb.pixels[i + 2]);   // B
        buffer[i + 1] = static_cast<char>(fb.pixels[i + 1]);   // G
        buffer[i + 2] = static_cast<char>(fb.pixels[i + 0]);   // R
        buffer[i + 3] = 0xFF;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = fb.width;
    info.bmiHeader.biHeight = -fb.height;          // haut en premier
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    StretchDIBits(dc, 0, 0, fb.width, fb.height, 0, 0, fb.width, fb.height,
                  buffer.data(), &info, DIB_RGB_COLORS, SRCCOPY);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<WindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return 0;
    }
    case WM_KEYDOWN:
    case WM_KEYUP:
        if (state && state->player) {
            const int code = MapKey(wParam);
            if (code != zenigh::key::Unknown) {
                state->player->Input().SetKey(code, msg == WM_KEYDOWN);
            }
            if (code == zenigh::key::Escape && msg == WM_KEYDOWN) {
                state->player->RequestQuit();
            }
        }
        return 0;
    case WM_CLOSE:
        if (state && state->player) state->player->RequestQuit();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_PAINT: {
        // Le rendu est présenté par la boucle principale ; on valide simplement
        // la zone invalidée pour éviter que Windows ne renvoie WM_PAINT en boucle.
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

int RunWindowed(PlayerCore& player, const std::string& title) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ZenighPlayer";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);

    WindowState state;
    state.player = &player;
    state.title = title;
    (void)state.title;

    const int width = player.FramebufferRef().width;
    const int height = player.FramebufferRef().height;
    RECT rect{0, 0, width, height};
    const DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRect(&rect, style, FALSE);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"ZENIGH", style, CW_USEDEFAULT, CW_USEDEFAULT,
                              rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr,
                              wc.hInstance, &state);
    if (!hwnd) return 1;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    // Un seul contexte de périphérique pour toute la vie de la fenêtre : en
    // demander un par image finirait par épuiser ceux du système.
    HDC dc = GetDC(hwnd);
    auto last = std::chrono::high_resolution_clock::now();
    double accumulator = 0.0;
    while (!player.QuitRequested()) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                player.RequestQuit();
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (player.QuitRequested()) break;

        const auto now = std::chrono::high_resolution_clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        if (dt > 0.25) dt = 0.25;          // une fenêtre déplacée ne fait pas sauter le jeu
        player.Frame(dt);

        Blit(dc, player.FramebufferRef());
        Sleep(1);
        accumulator += dt;
        if (accumulator > 0.5) {
            // Le titre affiche les images par seconde : utile pour vérifier que
            // le jeu ne s'effondre pas sur une machine modeste.
            const double seconds = player.Stats().simulatedSeconds;
            const double fps = static_cast<double>(player.Stats().frames) / (seconds > 0.001 ? seconds : 0.001);
            wchar_t text[128];
            swprintf(text, 128, L"ZENIGH — %hs — %.0f fps", player.Title().c_str(), fps);
            SetWindowTextW(hwnd, text);
            accumulator = 0;
        }
    }
    ReleaseDC(hwnd, dc);
    DestroyWindow(hwnd);
    return 0;
}

#else

int RunHeadless(PlayerCore& player, int frames) {
    player.RunFrames(frames);
    std::printf("frames=%llu seconds=%.3f scripts=%u\n",
                static_cast<unsigned long long>(player.Stats().frames),
                player.Stats().simulatedSeconds,
                player.Stats().activeScripts);
    return player.IsLoaded() ? 0 : 1;
}

#endif

// Dossier du jeu : celui de l'exécutable, pas celui d'où on l'a lancé. C'est ce
// qui permet de double-cliquer le jeu exporté depuis n'importe où.
std::string DefaultDirectory() {
    std::error_code ec;
#ifdef _WIN32
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return std::filesystem::path(exe).parent_path().string();
#else
    std::error_code linkEc;
    const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", linkEc);
    if (!linkEc) return self.parent_path().string();
    return std::filesystem::current_path(ec).string();
#endif
}

} // namespace

int RunApp(int argc, char** argv) {
    std::string directory = DefaultDirectory();
    int headlessFrames = -1;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--headless") {
            headlessFrames = 120;
        } else if (arg == "--frames" && i + 1 < argc) {
            headlessFrames = std::atoi(argv[++i]);
        } else if (arg == "--help" || arg == "-h") {
            std::printf("ZENIGH lecteur de jeu\n"
                        "  <dossier>        projet à jouer (défaut : à côté de l'exécutable)\n"
                        "  --headless       tourne sans fenêtre (tests)\n"
                        "  --frames N       nombre de frames en mode sans écran\n");
            return 0;
        } else if (!arg.empty() && arg[0] != '-') {
            directory = arg;
        }
    }

    zenigh::player::PlayerCore::Options options;
    options.headless = headlessFrames > 0;

    PlayerCore player;
    if (!player.LoadProject(directory, options)) {
        std::fprintf(stderr, "Impossible de charger le jeu : %s\n", player.Error().c_str());
#ifdef _WIN32
        MessageBoxW(nullptr, L"Le projet est introuvable ou illisible.\n"
                             L"Placez l'exécutable à côté du dossier du projet.",
                    L"ZENIGH", MB_ICONERROR);
#endif
        return 1;
    }

#ifdef _WIN32
    if (headlessFrames > 0) {
        player.RunFrames(headlessFrames);
        std::printf("frames=%llu seconds=%.3f\n",
                    static_cast<unsigned long long>(player.Stats().frames),
                    player.Stats().simulatedSeconds);
        return 0;
    }
    return RunWindowed(player, player.Title());
#else
    return RunHeadless(player, std::max(1, headlessFrames));
#endif
}

#ifdef _WIN32
// Sous-système Windows : le point d'entrée attendu est wWinMain, et les
// arguments arrivent par __argc/__argv (fournis par le CRT).
int RunApp(int argc, char** argv);

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return RunApp(__argc, __argv);
}
#else
int main(int argc, char** argv) { return RunApp(argc, argv); }
#endif
