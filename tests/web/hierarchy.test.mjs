// Vérifie la construction de la hiérarchie sans navigateur.
//
// C'est le bug qui a vidé l'éditeur : l'entité « Camera » portait
// l'identifiant 0, qui servait aussi de clé « racine ». L'arbre se appelait
// lui-même sans fin, la pile débordait, et plus rien ne s'affichait (ni objets,
// ni sélection, ni images par seconde). Ces tests figent le comportement :
// tous les objets, une fois chacun, jamais de boucle.
import { createRequire } from 'node:module';
import assert from 'node:assert';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const here = path.dirname(fileURLToPath(import.meta.url));
const require = createRequire(import.meta.url);
const H = require(path.join(here, '..', '..', 'tools', 'EditorWeb', 'web', 'hierarchy.js'));

let failures = 0;
function test(name, fn) {
  try {
    fn();
    console.log(`  ok   ${name}`);
  } catch (err) {
    failures++;
    console.log(`  FAIL ${name}\n       ${err.message}`);
  }
}

const scene = () => ([
  { id: 1, name: 'Camera', parent: 0, camera: {} },
  { id: 2, name: 'Soleil', parent: 0, light: { type: 0 } },
  { id: 3, name: 'Sol', parent: 0, mesh: { primitive: 'plan' } },
  { id: 4, name: 'Cube', parent: 3, mesh: { primitive: 'cube' } },
]);

test('tous les objets apparaissent, une seule fois', () => {
  const rows = H.buildHierarchy(scene());
  assert.strictEqual(rows.length, 4);
  assert.deepStrictEqual(rows.map((r) => r.entity.name).sort(), ['Camera', 'Cube', 'Sol', 'Soleil']);
  assert.strictEqual(new Set(rows.map((r) => r.entity.id)).size, 4);
});

test('les enfants sont sous leur parent', () => {
  const rows = H.buildHierarchy(scene());
  const cube = rows.find((r) => r.entity.name === 'Cube');
  const ground = rows.find((r) => r.entity.name === 'Sol');
  assert.strictEqual(cube.depth, ground.depth + 1);
});

test('une entité ne boucle pas sur elle-même', () => {
  const rows = H.buildHierarchy([
    { id: 1, name: 'Camera', parent: 1, camera: {} },
    { id: 2, name: 'Cube', parent: 0, mesh: {} },
  ]);
  assert.strictEqual(rows.length, 2);
  assert.strictEqual(rows[0].entity.name, 'Camera');
  assert.strictEqual(rows[0].depth, 0);
  assert.strictEqual(rows[0].note, 'cycle');
});

test('deux entités qui se parent mutuellement ne bouclent pas', () => {
  const rows = H.buildHierarchy([
    { id: 1, name: 'A', parent: 2 },
    { id: 2, name: 'B', parent: 1 },
    { id: 3, name: 'C', parent: 0 },
  ]);
  assert.strictEqual(rows.length, 3);
  assert.strictEqual(new Set(rows.map((r) => r.entity.id)).size, 3);
  assert.ok(rows.some((r) => r.note === 'cycle'), 'le lien cassé doit être signalé');
});

test('un parent supprimé laisse l’objet à la racine, signalé', () => {
  const rows = H.buildHierarchy([{ id: 7, name: 'Cube', parent: 42, mesh: {} }]);
  assert.strictEqual(rows.length, 1);
  assert.strictEqual(rows[0].depth, 0);
  assert.strictEqual(rows[0].note, 'orphelin');
});

test('identifiant 0 (ancienne scène) : rien ne boucle', () => {
  const rows = H.buildHierarchy([
    { id: 0, name: 'Camera', parent: 0, camera: {} },
    { id: 1, name: 'Cube', parent: 0, mesh: {} },
  ]);
  assert.strictEqual(rows.length, 2);
  assert.ok(rows.every((r) => r.depth === 0));
});

test('chaîne très profonde : bornée, sans débordement', () => {
  const chain = [];
  for (let i = 1; i <= 500; i++) chain.push({ id: i, name: `E${i}`, parent: i - 1 });
  const rows = H.buildHierarchy(chain);
  assert.strictEqual(rows.length, 500, 'aucun objet perdu');
  assert.ok(rows.every((r) => r.depth <= H.MAX_DEPTH));
});

test('données inutilisables : liste vide plutôt qu’exception', () => {
  assert.deepStrictEqual(H.buildHierarchy(undefined), []);
  assert.deepStrictEqual(H.buildHierarchy([]), []);
  const rows = H.buildHierarchy([null, { name: 'sans id' }, { id: 2, name: 'Cube', parent: 0 }]);
  assert.strictEqual(rows.length, 1);
});

test('chaque type a son icône', () => {
  assert.strictEqual(H.entityIcon({ camera: {} }).glyph, '🎥');
  assert.strictEqual(H.entityIcon({ light: { type: 0 } }).glyph, '☀');
  assert.strictEqual(H.entityIcon({ light: { type: 1 } }).glyph, '💡');
  assert.strictEqual(H.entityIcon({ mesh: {} }).glyph, '▣');
  assert.strictEqual(H.entityIcon({ body: {} }).glyph, '⬢');
  assert.strictEqual(H.entityIcon({}).glyph, '◇');
});

test('les étiquettes résument les composants', () => {
  const tags = H.entityTags({ mesh: { primitive: 'cube' }, body: {}, script: 'x' });
  assert.deepStrictEqual(tags, ['cube', 'phys', 'script']);
  // Le moteur envoie la primitive sous forme d'entier.
  assert.deepStrictEqual(H.entityTags({ mesh: { primitive: 2 } }), ['plan']);
  assert.deepStrictEqual(H.entityTags({ mesh: {} }), ['mesh']);
  assert.deepStrictEqual(H.entityTags(null), []);
});

if (failures) {
  console.error(`\nHiérarchie : ${failures} échec(s)`);
  process.exit(1);
}
console.log('\nHiérarchie : OK');
