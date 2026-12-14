// Éditeur ZENIGH. La scène, la physique et les scripts vivent côté moteur
// (C++) : cette page ne détient aucun état autoritatif, elle envoie des
// commandes et réaffiche ce que l'API renvoie.

const $ = (id) => document.getElementById(id);

let state = null;              // dernier /api/scene
let project = null;            // dernier /api/project
let selectedId = null;
let playing = false;
let tool = 'select';
let rendering = false;
let pendingRender = false;
let lastRefresh = 0;

// ------------------------------------------------------------------ utilitaires
async function api(path, body) {
  const options = body === undefined
    ? { method: 'GET' }
    : { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) };
  const response = await fetch(path, options);
  const text = await response.text();
  let data;
  try { data = JSON.parse(text); } catch { data = text; }
  if (!response.ok) throw new Error((data && data.error) || `${path} → HTTP ${response.status}`);
  return data;
}

function iconFor(entity) {
  if (entity.light) return '💡';
  if (entity.camera) return '🎥';
  if (entity.mesh) return ['◼', '◯', '▬', '▮', '▲'][entity.mesh.primitive] || '◼';
  return '◦';
}

const num = (id) => parseFloat($(id).value) || 0;

// ------------------------------------------------------------------ hiérarchie
function renderTree() {
  const list = $('entity-list');
  list.innerHTML = '';
  for (const entity of state.entities) {
    const li = document.createElement('li');
    li.dataset.id = entity.id;
    if (entity.id === selectedId) li.classList.add('selected');

    const icon = document.createElement('span');
    icon.className = 'icon';
    icon.textContent = iconFor(entity);

    const name = document.createElement('span');
    name.className = 'name';
    name.textContent = entity.name;

    li.append(icon, name);
    if (entity.script) {
      const tag = document.createElement('span');
      tag.className = 'badge-script';
      tag.textContent = 'script';
      li.appendChild(tag);
    }
    li.addEventListener('click', () => select(entity.id));
    list.appendChild(li);
  }
}

function select(id) {
  selectedId = id;
  renderTree();
  renderInspector();
  updateScriptTarget();
}

// L'onglet Script indique toujours sur quelle entité le code sera attaché.
function updateScriptTarget() {
  const label = $('script-target');
  const entity = state && state.entities.find((e) => e.id === selectedId);
  if (entity) {
    label.textContent = `cible : ${entity.name}`;
    label.classList.add('ok');
  } else {
    label.textContent = 'aucune entité sélectionnée';
    label.classList.remove('ok');
  }
}

// ------------------------------------------------------------------ inspecteur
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

  const parts = [`<div>id <b>${entity.id}</b></div>`];
  if (entity.mesh) {
    const kind = ['cube', 'sphère', 'plan', 'cylindre', 'cône'][entity.mesh.primitive] || 'cube';
    parts.push(`<div>maillage <b>${kind}</b></div>`);
    parts.push(`<div>rugosité <b>${entity.mesh.roughness.toFixed(2)}</b> · métal <b>${entity.mesh.metallic.toFixed(2)}</b></div>`);
  }
  if (entity.light) {
    parts.push(`<div>lumière <b>${entity.light.type === 1 ? 'ponctuelle' : 'directionnelle'}</b> · ${entity.light.intensity.toFixed(2)}</div>`);
  }
  if (entity.camera) parts.push(`<div>caméra <b>${entity.camera.active ? 'active' : 'inactive'}</b></div>`);
  if (entity.script) parts.push(`<div>script <b>${entity.script}</b></div>`);
  $('ins-meta').innerHTML = parts.join('');
}

// ------------------------------------------------------------------ état / stats
function renderStatus() {
  const s = state.stats;
  const fps = s.fps ? s.fps.toFixed(0) : '—';
  $('st-fps').textContent = `${fps} fps`;
  $('st-frame').textContent = `frame ${s.frames}`;
  $('st-tris').textContent = `${(s.triangles / 1000).toFixed(1)}k tris`;
  $('st-contacts').textContent = `${s.collisions} contacts`;
  $('st-scripts').textContent = `${s.scripts} scripts` + (s.scriptErrors ? ` · ⚠ ${s.scriptErrors}` : '');
  $('st-project').textContent = project && project.open ? `projet ${project.name}` : 'projet —';
  $('project-title').textContent = project && project.open
    ? `${project.name} — ${state.name}`
    : `${state.name} (démo)`;
  $('scene-name').textContent = state.name;
}

