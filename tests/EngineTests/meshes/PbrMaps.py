# Генератор фикстуры PbrMaps.gltf: квад 2x2 в XY (нормаль +Z) из двух половин - материал
# PBR с вшитыми (data-URI) картами base / ORM (metallic-roughness + occlusion) / emission /
# нормалей и материал без карт.
#
#   python tests/EngineTests/meshes/PbrMaps.py tests/EngineTests/meshes/PbrMaps.gltf
import base64, json, struct, sys, zlib


def png(w, h, rgba_rows):
    raw = b''.join(b'\x00' + bytes(sum(row, ())) for row in rgba_rows)
    def chunk(t, d):
        c = struct.pack('>I', len(d)) + t + d
        return c + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def uri(data):
    return 'data:image/png;base64,' + base64.b64encode(data).decode()


base   = png(2, 1, [[(255, 255, 255, 255), (128, 128, 128, 255)]])
orm    = png(2, 1, [[(255, 255, 0, 255), (0, 64, 255, 255)]])      # R occlusion, G roughness, B metallic
emis   = png(2, 1, [[(0, 0, 0, 255), (255, 128, 0, 255)]])
normal = png(2, 1, [[(128, 128, 255, 255), (128, 191, 238, 255)]])  # ровная | наклон вверх по картинке

# Два квада: x [-1,0] (Pbr) и [0,1] (Plain), y [-1,1].
pos, nrm, uv, idx = [], [], [], []
for q, (x0, x1) in enumerate([(-1.0, 0.0), (0.0, 1.0)]):
    b = len(pos)
    pos += [(x0, -1, 0), (x1, -1, 0), (x1, 1, 0), (x0, 1, 0)]
    nrm += [(0, 0, 1)] * 4
    uv  += [(0, 1), (1, 1), (1, 0), (0, 0)]
    idx.append([b, b + 1, b + 2, b, b + 2, b + 3])

bin_ = b''
views, accessors = [], []
def add(data, target, comp, count, typ, mn=None, mx=None):
    global bin_
    while len(bin_) % 4: bin_ += b'\x00'
    views.append({ 'buffer': 0, 'byteOffset': len(bin_), 'byteLength': len(data), 'target': target })
    bin_ += data
    a = { 'bufferView': len(views) - 1, 'componentType': comp, 'count': count, 'type': typ }
    if mn is not None: a['min'] = mn; a['max'] = mx
    accessors.append(a)
    return len(accessors) - 1

aPos = add(b''.join(struct.pack('<3f', *p) for p in pos), 34962, 5126, len(pos), 'VEC3',
           [-1, -1, 0], [1, 1, 0])
aNrm = add(b''.join(struct.pack('<3f', *n) for n in nrm), 34962, 5126, len(nrm), 'VEC3')
aUv  = add(b''.join(struct.pack('<2f', *t) for t in uv), 34962, 5126, len(uv), 'VEC2')
aIdx = [add(b''.join(struct.pack('<H', i) for i in q), 34963, 5123, 6, 'SCALAR') for q in idx]

doc = {
    'asset': { 'version': '2.0', 'generator': 'Fire2D test fixture' },
    'scene': 0,
    'scenes': [{ 'nodes': [0] }],
    'nodes': [{ 'name': 'Quads', 'mesh': 0 }],
    'meshes': [{ 'name': 'Quads', 'primitives': [
        { 'attributes': { 'POSITION': aPos, 'NORMAL': aNrm, 'TEXCOORD_0': aUv }, 'indices': aIdx[0], 'material': 0 },
        { 'attributes': { 'POSITION': aPos, 'NORMAL': aNrm, 'TEXCOORD_0': aUv }, 'indices': aIdx[1], 'material': 1 },
    ]}],
    'materials': [
        { 'name': 'Pbr',
          'pbrMetallicRoughness': { 'baseColorTexture': { 'index': 0 }, 'metallicFactor': 1.0,
                                    'roughnessFactor': 0.5, 'metallicRoughnessTexture': { 'index': 1 } },
          'occlusionTexture': { 'index': 1, 'strength': 0.5 },
          'emissiveTexture': { 'index': 2 }, 'emissiveFactor': [1.0, 1.0, 1.0],
          'normalTexture': { 'index': 3, 'scale': 0.75 } },
        { 'name': 'Plain',
          'pbrMetallicRoughness': { 'baseColorFactor': [0.2, 0.4, 0.6, 1.0], 'metallicFactor': 0.0,
                                    'roughnessFactor': 1.0 } },
    ],
    'textures': [{ 'source': 0 }, { 'source': 1 }, { 'source': 2 }, { 'source': 3 }],
    'images': [{ 'name': 'base', 'uri': uri(base) }, { 'name': 'orm', 'uri': uri(orm) },
               { 'name': 'emission', 'uri': uri(emis) }, { 'name': 'normal', 'uri': uri(normal) }],
    'buffers': [{ 'byteLength': len(bin_),
                  'uri': 'data:application/octet-stream;base64,' + base64.b64encode(bin_).decode() }],
    'bufferViews': views,
    'accessors': accessors,
}
out = sys.argv[1]
open(out, 'w', encoding='utf-8', newline='\n').write(json.dumps(doc, indent=1) + '\n')
print('written', out)
