// Vérifie la géométrie du viewport hors navigateur.
//
// Ces calculs décident de la sélection au clic et du comportement des gizmos :
// une erreur ici ne se voit pas comme un bug, mais comme un objet qui se
// téléporte. On les teste donc isolément, sans WebGL ni DOM.
import { createRequire } from 'node:module';
import assert from 'node:assert';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const here = path.dirname(fileURLToPath(import.meta.url));
const require = createRequire(import.meta.url);
const M = require(path.join(here, '..', '..', 'tools', 'EditorWeb', 'web', 'viewmath.js'));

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

const near = (a, b, tol = 1e-4) => assert.ok(Math.abs(a - b) <= tol, `${a} ≠ ${b}`);

// --- transformations de base ------------------------------------------
test('trs identité ne déplace rien', () => {
  const m = M.trs(M.v3(0, 0, 0), M.v3(0, 0, 0), M.v3(1, 1, 1));
  const p = M.transformPoint(m, M.v3(1, 2, 3));
  near(p.x, 1); near(p.y, 2); near(p.z, 3);
});

test('trs applique translation et échelle', () => {
  const m = M.trs(M.v3(10, 0, 0), M.v3(0, 0, 0), M.v3(2, 2, 2));
  const p = M.transformPoint(m, M.v3(1, 0, 0));
  near(p.x, 12);
});

test('rotation Y de 90° envoie +X vers -Z (même convention que le moteur)', () => {
  const m = M.trs(M.v3(0, 0, 0), M.v3(0, 90, 0), M.v3(1, 1, 1));
  const p = M.transformPoint(m, M.v3(1, 0, 0));
  near(p.x, 0); near(p.z, -1);
});

test('inverse défait la transformation', () => {
  const m = M.trs(M.v3(3, -2, 5), M.v3(20, 35, -10), M.v3(2, 0.5, 1.5));
  const p = M.v3(0.3, -1.2, 0.7);
  const back = M.transformPoint(M.invert(m), M.transformPoint(m, p));
  near(back.x, p.x, 1e-3); near(back.y, p.y, 1e-3); near(back.z, p.z, 1e-3);
});

test('les normales restent perpendiculaires sous échelle non uniforme', () => {
  const m = M.trs(M.v3(0, 0, 0), M.v3(0, 0, 0), M.v3(4, 1, 1));
  const nm = M.normalMatrix(m);
  // surface inclinée à 45° : normale (1,1,0)/√2
  const s = Math.SQRT1_2;
  const apply3 = (m, v) => M.v3(
    m[0] * v.x + m[3] * v.y + m[6] * v.z,
    m[1] * v.x + m[4] * v.y + m[7] * v.z,
    m[2] * v.x + m[5] * v.y + m[8] * v.z
  );
  const n = apply3(nm, M.v3(s, s, 0));                       // normale (1,1,0)/√2
  const tangent = M.transformPoint(m, M.v3(s, -s, 0));        // tangente (1,-1,0)/√2
  near(M.dot(M.normalize(n), M.normalize(tangent)), 0, 1e-3);
});

// --- caméra ------------------------------------------------------------
test('le point visé se projette au centre de l’écran', () => {
  const target = M.v3(0, 0, 0);
  const eye = M.orbitEye(target, 45, 30, 10);
  const view = M.lookAt(eye, target, M.v3(0, 1, 0));
  const proj = M.perspective(60, 16 / 9, 0.1, 500);
  const vp = M.multiply(proj, view);
  const screen = M.projectToScreen(vp, target, 1600, 900);
  near(screen.x, 800, 1); near(screen.y, 450, 1);
});

