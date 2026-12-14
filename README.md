# ZENIGH ENGINE

Moteur de jeux vidéo indépendant : C++20, CMake, Vulkan (à venir), Qt 6 pour l'éditeur.
**État : V0.1 en cours.** Voir `docs/ROADMAP.md` pour ce qui fonctionne réellement.

Tests : `ctest --preset linux` (11 suites, dont l'éditeur web).

## Compiler (Windows, Visual Studio 2022)
    cmake --preset windows-vs2022
    cmake --build --preset windows-release
    ctest --preset windows-release

Éditeur Qt 6 (nécessite Qt 6 installé, `CMAKE_PREFIX_PATH` pointant dessus) :

    cmake --preset windows-vs2022-editor

Sous Linux : `cmake --preset linux-ninja && cmake --build --preset linux-release && ctest --preset linux`.
Détails : `docs/INSTALLATION.md`.

## Éditeur web (sans Qt)

Un éditeur dans le navigateur, servi par le moteur lui-même : aucun paquet
externe, aucun framework front-end.

    cmake --build build --target zenigh_editor_web
    ./build/zenigh_editor_web --port 18095 --width 640 --height 400

Puis ouvrir <http://localhost:18095/>. Options : `--port`, `--webroot`,
`--width`, `--height`, `--projects-dir`. Le serveur s'arrête sur SIGINT/SIGTERM.

### Hub et création de projet

`/` ouvre le **Hub** : logo, version, état du moteur, formulaire « Nouveau
projet » (nom + dossier) et liste des projets existants sous
`~/Documents/ZENIGH Projects` (ou `--projects-dir`).

Créer un projet appelle `Project::Create` côté moteur : dossiers `Scenes`,
`Scripts`, `Assets`, fichier `project.zenigh` et scène de démarrage
(caméra, soleil, sol, cube) avec sa physique. La scène est chargée dans le
moteur et le navigateur **entre directement dans l'éditeur** — aucun
redémarrage, aucune étape intermédiaire.

`/editor.html` est l'éditeur : barre de menus, barre d'outils, arbre de scène,
système de fichiers, viewport, inspecteur, console ZenScript et barre d'état.
Les entités se sélectionnent dans l'arbre ; transform, suppression et
duplication passent par l'API.

### Développer dans l'appli

Le dock du bas a trois onglets : **Console** (expression ponctuelle), **Script**
et **Sortie**.

L'onglet Script est un éditeur de code : on écrit du ZenScript
(`let`, `function update(dt)`, `setRotation`, `onCollisionEnter`…), on vérifie
la compilation (Ctrl+Entrée, diagnostics avec ligne et colonne), on attache le
script à l'entité sélectionnée — il tourne immédiatement dans la simulation —
puis on l'enregistre dans `<projet>/Scripts/<nom>.zs` via `/api/script/save`.

Le **Hub Windows** (`zenigh_hub`) ne s'arrête plus à « l'éditeur arrive » : au
premier lancement il ouvre directement le moteur, et le bouton « Ouvrir
l'éditeur » comme la création d'un projet lancent `zenigh_editor_web.exe` puis
son URL. Le port est choisi par l'OS et transmis par `--url-file` ; le Hub
arrête le serveur à sa fermeture. Options associées : `--open-project DIR`,
`--url-file PATH`.

L'interface (HTML/CSS/JS) est livrée dans un dossier `web` **à côté du
binaire** : `ResolveWebRoot` cherche `web/` près de l'exécutable avant de
retomber sur le chemin de compilation. CMake copie ce dossier après le build et
le paquet l'installe dans `bin/web`, avec `zenigh_editor_web` dans `bin`.

- `engine/networking/HttpServer.*` : serveur HTTP minimal (routes, fichiers
  statiques, types MIME, protection contre « .. » dans les chemins).
- `tools/EditorWeb/` : `EditorServer` (API JSON + viewport PNG encodé à la main,
  DEFLATE et CRC32 maison pour rester sans dépendance zlib), `main.cpp`, et
  l'interface `web/` (HTML/CSS/JS).
- API : `scene`, `step`, `viewport`, `entity/add`, `entity/remove`,
  `entity/transform`, `script/attach`, `eval`, `script/check`, `scene/save`,
  `scene/load`, `scene/reset`, `project`, `projects`, `project/create`,
  `project/open`, `quit`.
- Réglages : `--port` (défaut 8080, `0` = port libre), `--webroot`,
  `--width`/`--height`.

## Physique

- Collisions boîte/boîte par **manifold multi-points** : SAT sur les 6 axes de
  faces, puis clipping Sutherland-Hodgman de la face incidente (jusqu'à 4 points
  d'appui). C'est ce qui permet d'empiler des caisses ; un contact unique au
  milieu des centres ne peut pas stabiliser une pile.
- Le couple est calculé au barycentre des points de contact, une seule fois par
  manifold : point par point, un cube tombant à plat (4 points symétriques)
  recevait tout le couple sur son premier point et partait en vrille.
- Rotation des corps par quaternion (axe-angle), jamais par addition d'angles
  d'Euler : les rotations cumulées atteignaient des dizaines de milliers de
  degrés.
- Bornes de sécurité (vitesse, vitesse angulaire, correction de position) pour
  que l'édition en direct — téléporter le sol sous des caisses — reste stable.
- Formes : boîte, sphère, capsule ; paires mixtes par contact simple.
  Joints : distance et ressort.

## Contenu
- `engine/` : bibliothèque du moteur (core, ecs, scene, physics, networking, resources, input, animation + modules non implémentés)
- `ai/` : fournisseur d'IA interchangeable, générateur de projet
- `editor/` : éditeur Qt 6 (non compilé ni testé à ce jour, voir la roadmap)
- `tools/EditorWeb/` : éditeur web autonome (voir ci-dessus)
- `tests/`, `tools/`, `shaders/`, `docs/`, `assets/`, `projects/`, `plugins/`

## Paquets d'installation
- **.deb** (Linux) : `cpack --config build/CPackConfig.cmake -G DEB` → `sudo dpkg -i zenigh-engine_*.deb` (testé).
- **.exe** (Windows, installeur NSIS : installe ZENIGH Hub avec raccourcis Menu Démarrer et Bureau) : `cpack --config build/CPackConfig.cmake -C Release -G NSIS` (construit par la CI, non testé).
- **.apk** (Android) : `gradle -p android assembleDebug` (SDK/NDK requis ; construit par la CI, non testé).
Le workflow `.github/workflows/release.yml` produit les trois ; un tag `vX.Y.Z` les publie dans une Release GitHub.
