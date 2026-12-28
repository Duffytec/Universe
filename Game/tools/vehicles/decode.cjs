// Off-line only. Meshoptimizer and the Basis Universal glue shipped by
// three.js unpack the approved CC0 inputs in a private build directory.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const { MeshoptDecoder } = require('meshoptimizer');
const [, , input, dir] = process.argv;
const put = (name, data) => fs.writeFileSync(path.join(dir, name), data);

async function decode() {
    const src = fs.readFileSync(input);
    const meta = src.readUInt32LE(12);
    const doc = JSON.parse(src.subarray(20, 20 + meta));
    const data = src.subarray(28 + meta);
    if (doc.asset.generator !== 'tevy.dev' || !doc.asset.copyright.includes('CC0 1.0')) {
        throw Error('Unsupported GLB input');
    }
    const files = path.join(path.dirname(require.resolve('three')), '../examples/jsm/libs/basis');
    // three.js marks the whole package as ES modules. This file is the
    // CommonJS Emscripten distribution, so give it the correct extension.
    put('basis.cjs', fs.readFileSync(path.join(files, 'basis_transcoder.js')));
    const init = require(path.resolve(dir, 'basis.cjs'));
    const basis = await init({ wasmBinary: fs.readFileSync(path.join(files, 'basis_transcoder.wasm')) });
    basis.initializeBasis();
    await MeshoptDecoder.ready;
    const views = doc.bufferViews.map((v, i) => {
        const e = v.extensions?.EXT_meshopt_compression;
        if (!e) return data.subarray(v.byteOffset || 0, (v.byteOffset || 0) + v.byteLength);
        if (e.byteStride * e.count !== v.byteLength || v.byteLength > 32 * 1024 * 1024) {
            throw Error('Invalid buffer size');
        }
        const decoded = Buffer.alloc(v.byteLength);
        const begin = e.byteOffset || 0;
        MeshoptDecoder.decodeGltfBuffer(decoded, e.count, e.byteStride,
            data.subarray(begin, begin + e.byteLength), e.mode, e.filter);
        put('view' + i, decoded);
        return decoded;
    });
    const textures = new Set();
    for (const m of doc.materials) {
        const base = m.pbrMetallicRoughness?.baseColorTexture;
        if (base) textures.add(base.index);
    }
    for (const i of textures) {
        const image = doc.images[doc.textures[i].extensions.KHR_texture_basisu.source];
        const f = new basis.KTX2File(new Uint8Array(views[image.bufferView]));
        try {
            const w = f.getWidth(), h = f.getHeight();
            if (!f.isValid() || w * h > 16777216 || !f.startTranscoding()) {
                throw Error('Invalid KTX2 image');
            }
            const pixels = Buffer.alloc(8 + 4 * w * h);
            pixels.writeUInt32LE(w, 0);
            pixels.writeUInt32LE(h, 4);
            if (!f.transcodeImage(pixels.subarray(8), 0, 0, 0, 13, 0, -1, -1)) {
                throw Error('Cannot transcode albedo to RGBA');
            }
            put('tex' + i, pixels);
        } finally {
            f.close();
            f.delete();
        }
    }
}
decode().catch(e => {console.error(e); process.exitCode = 1;});
