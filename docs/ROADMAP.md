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

## V0.2 → V1.0
Voir le plan de développement de la spécification maître (rendu 2D, scènes/collisions, rendu 3D, matériaux, physique/anim/script, IA/voix, multijoueur, VR/export).
