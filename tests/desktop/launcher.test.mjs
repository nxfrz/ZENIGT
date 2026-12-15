// Vérifie la poignée de main entre l'application et le moteur, sans Electron.
//
// C'est la partie qui casse silencieusement au lancement : mauvais dossier,
// port jamais écrit, moteur qui meurt aussitôt. On lance ici le vrai binaire du
// moteur, on attend son adresse, on vérifie qu'il sert bien l'interface, puis
// on l'arrête.
import { createRequire } from 'node:module';
import assert from 'node:assert';
import { fileURLToPath } from 'node:url';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const here = path.dirname(fileURLToPath(import.meta.url));
const require = createRequire(import.meta.url);
const repo = path.join(here, '..', '..');
const { startEngine, findEngine } = require(path.join(repo, 'desktop', 'engine.js'));

const exeName = process.platform === 'win32' ? 'zenigh_editor_web.exe' : 'zenigh_editor_web';
const engineDir = process.env.ZENIGH_ENGINE_DIR
  || [path.join(repo, 'build'), path.join(repo, 'build', 'Release'), path.join(repo, 'build', 'bin')]
    .find((dir) => fs.existsSync(path.join(dir, exeName)));

let failures = 0;
const check = async (name, fn) => {
  try {
    await fn();
    console.log(`  ok   ${name}`);
  } catch (err) {
    failures++;
    console.log(`  FAIL ${name}\n       ${err.message}`);
  }
};

// Ce contrôle ne demande pas Electron : il porte sur la façon dont
// l'application est empaquetée. En 0.4.0, `engine.js` n'était pas listé dans
// `build.files` : l'installateur démarrait puis plantait aussitôt
// (« Cannot find module './engine' »).
await check('le paquet contient tous les modules de l’application', () => {
  const appDir = path.join(repo, 'desktop');
  const pkg = JSON.parse(fs.readFileSync(path.join(appDir, 'package.json'), 'utf8'));
  const patterns = (pkg.build?.files ?? []).join(' ');
  const modules = fs.readdirSync(appDir).filter((f) => f.endsWith('.js'));
  assert.ok(modules.length > 0, 'aucun module dans desktop/');
  for (const module of modules) {
    const covered = patterns.includes('*.js') || patterns.includes(module);
    assert.ok(covered, `${module} n’est pas empaqueté (build.files = ${patterns})`);
  }
});

// Le lanceur doit aussi trouver le moteur dans l'installation réelle, où il
// n'est pas à côté de main.js mais dans resources/engine.
await check('le moteur est trouvé dans une installation empaquetée', () => {
  const fake = fs.mkdtempSync(path.join(os.tmpdir(), 'zenigh_pkg_'));
  const resources = path.join(fake, 'resources');
  fs.mkdirSync(path.join(resources, 'engine', 'web'), { recursive: true });
  fs.writeFileSync(path.join(resources, 'engine', exeName), '');
  // La variable d'environnement force un dossier de développement : on la
  // retire le temps de simuler une installation réelle.
  const forced = process.env.ZENIGH_ENGINE_DIR;
  delete process.env.ZENIGH_ENGINE_DIR;
  let found;
  try {
    found = findEngine({ resourcesPath: resources, appDir: path.join(fake, 'resources', 'app.asar') });
  } finally {
    if (forced) process.env.ZENIGH_ENGINE_DIR = forced;
  }
  assert.ok(found, 'moteur non trouvé dans resources/engine');
  assert.strictEqual(found.dir, path.join(resources, 'engine'));
  assert.strictEqual(found.webRoot, path.join(resources, 'engine', 'web'));
  fs.rmSync(fake, { recursive: true, force: true });
});

if (!engineDir) {
  console.log(`  —    moteur introuvable (${exeName}) : contrôles de démarrage ignorés`);
}

if (engineDir) await check('le moteur est trouvé à partir du dossier de l’application', () => {
  const found = findEngine({ appDir: repo, engineDir });
  assert.ok(found, 'moteur introuvable');
  assert.ok(found.exe.endsWith(exeName));
});

if (engineDir) await check('il démarre, écrit son adresse et sert l’éditeur', async () => {
  const projects = fs.mkdtempSync(path.join(os.tmpdir(), 'zenigh_projects_'));
  const engine = await startEngine({ appDir: repo, engineDir, projectsDir: projects, timeoutMs: 20000 });
  try {
    assert.match(engine.url, /^http:\/\/(127\.0\.0\.1|localhost):\d+\/$/);
    const page = await fetch(engine.url);
    assert.strictEqual(page.status, 200, `statut ${page.status}`);
    const html = await page.text();
    assert.ok(html.includes('ZENIGH'), 'la page ne contient pas ZENIGH');

    // Les fichiers de l'interface sont bien servis (c'est ce qui manquait dans
    // les premières archives).
    for (const asset of ['editor.html', 'app.js', 'viewport.js', 'viewmath.js']) {
      const res = await fetch(new URL(asset, engine.url));
      assert.strictEqual(res.status, 200, `${asset} → ${res.status}`);
    }

    // L'API répond : l'application n'affiche pas une page morte.
    const scene = await fetch(new URL('/api/scene', engine.url)).then((r) => r.json());
    assert.ok(Array.isArray(scene.entities), 'pas d’entités dans /api/scene');
  } finally {
    const exited = new Promise((resolve) => engine.child.once('exit', resolve));
    engine.cleanup();
    await Promise.race([exited, new Promise((r) => setTimeout(r, 3000))]);
    assert.ok(engine.child.killed || engine.child.exitCode !== null, 'le moteur tourne encore');
    fs.rmSync(projects, { recursive: true, force: true });
  }
});

if (engineDir) await check('un dossier moteur invalide produit une erreur claire', async () => {
  await assert.rejects(
    () => startEngine({ engineDir: path.join(os.tmpdir(), 'zenigh_absent_xyz'), timeoutMs: 1000 }),
    /introuvable/
  );
});

if (failures) {
  console.error(`\nDesktop : ${failures} échec(s)`);
  process.exit(1);
}
console.log('\nDesktop : OK');
