# Renders Sa's head offscreen, ONE picture per process (a commandlet never advances the frame,
# so several captures in one run bleed into each other). Saves no assets, only a PNG.
# Needs: -AllowCommandletRendering -RenderOffscreen and synchronous shader compiling.
# Environment: RIM_VIEW=front|side|back|body  RIM_MODE=off|hair|all  RIM_THICK=<float>  RIM_NAME=<file name>
import unreal, os

OUT = unreal.Paths.project_dir() + 'Scripts/CharaShaderRim/Shots'
BASE = '/Game/Characters/VTGCharacterShader/'
I_ON = 'NewRim_AlwaysOn?(0followMPC 1on)'
lib = unreal.MaterialEditingLibrary
VIEW = os.environ.get('RIM_VIEW', 'front')
MODE = os.environ.get('RIM_MODE', 'hair')
THICK = float(os.environ.get('RIM_THICK', '0'))
NAME = os.environ.get('RIM_NAME', '%s_%s_%g' % (VIEW, MODE, THICK))
VIEWS = {'front': (0, 110, 5), 'side': (95, 55, 10), 'back': (40, -105, 15)}

unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
world = unreal.EditorLevelLibrary.get_editor_world()

# state first, before anything is drawn (in memory only, nothing is saved)
hair = unreal.load_asset('/Game/Characters/Sa/Sa_materials/MM_Sa_Hair')
lib.set_material_instance_scalar_parameter_value(hair, I_ON, 0.0 if MODE == 'off' else 1.0)
lib.update_material_instance(hair)
mpc = unreal.load_asset(BASE + 'Player_LightColor')
unreal.MaterialLibrary.set_scalar_parameter_value(world, mpc, 'HasRimLight?(0no1yes)', 1.0 if MODE == 'all' else 0.0)
unreal.MaterialLibrary.set_scalar_parameter_value(world, mpc, 'RimlightThickness', THICK)
light = unreal.load_asset(BASE + 'Custom_Light_Assistance/LightSource')
d = unreal.Vector(-0.5, 0.6, 0.6).normal()
unreal.MaterialLibrary.set_vector_parameter_value(world, light, 'DirectLight', unreal.LinearColor(d.x, d.y, d.z, 0.0))

def spawn(cls):
    return unreal.EditorLevelLibrary.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))

actor = spawn(unreal.SkeletalMeshActor)
actor.skeletal_mesh_component.set_skeletal_mesh_asset(unreal.load_asset('/Game/Characters/Sa/Sa_Rig3'))
origin, extent = actor.get_actor_bounds(False)
head = unreal.Vector(origin.x, origin.y, origin.z + extent.z - 14.0)
off = VIEWS.get(VIEW, (0, 0, 0))
loc = unreal.Vector(head.x + off[0], head.y + off[1], head.z + off[2])
if VIEW == 'body':            # whole character, to see the height fade
    head = origin
    loc = unreal.Vector(origin.x - 120, origin.y + 420, origin.z)

rt = unreal.RenderingLibrary.create_render_target2d(world, 1280, 1280, unreal.TextureRenderTargetFormat.RTF_RGBA8)
cap = spawn(unreal.SceneCapture2D)
cap.set_actor_location_and_rotation(loc, unreal.MathLibrary.find_look_at_rotation(loc, head), False, False)
cc = cap.capture_component2d
cc.texture_target = rt
cc.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR
cc.fov_angle = 25.0
cc.capture_every_frame = False
cc.capture_on_movement = False
cc.capture_scene()
unreal.RenderingLibrary.export_render_target(world, rt, OUT, NAME + '.png')
