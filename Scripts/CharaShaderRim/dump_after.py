# Read-only dump of the VTG character shader graphs. Saves nothing.
import unreal, json, os

OUT = unreal.Paths.project_dir() + 'Scripts/CharaShaderRim/'
BASE = '/Game/Characters/VTGCharacterShader/'
MATS = ['MM_VTGChara_RimLightShadowMap', 'MM_VTGChara_Unlit', 'MM_VTGChara_Hit_Unlit1']
lib = unreal.MaterialEditingLibrary
reg = unreal.AssetRegistryHelpers.get_asset_registry()
res = {}

def t3d(obj, name):
    task = unreal.AssetExportTask()
    task.object = obj
    task.filename = OUT + 'after/' + name + '.t3d'
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    task.exporter = unreal.ObjectExporterT3D()
    return unreal.Exporter.run_asset_export_task(task)

def reachable(m):
    seen = {}
    def visit(n):
        if not n or n.get_name() in seen:
            return
        seen[n.get_name()] = n.get_class().get_name()
        for x in lib.get_inputs_for_material_expression(m, n):
            visit(x)
    roots = {}
    for p in unreal.MaterialProperty:
        try:
            n = lib.get_material_property_input_node(m, p)
        except Exception:
            n = None
        if n:
            roots[str(p)] = n.get_name()
            visit(n)
    return roots, seen

def referencers(pkg):
    opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
    return [str(x) for x in (reg.get_referencers(pkg, opt) or [])]

for name in MATS:
    m = unreal.load_asset(BASE + name)
    e = {'export_ok': t3d(m, name)}
    roots, seen = reachable(m)
    e['roots'] = roots
    e['reachable'] = seen
    for p in ['blend_mode', 'shading_model', 'two_sided', 'material_domain', 'opacity_mask_clip_value']:
        try: e[p] = str(m.get_editor_property(p))
        except Exception as ex: e[p] = 'ERR ' + str(ex)
    try:
        s = lib.get_statistics(m)
        e['stats'] = {k: s.get_editor_property(k) for k in ['num_vertex_shader_instructions', 'num_pixel_shader_instructions', 'num_samplers', 'num_vertex_texture_samples', 'num_pixel_texture_samples', 'num_virtual_texture_samples', 'num_uv_scalars', 'num_interpolator_scalars']}
    except Exception as ex:
        e['stats'] = 'ERR ' + str(ex)
    e['num_expressions'] = lib.get_num_material_expressions(m)
    e['used_textures'] = [t.get_path_name() for t in lib.get_used_textures(m)]
    e['referencers'] = referencers(BASE + name)
    res[name] = e

# MPCs
for mpcn in ['Player_LightColor', 'Sa_LightColor']:
    mpc = unreal.load_asset(BASE + mpcn)
    if not mpc:
        continue
    t3d(mpc, mpcn)
    res[mpcn] = {'referencers': referencers(BASE + mpcn)}

# Material instances: walk referencers of the masters recursively, dump parent + overrides
def dump_mi(path, depth=0):
    a = unreal.load_asset(path)
    if not isinstance(a, unreal.MaterialInstanceConstant):
        return None
    d = {'parent': a.parent.get_path_name() if a.parent else None}
    d['scalars'] = {str(p.parameter_info.name): p.parameter_value for p in a.scalar_parameter_values}
    d['vectors'] = {str(p.parameter_info.name): [round(p.parameter_value.r, 4), round(p.parameter_value.g, 4), round(p.parameter_value.b, 4), round(p.parameter_value.a, 4)] for p in a.vector_parameter_values}
    d['textures'] = {str(p.parameter_info.name): (p.parameter_value.get_path_name() if p.parameter_value else None) for p in a.texture_parameter_values}
    try:
        d['static_switches'] = {str(p.parameter_info.name): [p.value, p.override] for p in lib.get_static_switch_parameter_names(a) and []}
    except Exception:
        pass
    return d

mis = {}
queue = [BASE + n for n in MATS]
done = set()
while queue:
    p = queue.pop()
    if p in done:
        continue
    done.add(p)
    for r in referencers(p):
        if r in mis or r in done:
            continue
        try:
            d = dump_mi(r)
        except Exception as ex:
            d = {'ERR': str(ex)}
        if d:
            mis[r] = d
            queue.append(r)
res['instances'] = mis

# Sa hair
sa = {}
for p in ['/Game/Characters/Sa/Sa_materials/MM_Sa_Hair', '/Game/Characters/Sa/Past_Sa/MM_PastSa_Hair']:
    a = unreal.load_asset(p)
    if a:
        sa[p] = {'class': a.get_class().get_name(), 'detail': dump_mi(p), 'referencers': referencers(p)}
res['sa_hair'] = sa

with open(OUT + 'after/dump.json', 'w', encoding='utf-8') as f:
    json.dump(res, f, indent=1, ensure_ascii=False, default=str)
