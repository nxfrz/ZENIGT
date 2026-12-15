// Démarrage du moteur pour l'application de bureau.
//
// Isolé de tout code Electron : cette partie est la seule qui puisse échouer
// silencieusement au lancement (mauvais dossier, moteur qui ne répond pas,
// port jamais écrit). Elle est donc testable directement avec Node.
'use strict';

const { spawn } = require('node:child_process');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

const isWindows = process.platform === 'win32';

// Dossiers essayés, dans l'ordre : installation empaquetée, puis arbre de
// compilation courant (développement).
function candidateDirectories({ resourcesPath, appDir, engineDir } = {}) {
  const dirs = [];
  // ZENIGH_ENGINE_DIR : pratique en développement et en intégration continue
  // pour désigner un dossier de compilation sans installer l'application.
  const forced = engineDir || process.env.ZENIGH_ENGINE_DIR;
  if (forced) dirs.push(forced);
  if (resourcesPath) dirs.push(path.join(resourcesPath, 'engine'));
  if (appDir) {
    dirs.push(
      path.join(appDir, 'engine'),
      path.join(appDir, '..', 'build'),
      path.join(appDir, '..', 'build', 'Release'),
      path.join(appDir, '..', 'build', 'bin'),
      path.join(appDir, '..', 'out', 'build')
    );
  }
  return dirs;
}

function findEngine(options = {}) {
  const exeName = isWindows ? 'zenigh_editor_web.exe' : 'zenigh_editor_web';
  for (const dir of candidateDirectories(options)) {
    const exe = path.join(dir, exeName);
    if (fs.existsSync(exe)) {
      return { exe, dir, webRoot: path.join(dir, 'web') };
    }
  }
  return null;
}

// Le moteur choisit son port et l'écrit dans un fichier : on attend ce fichier
// plutôt que de parier sur un port fixe.
function waitForUrl(urlFile, timeoutMs = 25000, intervalMs = 60) {
  const started = Date.now();
  return new Promise((resolve, reject) => {
    const poll = () => {
      try {
        const text = fs.readFileSync(urlFile, 'utf8').trim();
        if (text.startsWith('http')) return resolve(text);
      } catch { /* pas encore écrit */ }
      if (Date.now() - started > timeoutMs) {
        return reject(new Error("le moteur n'a pas écrit son adresse à temps"));
      }
      setTimeout(poll, intervalMs);
    };
    poll();
  });
}

// Lance le moteur et renvoie son adresse locale. Rien n'est exposé au réseau :
// le serveur n'écoute que sur la boucle locale, et l'utilisateur n'a jamais à
// voir cette adresse.
async function startEngine({ resourcesPath, appDir, engineDir, projectsDir, extraArgs = [], timeoutMs } = {}) {
  const engine = findEngine({ resourcesPath, appDir, engineDir });
  if (!engine) {
    throw new Error("zenigh_editor_web est introuvable (application incomplète ?)");
  }
  const urlFile = path.join(os.tmpdir(), `zenigh_studio_${process.pid}_${Date.now()}.url`);
  try { fs.unlinkSync(urlFile); } catch { /* absent */ }

  // 127.0.0.1 : le serveur du moteur n'est joignable que par cette machine.
  // Une application de bureau ne doit rien exposer sur le réseau local.
  const args = ['--port', '0', '--bind', '127.0.0.1', '--url-file', urlFile];
  if (projectsDir) args.push('--projects-dir', projectsDir);
  if (fs.existsSync(engine.webRoot)) args.push('--webroot', engine.webRoot);
  args.push(...extraArgs);

  const child = spawn(engine.exe, args, {
    cwd: engine.dir,
    stdio: ['ignore', 'pipe', 'pipe'],
    windowsHide: true,
  });
  let stderr = '';
  child.stderr.on('data', (chunk) => { stderr += chunk.toString(); });

  const cleanup = () => {
    try { child.kill(); } catch { /* déjà arrêté */ }
    try { fs.unlinkSync(urlFile); } catch { /* déjà consommé */ }
  };

  try {
    const url = await waitForUrl(urlFile, timeoutMs);
    return { url, child, cleanup, stderr: () => stderr };
  } catch (err) {
    cleanup();
    throw new Error(`${err.message}${stderr ? ' — ' + stderr.trim() : ''}`);
  }
}

module.exports = { findEngine, waitForUrl, startEngine, candidateDirectories };
