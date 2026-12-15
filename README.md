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

## ZENIGH Studio (application de bureau)

**Le produit à installer** : moteur et éditeur réunis dans une seule
application, une seule version, un seul installateur. Sur Windows il n'y a rien
d'autre à télécharger — `ZENIGH-Studio-<version>-x64.exe` contient le moteur,
le lecteur de jeu et l'interface.

Une fenêtre native, sans navigateur ni adresse locale visible. Le moteur tourne
dans son propre processus et l'affiche comme n'importe quel logiciel ; son
serveur n'écoute que sur `127.0.0.1`, jamais sur le réseau.

    cd desktop
    npm install
    npm start          # en développement (moteur trouvé dans build/)

    npm run dist       # installateur Windows (electron-builder, NSIS)

L'application embarque `zenigh_editor_web`, `zenigh_player` et le dossier
`web/` dans `resources/engine`. Elle choisit un port libre, attend que le
moteur écrive son adresse, puis affiche l'éditeur. Fermer la fenêtre arrête le
moteur.

### Construire un jeu jouable

Dans l'éditeur : **Projet ▸ Construire le jeu** (`Ctrl+B`). ZENIGH enregistre
la scène, puis écrit dans `<projet>/Build` tout ce qu'il faut pour jouer, sans
l'éditeur : les scènes, les scripts, les assets, `project.zenigh` et un
exécutable à double-cliquer.

Le lecteur s'appelle `zenigh_player` ; il ouvre le projet placé **à côté de
lui** (pas celui d'où on le lance), donc le dossier `Build` se copie et se
donne tel quel. En ligne de commande :

    zenigh_player <dossier-du-jeu> [--headless --frames N]

Les scripts attachés dans l'éditeur sont écrits dans `<projet>/Scripts/*.zs` et
référencés par chemin relatif : le jeu exporté les exécute réellement
(`tests/PlayerTests.cpp` vérifie qu'un script fait tourner une entité pendant
120 frames).

La poignée de main (recherche du binaire, démarrage, attente de l'adresse,
arrêt) est testée sans Electron par `tests/desktop/launcher.test.mjs`, en CI et
localement. Deux contrôles portent sur l'empaquetage lui-même : tous les modules
doivent être inclus dans `build.files`, et le moteur doit être trouvé dans
`resources/engine` d'une installation réelle.

`npm run verify` refuse d'empaqueter une application incomplète (moteur,
lecteur, interface), et `npm run dist` l'appelle avant de construire.

### Vérifier une installation

L'application sait se tester elle-même, sans ouvrir de fenêtre — c'est ce que
fait la CI sur l'exécutable empaqueté avant de publier :

    "ZENIGH Studio.exe" --selftest

Elle démarre le moteur, lit `/api/health` et écrit un compte rendu
(`%TEMP%\zenigh-selftest.json`, ou `ZENIGH_SELFTEST_OUT`). Code de sortie 0 si
l'application et son moteur sont d'accord sur la version.

Dans l'application : **Aide ▸ À propos** affiche la version de l'application et
celle du moteur (elles doivent être identiques), et **Fichier ▸ Jouer un jeu
construit** lance un exécutable produit par « Construire le jeu ».

## Éditeur web (sans Qt)

Un éditeur dans le navigateur, servi par le moteur lui-même : aucun paquet
externe, aucun framework front-end.

    cmake --build build --target zenigh_editor_web
    ./build/zenigh_editor_web --port 18095 --width 640 --height 400

Cette variante reste disponible pour le développement et l'aperçu dans un
navigateur. C'est elle que ZENIGH Studio lance en interne ; elle accepte
`--bind 127.0.0.1` pour ne pas écouter sur le réseau.

Puis ouvrir <http://localhost:18095/>. Options : `--port`, `--webroot`,
`--width`, `--height`, `--projects-dir`. Le serveur s'arrête sur SIGINT/SIGTERM.

### Hiérarchie de la scène

Le panneau de gauche liste **tous** les objets, avec une icône par type (🎥
caméra, ☀ soleil, 💡 lumière, ▣ maillage, ⬢ corps physique, ◇ vide) et leurs
composants en clair (`cube · phys · script`). Un clic sélectionne l'objet et
arme aussitôt la manipulation dans la vue 3D : on le déplace à la souris sans
aller chercher un outil. Double-clic : la caméra de l'éditeur se cadre sur lui.
Glisser-déposer une ligne sur une autre en fait son enfant.

L'arbre est construit par `web/hierarchy.js`, testé sans navigateur
(`tests/web/hierarchy.test.mjs`) : une scène incohérente (parent supprimé, lien
circulaire, fichier d'une ancienne version) n'affiche plus jamais une boucle.
Ces liens fautifs sont coupés et signalés par ⚠ au lieu de bloquer l'éditeur.

Les identifiants échangés avec l'interface commencent à 1 ; **0 signifie
« aucun »** (pas de sélection, pas de parent). Sans ce décalage, la première
entité de la scène — la caméra — portait l'identifiant 0 et devenait
indistinguable du vide : impossible à sélectionner, et l'arbre se appelait
lui-même sans fin jusqu'à vider tout l'éditeur.

### Hub et création de projet

`/` ouvre le **Hub** : logo, version, état du moteur, formulaire « Nouveau
projet » (nom + dossier) et liste des projets existants sous
`~/Documents/ZENIGH Projects` (ou `--projects-dir`).

Créer un projet appelle `Project::Create` côté moteur : dossiers `Scenes`,
`Scripts`, `Assets`, fichier `project.zenigh` et scène de démarrage
(caméra, soleil, sol, cube) avec sa physique. La scène est chargée dans le
moteur et le navigateur **entre directement dans l'éditeur** — aucun
redémarrage, aucune étape intermédiaire.

`/editor.html` est l'éditeur : barre de menus, barre d'outils, hiérarchie,
assets, viewport, inspecteur par composants, console ZenScript et barre d'état.

### Viewport (carte graphique)

Le viewport est rendu **sur la carte graphique du navigateur** (WebGL) à partir
de l'état envoyé par le moteur : lumières directionnelles et ponctuelles,
ombres portées, matériaux métal-rugosité, textures procédurales (damier,
briques, grille, bois), ciel et brouillard. Le moteur reste seul maître de la
scène ; le navigateur ne fait que la dessiner. Si WebGL n'est pas disponible,
l'éditeur bascule automatiquement sur le rendu logiciel du serveur.

Navigation : bouton droit pour orbiter, Maj + bouton gauche pour déplacer la
vue, molette pour le zoom, `F` pour cadrer la sélection, double-clic sur une
ligne de la hiérarchie pour la cadrer.

### Outils de transformation

`Q` sélection, `W` déplacement, `E` rotation, `R` échelle. Les gizmos se
saisissent directement à la souris ; les maths de projection, de sélection au
rayon et de glissement sur un axe sont isolées dans `web/viewmath.js` et
testées sans navigateur (`node tests/web/viewmath.test.mjs`, exécuté aussi en
CI).

### Inspecteur et historique

L'inspecteur affiche un bloc par composant : transform, rendu (forme, couleur,
rugosité, métal, émission, texture, visibilité), lumière, caméra, colliders
boîte/sphère/capsule, corps rigide et script. On ajoute un composant via le
menu « ＋ Composant » et on le retire d'un clic.

Toute modification passe par `/api/component/*` et empile un instantané côté
moteur : `Ctrl+Z` annule, `Ctrl+Y` rétablit (50 pas). Copier-coller une entité :
`Ctrl+D`. Les entités se réorganisent par glisser-déposer dans la hiérarchie.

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