test('un point au-dessus de la cible se projette plus haut', () => {
  const eye = M.orbitEye(M.v3(0, 0, 0), 0, 0, 10);
  const vp = M.multiply(M.perspective(60, 1, 0.1, 500), M.lookAt(eye, M.v3(0, 0, 0), M.v3(0, 1, 0)));
  const below = M.projectToScreen(vp, M.v3(0, -1, 0), 800, 800);
  const above = M.projectToScreen(vp, M.v3(0, 1, 0), 800, 800);
  assert.ok(above.y < below.y, 'Y écran doit croître vers le bas');
});

test('le rayon du centre de l’écran suit l’axe de visée', () => {
  const eye = M.orbitEye(M.v3(0, 0, 0), 30, 20, 12);
  const view = M.lookAt(eye, M.v3(0, 0, 0), M.v3(0, 1, 0));
  const proj = M.perspective(60, 1, 0.1, 500);
  const inv = M.invert(M.multiply(proj, view));
  const ray = M.rayFromScreen(inv, 400, 400, 800, 800);
  const forward = M.normalize(M.sub(M.v3(0, 0, 0), eye));
  near(M.dot(ray.dir, forward), 1, 1e-3);
});

// --- sélection ---------------------------------------------------------
test('rayAabb touche une boîte devant et rate derrière', () => {
  const hit = M.rayAabb(M.v3(0, 0, 10), M.v3(0, 0, -1), M.v3(-1, -1, -1), M.v3(1, 1, 1));
  assert.ok(hit !== null && hit > 0, 'la boîte doit être touchée');
  const miss = M.rayAabb(M.v3(0, 0, 10), M.v3(0, 0, 1), M.v3(-1, -1, -1), M.v3(1, 1, 1));
  assert.strictEqual(miss, null);
});

test('rayAabb d’une entité mise à l’échelle suit son volume', () => {
  const small = M.entityAabb({ position: M.v3(0, 1, 0), scale: M.v3(1, 1, 1), mesh: { primitive: 0 } });
  const big = M.entityAabb({ position: M.v3(0, 1, 0), scale: M.v3(4, 4, 4), mesh: { primitive: 0 } });
  near(small.max.x, 0.5); near(big.max.x, 2);
});

// --- gizmos ------------------------------------------------------------
test('le glissement sur un axe ignore les mouvements latéraux', () => {
  // axe X partant de l'origine ; rayon qui vient de dessus et touche x = 2.5
  const t = M.closestPointOnAxis(
    M.v3(0, 0, 0), M.v3(1, 0, 0),
    M.v3(2.5, 5, 0), M.v3(0, -1, 0)
  );
  near(t, 2.5);
});

test('le glissement latéral ne fait pas dériver l’objet', () => {
  // même axe, rayon décalé en Z : la projection sur X doit rester identique
  const a = M.closestPointOnAxis(M.v3(0, 0, 0), M.v3(1, 0, 0), M.v3(2.5, 5, 0), M.v3(0, -1, 0));
  const b = M.closestPointOnAxis(M.v3(0, 0, 0), M.v3(1, 0, 0), M.v3(2.5, 5, 3), M.v3(0, -1, 0));
  near(a, b);
});

test('distance point/segment désigne le bon axe', () => {
  // même point, deux axes : l'axe X est à 2 px, l'axe Y à 100 px
  const onX = M.pointSegmentDistance(100, 2, 0, 0, 200, 0);
  const onY = M.pointSegmentDistance(100, 2, 0, 0, 0, 200);
  assert.ok(onX.distance < onY.distance);
  near(onX.distance, 2);
});

test('angleAroundAxis parcourt bien 360°', () => {
  const center = M.v3(0, 0, 0);
  const axis = M.v3(0, 1, 0);
  const view = M.v3(0, 0, -1);
  const total = M.angleAroundAxis(center, axis, M.v3(1, 0, 0), view) -
                M.angleAroundAxis(center, axis, M.v3(1, 0, 0), view);
  near(total, 0);
});

if (failures) {
  console.error(`\nViewMath : ${failures} échec(s)`);
  process.exit(1);
}
console.log('\nViewMath : OK');
