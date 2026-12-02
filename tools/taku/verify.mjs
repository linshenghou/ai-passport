#!/usr/bin/env node
import { readFile } from 'node:fs/promises';
import { resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import assert from 'node:assert/strict';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..');
const directory = resolve(root, 'assets/images/taku');
const metadata = JSON.parse(await readFile(resolve(directory, 'manifest.json'), 'utf8'));
const pixels = await readFile(resolve(directory, metadata.binary_file));
assert.equal(metadata.width, 160);
assert.equal(metadata.height, 216);
assert.equal(metadata.frame_count, 72);
assert.equal(metadata.frame_bytes, 160 * 216 * 2);
assert.equal(metadata.pixel_format, 'RGB565');
assert.equal(metadata.byte_order, 'little');
assert.equal(pixels.length, 4_976_640);
assert.equal(metadata.binary_bytes, pixels.length);
assert.equal(createHash('sha256').update(pixels).digest('hex'), metadata.sha256);
assert.deepEqual(metadata.view_frames, { front: 0, side: 18, rear: 36, other_side: 54 });
assert.equal(metadata.frame_sha256.length, 72);
for (const [file, hash] of Object.entries(metadata.source_sha256)) {
  const source = await readFile(resolve(root, 'assets/models/taku', file));
  assert.equal(createHash('sha256').update(source).digest('hex'), hash, `Source checksum differs: ${file}`);
}
const hashes = new Set();
for (let frame = 0; frame < 72; frame++) {
  const bytes = pixels.subarray(frame * metadata.frame_bytes, (frame + 1) * metadata.frame_bytes);
  const hash = createHash('sha256').update(bytes).digest('hex');
  assert.equal(hash, metadata.frame_sha256[frame], `Frame ${frame} checksum differs`);
  hashes.add(hash);
  let visible = 0;
  for (let y = 0; y < 216; y++) for (let x = 0; x < 160; x++) {
    const word = bytes.readUInt16LE((y * 160 + x) * 2);
    if (x < 4 || x >= 156 || y < 4 || y >= 212) assert.equal(word, 0x0841, `Frame ${frame} clips its margin at ${x},${y}`);
    if (word !== 0x0841) visible++;
  }
  assert.ok(visible > 2000, `Frame ${frame} is empty or unexpectedly small`);
}
assert.equal(hashes.size, 72, 'All rotation frames must be distinct');
console.log('Taku assets: PASS (72 distinct frames, RGB565 LE size/hash, uniform clear border)');
