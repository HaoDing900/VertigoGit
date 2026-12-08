import unreal, json, pathlib

ASSET = '/Game/Cyberpunk_Gigapack/Materials/Master/MM_OverlayDodge'
m = unreal.load_asset(ASSET)
assert m, 'material not found'
L = unreal.MaterialEditingLibrary

out = {'asset': ASSET, 'material': {}, 'nodes': {}, 'outputs': {}}

for p in ['blend_mode', 'shading_model', 'two_sided', 'translucency_lighting_mode',
          'translucency_pass', 'material_domain', 'used_with_skeletal_mesh']:
    try:
        out['material'][p] = str(m.get_editor_property(p))
    except Exception as e:
        out['material'][p] = 'ERR ' + str(e)

PROPS = ['parameter_name', 'group', 'default_value', 'constant', 'r', 'g', 'b', 'a',
         'exponent', 'exponent_in', 'base_reflect_fraction', 'texture', 'material_function',
         'desc', 'material_expression_editor_x', 'material_expression_editor_y',
         'speed_x', 'speed_y', 'scene_texture_id', 'sampler_type', 'const_a', 'const_b',
         'r_g_b_a', 'const_alpha']

def describe(n, depth=0):
    if not n:
        return None
    key = n.get_name()
    if key in out['nodes']:
        return key
    e = {'class': n.get_class().get_name()}
    out['nodes'][key] = e
    for p in PROPS:
        try:
            v = n.get_editor_property(p)
            if v is not None:
                e[p] = str(v)
        except Exception:
            pass
    try:
        names = [str(x) for x in L.get_material_expression_input_names(n)]
    except Exception:
        names = []
    try:
        srcs = L.get_inputs_for_material_expression(m, n)
    except Exception:
        srcs = []
    e['inputs'] = {}
    for i, nm in enumerate(names):
        s = srcs[i] if i < len(srcs) else None
        e['inputs'][nm] = s.get_name() if s else None
    for s in srcs:
        describe(s, depth + 1)
    return key

for p in unreal.MaterialProperty:
    try:
        n = L.get_material_property_input_node(m, p)
    except Exception:
        continue
    if n:
        out['outputs'][str(p).split('.')[-1].split(':')[0]] = n.get_name()
        describe(n)

try:
    out['params'] = {
        'scalar': [str(x) for x in L.get_scalar_parameter_names(m)],
        'vector': [str(x) for x in L.get_vector_parameter_names(m)],
    }
    out['param_defaults'] = {}
    for x in out['params']['scalar']:
        out['param_defaults'][x] = L.get_material_default_scalar_parameter_value(m, x)
    for x in out['params']['vector']:
        c = L.get_material_default_vector_parameter_value(m, x)
        out['param_defaults'][x] = [c.r, c.g, c.b, c.a]
except Exception as e:
    out['params'] = 'ERR ' + str(e)

dest = pathlib.Path(unreal.Paths.project_dir()) / 'Scripts' / 'OverlayDodge' / 'inspect.json'
dest.write_text(json.dumps(out, indent=1), encoding='utf-8')
unreal.log('OVERLAYDODGE_INSPECT nodes=%d outputs=%d' % (len(out['nodes']), len(out['outputs'])))