async function refreshScene(force) {
  const now = performance.now();
  if (!force && now - lastRefresh < 250 && !playing) return;
  lastRefresh = now;
  state = await api('/api/scene');
  if (selectedId !== null && !state.entities.some((e) => e.id === selectedId)) selectedId = null;
  renderTree();
  renderInspector();
  renderStatus();
}

// ------------------------------------------------------------------ viewport
async function renderViewport() {
  if (rendering) { pendingRender = true; return; }
  rendering = true;
  const started = performance.now();
  try {
    const dataUrl = await api('/api/viewport');
    $('viewport').src = dataUrl;
    const ms = Math.round(performance.now() - started);
    $('overlay').textContent = `${$('viewport').naturalWidth} × ${$('viewport').naturalHeight} · ${ms} ms`;
    $('viewport-res').textContent = `${$('viewport').naturalWidth} × ${$('viewport').naturalHeight}`;
    $('viewport-ms').textContent = `rendu ${ms} ms`;
  } catch {
    $('overlay').textContent = 'rendu indisponible';
  } finally {
    rendering = false;
    if (pendingRender && $('auto-render').checked) { pendingRender = false; renderViewport(); }
  }
}

function maybeRender() {
  if ($('auto-render').checked) renderViewport();
}

// Quadrillage discret par-dessus le rendu : repères de sol, pas une grille 3D.
function drawGrid() {
  const canvas = $('grid-overlay');
  const wrap = $('viewport-wrap');
  const dpr = window.devicePixelRatio || 1;
  canvas.width = Math.max(1, Math.round(wrap.clientWidth * dpr));
  canvas.height = Math.max(1, Math.round(wrap.clientHeight * dpr));
  canvas.style.display = $('show-grid').checked ? 'block' : 'none';

  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, wrap.clientWidth, wrap.clientHeight);
  if (!$('show-grid').checked) return;

  const w = wrap.clientWidth, h = wrap.clientHeight;
  const step = 40;
  ctx.strokeStyle = 'rgba(120, 150, 200, 0.07)';
  ctx.lineWidth = 1;
  ctx.beginPath();
  for (let x = (w / 2) % step; x < w; x += step) { ctx.moveTo(x, 0); ctx.lineTo(x, h); }
  for (let y = (h / 2) % step; y < h; y += step) { ctx.moveTo(0, y); ctx.lineTo(w, y); }
  ctx.stroke();

  // Repère central
  ctx.strokeStyle = 'rgba(139, 124, 240, 0.18)';
  ctx.beginPath();
  ctx.moveTo(w / 2, 0); ctx.lineTo(w / 2, h);
  ctx.moveTo(0, h / 2); ctx.lineTo(w, h / 2);
  ctx.stroke();
}

// ------------------------------------------------------------------ console
function log(text, kind) {
  for (const id of ['console-out', 'console-out-2']) {
    const out = $(id);
    if (!out) continue;
    const line = document.createElement('div');
    line.className = 'line' + (kind ? ' ' + kind : '');
    line.textContent = text;
    out.appendChild(line);
    while (out.childElementCount > 400) out.removeChild(out.firstChild);
    out.scrollTop = out.scrollHeight;
  }
}

async function evaluateConsole() {
  const input = $('console-in');
  const expression = input.value.trim();
  if (!expression) return;
  log('› ' + expression, 'echo');
  try {
    const result = await api('/api/eval', { expression });
    if (result.error) log('  erreur : ' + result.error, 'error');
    else log('  ' + result.value, 'ok');
  } catch (err) {
    log('  erreur réseau : ' + err.message, 'error');
  }
  input.value = '';
}

// ------------------------------------------------------------------ actions
async function stepOnce(frames) {
  state = await api('/api/step', { dt: 1 / 60, steps: frames });
  renderStatus();
  renderInspector();
  maybeRender();
}

function setPlaying(on) {
  playing = on;
  $('btn-play').classList.toggle('active', on);
  $('btn-play').textContent = on ? '❚❚' : '▶';
  if (on) log('simulation démarrée', 'ok');
}

async function addEntity() {
  const name = prompt('Nom de la nouvelle entité', 'Entité');
  if (!name) return;
  state = await api('/api/entity/add', { name, primitive: 0 });
  await refreshScene(true);
  maybeRender();
  log(`entité créée : ${name}`);
}

async function deleteSelected() {
  if (selectedId === null) return;
  const entity = state.entities.find((e) => e.id === selectedId);
  if (!confirm(`Supprimer « ${entity ? entity.name : selectedId} » ?`)) return;
  state = await api('/api/entity/remove', { id: selectedId });
  log(`entité supprimée : ${entity ? entity.name : selectedId}`);
  selectedId = null;
  renderTree();
  renderInspector();
  maybeRender();
}

