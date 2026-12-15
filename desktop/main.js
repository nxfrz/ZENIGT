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
const { startEngine } = require('./engine');

const isWindows = process.platform === 'win32';
let engine = null;
let mainWindow = null;

function projectsDirectory() {
  return path.join(app.getPath('documents'), 'ZENIGH Projects');
}

async function boot() {
  engine = await startEngine({
    resourcesPath: process.resourcesPath,
    appDir: __dirname,
    projectsDir: projectsDirectory(),
  });
  engine.child.on('exit', (code) => {
    if (app.isQuitting || !mainWindow) return;
    dialog.showErrorBox('ZENIGH Studio', `Le moteur s'est arrêté (code ${code}).`);
    app.quit();
  });
  createWindow(engine.url);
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
        { label: 'Dépôt du projet', click: () => shell.openExternal('https://github.com/nxfrz/ZENIGT') },
        { label: 'Dossier des projets', click: () => shell.openPath(projectsDirectory()) },
      ],
    },
  ]));
}

app.isQuitting = false;

app.whenReady().then(async () => {
  try {
    await boot();
  } catch (err) {
    dialog.showErrorBox('ZENIGH Studio', String(err.message || err));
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
