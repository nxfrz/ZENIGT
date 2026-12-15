// Interface de l'éditeur : hiérarchie, inspecteur par composants, viewport GPU,
// historique et scripts.
//
// Principe : le moteur C++ est la seule source de vérité. Ce fichier envoie des
// intentions (déplacer, changer une couleur, ajouter un collider) et redessine
// ce que le moteur renvoie. Aucun état de scène n'est inventé côté navigateur,
// sinon l'éditeur et le jeu finiraient par diverger.
'use strict';

const $ = (id) => document.getElementById(id);
// Arbre de la scène : fonctions pures, testées dans tests/web/hierarchy.test.mjs.
const { buildHierarchy, entityIcon, entityTags } = window.ZenighHierarchy;

async function api(path, body) {
  const options = body === undefined
    ? { method: 'GET' }
    : { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) };
  const response = await fetch(path, options);
  const text = await response.text();
  let data;
  try { data = JSON.parse(text); } catch { data = { error: text }; }
  if (!response.ok) throw new Error(data.error || `HTTP ${response.status}`);
  return data;
}

const state = {
  scene: null,
  selected: 0,
  tool: 'select',
  playing: false,
  project: null,
  history: { undo: 0, redo: 0 },
  useWebGL: true,
  snap: false,
  fps: 0,
};

let viewport = null;
let playTimer = null;
let pendingTransform = null;
let transformTimer = null;

// ------------------------------------------------------------------ journal
function log(message, kind) {
  const line = document.createElement('div');
  line.className = 'log-line' + (kind ? ' ' + kind : '');
  const stamp = new Date().toLocaleTimeString('fr-FR', { hour12: false });
  line.textContent = `[${stamp}] ${message}`;
  for (const id of ['console-out', 'console-out-2']) {
    const out = $(id);
    if (!out) continue;
    out.appendChild(line.cloneNode(true));
    out.scrollTop = out.scrollHeight;
  }
}

const entities = () => (state.scene ? state.scene.entities : []);
const selectedEntity = () => entities().find((e) => e.id === state.selected) || null;

// ------------------------------------------------------------------ scène
function applyScene(data, options = {}) {
  state.scene = data;
  state.history = data.history || { undo: 0, redo: 0 };
  if (data.project) {
    state.project = data.project;
    $('project-title').textContent = data.project.name || '—';
    $('st-project').textContent = 'projet ' + (data.project.name || '—');
    document.title = `ZENIGH — ${data.project.name || 'Éditeur'}`;
  }
  if (state.selected && !entities().some((e) => e.id === state.selected)) {
    state.selected = 0;
  }
  if (!state.selected && options.autoselect !== false) {
    const first = entities().find((e) => e.mesh) || entities()[0];
    if (first) state.selected = first.id;
  }
  renderAll();
}

async function refreshScene(options) {
  applyScene(await api('/api/scene'), options);
}

// ------------------------------------------------------------------ hiérarchie
function renderHierarchy() {
  const list = $('entity-list');
  list.innerHTML = '';
  const rows = buildHierarchy(entities());

  for (const { entity, depth, note } of rows) {
    const li = document.createElement('li');
    li.className = 'entity-row' + (entity.id === state.selected ? ' selected' : '');
    li.dataset.id = entity.id;
    li.draggable = true;
    li.style.paddingLeft = `${6 + Math.min(depth, 12) * 14}px`;
    li.style.display = 'flex';
    li.style.alignItems = 'center';
    li.style.gap = '6px';
    const icon = entityIcon(entity);
    li.title = `${entity.name} — ${icon.label}` + (note ? ` (${note})` : '');

    const glyph = document.createElement('span');
    glyph.className = 'entity-icon';
    glyph.textContent = icon.glyph;
    if (note) {
      // Un lien de parenté cassé ne doit pas passer inaperçu.
      glyph.textContent = '⚠';
      glyph.title = note === 'cycle'
        ? 'lien de parenté circulaire : remis à la racine'
        : 'parent introuvable : remis à la racine';
    }
    li.appendChild(glyph);

    const name = document.createElement('span');
    name.className = 'entity-name';
    name.textContent = entity.name;
    li.appendChild(name);

    const marks = document.createElement('span');
    marks.className = 'entity-marks';
    marks.textContent = entityTags(entity).join(' · ');
    li.appendChild(marks);

    // Un clic sélectionne ET arme la manipulation : l'objet est aussitôt
    // déplaçable à la souris dans la vue 3D, sans aller chercher un outil.
    li.addEventListener('click', () => {
      select(entity.id);
      if (state.tool === 'select') setTool('move');
    });
    li.addEventListener('dblclick', () => { if (viewport) viewport.focus(entity.id); });
    li.addEventListener('dragstart', (ev) => {
      ev.dataTransfer.setData('text/plain', String(entity.id));
      ev.dataTransfer.effectAllowed = 'move';
    });
    li.addEventListener('dragover', (ev) => { ev.preventDefault(); li.classList.add('drop-target'); });
    li.addEventListener('dragleave', () => li.classList.remove('drop-target'));
    li.addEventListener('drop', async (ev) => {
      ev.preventDefault();
      li.classList.remove('drop-target');
      const dragged = Number(ev.dataTransfer.getData('text/plain'));
      if (!dragged || dragged === entity.id) return;
      try {
        // Déposer sur une ligne = devenir son enfant ; sur le fond = racine.
        applyScene(await api('/api/entity/parent', { id: dragged, parent: entity.id }));
        log(`« ${name.textContent} » devient parent`);
      } catch (err) { log('hiérarchie : ' + err.message, 'error'); }
    });

    list.appendChild(li);
  }

  if (rows.length === 0) {
    const li = document.createElement('li');
    li.className = 'empty';
    li.textContent = 'Scène vide : créez une entité.';
    list.appendChild(li);
  }
  // (les écouteurs de dépôt sur le fond de liste sont branchés une seule fois
  // dans boot() : les ajouter à chaque rendu les empilerait)
}

