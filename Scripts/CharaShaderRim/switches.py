# Read-only: static switch values on instances of the rim shader. Saves nothing.
import unreal, json
lib = unreal.MaterialEditingLibrary
OUT = unreal.Paths.project_dir() + 'Scripts/CharaShaderRim/'
d = json.load(open(OUT + 'dump.json', encoding='utf-8'))
res = {}
for path, v in d['instances'].items():
    a = unreal.load_asset(path)
    if not a: continue
    base = a.get_base_material().get_name()
    if base != 'MM_VTGChara_RimLightShadowMap': continue
    res[path] = {str(n): lib.get_material_instance_static_switch_parameter_value(a, n) for n in lib.get_static_switch_parameter_names(a)}
json.dump(res, open(OUT + 'switches.json', 'w'), indent=1)
