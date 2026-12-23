// Loopback-only smoke test for the patched Companion. No real captures or devices.
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { createServer } from 'node:http';
import { createRequire } from 'node:module';
import { fileURLToPath, pathToFileURL } from 'node:url';

const app = new URL('../t3k-diy-pedal/app/', import.meta.url);
const require = createRequire(new URL('package.json', app));
const { createServer: viteServer } = await import(new URL('dist/node/index.js', pathToFileURL(require.resolve('vite/package.json'))));
const pairing = randomBytes(16).toString('hex');
const bank = Buffer.alloc(320);
bank.write('NAMP');
bank.writeUInt32LE(2, 4);
bank.writeUInt32LE(4, 8);
let posts = 0;
let polls = 0;
const pedal = createServer(async (req, res) => {
  if (req.headers['x-daisy-pairing'] !== pairing) return res.writeHead(403).end();
  res.setHeader('X-Daisy-Transfer', '1');
  if (req.method === 'POST' && req.url === '/presets') {
    posts++;
    const parts = [];
    for await (const chunk of req) parts.push(chunk);
    const body = Buffer.concat(parts);
    if (req.headers['x-daisy-upload'] !== '1' || !body.includes(bank)
        || !body.includes('name="preset"') || !body.toString().endsWith('--\r\n')) {
      return res.writeHead(400).end('Invalid multipart upload');
    }
    return res.writeHead(202).end('Upload received.');
  }
  if (req.method === 'GET' && req.url === '/presets/status') {
    if (++polls === 1) return res.destroy();
    return res.end('installed\nPreset bank saved and active.\n');
  }
  res.writeHead(404).end();
});
const listen = server => new Promise((resolve, reject) => {
  server.once('error', reject);
  server.listen(0, '127.0.0.1', () => resolve('127.0.0.1:' + server.address().port));
});
let vite, proxy;
try {
  const host = await listen(pedal);
  vite = await viteServer({
    root: fileURLToPath(app), configFile: false, envFile: false,
    server: { middlewareMode: true, hmr: false }, optimizeDeps: { noDiscovery: true },
    esbuild: { jsx: 'automatic' },
  });
  const { analyzeNamFile, buildBankImage, emptyPresets } = await vite.ssrLoadModule('/src/lib/flash.ts');
  // Synthetic metadata only. The rate checks do not require a playable capture.
  const model = { architecture: 'WaveNet', config: { layers: [] }, weights: [] };
  const analyze = capture => analyzeNamFile(JSON.stringify(capture));
  const container = inner => ({
    architecture: 'SlimmableContainer', sample_rate: 48000,
    config: { submodels: [{ max_value: 1, model: inner }] },
  });
  const valid = analyze(container(model));
  assert.throws(() => analyze(model), /missing.*48 kHz/);
  assert.throws(() => analyze({ ...model, sample_rate: 44100 }), /44100.*48 kHz/);
  assert.throws(() => analyze(container({ ...model, sample_rate: 96000 })), /96000.*48 kHz/);
  const presets = emptyPresets();
  const good = { namJson: valid.namJson, model: { id: 1, name: 'Test' } };
  const bad = { ...good, namJson: { ...model, sample_rate: 44100 } };
  const build = () => buildBankImage(presets, assert.fail, 128 * 1024);
  presets[0].nam = bad;
  await assert.rejects(build(), /44100.*48 kHz/);
  presets[0].nam = good;
  presets[0].nam2 = bad;
  await assert.rejects(build(), /44100.*48 kHz/);
  presets[0].nam2 = good;
  assert.ok((await build()).length > 320);

  const { Pedal } = await vite.ssrLoadModule('/src/components/Pedal.tsx');
  const panel = require('react-dom/server').renderToStaticMarkup(
    require('react').createElement(Pedal, { presets, selected: 0, firmwareVersion: 'test' }),
  );
  assert.match(panel, /Send to Pedal/);
  assert.match(panel, /Export preset bank/);
  assert.match(panel, /Sync from pedal \(USB\)/);
  assert.doesNotMatch(panel, /Flash via USB|Flash to pedal|Install firmware/i);
  console.log('Passed: capture rates, both NAM slots and wireless controls.');

  const { pedalUpload } = await vite.ssrLoadModule('/pedal-upload.ts');
  const middlewares = {
    use(route, handler) {
      assert.equal(route, '/pedal/send');
      proxy = createServer(handler);
    },
  };
  pedalUpload(host, pairing).configureServer({ middlewares });
  const origin = 'http://' + await listen(proxy);
  const send = body => fetch(origin + '/pedal/send', {
    method: 'POST', headers: { Origin: origin, 'Content-Type': 'application/octet-stream' },
    body, signal: AbortSignal.timeout(8000),
  });
  assert.equal((await send(Buffer.alloc(320))).status, 400);
  assert.equal(posts, 0);
  const reply = await send(bank);
  assert.equal(await reply.text(), 'Preset bank saved and active.');
  assert.equal(reply.status, 200);
  assert.equal(posts, 1);
  assert.equal(polls, 2);
  console.log('Passed: invalid bank blocked, one upload, two status checks.');
} finally {
  proxy?.close();
  pedal.close();
  await vite?.close();
}