function select(id) {
  state.selected = id;
  if (viewport) viewport.setSelected(id);
  renderHierarchy();
  renderInspector();
  renderStatus();
  updateScriptTarget();
}

// ------------------------------------------------------------------ inspecteur
function field(label, input) {
  const wrap = document.createElement('label');
  wrap.className = 'field';
  const span = document.createElement('span');
  span.textContent = label;
  wrap.appendChild(span);
  wrap.appendChild(input);
  return wrap;
}

function numberInput(value, onCommit, step = 0.1) {
  const input = document.createElement('input');
  input.type = 'number';
  input.step = String(step);
  const numeric = Number.isFinite(Number(value)) ? Number(value) : 0;
  input.value = Number(numeric.toFixed(4));
  input.addEventListener('change', () => {
    const v = Number(input.value);
    if (Number.isFinite(v)) onCommit(v);
  });
  return input;
}

function vec3Row(label, values, onCommit) {
  const row = document.createElement('div');
  row.className = 'vector';
  const title = document.createElement('label');
  title.textContent = label;
  row.appendChild(title);
  const box = document.createElement('div');
  box.className = 'vec3';
  const inputs = [];
  ['x', 'y', 'z'].forEach((axis, i) => {
    const ax = document.createElement('span');
    ax.className = 'ax ' + axis;
    ax.textContent = axis.toUpperCase();
    box.appendChild(ax);
    const input = numberInput(values[i], (v) => {
      const next = inputs.map((el) => Number(el.value));
      next[i] = v;
      onCommit(next);
    });
    inputs.push(input);
    box.appendChild(input);
  });
  row.appendChild(box);
  return row;
}

function colorRow(label, rgb, onCommit) {
  const row = document.createElement('div');
  row.className = 'vector';
  const title = document.createElement('label');
  title.textContent = label;
  row.appendChild(title);
  const box = document.createElement('div');
  box.className = 'vec3 single';
  const picker = document.createElement('input');
  picker.type = 'color';
  const toHex = (c) => Math.round(Math.max(0, Math.min(1, c)) * 255).toString(16).padStart(2, '0');
  picker.value = '#' + toHex(rgb[0]) + toHex(rgb[1]) + toHex(rgb[2]);
  picker.addEventListener('input', () => {
    const hex = picker.value;
    onCommit([
      parseInt(hex.slice(1, 3), 16) / 255,
      parseInt(hex.slice(3, 5), 16) / 255,
      parseInt(hex.slice(5, 7), 16) / 255,
    ]);
  });
  box.appendChild(picker);
  row.appendChild(box);
  return row;
}

function sliderRow(label, value, onCommit, min = 0, max = 1) {
  const row = document.createElement('div');
  row.className = 'vector';
  const title = document.createElement('label');
  title.textContent = label;
  row.appendChild(title);
  const box = document.createElement('div');
  box.className = 'range-box';
  const range = document.createElement('input');
  range.type = 'range';
  range.min = String(min);
  range.max = String(max);
  range.step = '0.01';
  range.value = String(value);
  const out = document.createElement('span');
  out.className = 'range-value';
  out.textContent = Number(value).toFixed(2);
  range.addEventListener('input', () => {
    out.textContent = Number(range.value).toFixed(2);
    onCommit(Number(range.value));
  });
  box.appendChild(range);
  box.appendChild(out);
  row.appendChild(box);
  return row;
}

function selectRow(label, value, options, onCommit) {
  const select = document.createElement('select');
  for (const [val, text] of options) {
    const option = document.createElement('option');
    option.value = String(val);
    option.textContent = text;
    if (String(val) === String(value)) option.selected = true;
    select.appendChild(option);
  }
  select.addEventListener('change', () => onCommit(select.value));
  return field(label, select);
}

function checkRow(label, checked, onCommit) {
  const wrap = document.createElement('label');
  wrap.className = 'toggle-row';
  const input = document.createElement('input');
  input.type = 'checkbox';
  input.checked = !!checked;
  input.addEventListener('change', () => onCommit(input.checked));
  wrap.appendChild(input);
  const span = document.createElement('span');
  span.textContent = label;
  wrap.appendChild(span);
  return wrap;
}

function card(title, options = {}) {
  const box = document.createElement('section');
  box.className = 'component';
  const head = document.createElement('header');
  const h = document.createElement('h3');
  h.textContent = title;
  head.appendChild(h);
  if (options.onRemove) {
    const remove = document.createElement('button');
    remove.className = 'mini danger';
    remove.title = 'Retirer ce composant';
    remove.textContent = '−';
    remove.addEventListener('click', options.onRemove);
    head.appendChild(remove);
  }
  box.appendChild(head);
  return box;
}

