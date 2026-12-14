// Interface de l'éditeur ZENIGH. Toute la logique passe par l'API JSON servie
// par le moteur : aucun état local n'est autoritatif, la scène vit côté C++.

const API = '';                                  // même origine
let state = null;                                // dernier /api/scene
let selectedId = null;
let rendering = false;
let pendingRender = false;

const $ = (id) => document.getElementById(id);

async function api(path, body) {
  const options = body === undefined
    ? { method: 'GET' }
    : { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) };
  const response = await fetch(API + path, options);
  if (!response.ok) throw new Error(`${path} -> HTTP ${response.status}`);
  const text = await response.text();
  try { return JSON.parse(text); } catch { return text; }
}

function iconFor(entity) {
  if (entity.light) return '💡';
  if (entity.camera) return '🎥';
  if (entity.mesh) {
    // 0 cube, 1 sphère, 2 plan, 3 cylindre, 4 cône
    return ['🧊', '⚪', '▬', '▮', '▲'][entity.mesh.primitive] || '🧊';
  }
  return '◦';
}

function renderHierarchy() {
  const list = $('entity-list');
  list.innerHTML = '';
  for (const entity of state.entities) {
    const li = document.createElement('li');
    li.dataset.id = entity.id;
    if (entity.id === selectedId) li.classList.add('selected');
    li.innerHTML =
      `<span class="icon">${iconFor(entity)}</span>` +
      `<span class="name"></span>` +
      (entity.script ? '<span class="count">script</span>' : '');
    li.querySelector('.name').textContent = entity.name;
    li.addEventListener('click', () => select(entity.id));
    list.appendChild(li);
  }
}

function renderStats() {
  const s = state.stats;
  $('stats').textContent =
    `${s.frames} frames · ${s.fps.toFixed(0)} fps · ` +
    `${(s.renderMicros / 1000).toFixed(1)} ms · ` +
    `${(s.triangles / 1000).toFixed(1)}k tris · ` +
    `${(s.fragments / 1000).toFixed(0)}k frags · ` +
    `${s.collisions} contacts · ${s.scripts} scripts` +
    (s.scriptErrors ? ` · ⚠ ${s.scriptErrors} erreur(s)` : '');
  $('scene-name').textContent = state.name || '—';
}

function select(id) {
  selectedId = id;
  renderHierarchy();
  renderInspector();
}

function renderInspector() {
  const entity = state?.entities.find((e) => e.id === selectedId);
  $('inspector-body').hidden = !entity;
  $('inspector-empty').hidden = !!entity;
  if (!entity) return;
  $('ins-name').value = entity.name;
  const p = entity.position || [0, 0, 0];
  const r = entity.rotation || [0, 0, 0];
  const s = entity.scale || [1, 1, 1];
  $('px').value = p[0].toFixed(2); $('py').value = p[1].toFixed(2); $('pz').value = p[2].toFixed(2);
  $('rx').value = r[0].toFixed(1); $('ry').value = r[1].toFixed(1); $('rz').value = r[2].toFixed(1);
  $('sx').value = s[0].toFixed(2); $('sy').value = s[1].toFixed(2); $('sz').value = s[2].toFixed(2);

  const parts = [];
  parts.push(`<div>id <b>${entity.id}</b></div>`);
  if (entity.mesh) {
    parts.push(`<div>maillage <b>${['cube', 'sphère', 'plan', 'cylindre', 'cône'][entity.mesh.primitive]}</b></div>`);
    parts.push(`<div>rugosité <b>${entity.mesh.roughness.toFixed(2)}</b> · métal <b>${entity.mesh.metallic.toFixed(2)}</b></div>`);
  }
  if (entity.light) parts.push(`<div>lumière <b>${entity.light.type === 1 ? 'ponctuelle' : 'directionnelle'}</b> · ${entity.light.intensity.toFixed(2)}</div>`);
  if (entity.camera) parts.push(`<div>caméra <b>${entity.camera.active ? 'active' : 'inactive'}</b></div>`);
  if (entity.script) parts.push(`<div>script <b>${entity.script}</b></div>`);
  $('ins-meta').innerHTML = parts.join('');
}

let lastStatsAt = 0;
async function refreshScene(force) {
  const now = performance.now();
  if (!force && now - lastStatsAt < 120) return;
  lastStatsAt = now;
  state = await api('/api/scene');
  if (selectedId !== null && !state.entities.some((e) => e.id === selectedId)) selectedId = null;
  renderHierarchy();
  renderStats();
  renderInspector();
}

