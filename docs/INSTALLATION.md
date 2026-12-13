# Installation

## Prérequis
- CMake ≥ 3.21 · Visual Studio 2022 (charge de travail C++) ou GCC/Clang + Ninja
- Éditeur (optionnel) : Qt 6 (Widgets)
- Vulkan SDK : pas encore requis (le backend Vulkan n'existe pas)

## Moteur + tests
    cmake --preset windows-vs2022
    cmake --build --preset windows-release
    ctest --preset windows-release

## Éditeur
    cmake --preset windows-vs2022-editor -DCMAKE_PREFIX_PATH=C:/Qt/6.x.x/msvc2022_64
    cmake --build --preset windows-release

Le thème sombre est copié à côté de l'exécutable (`themes/DarkTheme.qss`).

## Créer un projet
    zenigh_project_creator <dossier> "<nom>"
