// ZENIGH Studio — application de bureau.
//
// Le moteur (C++) tourne dans son propre processus et sert l'interface ; cette
// fenêtre l'affiche comme n'importe quelle application. Aucun navigateur ne
// s'ouvre, aucune adresse n'est visible : l'utilisateur lance un programme et
// travaille dans sa fenêtre.
//
// Le serveur du moteur reste sur la boucle locale (127.0.0.1) : rien n'est
// exposé sur le réseau, et ce détail ne regarde pas l'utilisateur.
'use strict';

const { app, BrowserWindow, Menu, dialog, shell } = require('electron');
const path = require('node:path');
const fs = require('node:fs');
const os = require('node:os');
const { spawn } = require('node:child_process');
const { startEngine } = require('./engine');

const isWindows = process.platform === 'win32';
let engine = null;
let mainWindow = null;
let engineInfo = null;   // { app, engine, project } renvoyé par le moteur

function projectsDirectory() {
  return path.join(app.getPath('documents'), 'ZENIGH Projects');
}

// Identité du moteur : version et projet ouvert. Sert à l'écran « À propos » et
// à l'autotest — c'est aussi la preuve que l'application parle bien au moteur
// qu'elle embarque.
async function readEngineInfo(url, timeoutMs = 5000) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const response = await fetch(`${url}api/health`, { signal: controller.signal });
    if (!response.ok) throw new Error(`le moteur a répondu ${response.status}`);
    return await response.json();
  } finally {
    clearTimeout(timer);
  }
}

async function boot() {
  engine = await startEngine({
    resourcesPath: process.resourcesPath,
    appDir: __dirname,
    projectsDir: projectsDirectory(),
  });
  engineInfo = await readEngineInfo(engine.url).catch(() => null);
  engine.child.on('exit', (code) => {
    if (app.isQuitting || !mainWindow) return;
    dialog.showErrorBox('ZENIGH Studio', `Le moteur s'est arrêté (code ${code}).`);
    app.quit();
  });
  createWindow(engine.url);
}

// Autotest de l'application empaquetée : démarre le moteur, l'interroge, écrit
// un compte rendu et sort avec un code d'erreur le cas échéant. Il n'ouvre
// aucune fenêtre, donc il tourne en intégration continue — c'est ce qui aurait
// attrapé le plantage « Cannot find module './engine' » de la 0.4.0.
async function selftest() {
  const report = { app: app.getVersion(), ok: false };
  try {
    engine = await startEngine({
      resourcesPath: process.resourcesPath,
      appDir: __dirname,
      projectsDir: projectsDirectory(),
    });
    const health = await readEngineInfo(engine.url);
    report.engine = health.engine;
    report.product = health.app;
    report.ok = health.ok === true && typeof health.engine === 'string';
    if (!report.ok) report.error = 'réponse du moteur inattendue';
  } catch (err) {
    report.error = String((err && err.message) || err);
  } finally {
    if (engine) { try { engine.cleanup(); } catch { /* déjà arrêté */ } engine = null; }
  }
  const out = process.env.ZENIGH_SELFTEST_OUT || path.join(os.tmpdir(), 'zenigh-selftest.json');
  try { fs.writeFileSync(out, JSON.stringify(report, null, 2)); } catch { /* chemin en lecture seule */ }
  process.stdout.write(JSON.stringify(report) + '\n');
  app.exit(report.ok ? 0 : 1);
}

// Lancer un jeu construit, depuis l'application : même moteur, autre fenêtre.
async function playBuiltGame() {
  const options = { title: 'Choisir le jeu à lancer', defaultPath: projectsDirectory() };
  if (isWindows) {
    options.properties = ['openFile'];
    options.filters = [{ name: 'Jeu ZENIGH', extensions: ['exe'] }];
  } else {
    options.properties = ['openFile'];
  }
  const { canceled, filePaths } = await dialog.showOpenDialog(mainWindow, options);
  if (canceled || filePaths.length === 0) return;
  try {
    const child = spawn(filePaths[0], [], { detached: true, stdio: 'ignore', cwd: path.dirname(filePaths[0]) });
    child.on('error', (err) => dialog.showErrorBox('ZENIGH Studio', `Jeu impossible à lancer : ${err.message}`));
    child.unref();
  } catch (err) {
    dialog.showErrorBox('ZENIGH Studio', String(err.message || err));
  }
}

