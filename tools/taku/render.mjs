#!/usr/bin/env node
import { createServer } from 'node:http';
import { readFile, writeFile, mkdir, access } from 'node:fs/promises';
import { dirname, extname, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import { chromium } from 'playwright-core';
import gifenc from 'gifenc';

const { GIFEncoder, quantize, applyPalette } = gifenc;
const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '../..');
const OUTPUT = resolve(ROOT, 'assets/images/taku');
const PREVIEW = resolve(ROOT, 'build/taku-preview');
const WIDTH = 160, HEIGHT = 216, FRAMES = 72, STRIDE = WIDTH * HEIGHT * 2;
const sha256 = data => createHash('sha256').update(data).digest('hex');
const imageData = url => Buffer.from(url.split(',')[1], 'base64');
const types = { '.html': 'text/html', '.mjs': 'text/javascript', '.js': 'text/javascript', '.json': 'application/json', '.glb': 'model/gltf-binary', '.wasm': 'application/wasm' };

async function browserPath() {
  if (process.env.CHROME_PATH) return process.env.CHROME_PATH;
  for (const candidate of ['/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser', '/usr/bin/google-chrome']) {
    try { await access(candidate); return candidate; } catch {}
  }
  throw new Error('Chrome/Chromium is required. Set CHROME_PATH to its executable.');
}