async function mutate(path, body, note) {
  try {
    applyScene(await api(path, body));
    if (note) log(note);
  } catch (err) {
    log('échec : ' + err.message, 'error');
  }
}

function updateComponent(entity, type, patch, note) {
  return mutate('/api/component/update', Object.assign({ id: entity.id, type }, patch), note);
}

function renderInspector() {
  const entity = selectedEntity();
  const body = $('inspector-body');
  const empty = $('inspector-empty');
  if (!entity) {
    body.hidden = true;
    empty.hidden = false;
    return;
  }
  empty.hidden = true;
  body.hidden = false;
  body.innerHTML = '';

  // --- nom ---------------------------------------------------------
  const nameCard = card('Entité');
  const nameInput = document.createElement('input');
  nameInput.type = 'text';
  nameInput.value = entity.name;
  nameInput.addEventListener('change', () => {
    if (nameInput.value.trim()) mutate('/api/entity/rename', { id: entity.id, name: nameInput.value.trim() });
  });
  nameCard.appendChild(field('Nom', nameInput));
  const meta = document.createElement('p');
  meta.className = 'meta';
  meta.textContent = `identifiant ${entity.id}`;
  nameCard.appendChild(meta);
  body.appendChild(nameCard);

  // --- transform ---------------------------------------------------
  const transform = card('Transform');
  const commitTransform = () => {
    api('/api/entity/transform', {
      id: entity.id,
      x: entity.position[0], y: entity.position[1], z: entity.position[2],
      rx: entity.rotation[0], ry: entity.rotation[1], rz: entity.rotation[2],
      sx: entity.scale[0], sy: entity.scale[1], sz: entity.scale[2],
      history: 1,
    }).then(applyScene).catch((err) => log('transform : ' + err.message, 'error'));
  };
  transform.appendChild(vec3Row('Position', entity.position, (v) => { entity.position = v; commitTransform(); }));
  transform.appendChild(vec3Row('Rotation °', entity.rotation, (v) => { entity.rotation = v; commitTransform(); }));
  transform.appendChild(vec3Row('Échelle', entity.scale, (v) => { entity.scale = v; commitTransform(); }));
  body.appendChild(transform);

  // --- rendu -------------------------------------------------------
  if (entity.mesh) {
    const m = entity.mesh;
    const meshCard = card('Rendu', {
      onRemove: () => mutate('/api/component/remove', { id: entity.id, type: 'mesh' }, 'rendu retiré'),
    });
    meshCard.appendChild(selectRow('Forme', m.primitive, [
      [0, 'Cube'], [1, 'Sphère'], [2, 'Plan'], [3, 'Cylindre'], [4, 'Cône'],
    ], (v) => updateComponent(entity, 'mesh', { primitive: Number(v) })));
    meshCard.appendChild(colorRow('Couleur', m.color, (v) => updateComponent(entity, 'mesh', { r: v[0], g: v[1], b: v[2] })));
    meshCard.appendChild(sliderRow('Rugosité', m.roughness, (v) => updateComponent(entity, 'mesh', { roughness: v })));
    meshCard.appendChild(sliderRow('Métal', m.metallic, (v) => updateComponent(entity, 'mesh', { metallic: v })));
    meshCard.appendChild(colorRow('Émission', m.emission, (v) => updateComponent(entity, 'mesh', { er: v[0], eg: v[1], eb: v[2] })));
    meshCard.appendChild(selectRow('Texture', m.texture || '', [
      ['', 'Aucune'], ['damier', 'Damier'], ['briques', 'Briques'], ['grille', 'Grille'], ['bois', 'Bois'],
    ], (v) => updateComponent(entity, 'mesh', { texture: v })));
    meshCard.appendChild(checkRow('Visible', m.visible, (v) => updateComponent(entity, 'mesh', { visible: v ? 1 : 0 })));
    body.appendChild(meshCard);
  }

  // --- lumière -----------------------------------------------------
  if (entity.light) {
    const l = entity.light;
    const lightCard = card('Lumière', {
      onRemove: () => mutate('/api/component/remove', { id: entity.id, type: 'light' }, 'lumière retirée'),
    });
    lightCard.appendChild(selectRow('Type', l.type, [[0, 'Directionnelle'], [1, 'Ponctuelle']],
      (v) => updateComponent(entity, 'light', { lightType: Number(v) })));
    lightCard.appendChild(colorRow('Couleur', l.color, (v) => updateComponent(entity, 'light', { r: v[0], g: v[1], b: v[2] })));
    lightCard.appendChild(sliderRow('Intensité', l.intensity, (v) => updateComponent(entity, 'light', { intensity: v }), 0, 5));
    if (l.type === 1) {
      lightCard.appendChild(sliderRow('Portée', l.range, (v) => updateComponent(entity, 'light', { range: v }), 1, 60));
    } else {
      lightCard.appendChild(vec3Row('Direction', l.direction, (v) => updateComponent(entity, 'light', { dx: v[0], dy: v[1], dz: v[2] })));
    }
    lightCard.appendChild(checkRow('Active', l.enabled, (v) => updateComponent(entity, 'light', { enabled: v ? 1 : 0 })));
    body.appendChild(lightCard);
  }

  // --- caméra ------------------------------------------------------
  if (entity.camera) {
    const c = entity.camera;
    const camCard = card('Caméra', {
      onRemove: () => mutate('/api/component/remove', { id: entity.id, type: 'camera' }, 'caméra retirée'),
    });
    camCard.appendChild(sliderRow('Champ de vision', c.fov, (v) => updateComponent(entity, 'camera', { fov: v }), 10, 120));
    camCard.appendChild(numberInputRow('Plan proche', c.near, (v) => updateComponent(entity, 'camera', { near: v })));
    camCard.appendChild(numberInputRow('Plan lointain', c.far, (v) => updateComponent(entity, 'camera', { far: v })));
    camCard.appendChild(checkRow('Active', c.active, (v) => updateComponent(entity, 'camera', { active: v ? 1 : 0 })));
    body.appendChild(camCard);
  }

  // --- colliders ---------------------------------------------------
  const colliders = [
    ['box', 'Collider boîte', entity.box, () => [
      vec3Row('Demi-tailles', entity.box.halfExtents, (v) => updateComponent(entity, 'box', { hx: v[0], hy: v[1], hz: v[2] })),
    ]],
    ['sphere', 'Collider sphère', entity.sphere, () => [
      numberInputRow('Rayon', entity.sphere.radius, (v) => updateComponent(entity, 'sphere', { radius: v })),
    ]],
    ['capsule', 'Collider capsule', entity.capsule, () => [
      numberInputRow('Demi-hauteur', entity.capsule.halfHeight, (v) => updateComponent(entity, 'capsule', { halfHeight: v })),
      numberInputRow('Rayon', entity.capsule.radius, (v) => updateComponent(entity, 'capsule', { radius: v })),
    ]],
  ];
  for (const [type, title, data, build] of colliders) {
    if (!data) continue;
    const c = card(title, {
      onRemove: () => mutate('/api/component/remove', { id: entity.id, type }, title + ' retiré'),
    });
    for (const row of build()) c.appendChild(row);
    c.appendChild(checkRow('Déclencheur (trigger)', data.trigger,
      (v) => updateComponent(entity, type, { trigger: v ? 1 : 0 })));
    body.appendChild(c);
  }

  // --- corps rigide ------------------------------------------------
  if (entity.body) {
    const b = entity.body;
    const rb = card('Corps rigide', {
      onRemove: () => mutate('/api/component/remove', { id: entity.id, type: 'body' }, 'corps rigide retiré'),
    });
    rb.appendChild(numberInputRow('Masse', b.mass, (v) => updateComponent(entity, 'body', { mass: v })));
    rb.appendChild(sliderRow('Rebond', b.restitution, (v) => updateComponent(entity, 'body', { restitution: v })));
    rb.appendChild(sliderRow('Frottement', b.friction, (v) => updateComponent(entity, 'body', { friction: v })));
    rb.appendChild(checkRow('Gravité', b.gravity, (v) => updateComponent(entity, 'body', { gravity: v ? 1 : 0 })));
    rb.appendChild(checkRow('Statique', b.static, (v) => updateComponent(entity, 'body', { static: v ? 1 : 0 })));
    rb.appendChild(checkRow('Bloquer la rotation', b.lockRotation,
      (v) => updateComponent(entity, 'body', { lockRotation: v ? 1 : 0 })));
    body.appendChild(rb);
  }

  // --- script ------------------------------------------------------
  const scriptCard = card('Script');
  const scriptInfo = document.createElement('p');
  scriptInfo.className = 'meta';
  scriptInfo.textContent = entity.script ? `actif : ${entity.script}` : 'aucun script attaché';
  scriptCard.appendChild(scriptInfo);
  if (entity.script) {
    const remove = document.createElement('button');
    remove.className = 'small danger';
    remove.textContent = 'Retirer le script';
    remove.addEventListener('click', () => mutate('/api/component/remove', { id: entity.id, type: 'script' }, 'script retiré'));
    scriptCard.appendChild(remove);
  } else {
    const hint = document.createElement('button');
    hint.className = 'small ghost';
    hint.textContent = 'Ouvrir l’onglet Script';
    hint.addEventListener('click', () => switchTab('script'));
    scriptCard.appendChild(hint);
  }
  body.appendChild(scriptCard);
}

