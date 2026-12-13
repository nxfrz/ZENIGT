# Architecture

`zenigh_engine` (bibliothèque statique) contient tous les modules de `engine/`. Les includes se font depuis `engine/` (`#include "ecs/World.h"`).
`zenigh_ai` dépend de `zenigh_engine`. L'éditeur (`editor/`) dépend du moteur et de Qt 6 ; le moteur ne dépend jamais de Qt.

## ECS
`EntityId` = indice + génération (un identifiant périmé reste invalide). `World` possède un `ComponentPool<T>` par type.
Stockage V0.1 : table de hachage (simple, non optimisé).

## Format de scène `.zscene` (version 1, texte, séparateur tabulation)
    ZENIGH_SCENE <TAB> 1 <TAB> <nom de scène>
    E <TAB> <nom> <TAB> px py pz <TAB> rx ry rz <TAB> sx sy sz     (une ligne par entité)
Un fichier invalide est rejeté en entier : la scène en mémoire reste inchangée.

## Sécurité des fichiers
`AssetManager` refuse les chemins absolus et ceux contenant `..`. `ProjectGenerator` n'accepte que des noms alphanumériques, `_`, `-` et espace.

## IA
`IAIProvider` est l'interface des fournisseurs interchangeables. Aucun fournisseur n'est fourni ; les clés API ne doivent jamais être versionnées.
