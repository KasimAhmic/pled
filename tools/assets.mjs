import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { gzipSync } from 'node:zlib';

import { transform } from 'lightningcss';
import { rolldown } from 'rolldown';

const directory = resolve(process.argv[2]);

await mkdir(directory, { recursive: true });

const bundle = await rolldown({ input: 'web/app.ts' });

const { output } = await bundle.generate({ format: 'iife', minify: true });

await bundle.close();

const html = (await readFile('web/index.html', 'utf8')).replace(/>\s+</g, '><').trim();

const css = transform({ filename: 'style.css', code: await readFile('web/style.css'), minify: true }).code;

const assets = { index: Buffer.from(html), style: css, script: Buffer.from(output[0].code) };

const definitions = ['#pragma once', '#include <cstdint>', 'namespace assets {'];

for (const [name, data] of Object.entries(assets)) {
  for (const [suffix, bytes] of [
    ['', data],
    ['_gzip', gzipSync(data, { level: 9 })],
  ]) {
    const rows = [];

    for (let offset = 0; offset < bytes.length; offset += 64) {
      rows.push(Array.from(bytes.subarray(offset, offset + 64)).join(','));
    }

    definitions.push('inline constexpr std::uint8_t ' + name + suffix + '[] = {' + rows.join(',\n') + '};');
  }
}

definitions.push('}');

await writeFile(resolve(directory, 'web_assets.hpp'), definitions.join('\n'));
