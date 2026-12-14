// Mathématique du viewport : matrices, caméra orbitale, sélection au rayon et
// manipulation des gizmos.
//
// Ce fichier ne touche ni au DOM ni à WebGL : il est donc testable directement
// en Node (tests/web/viewmath.test.mjs). C'est volontaire — la géométrie d'un
// gizmo est facile à casser sans qu'on le voie, et une erreur de projection se
// traduit par « le cube part dans le décor » plutôt que par un message clair.
(function (root, factory) {
  if (typeof module === 'object' && module.exports) module.exports = factory();
  else root.ViewMath = factory();
})(typeof self !== 'undefined' ? self : this, function () {
  'use strict';

  const DEG = Math.PI / 180;

  // --- vecteurs ---------------------------------------------------------
  const v3 = (x = 0, y = 0, z = 0) => ({ x, y, z });
  const add = (a, b) => v3(a.x + b.x, a.y + b.y, a.z + b.z);
  const sub = (a, b) => v3(a.x - b.x, a.y - b.y, a.z - b.z);
  const mul = (a, s) => v3(a.x * s, a.y * s, a.z * s);
  const dot = (a, b) => a.x * b.x + a.y * b.y + a.z * b.z;
  const cross = (a, b) => v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
  const length = (a) => Math.sqrt(dot(a, a));
  const normalize = (a) => {
    const l = length(a);
    return l > 1e-9 ? mul(a, 1 / l) : v3(0, 0, 0);
  };

  // --- matrices 4x4, colonne majeure (même convention que WebGL) ---------
  const identity = () => new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]);

  function multiply(a, b) {
    const out = new Float32Array(16);
    for (let c = 0; c < 4; ++c) {
      for (let r = 0; r < 4; ++r) {
        let sum = 0;
        for (let k = 0; k < 4; ++k) sum += a[k * 4 + r] * b[c * 4 + k];
        out[c * 4 + r] = sum;
      }
    }
    return out;
  }

  // Rz * Ry * Rx, comme le moteur (Transform.h) : les angles sont en degrés.
  function trs(position, rotationDeg, scale) {
    const rx = rotationDeg.x * DEG, ry = rotationDeg.y * DEG, rz = rotationDeg.z * DEG;
    const cx = Math.cos(rx), sx = Math.sin(rx);
    const cy = Math.cos(ry), sy = Math.sin(ry);
    const cz = Math.cos(rz), sz = Math.sin(rz);
    // Rz*Ry*Rx
    const m00 = cz * cy;
    const m01 = cz * sy * sx - sz * cx;
    const m02 = cz * sy * cx + sz * sx;
    const m10 = sz * cy;
    const m11 = sz * sy * sx + cz * cx;
    const m12 = sz * sy * cx - cz * sx;
    const m20 = -sy;
    const m21 = cy * sx;
    const m22 = cy * cx;
    const m = new Float32Array(16);
    m[0] = m00 * scale.x; m[1] = m10 * scale.x; m[2] = m20 * scale.x; m[3] = 0;
    m[4] = m01 * scale.y; m[5] = m11 * scale.y; m[6] = m21 * scale.y; m[7] = 0;
    m[8] = m02 * scale.z; m[9] = m12 * scale.z; m[10] = m22 * scale.z; m[11] = 0;
    m[12] = position.x; m[13] = position.y; m[14] = position.z; m[15] = 1;
    return m;
  }

  function perspective(fovY, aspect, near, far) {
    const f = 1 / Math.tan((fovY * DEG) / 2);
    const m = new Float32Array(16);
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (far + near) / (near - far);
    m[11] = -1;
    m[14] = (2 * far * near) / (near - far);
    return m;
  }

  // Projection orthographique, utilisée pour la carte d'ombres du soleil.
  function ortho(l, r, b, t, n, f) {
    const m = identity();
    m[0] = 2 / (r - l);
    m[5] = 2 / (t - b);
    m[10] = -2 / (f - n);
    m[12] = -(r + l) / (r - l);
    m[13] = -(t + b) / (t - b);
    m[14] = -(f + n) / (f - n);
    return m;
  }

  function lookAt(eye, target, up) {
    const z = normalize(sub(eye, target));
    const x = normalize(cross(up, z));
    const y = cross(z, x);
    const m = identity();
    m[0] = x.x; m[1] = y.x; m[2] = z.x; m[3] = 0;
    m[4] = x.y; m[5] = y.y; m[6] = z.y; m[7] = 0;
    m[8] = x.z; m[9] = y.z; m[10] = z.z; m[11] = 0;
    m[12] = -dot(x, eye); m[13] = -dot(y, eye); m[14] = -dot(z, eye); m[15] = 1;
    return m;
  }

  function invert(m) {
    const inv = new Float32Array(16);
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] +
             m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] -
             m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] +
             m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] -
              m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] -
             m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] +
             m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] -
             m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] +
              m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] +
             m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] -
             m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] +
              m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] -
              m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
             m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
             m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] -
              m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] +
              m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    let det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (Math.abs(det) < 1e-12) return identity();
    det = 1 / det;
    for (let i = 0; i < 16; ++i) inv[i] *= det;
    return inv;
  }

  function transformPoint(m, p) {
    const x = m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12];
    const y = m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13];
    const z = m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14];
    const w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
    const iw = Math.abs(w) < 1e-9 ? 1 : 1 / w;
    return v3(x * iw, y * iw, z * iw);
  }

  // Inverse-transposée de la partie 3x3 : indispensable pour que les normales
  // restent perpendiculaires à une surface mise à l'échelle (sinon l'éclairage
  // s'écrase sur les objets étirés).
  function normalMatrix(m) {
    const a = m[0], b = m[1], c = m[2];
    const d = m[4], e = m[5], f = m[6];
    const g = m[8], h = m[9], i = m[10];
    const A = e * i - f * h, B = f * g - d * i, C = d * h - e * g;
    let det = a * A + b * B + c * C;
    if (Math.abs(det) < 1e-12) det = 1;
    const id = 1 / det;
    // (M^-1)^T pour la partie 3x3, en colonne majeure.
    return new Float32Array([
      A * id, B * id, C * id,
      (c * h - b * i) * id, (a * i - c * g) * id, (b * g - a * h) * id,
      (b * f - c * e) * id, (c * d - a * f) * id, (a * e - b * d) * id,
    ]);
  }

  // --- caméra orbitale --------------------------------------------------
  // yaw autour de Y, pitch autour de X, distance = recul. C'est le
  // comportement attendu quand on tourne autour d'un objet (bouton droit).
  function orbitEye(target, yawDeg, pitchDeg, distance) {
    const yaw = yawDeg * DEG, pitch = pitchDeg * DEG;
    const cp = Math.cos(pitch);
    return v3(
      target.x + distance * cp * Math.sin(yaw),
      target.y + distance * Math.sin(pitch),
      target.z + distance * cp * Math.cos(yaw)
    );
  }

  // --- écran vers scène -------------------------------------------------
  // projette un point du monde à l'écran ; renvoie aussi la profondeur NDC
  // (utile pour trier les gizmos devant/derrière la caméra).
  function projectToScreen(viewProj, p, width, height) {
    const clip = transformPoint(viewProj, p);
    // transformPoint a déjà divisé par w : on récupère le w pour le signe.
    const x = ((clip.x + 1) / 2) * width;
    const y = ((1 - clip.y) / 2) * height;
    return { x, y, depth: clip.z, visible: clip.z > -1 && clip.z < 1 };
  }

  function rayFromScreen(invViewProj, x, y, width, height) {
    const nx = (x / width) * 2 - 1;
    const ny = 1 - (y / height) * 2;
    const near = transformPoint(invViewProj, v3(nx, ny, -1));
    const far = transformPoint(invViewProj, v3(nx, ny, 1));
    return { origin: near, dir: normalize(sub(far, near)) };
  }

  // Distance d'un point à un segment : sert à savoir quel axe du gizmo est
  // visé, sans avoir à faire un rendu de picking.
  function pointSegmentDistance(px, py, ax, ay, bx, by) {
    const dx = bx - ax, dy = by - ay;
    const l2 = dx * dx + dy * dy;
    let t = l2 > 1e-9 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
    t = Math.max(0, Math.min(1, t));
    const cx = ax + t * dx, cy = ay + t * dy;
    return { distance: Math.hypot(px - cx, py - cy), t };
  }

  // Intersection rayon / boîte alignée sur les axes (en espace monde).
  function rayAabb(origin, dir, min, max) {
    let tmin = -Infinity, tmax = Infinity;
    const o = [origin.x, origin.y, origin.z];
    const d = [dir.x, dir.y, dir.z];
    const lo = [min.x, min.y, min.z];
    const hi = [max.x, max.y, max.z];
    for (let i = 0; i < 3; ++i) {
      if (Math.abs(d[i]) < 1e-9) {
        if (o[i] < lo[i] || o[i] > hi[i]) return null;
      } else {
        const t1 = (lo[i] - o[i]) / d[i];
        const t2 = (hi[i] - o[i]) / d[i];
        tmin = Math.max(tmin, Math.min(t1, t2));
        tmax = Math.min(tmax, Math.max(t1, t2));
        if (tmin > tmax) return null;
      }
    }
    return tmax < 0 ? null : Math.max(tmin, 0);
  }

  // Point où deux droites (axe du gizmo / rayon de la souris) sont les plus
  // proches : c'est ce qui permet de faire glisser un objet le long d'un axe
  // sans qu'il « dérive » quand on bouge la souris perpendiculairement.
  function closestPointOnAxis(axisOrigin, axisDir, rayOrigin, rayDir) {
    const w0 = sub(axisOrigin, rayOrigin);
    const a = dot(axisDir, axisDir);
    const b = dot(axisDir, rayDir);
    const c = dot(rayDir, rayDir);
    const d = dot(axisDir, w0);
    const e = dot(rayDir, w0);
    const denom = a * c - b * b;
    if (Math.abs(denom) < 1e-9) return 0;       // axe parallèle au regard
    return (b * e - c * d) / denom;
  }

  // Angle (en degrés) d'un point autour d'un axe, dans le plan perpendiculaire
  // à la caméra : sert à faire tourner un objet en cercle à la souris.
  function angleAroundAxis(center, axis, point, viewDir) {
    // Base du plan : u perpendiculaire à l'axe, v = axe x u.
    let u = cross(axis, viewDir);
    if (length(u) < 1e-6) u = cross(axis, v3(0, 1, 0));
    u = normalize(u);
    const v = normalize(cross(axis, u));
    const d = sub(point, center);
    return Math.atan2(dot(d, v), dot(d, u)) / DEG;
  }

  // Boîte englobante (demi-tailles) d'une primitive dans son espace local.
  const PRIMITIVE_BOUNDS = [
    v3(0.5, 0.5, 0.5),   // cube
    v3(0.5, 0.5, 0.5),   // sphère (rayon 0.5)
    v3(0.5, 0.02, 0.5),  // plan
    v3(0.5, 0.5, 0.5),   // cylindre
    v3(0.5, 0.5, 0.5),   // cône
  ];

  function entityAabb(entity) {
    const base = PRIMITIVE_BOUNDS[entity.mesh ? entity.mesh.primitive : 0] || PRIMITIVE_BOUNDS[0];
    const s = entity.scale || v3(1, 1, 1);
    const p = entity.position || v3(0, 0, 0);
    const half = v3(Math.abs(base.x * s.x), Math.abs(base.y * s.y), Math.abs(base.z * s.z));
    return {
      min: v3(p.x - half.x, p.y - half.y, p.z - half.z),
      max: v3(p.x + half.x, p.y + half.y, p.z + half.z),
    };
  }

  return {
    DEG,
    v3, add, sub, mul, dot, cross, length, normalize,
    identity, multiply, trs, perspective, ortho, lookAt, invert, transformPoint, normalMatrix,
    orbitEye, projectToScreen, rayFromScreen, pointSegmentDistance, rayAabb,
    closestPointOnAxis, angleAroundAxis, entityAabb, PRIMITIVE_BOUNDS,
  };
});