function numberInputRow(label, value, onCommit) {
  const row = document.createElement('div');
  row.className = 'vector';
  const title = document.createElement('label');
  title.textContent = label;
  row.appendChild(title);
  const box = document.createElement('div');
  box.className = 'vec3 single';
  box.appendChild(numberInput(value, onCommit, 0.1));
  row.appendChild(box);
  return row;
}

// ------------------------------------------------------------------ statut
function renderStatus() {
  const entity = selectedEntity();
  $('st-draw').textContent = `${entities().filter((e) => e.mesh).length} objets`;
  $('st-selected').textContent = entity ? entity.name : '—';
  if (state.scene) {
    const s = state.scene.stats || {};
    $('st-frame').textContent = 'frame ' + (s.frames || 0);
    $('st-contacts').textContent = (s.collisions || 0) + ' contacts';
    $('st-fps').textContent = Math.round(state.fps) + ' fps';
    $('scene-name').textContent = state.scene.name || 'scène';
  }
  $('btn-undo').disabled = !state.history.undo;
  $('btn-redo').disabled = !state.history.redo;
  const res = viewport ? `${viewport.width}×${viewport.height}` : '—';
  $('viewport-res').textContent = res + (state.useWebGL ? ' GPU' : ' serveur');
  $('render-mode').textContent = state.useWebGL ? 'WebGL' : 'rendu serveur';
}

