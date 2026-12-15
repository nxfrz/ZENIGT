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

if (!engineDir) {
  console.log(`  —    moteur introuvable (${exeName}) : test ignoré`);
  process.exit(0);
}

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

await check('le moteur est trouvé à partir du dossier de l’application', () => {
  const found = findEngine({ appDir: repo, engineDir });
  assert.ok(found, 'moteur introuvable');
  assert.ok(found.exe.endsWith(exeName));
});

await check('il démarre, écrit son adresse et sert l’éditeur', async () => {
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

await check('un dossier moteur invalide produit une erreur claire', async () => {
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
