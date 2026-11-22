# Эталон тангентов MikkTSpace для EngineTests (Tangents): Blender считает их своей
# реализацией MikkTSpace (mesh.calc_tangents), тест сверяет с ними IO::ComputeMikkTangents.
#
# Пересобрать фикстуру (Blender 4.1+):
#   blender -b --factory-startup --python tests/EngineTests/meshes/MikkTangents.py -- \
#           tests/EngineTests/meshes/MikkTangents.bin
#
# Формат (little-endian): 'MIKK', uint32 число мешей; на меш - uint32 длина имени, имя,
# uint32 число углов, затем по углу 12 float: позиция xyz, нормаль xyz, UV (сверху вниз,
# как в движке), тангент xyz, знак битангента.

import bmesh
import bpy
import struct
import sys


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def triangulated(obj):
    deps = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(obj.evaluated_get(deps))   # с модификаторами
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(me)
    bm.free()
    return me


def corners(me):
    me.calc_tangents()
    uv = me.uv_layers.active.data
    out = []
    for poly in me.polygons:
        assert poly.loop_total == 3
        for li in poly.loop_indices:
            loop = me.loops[li]
            p = me.vertices[loop.vertex_index].co
            n = me.corner_normals[li].vector
            u = uv[li].uv
            t = loop.tangent
            out.append((p.x, p.y, p.z, n.x, n.y, n.z, u.x, 1.0 - u.y, t.x, t.y, t.z, loop.bitangent_sign))
    return out


def smooth():
    bpy.ops.object.shade_smooth()


def cube():
    bpy.ops.mesh.primitive_cube_add()


def sphere():
    bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=8)   # шов развёртки, полюса
    smooth()


def suzanne():
    bpy.ops.mesh.primitive_monkey_add()                                 # неровная развёртка
    smooth()


def cylinder():
    bpy.ops.mesh.primitive_cylinder_add(vertices=12)                    # шов боковины + крышки
    smooth()


def mirrored():
    # Сетка в x [0, 2] + зеркало по X с отражением U: половины делят развёртку,
    # на линии x = 0 вершины общие, знак битангента разный.
    bpy.ops.mesh.primitive_grid_add(x_subdivisions=4, y_subdivisions=4, size=2)
    obj = bpy.context.active_object
    for v in obj.data.vertices:
        v.co.x += 1.0
        v.co.z = 0.2 * v.co.x * v.co.x   # изгиб - нормали не все одинаковые
    m = obj.modifiers.new('mirror', 'MIRROR')
    m.use_axis[0] = True
    m.use_mirror_u = True
    m.use_mirror_merge = True
    smooth()


def zero_uv():
    # У одной грани все UV в одной точке: треугольники без площади в UV.
    bpy.ops.mesh.primitive_grid_add(x_subdivisions=3, y_subdivisions=3, size=2)
    obj = bpy.context.active_object
    uv = obj.data.uv_layers.active.data
    for li in obj.data.polygons[4].loop_indices:
        uv[li].uv = (0.5, 0.5)
    smooth()


CASES = [('cube', cube), ('sphere', sphere), ('suzanne', suzanne), ('cylinder', cylinder),
         ('mirrored', mirrored), ('zero_uv', zero_uv)]

path = sys.argv[sys.argv.index('--') + 1]
with open(path, 'wb') as f:
    f.write(b'MIKK')
    f.write(struct.pack('<I', len(CASES)))
    for name, build in CASES:
        reset()
        build()
        data = corners(triangulated(bpy.context.active_object))
        f.write(struct.pack('<I', len(name)))
        f.write(name.encode('ascii'))
        f.write(struct.pack('<I', len(data)))
        for c in data:
            f.write(struct.pack('<12f', *c))
        print('MIKK', name, len(data), 'corners')