function renderAll() {
  renderHierarchy();
  renderInspector();
  renderStatus();
  syncViewport();
  updateScriptTarget();
}

function syncViewport() {
  if (!viewport || !state.scene) return;
  viewport.setEntities(state.scene.entities);
  viewport.setSelected(state.selected);
  viewport.render();
}

// ------------------------------------------------------------------ viewport
function showServerRender() {
  state.useWebGL = false;
  const canvas = $('viewport');
  const img = $('viewport-server');
  canvas.hidden = true;
  img.hidden = false;
  if (viewport) viewport = null;
  log('WebGL indisponible : repli sur le rendu serveur', 'warn');
  const tick = async () => {
    try {
      // Le rendu serveur renvoie un PNG encodé en base64, en text/plain.
      const response = await fetch('/api/viewport');
      if (response.ok) {
        const base64 = await response.text();
        if (base64) img.src = 'data:image/png;base64,' + base64;
      }
    } catch { /* le serveur peut être occupé */ }
    setTimeout(tick, 250);
  };
  tick();
}

function initViewport() {
  try {
    viewport = new window.ViewportGL($('viewport'));
    viewport.on('pick', (id) => { select(id || state.selected); });
    viewport.on('focus', (id) => viewport.focus(id));
    viewport.on('transform', (id, patch) => {
      const entity = entities().find((e) => e.id === id);
      if (!entity) return;
      if (patch.position) entity.position = patch.position;
      if (patch.rotation) entity.rotation = patch.rotation;
      if (patch.scale) entity.scale = patch.scale;
      viewport.render();
      pendingTransform = { id, entity };
      if (!transformTimer) {
        transformTimer = setTimeout(flushTransform, 90);
      }
    });
    viewport.on('dragend', () => {
      flushTransform(true);
    });
    viewport.setTool(state.tool);
    viewport.snap = state.snap;
    syncViewport();          // sans ça le viewport resterait vide au démarrage
    log('viewport : rendu GPU (WebGL) actif', 'ok');
  } catch (err) {
    log('WebGL : ' + err.message, 'warn');
    showServerRender();
    return;
  }

  const loop = () => {
    if (!viewport) return;
    const now = performance.now();
    viewport.render();
    const dt = now - (loop.last || now);
    loop.last = now;
    if (dt > 0) {
      const instant = 1000 / dt;
      state.fps = state.fps ? state.fps * 0.9 + instant * 0.1 : instant;
    }
    requestAnimationFrame(loop);
  };
  requestAnimationFrame(loop);
}

function flushTransform(commit) {
  if (transformTimer) { clearTimeout(transformTimer); transformTimer = null; }
  if (!pendingTransform) return;
  const { id, entity } = pendingTransform;
  if (commit) pendingTransform = null;
  api('/api/entity/transform', {
    id,
    x: entity.position[0], y: entity.position[1], z: entity.position[2],
    rx: entity.rotation[0], ry: entity.rotation[1], rz: entity.rotation[2],
    sx: entity.scale[0], sy: entity.scale[1], sz: entity.scale[2],
    history: commit ? 1 : 0,
  }).then((data) => {
    if (!commit) return;
    applyScene(data);
  }).catch((err) => log('transform : ' + err.message, 'error'));
}

// ------------------------------------------------------------------ actions
const actions = {
  async save() {
    const data = await api('/api/scene/save', {});
    log('scène enregistrée' + (data.path ? ' : ' + data.path : ''), 'ok');
  },
  async reset() {
    applyScene(await api('/api/scene/reset', {}));
    log('scène rechargée');
  },
  hub() { window.location.href = 'index.html'; },
  async build() {
    try {
      const result = await api('/api/build', {});
      log(`jeu exporté : ${result.path}`, 'ok');
      log('double-cliquez cet exécutable pour jouer, sans l’éditeur', 'info');
    } catch (err) {
      log('export impossible : ' + err.message, 'error');
    }
  },
  async undo() {
    try { applyScene(await api('/api/history/undo', {})); log('annulé'); }
    catch (err) { log('rien à annuler', 'warn'); }
  },
  async redo() {
    try { applyScene(await api('/api/history/redo', {})); log('rétabli'); }
    catch (err) { log('rien à rétablir', 'warn'); }
  },
  async duplicate() {
    if (!state.selected) return;
    applyScene(await api('/api/entity/duplicate', { id: state.selected }));
    log('entité dupliquée');
  },
  async delete() {
    if (!state.selected) return;
    const entity = selectedEntity();
    applyScene(await api('/api/entity/remove', { id: state.selected }));
    log(`« ${entity ? entity.name : ''} » supprimée`);
    state.selected = 0;
    renderAll();
  },
  async 'add-light'() {
    const data = await api('/api/entity/add', { name: 'Lumière', primitive: -1 });
    const created = data.entities[data.entities.length - 1];
    applyScene(await api('/api/component/add', { id: created.id, type: 'light', lightType: 1 }));
    select(created.id);
  },
  async 'add-camera'() {
    const data = await api('/api/entity/add', { name: 'Caméra', primitive: -1 });
    const created = data.entities[data.entities.length - 1];
    applyScene(await api('/api/component/add', { id: created.id, type: 'camera' }));
    select(created.id);
  },
  'toggle-grid'() {
    $('show-grid').checked = !$('show-grid').checked;
    if (viewport) viewport.setGrid($('show-grid').checked);
  },
  'toggle-shadows'() {
    $('show-shadows').checked = !$('show-shadows').checked;
    if (viewport) viewport.setShadows($('show-shadows').checked);
  },
  frame() { if (viewport && state.selected) viewport.focus(state.selected); },
  'reset-camera'() {
    if (!viewport) return;
    viewport.camera = { target: { x: 0, y: 1, z: 0 }, yaw: 35, pitch: 22, distance: 14 };
  },
  'clear-console'() {
    for (const id of ['console-out', 'console-out-2']) $(id).innerHTML = '';
  },
  'help-controls'() {
    log('vue : bouton droit = orbiter, Maj+gauche = déplacer, molette = zoom, F = cadrer, Q/W/E/R = outils', 'info');
  },
  'help-script'() {
    log('script : onglet Script, vérifier puis attacher. API : setPosition, setRotation, setScale, dt, time', 'info');
  },
};

