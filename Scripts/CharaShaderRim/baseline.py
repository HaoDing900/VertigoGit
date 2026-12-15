# Read-only: shader stats before the change + a few probes. Saves nothing.
import unreal, json
lib = unreal.MaterialEditingLibrary
OUT = unreal.Paths.project_dir() + 'Scripts/CharaShaderRim/'
BASE = '/Game/Characters/VTGCharacterShader/'
KEYS = ['num_vertex_shader_instructions', 'num_pixel_shader_instructions', 'num_samplers', 'num_pixel_texture_samples']
res = {}
def stats(p):
    s = lib.get_statistics(unreal.load_asset(p))
    return {k: s.get_editor_property(k) for k in KEYS}
for p in [BASE + 'MM_VTGChara_RimLightShadowMap', BASE + 'MM_VTGChara_Unlit', BASE + 'MM_VTGChara_Hit_Unlit1',
          '/Game/Characters/Sa/Sa_materials/MM_Sa_Hair', '/Game/Characters/May/Materials/MM_May_Hair']:
    try: res[p] = stats(p)
    except Exception as e: res[p] = 'ERR ' + str(e)
mpc = unreal.load_asset(BASE + 'Player_LightColor')
try:
    sp = mpc.get_editor_property('scalar_parameters')
    res['mpc_scalars'] = [str(x.get_editor_property('parameter_name')) for x in sp]
    res['mpc_struct_dir'] = [a for a in dir(sp[0]) if not a.startswith('_')]
except Exception as e:
    res['mpc_scalars'] = 'ERR ' + str(e)
t = unreal.load_asset('/Game/Resource/0PureWhite')
tp = {}
for k in ['compression_settings', 'compression_no_alpha', 'srgb']:
    try: tp[k] = str(t.get_editor_property(k))
    except Exception as e: tp[k] = 'ERR ' + str(e)
try: tp['has_alpha'] = t.has_alpha_channel()
except Exception as e: tp['has_alpha'] = 'ERR ' + str(e)
res['purewhite'] = tp
json.dump(res, open(OUT + 'baseline.json', 'w'), indent=1)