const sourceManifest = JSON.parse(await readFile(new URL('./sources.json', import.meta.url), 'utf8'));
for (const source of sourceManifest.files) {
  const bytes = await readFile(resolve(ROOT, 'assets/models/taku', source.file));
  if (sha256(bytes) !== source.sha256) throw new Error(`Source checksum differs: ${source.file}`);
}
await Promise.all([mkdir(OUTPUT, { recursive: true }), mkdir(PREVIEW, { recursive: true })]);
const server = createServer(async (request, response) => {
  try {
    const path = resolve(ROOT, '.' + decodeURIComponent(new URL(request.url, 'http://localhost').pathname));
    if (!path.startsWith(ROOT + sep)) throw new Error('Path outside repository');
    response.writeHead(200, { 'Content-Type': types[extname(path)] ?? 'application/octet-stream' });
    response.end(await readFile(path));
  } catch {
    if (!response.headersSent) response.writeHead(404);
    response.end();
  }
});
await new Promise((resolve, reject) => { server.once('error', reject); server.listen(0, '127.0.0.1', resolve); });
let browser;
try {
  browser = await chromium.launch({ executablePath: await browserPath(), headless: true,
    args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--force-color-profile=srgb'] });
  const page = await browser.newPage({ viewport: { width: WIDTH * 3, height: HEIGHT * 3 }, deviceScaleFactor: 1 });
  page.on('pageerror', error => console.error(error));
  await page.goto(`http://127.0.0.1:${server.address().port}/tools/taku/scene.html`, { waitUntil: 'networkidle' });
  await page.waitForFunction(() => window.takuReady || window.takuError, null, { timeout: 60000 });
  const error = await page.evaluate(() => window.takuError);
  if (error) throw new Error(error);
  const info = await page.evaluate(() => window.takuInfo);
  if (info.width !== WIDTH || info.height !== HEIGHT || info.frames !== FRAMES) throw new Error('Scene/packer contract mismatch');
  const packed = Buffer.alloc(STRIDE * FRAMES), rgbaFrames = [], pngs = [], frameHashes = [];
  for (let frame = 0; frame < FRAMES; frame++) {
    const result = await page.evaluate(n => window.renderFrame(n), frame);
    const rgba = Buffer.from(result.rgba, 'base64');
    if (rgba.length !== WIDTH * HEIGHT * 4) throw new Error(`Invalid frame ${frame}`);
    // Top-to-bottom rows, left-to-right pixels. R5 G6 B5 words are little endian.
    for (let pixel = 0; pixel < WIDTH * HEIGHT; pixel++) {
      const i = pixel * 4;
      const word = (rgba[i] >> 3) << 11 | (rgba[i + 1] >> 2) << 5 | (rgba[i + 2] >> 3);
      packed.writeUInt16LE(word, frame * STRIDE + pixel * 2);
      // Preview the exact quantized RGB565 colors that the firmware displays.
      rgba[i] = Math.round((word >> 11) * 255 / 31);
      rgba[i + 1] = Math.round(((word >> 5) & 63) * 255 / 63);
      rgba[i + 2] = Math.round((word & 31) * 255 / 31);
      rgba[i + 3] = 255;
    }
    const frameBytes = packed.subarray(frame * STRIDE, (frame + 1) * STRIDE);
    let visible = 0;
    for (let y = 0; y < HEIGHT; y++) for (let x = 0; x < WIDTH; x++) {
      const word = frameBytes.readUInt16LE((y * WIDTH + x) * 2);
      if ((x < 4 || x >= WIDTH - 4 || y < 4 || y >= HEIGHT - 4) && word !== 0x0841)
        throw new Error(`Frame ${frame} clips its clear border at ${x},${y} (0x${word.toString(16)})`);
      if (word !== 0x0841) visible++;
    }
    if (visible < 2000) throw new Error(`Frame ${frame} is empty or unexpectedly small`);
    frameHashes.push(sha256(frameBytes));
    rgbaFrames.push(rgba);
    const png = await page.evaluate(({ bytes, width, height }) => {
      const canvas = document.createElement('canvas'); canvas.width = width; canvas.height = height;
      const raw = Uint8ClampedArray.from(atob(bytes), x => x.charCodeAt(0));
      canvas.getContext('2d').putImageData(new ImageData(raw, width, height), 0, 0);
      return canvas.toDataURL();
    }, { bytes: rgba.toString('base64'), width: WIDTH, height: HEIGHT });
    pngs.push(png);
    await writeFile(resolve(PREVIEW, `frame-${String(frame).padStart(2, '0')}.png`), imageData(png));
    if (frame === 0) {
      await writeFile(resolve(OUTPUT, 'front.png'), imageData(png));
      await writeFile(resolve(PREVIEW, 'front-high.png'), imageData(result.highPng));
    }
    if (frame % 12 === 0) console.log(`Rendered ${frame + 1}/${FRAMES}`);
  }
  const palette = quantize(Buffer.concat(rgbaFrames), 256, { format: 'rgb565' });
  const gif = GIFEncoder();
  for (let frame = 0; frame < FRAMES; frame++) {
    gif.writeFrame(applyPalette(rgbaFrames[frame], palette, 'rgb565'), WIDTH, HEIGHT,
      { palette, delay: [80, 80, 90][frame % 3], repeat: 0 });
  }
  gif.finish();
  await writeFile(resolve(PREVIEW, 'turntable.gif'), gif.bytes());
  const sheet = await page.evaluate(async ({ pngs, width, height }) => {
    const canvas = document.createElement('canvas');
    const cellW = width * 2 + 24, cellH = height * 2 + 40;
    canvas.width = cellW * 4; canvas.height = cellH * 3;
    const ctx = canvas.getContext('2d');
    ctx.fillStyle = '#080a0d'; ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.imageSmoothingEnabled = false;
    for (let n = 0; n < 12; n++) {
      const img = new Image(); img.src = pngs[n * 6]; await img.decode();
      const x = (n % 4) * cellW, y = Math.floor(n / 4) * cellH;
      ctx.drawImage(img, x + 12, y + 8, width * 2, height * 2);
      ctx.fillStyle = '#cda76b'; ctx.font = '14px monospace'; ctx.textAlign = 'center';
      ctx.fillText(`${String(n * 30).padStart(3, '0')}°  /  FRAME ${String(n * 6).padStart(2, '0')}`, x + cellW / 2, y + cellH - 12);
    }
    return canvas.toDataURL();
  }, { pngs, width: WIDTH, height: HEIGHT });
  await writeFile(resolve(PREVIEW, 'contact-sheet.png'), imageData(sheet));
  const manifest = {
    schema: 'ai-passport.taku-turntable.v1',
    width: WIDTH, height: HEIGHT, frame_count: FRAMES, frame_bytes: STRIDE,
    pixel_format: 'RGB565', byte_order: 'little', row_order: 'top-to-bottom',
    rotation_step_degrees: 5, view_frames: { front: 0, side: 18, rear: 36, other_side: 54 },
    background_srgb: '#080a0d', background_rgb565: '0x0841',
    binary_file: 'turntable.rgb565', binary_bytes: packed.length, sha256: sha256(packed),
    frame_sha256: frameHashes,
    source_file: '../../../tools/taku/sources.json',
    source_sha256: Object.fromEntries(sourceManifest.files.map(source => [source.file, source.sha256])),
    render: { three: '0.187.0', chromium: browser.version(), supersampling: 3,
      style: info.style,
      appearance_references: info.appearanceReferences,
      projection: 'orthographic', camera_position: [4, 0.28, 0],
      half_height: info.halfHeight, mesh_count: info.meshCount, minimum_border_pixels: 8 },
  };
  await writeFile(resolve(OUTPUT, 'turntable.rgb565'), packed);
  await writeFile(resolve(OUTPUT, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n');
  console.log(`Wrote ${packed.length} bytes; SHA-256 ${manifest.sha256}`);
} finally {
  await browser?.close();
  await new Promise(resolve => server.close(resolve));
}
