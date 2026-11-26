import { readFile, writeFile } from 'node:fs/promises';
import { deflateSync, inflateSync } from 'node:zlib';
import assert from 'node:assert/strict';

const original = await readFile(new URL('./UnifontCN.inc', import.meta.url), 'utf8');
function values(name) {
  const match = original.match(new RegExp(`${name}\\[\\][^=]+=[ ]*\\{([^}]+)\\}`));
  assert(match, `Missing Unifont table ${name}`);
  return Array.from(match[1].matchAll(/0x([0-9a-f]+)/gi), item => parseInt(item[1], 16));
}

const bitmap = Buffer.from(values('unifontCNBitmap'));
const codepoints = values('unifontCNCodepoints');
assert.equal(bitmap.length, 32 * codepoints.length);
const index = [];
let previous = 0;
for (const point of codepoints) {
  let delta = point - previous;
  assert(delta > 0 && point <= 0xffff, 'Expected strictly sorted 16-bit codepoints');
  while (delta >= 0x80) {
    index.push(0x80 | (delta & 0x7f));
    delta >>>= 7;
  }
  index.push(delta);
  previous = point;
}

const indexBytes = codepoints.length * 2;
const indexOffset = bitmap.length + indexBytes - index.length;
const payload = Buffer.concat([bitmap, Buffer.alloc(indexBytes - index.length), Buffer.from(index)]);
const packed = deflateSync(payload, { level: 9 });
const decoded = inflateSync(packed);
assert.deepEqual(decoded.subarray(0, bitmap.length), bitmap);
let at = indexOffset;
previous = 0;
for (let i = 0; i < codepoints.length; i++) {
  let delta = 0;
  for (let shift = 0; ; shift += 7) {
    assert(shift <= 14 && at < decoded.length);
    const token = decoded[at++];
    delta |= (token & 0x7f) << shift;
    if (!(token & 0x80)) break;
  }
  previous += delta;
  assert.equal(previous, codepoints[i]);
  const output = bitmap.length + 2 * i;
  assert(output + 2 <= at, 'In-place indexing must not overwrite unread bytes');
  decoded.writeUInt16LE(previous, output);
}
assert.equal(at, decoded.length);

const rows = [];
for (let offset = 0; offset < packed.length; offset += 16) {
  const bytes = [...packed.subarray(offset, offset + 16)];
  rows.push(`  ${bytes.map(byte => `0x${byte.toString(16).padStart(2, '0')}`).join(', ')},`);
}
const result = `// Generated from UnifontCN.inc by pack-unifont-s31.mjs.
// GNU Unifont 16.0.04, SIL OFL 1.1. See Fonts/licenses/ and Fonts/README.md.
static constexpr size_t packedUnifontGlyphCount = ${codepoints.length};
static constexpr size_t packedUnifontBitmapBytes = ${bitmap.length};
static constexpr size_t packedUnifontIndexOffset = ${indexOffset};
static constexpr size_t packedUnifontOutputBytes = ${payload.length};
static const uint8_t packedUnifontData[] PROGMEM = {
${rows.join('\n')}
};
`;
const destination = new URL('./UnifontCNPacked.inc', import.meta.url);
if (process.argv.includes('--check')) assert.equal(await readFile(destination, 'utf8'), result);
else await writeFile(destination, result);
console.log(`Verified ${codepoints.length} Unifont glyphs, ${payload.length} → ${packed.length} bytes`);
