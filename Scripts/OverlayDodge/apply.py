import unreal, pathlib, shutil, datetime

ASSET = '/Game/Cyberpunk_Gigapack/Materials/Master/MM_OverlayDodge'
SOURCE = 'Content/Cyberpunk_Gigapack/Materials/Master/MM_OverlayDodge.uasset'
L = unreal.MaterialEditingLibrary

m = unreal.load_asset(ASSET)
assert m, 'material not found'

root = pathlib.Path(unreal.Paths.project_dir())
src = root / SOURCE
backup = root / 'Scripts' / 'OverlayDodge' / 'Backup'
backup.mkdir(parents=True, exist_ok=True)
stamp = backup / (datetime.datetime.now().strftime('%Y%m%d_%H%M%S') + '_MM_OverlayDodge.uasset')
if src.exists():
    shutil.copy2(str(src), str(stamp))

# ---- find the nodes we care about, by walking back from the outputs ----
seen = {}
def walk(n):
    if not n or n.get_name() in seen:
        return
    seen[n.get_name()] = n
    for s in L.get_inputs_for_material_expression(m, n):
        walk(s)

for p in unreal.MaterialProperty:
    try:
        walk(L.get_material_property_input_node(m, p))
    except Exception:
        pass

def by_param(name):
    for n in seen.values():
        try:
            if str(n.get_editor_property('parameter_name')) == name:
                return n
        except Exception:
            pass
    raise AssertionError('missing parameter ' + name)

emissive_lerp = L.get_material_property_input_node(m, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
opacity_mul = L.get_material_property_input_node(m, unreal.MaterialProperty.MP_OPACITY)
assert emissive_lerp.get_class().get_name() == 'MaterialExpressionLinearInterpolate'
assert opacity_mul.get_class().get_name() == 'MaterialExpressionMultiply'

center_glow = by_param('Center_Glow')
edge_glow = by_param('Edge_Glow')
fresnel = [n for n in seen.values() if n.get_class().get_name() == 'MaterialExpressionFresnel'][0]
caustics_blend = L.get_inputs_for_material_expression(m, opacity_mul)[1]
assert caustics_blend is not None, 'opacity B pin empty'

already = 'Edge Glow Intensity' in [str(x) for x in L.get_scalar_parameter_names(m)]

def make(cls, x, y):
    return L.create_material_expression(m, cls, x, y)

def connect(a, out, b, pin):
    assert L.connect_material_expressions(a, out, b, pin), '%s -> %s.%s' % (a.get_name(), b.get_name(), pin)

def scalar(name, value, x, y, group, desc):
    s = make(unreal.MaterialExpressionScalarParameter, x, y)
    s.set_editor_property('parameter_name', name)
    s.set_editor_property('default_value', value)
    s.set_editor_property('group', group)
    s.set_editor_property('desc', desc)
    return s

group = ''
try:
    group = str(edge_glow.get_editor_property('group'))
except Exception:
    pass
if group in ('None', 'NONE'):
    group = ''

if not already:
    # --- emissive: give the rim and the body their own brightness knobs ---
    ex, ey = int(edge_glow.get_editor_property('material_expression_editor_x')), int(edge_glow.get_editor_property('material_expression_editor_y'))

    edge_gain = scalar('Edge Glow Intensity', 6.0, ex - 260, ey + 90, group,
                       'How hard the silhouette burns. Above 1 it reaches the bloom threshold.')
    center_gain = scalar('Center Glow Intensity', 1.5, ex - 260, ey - 170, group,
                         'Brightness of the body between the edges. Keep it well under the edge.')

    edge_mul = make(unreal.MaterialExpressionMultiply, ex + 170, ey + 40)
    connect(edge_glow, '', edge_mul, 'A')
    connect(edge_gain, '', edge_mul, 'B')

    center_mul = make(unreal.MaterialExpressionMultiply, ex + 170, ey - 200)
    connect(center_glow, '', center_mul, 'A')
    connect(center_gain, '', center_mul, 'B')

    connect(center_mul, '', emissive_lerp, 'A')
    connect(edge_mul, '', emissive_lerp, 'B')

    # --- opacity: let the caustics dim the body, never the rim ---
    ox, oy = int(opacity_mul.get_editor_property('material_expression_editor_x')), int(opacity_mul.get_editor_property('material_expression_editor_y'))
    rim_keep = make(unreal.MaterialExpressionLinearInterpolate, ox - 220, oy + 160)
    rim_keep.set_editor_property('const_b', 1.0)
    connect(caustics_blend, '', rim_keep, 'A')
    connect(fresnel, '', rim_keep, 'Alpha')
    connect(rim_keep, '', opacity_mul, 'B')

# --- retune, whether or not the graph was already rewired ---
center_glow.set_editor_property('default_value', unreal.LinearColor(0.06, 0.38, 0.55, 1.0))
edge_glow.set_editor_property('default_value', unreal.LinearColor(0.55, 0.95, 1.0, 1.0))
fresnel.set_editor_property('base_reflect_fraction', 0.04)
fresnel.set_editor_property('exponent', 3.5)
by_param('Edge/Center Transition').set_editor_property('default_value', 3.5)
by_param('Opacity Center').set_editor_property('default_value', 0.18)
by_param('Opacity Edge ').set_editor_property('default_value', 1.0)
if already:
    by_param('Edge Glow Intensity').set_editor_property('default_value', 6.0)
    by_param('Center Glow Intensity').set_editor_property('default_value', 1.5)

m.set_editor_property('used_with_skeletal_mesh', True)
try:
    m.set_editor_property('used_with_morph_targets', True)
except Exception:
    pass

L.recompile_material(m)
# recompile_material already runs PostEditChange + refreshes the cached expression data
unreal.EditorAssetLibrary.save_asset(ASSET, only_if_is_dirty=False)
unreal.log('OVERLAYDODGE_APPLY rewired=%s backup=%s' % (not already, stamp.name))