// --- viewport --------------------------------------------------------------
async function renderViewport() {
  if (rendering) { pendingRender = true; return; }
  rendering = true;
  try {
    const started = performance.now();
    const dataUrl = await api('/api/viewport');
    $('viewport').src = dataUrl;
    const ms = Math.round(performance.now() - started);
    $('overlay').textContent = `${$('viewport').naturalWidth}×${$('viewport').naturalHeight} · ${ms} ms`;
  } catch (err) {
    $('overlay').textContent = 'rendu indisponible';
  } finally {
    rendering = false;
    if (pendingRender && $('auto-render').checked) { pendingRender = false; renderViewport(); }
  }
}

// --- actions ---------------------------------------------------------------
async function step(frames) {
  state = await api('/api/step', { dt: 1 / 60, steps: frames });
  renderStats();
  renderInspector();
  if ($('auto-render').checked) renderViewport();
}

async function addEntity() {
  const name = prompt('Nom de la nouvelle entité', 'Entité');
  if (!name) return;
  state = await api('/api/entity/add', { name, primitive: 0 });
  renderHierarchy();
  await refreshScene(true);
  if ($('auto-render').checked) renderViewport();
}

async function deleteSelected() {
  if (selectedId === null) return;
  if (!confirm('Supprimer cette entité ?')) return;
  state = await api('/api/entity/remove', { id: selectedId });
  selectedId = null;
  renderHierarchy();
  renderInspector();
  if ($('auto-render').checked) renderViewport();
}

async function applyTransform() {
  if (selectedId === null) return;
  const num = (id) => parseFloat($(id).value) || 0;
  await api('/api/entity/transform', {
    id: selectedId,
    x: num('px'), y: num('py'), z: num('pz'),
    rx: num('rx'), ry: num('ry'), rz: num('rz'),
    sx: num('sx') || 1, sy: num('sy') || 1, sz: num('sz') || 1,
  });
  await refreshScene(true);
  if ($('auto-render').checked) renderViewport();
}

function log(text, kind) {
  const out = $('console-out');
  const line = document.createElement('div');
  line.className = 'line' + (kind ? ' ' + kind : '');
  line.textContent = text;
  out.appendChild(line);
  out.scrollTop = out.scrollHeight;
}

async function evaluateConsole() {
  const input = $('console-in');
  const expression = input.value.trim();
  if (!expression) return;
  log('> ' + expression);
  try {
    const result = await api('/api/eval', { expression });
    if (result.error) log('erreur : ' + result.error, 'error');
    else log('= ' + result.value, 'ok');
  } catch (err) {
    log('erreur réseau : ' + err.message, 'error');
  }
  input.value = '';
}

// --- démarrage -------------------------------------------------------------
async function boot() {
  await refreshScene(true);
  $('btn-play').addEventListener('click', () => step(1));
  $('btn-play10').addEventListener('click', () => step(10));
  $('btn-render').addEventListener('click', renderViewport);
  $('btn-add').addEventListener('click', addEntity);
  $('btn-delete').addEventListener('click', deleteSelected);
  $('btn-apply').addEventListener('click', applyTransform);
  $('btn-eval').addEventListener('click', evaluateConsole);
  $('console-in').addEventListener('keydown', (e) => { if (e.key === 'Enter') evaluateConsole(); });
  $('auto-render').addEventListener('change', () => { if ($('auto-render').checked) renderViewport(); });

  $('btn-reset').addEventListener('click', async () => {
    state = await api('/api/scene/reset', {});
    selectedId = null;
    renderHierarchy();
    renderStats();
    renderInspector();
    renderViewport();
  });
  $('btn-save').addEventListener('click', async () => {
    const path = prompt('Chemin du fichier .zscene', 'scenes/sauvegarde.zscene');
    if (!path) return;
    const result = await api('/api/scene/save', { path });
    log(result.ok ? `scène enregistrée : ${path}` : `échec de l'enregistrement : ${path}`,
        result.ok ? 'ok' : 'error');
  });

  renderViewport();
  // La simulation avance côté serveur ; on rafraîchit l'état et l'image.
  setInterval(() => refreshScene(false), 300);
  setInterval(() => { if ($('auto-render').checked && !document.hidden) renderViewport(); }, 1400);
  log('console prête. Essayez : 2 + 2   |   sin(1)   |   random()');
}

boot().catch((err) => {
  document.body.innerHTML =
    `<pre style="padding:24px;color:#ff5d6c">Éditeur indisponible : ${err.message}\n` +
    `Vérifiez que zenigh_editor tourne et que ce fichier est servi par lui.</pre>`;
});