function createWindow(url) {
  mainWindow = new BrowserWindow({
    width: 1500,
    height: 950,
    minWidth: 1024,
    minHeight: 640,
    show: false,
    backgroundColor: '#0b0d12',
    title: 'ZENIGH Studio',
    autoHideMenuBar: true,
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      // Le viewport utilise WebGL : on ne veut pas que la carte graphique soit
      // mise en veille quand la fenêtre perd le focus.
      backgroundThrottling: false,
    },
  });

  mainWindow.once('ready-to-show', () => mainWindow.show());
  mainWindow.on('closed', () => { mainWindow = null; });
  mainWindow.loadURL(url);

  // Les liens externes (documentation) s'ouvrent dans le navigateur du système.
  mainWindow.webContents.setWindowOpenHandler(({ url: target }) => {
    if (target.startsWith('http')) shell.openExternal(target);
    return { action: 'deny' };
  });

  if (process.env.ZENIGH_SHOT) {
    // Capture de contrôle : sert à vérifier en intégration continue que la
    // fenêtre affiche bien l'éditeur.
    mainWindow.webContents.once('did-finish-load', () => {
      setTimeout(async () => {
        try {
          const image = await mainWindow.webContents.capturePage();
          require('node:fs').writeFileSync(process.env.ZENIGH_SHOT, image.toPNG());
        } catch (err) {
          console.error('capture impossible :', err.message);
        }
        app.quit();
      }, Number(process.env.ZENIGH_SHOT_DELAY || 5000));
    });
  }
}

function buildMenu() {
  Menu.setApplicationMenu(Menu.buildFromTemplate([
    {
      label: 'Fichier',
      submenu: [
        { label: 'Jouer un jeu construit…', accelerator: 'CmdOrCtrl+Shift+P', click: playBuiltGame },
        { type: 'separator' },
        { label: 'Recharger', accelerator: 'CmdOrCtrl+R', click: () => mainWindow && mainWindow.reload() },
        { type: 'separator' },
        { label: 'Quitter', accelerator: 'CmdOrCtrl+Q', role: 'quit' },
      ],
    },
    {
      label: 'Affichage',
      submenu: [
        { role: 'togglefullscreen', label: 'Plein écran' },
        { role: 'zoomIn', label: 'Agrandir' },
        { role: 'zoomOut', label: 'Réduire' },
        { role: 'resetZoom', label: 'Taille normale' },
        { type: 'separator' },
        { role: 'toggleDevTools', label: 'Outils de développement' },
      ],
    },
    {
      label: 'Aide',
      submenu: [
        {
          label: 'À propos de ZENIGH Studio',
          click: () => {
            const engineVersion = (engineInfo && engineInfo.engine) || 'inconnue';
            dialog.showMessageBox(mainWindow, {
              type: 'info',
              title: 'ZENIGH Studio',
              message: 'ZENIGH Studio',
              detail: [
                `Application ${app.getVersion()}`,
                `Moteur ${engineVersion}`,
                `Electron ${process.versions.electron} · Chromium ${process.versions.chrome}`,
                `Projets : ${projectsDirectory()}`,
              ].join('\n'),
            });
          },
        },
        { label: 'Dépôt du projet', click: () => shell.openExternal('https://github.com/nxfrz/ZENIGT') },
        { label: 'Dossier des projets', click: () => shell.openPath(projectsDirectory()) },
      ],
    },
  ]));
}

app.isQuitting = false;

app.whenReady().then(async () => {
  if (process.argv.includes('--selftest')) {
    await selftest();
    return;
  }
  try {
    await boot();
  } catch (err) {
    dialog.showErrorBox(
      'ZENIGH Studio',
      `${err.message || err}\n\nL'installation est peut-être incomplète : réinstallez ZENIGH Studio.`
    );
    app.quit();
    return;
  }
  buildMenu();
  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0 && engine) createWindow(engine.url);
  });
});

app.on('before-quit', () => { app.isQuitting = true; });

app.on('window-all-closed', () => {
  app.isQuitting = true;
  if (engine) { engine.cleanup(); engine = null; }
  app.quit();
});

process.on('exit', () => {
  if (engine) { try { engine.cleanup(); } catch { /* ignoré */ } }
});