function closeMenus() {
  for (const item of document.querySelectorAll('.menu-item.open')) item.classList.remove('open');
}

async function createEntity(kind) {
  const primitives = { cube: 0, sphere: 1, plane: 2, cylinder: 3, cone: 4 };
  const name = { empty: 'Entité', cube: 'Cube', sphere: 'Sphère', plane: 'Plan', cylinder: 'Cylindre', cone: 'Cône' }[kind];
  const primitive = kind in primitives ? primitives[kind] : -1;
  try {
    const data = await api('/api/entity/add', { name, primitive });
    const created = data.entities[data.entities.length - 1];
    applyScene(data);
    select(created.id);
    log(`« ${name} » créée`);
  } catch (err) { log('création : ' + err.message, 'error'); }
}

// ------------------------------------------------------------------ lecture
function setPlaying(playing) {
  state.playing = playing;
  $('btn-play').textContent = playing ? '⏸' : '▶';
  $('btn-play').classList.toggle('active', playing);
  if (playing) {
    // On fige l'état édité : arrêter la lecture y reviendra exactement.
    api('/api/history/push', {}).catch(() => {});
    playTimer = setInterval(async () => {
      try {
        const data = await api('/api/step', { steps: 2, dt: 0.0166667 });
        if (data && data.entities) {
          // 30 fois par seconde : on ne redessine que ce qui bouge. Reconstruire
          // l'inspecteur à ce rythme rendrait les champs inutilisables.
          state.scene = data;
          state.history = data.history || state.history;
          syncViewport();
          renderStatus();
        }
      } catch (err) {
        log('simulation : ' + err.message, 'error');
        setPlaying(false);
      }
    }, 33);
  } else if (playTimer) {
    clearInterval(playTimer);
    playTimer = null;
  }
}

// ------------------------------------------------------------------ scripts
const SCRIPT_EXAMPLE = `// Tourne la cible autour de l'axe Y.
let spin = 0;
function update(dt) {
    spin = spin + dt * 60;
    setRotation(0, spin, 0);
}`;

function updateGutter() {
  const source = $('script-source');
  const lines = source.value.split('\n').length;
  let g = '';
  for (let i = 1; i <= Math.max(lines, 1); i += 1) g += i + '\n';
  const gutter = $('script-gutter');
  gutter.textContent = g;
  gutter.scrollTop = source.scrollTop;
}

function setScriptState(text, kind) {
  const el = $('script-state');
  el.textContent = text;
  el.className = 'script-state' + (kind ? ' ' + kind : '');
}

function showDiagnostics(diagnostics) {
  const box = $('script-diag');
  box.innerHTML = '';
  if (!diagnostics || !diagnostics.length) {
    const p = document.createElement('p');
    p.className = 'diag-ok';
    p.textContent = 'Aucune erreur. Le script peut être attaché.';
    box.appendChild(p);
    return;
  }
  for (const d of diagnostics) {
    const span = document.createElement('span');
    span.className = 'diag-line diag-err';
    span.textContent = `${d.line}:${d.column} — ${d.message}`;
    box.appendChild(span);
  }
}

async function checkScript() {
  const source = $('script-source').value;
  try {
    const result = await api('/api/script/check', { source });
    if (result.ok) {
      setScriptState('compile ✔', 'ok');
      showDiagnostics([]);
    } else {
      setScriptState('erreurs de compilation', 'bad');
      showDiagnostics(result.diagnostics && result.diagnostics.length
        ? result.diagnostics
        : [{ line: 0, column: 0, message: 'échec de compilation' }]);
    }
    return result.ok;
  } catch (err) {
    setScriptState('vérification impossible', 'bad');
    log('erreur : ' + err.message, 'error');
    return false;
  }
}

async function attachScript() {
  if (!state.selected) {
    setScriptState('sélectionnez une entité', 'bad');
    return;
  }
  if (!(await checkScript())) return;
  try {
    const result = await api('/api/script/attach', {
      id: state.selected,
      name: ($('script-name').value || 'script').trim(),
      source: $('script-source').value,
    });
    if (result.ok) {
      setScriptState('script actif', 'ok');
      const entity = selectedEntity();
      const where = result.path ? ` (enregistré dans ${result.path})` : ' (non enregistré : aucun projet ouvert)';
      log(`script attaché à « ${entity ? entity.name : state.selected} »${where}`, 'ok');
      await refreshScene();
    } else {
      setScriptState('attachement refusé', 'bad');
      showDiagnostics([{ line: 0, column: 0, message: result.error || 'erreur' }]);
    }
  } catch (err) {
    setScriptState('attachement impossible', 'bad');
    log('erreur : ' + err.message, 'error');
  }
}

