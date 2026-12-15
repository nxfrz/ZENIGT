# Roadmap

Légende : [x] fait et testé · [~] écrit mais non testé · [ ] à faire

## V0.1 — Fondations
- [x] CMake C++20, structure du dépôt, presets Windows/Linux
- [x] Core : Logger, Time (pas fixe), Application (boucle), Engine
- [x] ECS : EntityManager (générations), World, composants, systèmes
- [x] Scene : entités, Transform, sauvegarde/chargement texte versionné
- [x] Physics : gravité, corps rigides (translation), boîtes AABB + sphères, résolution par impulsions (rebond, frottement), triggers, raycasting, joints distance/ressort — 12 scénarios testés (PhysicsTests). Limites : pas de rotation des corps, pas de broadphase (O(n²)), pas de capsules/meshes
- [x] Resources : AssetManager (chemins sécurisés, ressources manquantes)
- [x] Input : InputManager, ActionMap · Animation : pistes Vec3 + Animator
- [x] Renderer : chargement/validation SPIR-V (Shader)
- [x] ProjectGenerator + outil `zenigh_project_creator`
- [x] Tests automatisés (5 exécutables) — vérifiés avec g++ sous Linux
- [~] CI GitHub Actions et CMakePresets : écrits, jamais exécutés
- [~] Éditeur Qt 6 (fenêtre, panneaux, menus, thème sombre) : écrit, jamais compilé
- [ ] Initialisation Vulkan (instance, device, swapchain, viewport)
- [ ] Shaders GLSL : écrits, jamais compilés en SPIR-V
- [ ] Validation complète sous Visual Studio 2022

Critère de validation V0.1 : build Windows + tests verts + éditeur qui s'ouvre + fenêtre Vulkan initialisée.

## Modules présents mais NON implémentés
Audio, Scripting (Lua), Networking, VR, VoiceAssistant, CodeHelper, chargeurs de textures/modèles (interfaces seulement).

## V0.2 → V1.0 — Capacités visées

Les 30 catégories de capacités visées pour ZENIGH sont détaillées, point par point, dans
`docs/UNREAL_CAPACITES.md` (le numéro entre parenthèses renvoie à cette liste).
Ici, chaque catégorie est rangée dans une version. État réel : tout est [ ] sauf mention contraire.

### V0.2 — Rendu, matériaux, import, éditeur
- [ ] Rendu 3D temps réel sur Vulkan : éclairage, ombres, post-traitement, brouillard volumétrique, décals, transparence (3)
- [ ] Matériaux PBR, instances de matériaux, textures et streaming de textures (4)
- [ ] Import FBX, OBJ, glTF, USD et réimportation ; organisation et références des ressources (19) — `AssetManager` existe déjà (chemins sécurisés), chargeurs à écrire
- [ ] Modélisation de base : primitives, collisions, UV, importation depuis Blender/Maya/3ds Max (6)
- [~] Outils d'éditeur : viewport 3D, hiérarchie, panneau de détails, navigateur de contenu, console, journal (23) — viewport et hiérarchie présents, le reste à faire

### V0.3 — Gameplay, scripts, monde, physique, interface
- [ ] Briques de jeu : personnages et déplacements, inventaire, compétences, quêtes, dialogues, sauvegardes, points de contrôle, crafting (1) — `Scene` sait déjà sauvegarder/charger
- [ ] Programmation : script visuel, Lua, C++, variables, événements, fonctions, interfaces, minuteurs, composants personnalisés (2) — module `scripting` à implémenter
- [ ] Création de mondes : terrain (sculpture, peinture), végétation, eau, découpage et streaming de niveaux (5)
- [ ] Physique : rotation des corps, capsules et maillages de collision, broadphase, ragdoll, véhicules, destruction, tissus (10) — physique de base testée (voir V0.1)
- [ ] Interfaces et menus : HUD, menus, inventaires, barres de vie, mini-cartes, écrans de chargement, interfaces multilingues (13)

### V0.4 — Animation, effets, audio, cinématiques
- [ ] Animation : squelettes, morph targets, animation faciale, IK, retargeting, machines à états, montages, motion matching (7) — pistes `Vec3` et `Animator` présents
- [ ] Effets et particules GPU/CPU : pluie, neige, fumée, feu, étincelles, magie, débris (9)
- [ ] Eau, météo, ciel dynamique, cycle jour/nuit, vent, végétation animée (11)
- [ ] Audio : sons 3D, atténuation, réverbération, occlusion, musique dynamique, synchronisation avec l'animation (12) — module `audio` à implémenter
- [ ] Cinématiques : séquenceur, caméras multiples, rendu vidéo, enregistrement de prises (15)

### V0.5 — Intelligence artificielle et contenu procédural
- [ ] IA de jeu : contrôleurs, arbres de comportement, perception, navigation, objets intelligents, foules (8)
- [ ] Génération procédurale : forêts, routes, bâtiments, villes, rochers, végétation, répartition automatique (20)

### V0.6 — Multijoueur
- [ ] Réplication, RPC, serveurs dédiés et hébergés, sessions, équipes, prédiction réseau, services en ligne (14) — module `networking` à implémenter

### V0.7 — Performances, tests, automatisation
- [ ] Profilage CPU/GPU/mémoire/réseau, LOD, occlusion, chargement asynchrone, résolution dynamique (24)
- [ ] Débogage et qualité : points d'arrêt, tests automatisés et fonctionnels, journaux, validation des ressources (25) — 11 suites de tests existent déjà
- [ ] Assistant IA et automatisation de l'éditeur : API Python, gestion des ressources, génération assistée, intégration d'agents (28) — modules `ai/` présents, non implémentés

### V0.8 — Réalité virtuelle/augmentée et publication
- [ ] VR, AR, MR : OpenXR, contrôleurs, mains, téléportation, audio spatial, ancres (16) — module `vr` à implémenter
- [ ] Publication : Windows, Linux, macOS, Android, iOS, consoles (selon accès aux SDK), casques VR ; empaquetage et distribution (26)

### V1.0 — Extensions et domaines d'usage
- [ ] Système d'extensions : plugins officiels et tiers (27) — voir `plugins/README.md`
- [ ] Architecture et visualisation immobilière : visites virtuelles, configurateurs (17)
- [ ] Automobile et transport : configurateurs, simulation de conduite, tableaux de bord virtuels (18)
- [ ] Simulation et environnements scientifiques : jumeaux numériques, formation, simulation industrielle et robotique (21)
- [ ] Production virtuelle et cinéma : murs LED, caméras virtuelles, prévisualisation (22)
- [ ] Autres usages : musées virtuels, expositions, concerts, installations interactives, visualisation de données (29)
- [ ] Les 15 outils majeurs à maîtriser (30) : scripts, rendu, matériaux, particules, procédural, physique, séquenceur, rig d'animation, monde, interface, audio, profilage
