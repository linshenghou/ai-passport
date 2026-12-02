#!/usr/bin/env node
import { readFile, writeFile, mkdir } from 'node:fs/promises';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';

const directory = resolve(dirname(fileURLToPath(import.meta.url)), '../../assets/models/taku');
const manifest = JSON.parse(await readFile(new URL('./sources.json', import.meta.url), 'utf8'));
await mkdir(directory, { recursive: true });
for (const source of manifest.files) {
  const response = await fetch(source.url);
  if (!response.ok) throw new Error(`${response.status}: ${source.url}`);
  const data = source.encoding === 'base64' ? Buffer.from((await response.text()).trim(), 'base64') : Buffer.from(await response.arrayBuffer());
  const hash = createHash('sha256').update(data).digest('hex');
  if (hash !== source.sha256) throw new Error(`Upstream asset changed: ${source.file}; inspect before updating the source manifest`);
  await writeFile(resolve(directory, source.file), data);
  console.log(`${source.file}: verified ${hash}`);
}
