# ZENIGH ENGINE

Moteur de jeux vidéo indépendant : C++20, CMake, Vulkan (à venir), Qt 6 pour l'éditeur.
**État : V0.1 en cours.** Voir `docs/ROADMAP.md` pour ce qui fonctionne réellement.

## Compiler (Windows, Visual Studio 2022)
    cmake --preset windows-vs2022
    cmake --build --preset windows-release
    ctest --preset windows-release

Éditeur Qt 6 (nécessite Qt 6 installé, `CMAKE_PREFIX_PATH` pointant dessus) :

    cmake --preset windows-vs2022-editor

Sous Linux : `cmake --preset linux-ninja && cmake --build --preset linux-release && ctest --preset linux`.
Détails : `docs/INSTALLATION.md`.

## Contenu
- `engine/` : bibliothèque du moteur (core, ecs, scene, physics, resources, input, animation + modules non implémentés)
- `ai/` : fournisseur d'IA interchangeable, générateur de projet
- `editor/` : éditeur Qt 6 (non compilé ni testé à ce jour, voir la roadmap)
- `tests/`, `tools/`, `shaders/`, `docs/`, `assets/`, `projects/`, `plugins/`

## Paquets d'installation
- **.deb** (Linux) : `cpack --config build/CPackConfig.cmake -G DEB` → `sudo dpkg -i zenigh-engine_*.deb` (testé).
- **.exe** (Windows, installeur NSIS : installe ZENIGH Hub avec raccourcis Menu Démarrer et Bureau) : `cpack --config build/CPackConfig.cmake -C Release -G NSIS` (construit par la CI, non testé).
- **.apk** (Android) : `gradle -p android assembleDebug` (SDK/NDK requis ; construit par la CI, non testé).
Le workflow `.github/workflows/release.yml` produit les trois ; un tag `vX.Y.Z` les publie dans une Release GitHub.
