// Vérifie que le moteur est bien réuni dans l'application avant l'empaquetage.
//
// ZENIGH Studio n'est pas une coquille : l'exécutable du moteur, le lecteur de
// jeu et l'interface doivent être présents dans `desktop/engine` pour que
// l'application installée fonctionne. Un oubli ici ne se voit qu'après
// installation, chez l'utilisateur — donc on refuse de construire.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const appDir = path.resolve(here, '..');
const engineDir = process.env.ZENIGH_ENGINE_DIR || path.join(appDir, 'engine');

const windows = process.platform === 'win32';
const exe = (name) => (windows ? `${name}.exe` : name);

const required = [
  [path.join(engineDir, exe('zenigh_editor_web')), 'moteur (zenigh_editor_web)'],
  [path.join(engineDir, exe('zenigh_player')), 'lecteur de jeu (zenigh_player)'],
  [path.join(engineDir, 'web', 'index.html'), 'interface (web/index.html)'],
  [path.join(engineDir, 'web', 'editor.html'), 'éditeur (web/editor.html)'],
  [path.join(engineDir, 'web', 'app.js'), 'éditeur (web/app.js)'],
  [path.join(appDir, 'main.js'), 'fenêtre (main.js)'],
  [path.join(appDir, 'engine.js'), 'lanceur (engine.js)'],
];

const missing = required.filter(([file]) => !fs.existsSync(file));
if (missing.length > 0) {
  console.error("ZENIGH Studio : application incomplète, empaquetage annulé.");
  for (const [, label] of missing) console.error(`  manquant : ${label}`);
  console.error(`\nDossier du moteur : ${engineDir}`);
  console.error("Construisez-le (cmake --build build --config Release --target zenigh_editor_web zenigh_player)");
  console.error("puis copiez-le dans desktop/engine/, ou indiquez ZENIGH_ENGINE_DIR.");
  process.exit(1);
}

// Le paquet doit contenir tous les modules : c'est exactement ce qui manquait
// dans la version 0.4.0 (engine.js absent de l'archive → plantage au démarrage).
const pkg = JSON.parse(fs.readFileSync(path.join(appDir, 'package.json'), 'utf8'));
const modules = fs.readdirSync(appDir).filter((f) => f.endsWith('.js'));
const patterns = (pkg.build?.files ?? []).join(' ');
if (!patterns.includes('*.js') && modules.some((m) => !patterns.includes(m))) {
  console.error(`Un module de l'application n'est pas empaqueté par "build.files" : ${patterns}`);
  process.exit(1);
}

console.log(`Application complète : ${modules.length} modules, moteur dans ${engineDir}`);
