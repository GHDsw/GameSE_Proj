"""Bake world character GLBs, sampled animation clips, and equipped weapons.

Run: blender --background --factory-startup --python-exit-code 1 --python Tools/BakeNpcModels.py
"""

import math
import struct
from array import array
from pathlib import Path

import bpy


ASSETS = Path(__file__).resolve().parents[1] / "SimpleGame" / "Assets"
MODELS = ("Wuxia_NPC_Villager_Animated.glb", "Wuxia_NPC_Martial_Artist_Animated.glb")
CLIPS = ("Idle", "Walk", "Run", "Talk", "CombatIdle", "Guard", "Attack_Slash", "Attack_Pierce", "Attack_Strike")
POSITION_SCALE = 16384
SAMPLE_FPS = 12
TRIANGLE_LIMIT = 1160
WEAPONS = (
    ("Jian", 1.00, 0.15), ("Dao", 0.95, 0.17), ("Guandao", 2.00, 0.38),
    ("Qiang", 1.98, 0.42), ("Gun", 1.73, 0.48),
)


def texture_reader(obj):
    material = obj.data.materials[0]
    image = next(node.image for node in material.node_tree.nodes if node.type == "TEX_IMAGE")
    width, height = image.size
    pixels = array("f", [0]) * (width * height * 4)
    image.pixels.foreach_get(pixels)

    def read(uv):
        x = int((uv.x % 1) * width)
        y = int((uv.y % 1) * height)
        start = (y * width + x) * 4
        return bytes(round(255 * max(0, min(1, value))) for value in pixels[start:start + 3])

    return read


def bind_clip(armature, action):
    animation = armature.animation_data
    animation.use_nla = False
    animation.action = action
    animation.action_slot = action.slots[0]


def packed_point(point):
    return struct.pack("<3h", *(round(value * POSITION_SCALE) for value in point))


def hand_socket(armature, delta):
    def joint(suffix):
        return armature.matrix_world @ armature.pose.bones[f"mixamorig:RightHand{suffix}"].head

    wrist, middle = joint(""), joint("Middle1")
    blade = (joint("Index1") - joint("Pinky1")).normalized()
    normal = blade.cross(middle - wrist).normalized()
    across = normal.cross(blade)
    grip = wrist.lerp(middle, 0.72) - delta
    return b"".join(packed_point(point) for point in (grip, across, normal, blade))


def pack_clip(output, mesh, armature, action):
    if action is None:
        output.write(struct.pack("<If", 0, 0.0))
        return
    bind_clip(armature, action)
    scene = bpy.context.scene
    start, end = action.frame_range
    seconds = (end - start) * scene.render.fps_base / scene.render.fps
    samples = max(2, math.ceil(seconds * SAMPLE_FPS) + 1)
    output.write(struct.pack("<If", samples, seconds))
    hip = armature.pose.bones.get("mixamorig:Hips")
    reference = None
    sockets = []
    for sample in range(samples):
        time = start + (end - start) * sample / (samples - 1)
        scene.frame_set(math.floor(time), subframe=time % 1)
        evaluated = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
        center = armature.matrix_world @ hip.head
        if reference is None:
            reference = center.copy()
        delta = center - reference
        delta.z = 0
        for vertex in evaluated.data.vertices:
            output.write(packed_point(evaluated.matrix_world @ vertex.co - delta))
        sockets.append(hand_socket(armature, delta))
    output.writelines(sockets)


def reduce_mesh(mesh, limit):
    mesh.data.calc_loop_triangles()
    if len(mesh.data.loop_triangles) > limit:
        bpy.context.view_layer.objects.active = mesh
        modifier = mesh.modifiers.new("Field mesh", "DECIMATE")
        modifier.ratio = limit / len(mesh.data.loop_triangles)
        mesh.modifiers.move(len(mesh.modifiers) - 1, 0)
        bpy.ops.object.modifier_apply(modifier=modifier.name)
        mesh.data.calc_loop_triangles()


def bake_model(output, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path), merge_vertices=True)
    mesh = next(obj for obj in bpy.context.scene.objects if obj.type == "MESH"
                and any(modifier.type == "ARMATURE" for modifier in obj.modifiers))
    armature = next(modifier.object for modifier in mesh.modifiers if modifier.type == "ARMATURE")
    actions = {name: bpy.data.actions.get(name) for name in CLIPS}
    if path.name == MODELS[0]:
        # The rigs share Mixamo bone names. Villagers use the unarmed strike when cornered.
        bpy.ops.import_scene.gltf(filepath=str(path.with_name(MODELS[1])), merge_vertices=True)
        actions["Attack_Strike"] = bpy.data.actions["Attack_Strike"]
    reduce_mesh(mesh, TRIANGLE_LIMIT)
    triangles = mesh.data.loop_triangles
    output.write(struct.pack("<II", len(mesh.data.vertices), len(triangles)))
    color = texture_reader(mesh)
    uv_layer = mesh.data.uv_layers.active.data
    for triangle in triangles:
        for loop in triangle.loops:
            output.write(struct.pack("<H", mesh.data.loops[loop].vertex_index))
            output.write(color(uv_layer[loop].uv))
    for action in actions.values():
        pack_clip(output, mesh, armature, action)
    print(f"{path.name}: {len(mesh.data.vertices)} vertices, {len(triangles)} triangles")


def bake_weapon(output, name, length, grip):
    path = ASSETS / "Wuxia" / f"Wuxia_Weapon_{name}.glb"
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path), merge_vertices=True)
    mesh = next(obj for obj in bpy.context.scene.objects if obj.type == "MESH")
    reduce_mesh(mesh, 280)
    triangles = mesh.data.loop_triangles
    output.write(struct.pack("<I", len(triangles)))
    color = texture_reader(mesh)
    uv_layer = mesh.data.uv_layers.active.data
    for triangle in triangles:
        for loop in triangle.loops:
            point = mesh.matrix_world @ mesh.data.vertices[mesh.data.loops[loop].vertex_index].co
            point *= length
            point.z -= grip
            output.write(packed_point(point))
            output.write(color(uv_layer[loop].uv))
    print(f"{path.name}: {len(triangles)} triangles")


def main():
    destination = ASSETS / "NpcModels.bin"
    temporary = destination.with_suffix(".tmp")
    with temporary.open("wb") as output:
        output.write(b"WXNPC002")
        for name in MODELS:
            bake_model(output, ASSETS / "Wuxia" / name)
        for weapon in WEAPONS:
            bake_weapon(output, *weapon)
    temporary.replace(destination)


if __name__ == "__main__":
    main()