async function duplicateSelected() {
  if (selectedId === null) return;
  const entity = state.entities.find((e) => e.id === selectedId);
  if (!entity) return;
  const created = await api('/api/entity/add', { name: `${entity.name} (copie)`, primitive: entity.mesh ? entity.mesh.primitive : 0 });
  const newId = created.entities[created.entities.length - 1].id;
  await api('/api/entity/transform', {
    id: newId,
    x: entity.position[0] + 1.2, y: entity.position[1], z: entity.position[2],
    rx: entity.rotation[0], ry: entity.rotation[1], rz: entity.rotation[2],
    sx: entity.scale[0], sy: entity.scale[1], sz: entity.scale[2],
  });
  state = await api('/api/scene');
  select(newId);
  maybeRender();
  log(`dupliqué : ${entity.name}`);
}

async function applyTransform() {
  if (selectedId === null) return;
  await api('/api/entity/transform', {
    id: selectedId,
    x: num('px'), y: num('py'), z: num('pz'),
    rx: num('rx'), ry: num('ry'), rz: num('rz'),
    sx: num('sx') || 1, sy: num('sy') || 1, sz: num('sz') || 1,
  });
  await refreshScene(true);
  maybeRender();
  log('transform appliqué');
}

async function saveScene() {
  const suggested = project && project.open ? `${project.directory}/Scenes/Main.zscene` : 'scenes/sauvegarde.zscene';
  const path = prompt('Chemin du fichier .zscene', suggested);
  if (!path) return;
  const result = await api('/api/scene/save', { path });
  log(result.ok ? `scène enregistrée : ${path}` : `échec : ${path}`, result.ok ? 'ok' : 'error');
}

async function loadScene() {
  const path = prompt('Chemin du fichier .zscene à charger');
  if (!path) return;
  state = await api('/api/scene/load', { path });
  selectedId = null;
  renderTree(); renderInspector(); renderStatus();
  maybeRender();
  log(`scène chargée : ${path}`);
}

async function resetScene() {
  state = await api('/api/scene/reset', {});
  selectedId = null;
  setPlaying(false);
  renderTree(); renderInspector(); renderStatus();
  maybeRender();
  log('scène rechargée');
}

// ------------------------------------------------------------------ menus
function closeMenus() {
  for (const item of document.querySelectorAll('.menu-item.open')) item.classList.remove('open');
}

const actions = {
  'new-entity': addEntity,
  'duplicate': duplicateSelected,
  'delete': () => deleteSelected(),
  'save': saveScene,
  'load': loadScene,
  'reset': resetScene,
  'clear-console': () => { $('console-out').innerHTML = ''; },
  'refresh': () => { refreshScene(true); renderViewport(); },
  'toggle-grid': () => { $('show-grid').checked = !$('show-grid').checked; drawGrid(); },
  'toggle-autorender': () => { $('auto-render').checked = !$('auto-render').checked; },
  'hub': () => { window.location.href = 'index.html'; },
  'help-physics': () => log('Formes : cube, sphère, plan, cylindre, cône. Physique : boîte/sphère/capsule, piles multi-points, joints distance et ressort.', 'ok'),
  'help-script': () => log('ZenScript : onCollisionEnter/Stay/Exit, 35 natifs, isKeyDown. Essayez dans la console : 2+2, sin(0.5), random().', 'ok'),
};

