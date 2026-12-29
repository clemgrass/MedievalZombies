# Genera los dos modelos de M3: el poste que se corta y la sala donde está.
#
#   blender="$(tools/ci/install-blender.sh)"
#   "$blender" -b --factory-startup -noaudio --python-exit-code 1 \
#       --python tools/blender/make_m3_assets.py -- assets/models
#
# Escribe training_post.blend y room.blend en esa carpeta. La fuente de cada modelo es su
# .blend, no este script: el build no lo corre. Está porque un .blend es binario y no se puede
# revisar en un diff. Si un modelo se edita a mano en Blender, este script deja de describirlo,
# y hay que borrar su parte.
#
# Las medidas van en metros y en los ejes de Blender (Z arriba). El frente de un modelo mira
# hacia −Y: el exportador y el cocinador lo llevan a −Z, el frente en el engine.
#
# Cada modelo es un solo objeto, en el origen y sin transformación, porque así lo pide el
# cocinador. Sus piezas son cáscaras separadas, cerradas y convexas, que se encajan unas dentro
# de otras sin compartir ningún vértice: dos piezas con un vértice en el mismo punto serían una
# sola cáscara, y ya no convexa.
import math
import os
import sys

import bpy
from mathutils import Vector


def box(low, high):
    """Los vértices y las caras de una caja, con las caras hacia afuera."""
    (x0, y0, z0), (x1, y1, z1) = low, high
    return prism([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], z0, z1)


def prism(outline, bottom, top):
    """Un contorno convexo del plano XY, en sentido antihorario, levantado de bottom a top."""
    count = len(outline)
    vertices = [(x, y, z) for z in (bottom, top) for x, y in outline]
    sides = [(i, (i + 1) % count, count + (i + 1) % count, count + i) for i in range(count)]
    # La tapa de abajo va al revés, para que mire hacia abajo.
    caps = [tuple(reversed(range(count))), tuple(range(count, 2 * count))]
    return vertices, sides + caps


def octagon(width):
    """Un octágono regular de `width` metros entre dos lados opuestos, con lados en ±X y ±Y."""
    half = width / 2
    # Media arista: el lado mide width · tan(22,5°).
    side = half * math.tan(math.pi / 8)
    return [
        (half, -side), (half, side), (side, half), (-side, half),
        (-half, side), (-half, -side), (-side, -half), (side, -half),
    ]  # fmt: skip


def unwrap(mesh):
    """UV en metros: cada cara se proyecta sobre su propio plano, sin estirarse, y una textura
    que se repite cada unidad mide 1 m en cualquier pieza."""
    uv = mesh.uv_layers.new(name="UVMap")
    for polygon in mesh.polygons:
        normal = polygon.normal
        # En una cara vertical, V apunta hacia arriba. En una horizontal, U es el eje X.
        across = Vector((1, 0, 0)) if abs(normal.z) > 0.5 else Vector((0, 0, 1)).cross(normal)
        across.normalize()
        along = normal.cross(across)
        for loop in polygon.loop_indices:
            position = mesh.vertices[mesh.loops[loop].vertex_index].co
            uv.data[loop].uv = (position.dot(across), position.dot(along))


def add_model(name, parts):
    """Un objeto con todas las piezas. Cada una es (material, color, (vértices, caras))."""
    vertices, faces, face_materials, materials = [], [], [], []
    for material_name, color, (part_vertices, part_faces) in parts:
        if material_name not in bpy.data.materials:
            material = bpy.data.materials.new(material_name)
            # Solo para verlo en Blender: el cocinador todavía no lee los colores.
            material.diffuse_color = color
            materials.append(material_name)
        first = len(vertices)
        vertices += part_vertices
        faces += [tuple(first + v for v in face) for face in part_faces]
        face_materials += [materials.index(material_name)] * len(part_faces)

    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    for material_name in materials:
        mesh.materials.append(bpy.data.materials[material_name])
    mesh.polygons.foreach_set("material_index", face_materials)
    unwrap(mesh)
    if mesh.validate(verbose=True):
        raise SystemExit(f"{name}: Blender tuvo que corregir la malla")
    bpy.context.scene.collection.objects.link(bpy.data.objects.new(name, mesh))


WOOD = ("wood", (0.35, 0.22, 0.12, 1.0))
IRON = ("iron", (0.45, 0.46, 0.50, 1.0))
STONE = ("stone", (0.40, 0.40, 0.42, 1.0))


def make_training_post():
    """Un poste de 2,2 m con una placa a la altura del pecho, que entra 2 cm en la madera."""
    add_model("training_post", [
        (*WOOD, prism(octagon(0.30), 0.0, 2.2)),
        (*IRON, box((-0.30, -0.18, 1.25), (0.30, -0.13, 1.75))),
    ])  # fmt: skip


def make_room():
    """Una sala de 8 × 8 m por dentro, sin techo. Cada pared termina a la mitad del grosor de su
    vecina y baja 0,1 m dentro del piso: así ninguna pieza comparte un vértice con otra. Los
    pilares tapan la muesca que eso deja en cada esquina."""
    parts = [(*STONE, box((-4.5, -4.5, -0.2), (4.5, 4.5, 0.0)))]
    for low, high in ((-4.3, -4.0), (4.0, 4.3)):
        parts.append((*STONE, box((low, -4.15, -0.1), (high, 4.15, 3.0))))
        parts.append((*STONE, box((-4.15, low, -0.1), (4.15, high, 3.0))))
    for x in (-4.15, 4.15):
        for y in (-4.15, 4.15):
            parts.append((*STONE, box((x - 0.3, y - 0.3, -0.1), (x + 0.3, y + 0.3, 3.2))))
    add_model("room", parts)


def main():
    arguments = sys.argv[sys.argv.index("--") + 1 :]
    if len(arguments) != 1:
        raise SystemExit("Uso: ... --python make_m3_assets.py -- <carpeta de salida>")
    # Una ruta absoluta: Blender no guarda un .blend en una relativa.
    folder = os.path.abspath(arguments[0])
    os.makedirs(folder, exist_ok=True)

    for name, make in (("training_post", make_training_post), ("room", make_room)):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        # Sin la copia .blend1 de la versión anterior: para eso está git.
        bpy.context.preferences.filepaths.save_version = 0
        make()
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(folder, f"{name}.blend"))


main()
