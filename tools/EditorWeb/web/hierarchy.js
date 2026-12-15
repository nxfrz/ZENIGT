// Construction de l'arbre de la scène, isolée de l'interface pour être testable
// sans navigateur (voir tests/web/hierarchy.test.mjs).
//
// Une scène peut être incohérente : parent supprimé, fichier écrit par une
// ancienne version, lien qui boucle. L'affichage doit rester complet et
// lisible — tous les objets visibles, une seule fois chacun — et jamais boucler
// (un arbre cyclique faisait déborder la pile et vidait tout l'éditeur).
(function (root, factory) {
  if (typeof module === 'object' && module.exports) module.exports = factory();
  else root.ZenighHierarchy = factory();
})(typeof self !== 'undefined' ? self : this, function () {
  'use strict';

  // Construction de l'arbre de la scène, isolée de l'interface pour être testable
  // sans navigateur (voir tests/web/hierarchy.test.mjs).
  //
  // Une scène peut être incohérente : parent supprimé, fichier écrit par une
  // ancienne version, lien qui boucle. L'affichage doit rester complet et
  // lisible — tous les objets visibles, une seule fois chacun — et jamais boucler
  // (un arbre cyclique faisait déborder la pile et vidait tout l'éditeur).

  const ROOT = 0;
  const MAX_DEPTH = 64;

  // Noms des primitives du moteur (engine/scene/Component.h) : le JSON envoie
  // un entier, la hiérarchie doit rester lisible.
  const PRIMITIVES = ['cube', 'sphère', 'plan', 'cylindre', 'cône'];

  function primitiveName(value) {
    if (typeof value === 'string' && value.length > 0) return value;
    if (Number.isInteger(value) && PRIMITIVES[value]) return PRIMITIVES[value];
    return 'mesh';
  }

  // Icône et intitulé du type principal d'une entité.
  function entityIcon(entity) {
    if (!entity) return { glyph: '◇', label: 'objet' };
    if (entity.camera) return { glyph: '🎥', label: 'caméra' };
    if (entity.light) {
      return entity.light.type === 1
        ? { glyph: '💡', label: 'lumière point' }
        : { glyph: '☀', label: 'lumière directionnelle' };
    }
    if (entity.mesh) return { glyph: '▣', label: 'maillage' };
    if (entity.body) return { glyph: '⬢', label: 'corps physique' };
    return { glyph: '◇', label: 'entité vide' };
  }

  // Étiquettes courtes affichées à droite du nom (composants notables).
  function entityTags(entity) {
    if (!entity) return [];
    const tags = [];
    if (entity.mesh) tags.push(primitiveName(entity.mesh.primitive));
    if (entity.camera) tags.push('cam');
    if (entity.light) tags.push(entity.light.type === 1 ? 'point' : 'soleil');
    if (entity.body) tags.push('phys');
    if (entity.script) tags.push('script');
    return tags;
  }

  // Liste aplatie dans l'ordre d'affichage : { entity, depth, note }.
  // `note` vaut 'orphelin' quand le parent n'existe plus, 'cycle' quand le lien
  // de parenté revient sur lui-même.
  function buildHierarchy(entities) {
    const all = Array.isArray(entities) ? entities.filter((e) => e && Number.isFinite(e.id)) : [];
    const byId = new Map();
    for (const entity of all) if (!byId.has(entity.id)) byId.set(entity.id, entity);

    const children = new Map();
    const notes = new Map();
    for (const entity of all) {
      const parent = Number.isFinite(entity.parent) ? entity.parent : ROOT;
      if (parent === ROOT) continue;
      if (parent === entity.id) {
        // Une entité ne peut pas être son propre parent : elle repasse à la racine.
        notes.set(entity.id, 'cycle');
        continue;
      }
      if (!byId.has(parent)) {
        notes.set(entity.id, 'orphelin');
        continue;
      }
      if (!children.has(parent)) children.set(parent, []);
      children.get(parent).push(entity);
    }

    const rows = [];
    const seen = new Set();

    const walk = (entity, depth, ancestors) => {
      if (seen.has(entity.id) || depth > MAX_DEPTH) return;   // déjà montré, ou trop profond
      seen.add(entity.id);
      const row = { entity, depth, note: notes.get(entity.id) || null };
      rows.push(row);
      ancestors.add(entity.id);
      for (const child of children.get(entity.id) || []) {
        if (ancestors.has(child.id)) {          // le lien remonte : on le coupe
          notes.set(child.id, 'cycle');
          // Le signalement va sur la ligne affichée : c'est elle qui porte le
          // lien fautif, et l'utilisateur doit pouvoir le repérer.
          row.note = row.note || 'cycle';
          continue;
        }
        walk(child, depth + 1, ancestors);
      }
      ancestors.delete(entity.id);
    };

    // Racines : entités sans parent valide, dans l'ordre de la scène.
    for (const entity of all) {
      const parent = Number.isFinite(entity.parent) ? entity.parent : ROOT;
      const isRoot = parent === ROOT || parent === entity.id || !byId.has(parent);
      if (isRoot) walk(entity, 0, new Set());
    }
    // Filet de sécurité : ce qui n'a pas encore été montré (cycle entre plusieurs
    // entités, profondeur anormale) apparaît quand même, à la racine.
    for (const entity of all) if (!seen.has(entity.id)) walk(entity, 0, new Set());

    return rows;
  }

  return { ROOT, MAX_DEPTH, primitiveName, entityIcon, entityTags, buildHierarchy };
});
