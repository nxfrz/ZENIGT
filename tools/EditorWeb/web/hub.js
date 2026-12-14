// Écran d'accueil (Hub) : création et ouverture de projets.
// Toute la logique de fichiers vit côté moteur (C++) ; cette page ne fait que
// dialoguer avec l'API JSON et rediriger vers l'éditeur.

const $ = (id) => document.getElementById(id);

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

function setEngineState(ok) {
  const el = $('engine-state');
  if (ok) {
    el.innerHTML = '<span class="dot ok"></span> Moteur : initialisé';
  } else {
    el.innerHTML = '<span class="dot bad"></span> Moteur : injoignable';
  }
}

// Le chemin par défaut combine la racine des projets et le nom saisi.
let projectsRoot = '';
function suggestDirectory() {
  const name = $('project-name').value.trim();
  if (!projectsRoot) return;
  const sep = projectsRoot.includes('\\') ? '\\' : '/';
  const base = projectsRoot.replace(/[\\/]+$/, '');
  $('project-dir').value = name ? `${base}${sep}${name}` : base;
}

async function refreshProjects() {
  const list = $('project-list');
  try {
    const data = await api('/api/projects');
    projectsRoot = data.root || '';
    $('projects-root').textContent = projectsRoot || '—';
    $('projects-count').textContent = data.projects.length ? String(data.projects.length) : '';

    list.innerHTML = '';
    if (!data.projects.length) {
      const li = document.createElement('li');
      li.className = 'empty';
      li.textContent = 'Aucun projet pour le moment. Créez-en un ci-dessus.';
      list.appendChild(li);
    }
    for (const project of data.projects) {
      const li = document.createElement('li');
      li.className = 'project-row';
      li.innerHTML = '<span class="project-icon">▣</span>' +
                     '<span class="project-name"></span>' +
                     '<span class="project-path"></span>';
      li.querySelector('.project-name').textContent = project.name;
      li.querySelector('.project-path').textContent = project.directory;
      li.addEventListener('click', () => openProject(project.directory));
      list.appendChild(li);
    }
    if (!$('project-dir').value) suggestDirectory();
  } catch (err) {
    list.innerHTML = `<li class="empty bad">Liste indisponible : ${err.message}</li>`;
  }
}

function enterEditor() {
  window.location.href = 'editor.html';
}

async function openProject(directory) {
  try {
    await api('/api/project/open', { directory });
    enterEditor();
  } catch (err) {
    $('create-hint').textContent = 'Ouverture impossible : ' + err.message;
    $('create-hint').classList.add('bad');
  }
}

async function createProject(event) {
  event.preventDefault();
  const name = $('project-name').value.trim();
  const directory = $('project-dir').value.trim();
  const button = $('btn-create');
  button.disabled = true;
  $('create-hint').classList.remove('bad');
  $('create-hint').textContent = 'Création…';
  try {
    await api('/api/project/create', { name, directory });
    // Accès direct au moteur : on entre dans l'éditeur sans étape intermédiaire.
    enterEditor();
  } catch (err) {
    $('create-hint').textContent = 'Création impossible : ' + err.message;
    $('create-hint').classList.add('bad');
    button.disabled = false;
  }
}

async function boot() {
  // L'utilisateur qui édite le dossier à la main ne doit plus être écrasé.
  let dirtyDir = false;
  try {
    const stats = await api('/api/scene');
    setEngineState(true);
    $('version').textContent = stats.version || $('version').textContent;
    // Un projet déjà ouvert côté moteur : le bouton y mène directement.
    const project = await api('/api/project');
    if (project.open) {
      $('btn-editor').disabled = false;
      $('btn-editor').textContent = `Continuer « ${project.name} »`;
      $('project-name').value = project.name;
      $('project-dir').value = project.directory;
    }
  } catch {
    setEngineState(false);
  }

  $('btn-suggest').addEventListener('click', suggestDirectory);
  $('project-name').addEventListener('input', () => { if (!dirtyDir) suggestDirectory(); });
  $('create-form').addEventListener('submit', createProject);
  $('btn-editor').addEventListener('click', enterEditor);
  $('project-dir').addEventListener('input', () => { dirtyDir = true; });

  await refreshProjects();
}

boot();
