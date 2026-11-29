import { readFile, writeFile } from 'node:fs/promises';
import { resolve, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const dataDir = dirname(fileURLToPath(import.meta.url));
const exampleDir = resolve(dataDir, '..');
const serviceRoot = process.argv[2]
  ? resolve(process.argv[2])
  : resolve(dataDir, '../../../../../nice_gfx_service');
const load = file => import(pathToFileURL(resolve(serviceRoot, 'packages/html-ui', file)).href);
const { compileProject } = await load('src/index.js');
const { validateHardware } = await load('hardware.mjs');
const projectFile = resolve(dataDir, 'project.gfx.json');
const project = JSON.parse(await readFile(projectFile, 'utf8'));
const page = project.pages.find(({ id }) => id === 'home');
if (!page) throw new Error('Missing camera page');
page.html = await readFile(resolve(dataDir, 'home.html'), 'utf8');
page.css = await readFile(resolve(dataDir, 'home.css'), 'utf8');
const hardwareErrors = validateHardware(project);
if (hardwareErrors.length) throw new Error(hardwareErrors.join('\n'));
const compiled = compileProject(project);
if (!compiled.ok) throw new Error(compiled.diagnostics.map(d => `${d.severity} ${d.code}: ${d.message}`).join('\n'));
const expected = ['preview', 'status', 'fps', 'detect', ...Array.from({ length: 4 }, (_, i) => `box${i}`), ...Array.from({ length: 4 }, (_, i) => `label${i}`)];
const cameraPage = compiled.pages.find(({ id }) => id === page.id);
if (!cameraPage) throw new Error('Missing compiled camera page');
const nodes = new Map(cameraPage.nodes.map(node => [node.id, node]));
for (const id of expected) if (!nodes.has(id)) throw new Error(`Missing public ID ${id}`);
for (const node of nodes.values()) {
  if (node.x < 0 || node.y < 0 || node.x + node.width > 480 || node.y + node.height > 480) throw new Error(`Out of screen: ${node.id}`);
}
const preview = nodes.get('preview');
if (preview.x !== 80 || preview.y !== 96 || preview.width !== 320 || preview.height !== 240 || !preview.mediaDynamic) throw new Error('Invalid camera viewport');
for (let i = 0; i < 4; ++i) for (const prefix of ['box', 'label']) {
  if (!nodes.get(`${prefix}${i}`).runtimeHidden) throw new Error(`${prefix}${i} must start hidden`);
}
await writeFile(projectFile, JSON.stringify(project, null, 2) + '\n');
await writeFile(resolve(exampleDir, 'ui.h'), compiled.uiHeader);
await writeFile(resolve(dataDir, 'ui-build-report.json'), JSON.stringify({
  compiler: '@nice-gfx/html-ui', hardwareErrors, diagnostics: compiled.diagnostics,
  stats: compiled.stats,
  viewport: { x: preview.x, y: preview.y, width: preview.width, height: preview.height },
  publicElements: Object.fromEntries(expected.map(id => {
    const n = nodes.get(id); return [id, { kind: n.kind, x: n.x, y: n.y, width: n.width, height: n.height, hidden: !!n.runtimeHidden }];
  })),
}, null, 2) + '\n');
console.log(JSON.stringify({ ok: compiled.ok, pages: compiled.stats.pages, nodes: compiled.stats.nodes, diagnostics: compiled.diagnostics, viewport: { x: preview.x, y: preview.y, width: preview.width, height: preview.height }, serviceRoot, exampleDir, dataDir }, null, 2));