async function saveScript() {
  const name = ($('script-name').value || 'script').trim();
  try {
    const result = await api('/api/script/save', { source: $('script-source').value, name });
    log(`script enregistré : ${result.path}`, 'ok');
    setScriptState('enregistré dans le projet', 'ok');
    loadAssets();
  } catch (err) {
    setScriptState('enregistrement impossible', 'bad');
    log('erreur : ' + err.message + ' (un projet doit être ouvert)', 'error');
  }
}

function insertScriptExample() {
  $('script-source').value = SCRIPT_EXAMPLE;
  updateGutter();
  setScriptState('exemple chargé');
}

function switchTab(name) {
  for (const tab of document.querySelectorAll('.tab-btn')) {
    tab.classList.toggle('active', tab.dataset.tab === name);
  }
  for (const pane of document.querySelectorAll('.pane')) {
    pane.hidden = pane.dataset.pane !== name;
  }
  if (name === 'script') updateGutter();
}

function updateScriptTarget() {
  const entity = selectedEntity();
  $('script-target').textContent = entity ? `cible : ${entity.name}` : 'aucune entité sélectionnée';
}

// ------------------------------------------------------------------ assets
async function loadAssets() {
  const list = $('asset-list');
  try {
    const data = await api('/api/assets');
    list.innerHTML = '';
    if (!data.files.length) {
      const li = document.createElement('li');
      li.className = 'empty';
      li.textContent = state.project ? 'Aucun fichier dans le projet.' : 'Ouvrez un projet pour voir ses fichiers.';
      list.appendChild(li);
      return;
    }
    const sorted = data.files.slice().sort((a, b) => a.path.localeCompare(b.path));
    for (const file of sorted) {
      const li = document.createElement('li');
      li.className = 'asset-row';
      const ext = (file.ext || '').toLowerCase();
      const icon = ext === '.zs' ? '⌨' : ext === '.zscene' ? '▤' : ['.png', '.jpg', '.bmp'].includes(ext) ? '🖼' : '📄';
      li.innerHTML = `<span class="asset-icon">${icon}</span>` +
                     `<span class="asset-name"></span><span class="asset-size"></span>`;
      li.querySelector('.asset-name').textContent = file.path;
      li.querySelector('.asset-size').textContent = file.size > 1024
        ? Math.round(file.size / 1024) + ' ko' : file.size + ' o';
      li.title = file.path;
      list.appendChild(li);
    }
  } catch (err) {
    list.innerHTML = '';
    const li = document.createElement('li');
    li.className = 'empty bad';
    li.textContent = 'Assets indisponibles : ' + err.message;
    list.appendChild(li);
  }
}

// ------------------------------------------------------------------ clavier
function bindKeys() {
  document.addEventListener('keydown', (ev) => {
    const typing = ev.target.matches('input, textarea, select');
    const ctrl = ev.ctrlKey || ev.metaKey;

    if (ctrl && ev.key.toLowerCase() === 'z' && !typing) { ev.preventDefault(); actions.undo(); return; }
    if (ctrl && (ev.key.toLowerCase() === 'y') && !typing) { ev.preventDefault(); actions.redo(); return; }
    if (ctrl && ev.key.toLowerCase() === 'd') { ev.preventDefault(); actions.duplicate(); return; }
    if (ctrl && ev.key.toLowerCase() === 's') { ev.preventDefault(); actions.save(); return; }
    if (ctrl && ev.key.toLowerCase() === 'p') { ev.preventDefault(); setPlaying(!state.playing); return; }
    if (ctrl && ev.key.toLowerCase() === 'b') { ev.preventDefault(); actions.build(); return; }
    if (typing) {
      if (ev.key === 'Enter' && ctrl && $('script-source') === document.activeElement) {
        ev.preventDefault();
        checkScript();
      }
      return;
    }

    switch (ev.key.toLowerCase()) {
      case 'q': setTool('select'); break;
      case 'w': setTool('move'); break;
      case 'e': setTool('rotate'); break;
      case 'r': setTool('scale'); break;
      case 'f': actions.frame(); break;
      case 'delete':
      case 'backspace': actions.delete(); break;
      case 'escape': select(0); break;
      default: break;
    }
  });
}

function setTool(tool) {
  state.tool = tool;
  for (const button of document.querySelectorAll('.tool')) {
    button.classList.toggle('active', button.dataset.tool === tool);
  }
  if (viewport) viewport.setTool(tool);
}