// ------------------------------------------------------------------ script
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
  if (selectedId === null) {
    setScriptState('sélectionnez une entité', 'bad');
    return;
  }
  if (!(await checkScript())) return;
  try {
    const result = await api('/api/script/attach', {
      id: selectedId,
      source: $('script-source').value,
    });
    if (result.ok) {
      setScriptState('script actif', 'ok');
      const entity = state.entities.find((e) => e.id === selectedId);
      log(`script attaché à « ${entity ? entity.name : selectedId} »`, 'ok');
      await refreshScene(true);
      maybeRender();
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

// ------------------------------------------------------------------ démarrage
async function boot() {
  state = await api('/api/scene');
  try { project = await api('/api/project'); } catch { project = null; }

  renderTree();
  renderInspector();
  renderStatus();
  drawGrid();
  renderViewport();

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

  // Outils
  for (const button of document.querySelectorAll('.tool')) {
    button.addEventListener('click', () => {
      tool = button.dataset.tool;
      for (const other of document.querySelectorAll('.tool')) other.classList.toggle('active', other === button);
    });
  }

  // Barre de lecture
  $('btn-play').addEventListener('click', () => setPlaying(!playing));
  $('btn-step').addEventListener('click', () => stepOnce(1));
  $('btn-stop').addEventListener('click', resetScene);
  $('btn-refresh').addEventListener('click', () => { refreshScene(true); renderViewport(); });

  // Édition
  $('btn-add').addEventListener('click', addEntity);
  $('toolbar-add').addEventListener('click', addEntity);
  $('btn-delete').addEventListener('click', deleteSelected);
  $('toolbar-delete').addEventListener('click', deleteSelected);
  $('btn-delete-2').addEventListener('click', deleteSelected);
  $('btn-apply').addEventListener('click', applyTransform);

  // Console
  $('btn-eval').addEventListener('click', evaluateConsole);
  $('console-in').addEventListener('keydown', (e) => { if (e.key === 'Enter') evaluateConsole(); });
  $('btn-clear').addEventListener('click', () => { $('console-out').innerHTML = ''; });

  // Onglets du dock bas : Console, Script, Sortie
  for (const tab of document.querySelectorAll('.tab-btn')) {
    tab.addEventListener('click', () => switchTab(tab.dataset.tab));
  }

  // Éditeur de script
  $('btn-check').addEventListener('click', checkScript);
  $('btn-attach').addEventListener('click', attachScript);
  $('btn-save-script').addEventListener('click', saveScript);
  $('btn-example').addEventListener('click', insertScriptExample);
  const source = $('script-source');
  source.addEventListener('input', () => { updateGutter(); setScriptState(''); });
  source.addEventListener('scroll', () => { $('script-gutter').scrollTop = source.scrollTop; });
  source.addEventListener('keydown', (event) => {
    // Tab insère une indentation au lieu de quitter le champ.
    if (event.key === 'Tab') {
      event.preventDefault();
      const start = source.selectionStart;
      const end = source.selectionEnd;
      source.value = source.value.slice(0, start) + '    ' + source.value.slice(end);
      source.selectionStart = source.selectionEnd = start + 4;
      updateGutter();
    } else if (event.key === 'Enter' && (event.ctrlKey || event.metaKey)) {
      event.preventDefault();
      checkScript();
    }
  });
  updateGutter();

  $('auto-render').addEventListener('change', maybeRender);
  $('show-grid').addEventListener('change', drawGrid);
  window.addEventListener('resize', drawGrid);

  // Raccourcis clavier (hors champ de saisie)
  window.addEventListener('keydown', (event) => {
    const tag = (event.target.tagName || '').toLowerCase();
    if (tag === 'input' || tag === 'textarea') return;
    if (event.key === 'Delete' || event.key === 'Backspace') deleteSelected();
    else if (event.key === 'q' || event.key === 'Q') $('tools').querySelector('[data-tool="select"]').click();
    else if (event.key === 'w' || event.key === 'W') $('tools').querySelector('[data-tool="move"]').click();
    else if (event.key === 'e' || event.key === 'E') $('tools').querySelector('[data-tool="rotate"]').click();
    else if (event.key === 'r' || event.key === 'R') $('tools').querySelector('[data-tool="scale"]').click();
    else if (event.code === 'Space') { event.preventDefault(); setPlaying(!playing); }
  });

  // Boucle : simulation et rafraîchissement.
  let last = performance.now();
  let accumulator = 0;
  function frame(now) {
    const dt = Math.min(0.25, (now - last) / 1000);
    last = now;
    if (playing) {
      accumulator += dt;
      // On avance par paquets de 4 pas pour éviter d'écraser le serveur.
      if (accumulator > 1 / 30) {
        accumulator = 0;
        stepOnce(2).catch(() => setPlaying(false));
      }
    }
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);

  setInterval(() => { if (!document.hidden) refreshScene(false).catch(() => {}); }, 300);
  setInterval(() => {
    if ($('auto-render').checked && !document.hidden) renderViewport();
  }, 1400);

  log('console prête. Essayez : 2 + 2   |   sin(1)   |   random()');
  if (project && project.open) log(`projet ouvert : ${project.name} (${project.directory})`, 'ok');
}

boot().catch((err) => {
  document.body.innerHTML =
    `<pre style="padding:24px;color:#ff5d6c;font-family:monospace">Éditeur indisponible : ${err.message}\n\n` +
    `Le moteur doit servir cette page. Lancez :\n  zenigh_editor_web --port 8080</pre>`;
});