// ------------------------------------------------------------------ démarrage
async function boot() {
  // Menus
  for (const item of document.querySelectorAll('.menu-item')) {
    item.querySelector('button').addEventListener('click', (event) => {
      event.stopPropagation();
      const wasOpen = item.classList.contains('open');
      closeMenus();
      if (!wasOpen) item.classList.add('open');
    });
  }
  document.addEventListener('click', closeMenus);

  for (const button of document.querySelectorAll('[data-action]')) {
    button.addEventListener('click', (event) => {
      event.stopPropagation();
      closeMenus();
      const fn = actions[button.dataset.action];
      if (fn) Promise.resolve(fn()).catch((err) => log('erreur : ' + err.message, 'error'));
    });
  }
  for (const button of document.querySelectorAll('[data-create]')) {
    button.addEventListener('click', (event) => {
      event.stopPropagation();
      closeMenus();
      createEntity(button.dataset.create);
    });
  }

  // Outils
  for (const button of document.querySelectorAll('.tool')) {
    button.addEventListener('click', () => setTool(button.dataset.tool));
  }
  $('show-grid').addEventListener('change', () => viewport && viewport.setGrid($('show-grid').checked));
  $('show-shadows').addEventListener('change', () => viewport && viewport.setShadows($('show-shadows').checked));
  state.snap = $('snap-mode').checked;
  $('snap-mode').addEventListener('change', () => {
    state.snap = $('snap-mode').checked;
    if (viewport) viewport.snap = state.snap;
  });

  // Hiérarchie / création
  $('toolbar-add').addEventListener('click', () => createEntity('cube'));
  $('btn-add').addEventListener('click', () => createEntity('cube'));
  $('toolbar-duplicate').addEventListener('click', () => actions.duplicate());
  $('toolbar-delete').addEventListener('click', () => actions.delete());
  $('btn-delete').addEventListener('click', () => actions.delete());
  $('btn-undo').addEventListener('click', () => actions.undo());
  $('btn-redo').addEventListener('click', () => actions.redo());
  $('btn-refresh').addEventListener('click', () => refreshScene().catch((e) => log(e.message, 'error')));

  // Ajout de composant
  $('add-component').addEventListener('change', async (ev) => {
    const type = ev.target.value;
    ev.target.value = '';
    if (!type || !state.selected) return;
    const body = { id: state.selected, type };
    if (type === 'light') body.lightType = 1;
    if (type === 'mesh') body.primitive = 0;
    mutate('/api/component/add', body, 'composant ajouté');
  });

  // Onglets et console
  for (const tab of document.querySelectorAll('.tab-btn')) {
    tab.addEventListener('click', () => switchTab(tab.dataset.tab));
  }
  $('btn-clear').addEventListener('click', () => actions['clear-console']());
  $('btn-check').addEventListener('click', checkScript);
  $('btn-attach').addEventListener('click', attachScript);
  $('btn-save-script').addEventListener('click', saveScript);
  $('btn-example').addEventListener('click', insertScriptExample);
  $('script-source').addEventListener('input', updateGutter);
  $('script-source').addEventListener('scroll', () => {
    $('script-gutter').scrollTop = $('script-source').scrollTop;
  });
  $('script-source').addEventListener('keydown', (ev) => {
    if (ev.key === 'Tab') {
      ev.preventDefault();
      const el = ev.target;
      const start = el.selectionStart;
      el.value = el.value.slice(0, start) + '    ' + el.value.slice(el.selectionEnd);
      el.selectionStart = el.selectionEnd = start + 4;
      updateGutter();
    }
  });

  const runEval = async () => {
    const input = $('console-in');
    const source = input.value.trim();
    if (!source) return;
    try {
      const result = await api('/api/eval', { source });
      log('› ' + source, 'info');
      log(String(result.value), 'ok');
    } catch (err) {
      log('› ' + source, 'info');
      log(err.message, 'error');
    }
    input.value = '';
  };
  $('btn-eval').addEventListener('click', runEval);
  $('console-in').addEventListener('keydown', (ev) => { if (ev.key === 'Enter') runEval(); });

  // Lecture
  $('btn-play').addEventListener('click', () => setPlaying(!state.playing));
  $('btn-stop').addEventListener('click', async () => {
    setPlaying(false);
    try { applyScene(await api('/api/history/undo', {})); log('retour à l’état édité'); }
    catch (err) { log(err.message, 'error'); }
  });
  $('btn-step').addEventListener('click', async () => {
    try { applyScene(await api('/api/step', { steps: 1, dt: 0.0166667 }), { autoselect: false }); }
    catch (err) { log(err.message, 'error'); }
  });

  $('btn-assets').addEventListener('click', loadAssets);
  const hierarchy = $('entity-list');
  hierarchy.addEventListener('dragover', (ev) => ev.preventDefault());
  hierarchy.addEventListener('drop', async (ev) => {
    if (ev.target.closest('.entity-row')) return;   // déjà traité par la ligne
    ev.preventDefault();
    const dragged = Number(ev.dataTransfer.getData('text/plain'));
    if (!dragged) return;
    try {
      applyScene(await api('/api/entity/parent', { id: dragged, parent: 0 }));
      log('entité replacée à la racine');
    } catch (err) { log('hiérarchie : ' + err.message, 'error'); }
  });
  bindKeys();

  // Premier chargement
  try {
    const data = await api('/api/scene');
    applyScene(data);
  } catch (err) {
    log('scène indisponible : ' + err.message, 'error');
  }
  try { state.project = await api('/api/project'); } catch { /* pas de projet */ }
  initViewport();
  loadAssets();
  updateGutter();
  log('éditeur prêt — Q/W/E/R pour les outils, clic droit pour orbiter', 'info');
}

window.addEventListener('resize', () => { if (viewport) viewport.render(); });
boot();
