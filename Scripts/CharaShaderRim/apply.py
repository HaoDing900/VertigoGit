# Adds the new screen-blend rim light to MM_VTGChara_RimLightShadowMap and removes dead nodes
# from the three character master materials. Idempotent: a second run changes nothing.
# Run with -AllowCommandletRendering -RenderOffscreen so shaders really compile.
import unreal, json, re

lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
OUT = unreal.Paths.project_dir() + 'Scripts/CharaShaderRim/'
DIR = '/Game/Characters/VTGCharacterShader'
BASE = DIR + '/'
MPC_PATH = BASE + 'Player_LightColor'
LIGHT_MPC = BASE + 'Custom_Light_Assistance/LightSource'
MF_NAME = 'MF_VTGChara_ScreenRim'
HAIR = '/Game/Characters/Sa/Sa_materials/MM_Sa_Hair'

P_ON = 'HasRimLight?(0no1yes)'
P_THICK = 'RimlightThickness'
P_COLOR = 'RimLightAddColor'
I_ON = 'NewRim_AlwaysOn?(0followMPC 1on)'
I_THICK = 'NewRim_ThicknessOffset'
GROUP = 'Rim Light (New)'
I_SHADE = 'NewRim_ShadeSideStrength(0-1)'   # rim strength where the toon shading is in shadow
I_LOW = 'NewRim_LowHeightStrength(0-1)'     # rim strength at the feet (1 at the top of the head)
BASE_WIDTH_PX = 2.5          # rim width in pixels at 1080p when thickness is 0
MF_VERSION = 'v3'            # bump to make this script rebuild the function

log = {}
KEYS = ['num_vertex_shader_instructions', 'num_pixel_shader_instructions', 'num_samplers', 'num_pixel_texture_samples']

def stats(a):
    s = lib.get_statistics(a)
    return {k: s.get_editor_property(k) for k in KEYS}

def C(a, b, pin='', out=''):
    ok = lib.connect_material_expressions(a, out, b, pin)
    if not ok:
        raise RuntimeError('connect failed: %s -> %s.%s' % (a.get_name(), b.get_name(), pin))

# ---------------------------------------------------------------- 1. MPC
mpc = unreal.load_asset(MPC_PATH)
sp = list(mpc.get_editor_property('scalar_parameters'))
vp = list(mpc.get_editor_property('vector_parameters'))
before_ids = [x.export_text() for x in sp] + [x.export_text() for x in vp]
have_s = [str(x.get_editor_property('parameter_name')) for x in sp]
have_v = [str(x.get_editor_property('parameter_name')) for x in vp]
mpc_changed = False
new_s = []
for name, val in [(P_ON, 0.0), (P_THICK, 0.0)]:
    if name not in have_s:
        p = unreal.CollectionScalarParameter()
        p.set_editor_property('parameter_name', name)
        p.set_editor_property('default_value', val)
        new_s.append(p)
if new_s:
    mpc.set_editor_property('scalar_parameters', sp + new_s)
    mpc_changed = True
if P_COLOR not in have_v:
    p = unreal.CollectionVectorParameter()
    p.set_editor_property('parameter_name', P_COLOR)
    p.set_editor_property('default_value', unreal.LinearColor(0.5, 0.6, 0.8, 1.0))
    mpc.set_editor_property('vector_parameters', vp + [p])
    mpc_changed = True
sp2 = list(mpc.get_editor_property('scalar_parameters'))
vp2 = list(mpc.get_editor_property('vector_parameters'))
after_ids = [x.export_text() for x in sp2[:len(sp)]] + [x.export_text() for x in vp2[:len(vp)]]
if before_ids != after_ids:
    raise RuntimeError('existing MPC parameters changed - nothing saved')
allids = [re.search(r'Id=([0-9A-F]+)', x.export_text()).group(1) for x in sp2 + vp2]
if len(set(allids)) != len(allids) or any(set(i) == {'0'} for i in allids):
    raise RuntimeError('MPC ids are not unique - nothing saved: %s' % allids)
log['mpc'] = {'changed': mpc_changed, 'scalars': [x.export_text() for x in sp2], 'vectors': [x.export_text() for x in vp2]}
if mpc_changed:
    eal.save_loaded_asset(mpc, False)

# ---------------------------------------------------------------- 2. Material Function
mf = unreal.load_asset(BASE + MF_NAME)
mf_created = False
if not mf or MF_VERSION not in str(mf.get_editor_property('description')):
    mf_created = True
    if not mf:
        mf = unreal.AssetToolsHelpers.get_asset_tools().create_asset(MF_NAME, DIR, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    else:
        lib.delete_all_material_expressions_in_function(mf)
    mf.set_editor_property('description', 'Thin silhouette rim, strong where the toon shading is lit, fading towards the feet, blended onto Base as a screen. Width is in pixels. Switched by Player_LightColor. ' + MF_VERSION)
    ME = unreal

    def N(cls, x, y, **props):
        e = lib.create_material_expression_in_function(mf, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def coll(path, name, x, y):
        e = N(ME.MaterialExpressionCollectionParameter, x, y)
        e.set_editor_property('collection', unreal.load_asset(path))
        e.set_editor_property('parameter_name', name)
        return e

    # --- inputs
    base = N(ME.MaterialExpressionFunctionInput, -2600, 900, input_name='Base', input_type=ME.FunctionInputType.FUNCTION_INPUT_VECTOR3, description='Colour in 0-1 range the rim is screened onto')
    # --- how many pixels from the silhouette
    nrm = N(ME.MaterialExpressionVertexNormalWS, -2600, -200)
    cam = N(ME.MaterialExpressionCameraVectorWS, -2600, -80)
    ndv = N(ME.MaterialExpressionDotProduct, -2380, -160); C(nrm, ndv, 'A'); C(cam, ndv, 'B')
    andv = N(ME.MaterialExpressionAbs, -2220, -160, desc='0 at the silhouette, 1 facing camera'); C(ndv, andv)
    dx = N(ME.MaterialExpressionDDX, -2040, -60); C(andv, dx)
    dy = N(ME.MaterialExpressionDDY, -2040, 40); C(andv, dy)
    adx = N(ME.MaterialExpressionAbs, -1900, -60); C(dx, adx)
    ady = N(ME.MaterialExpressionAbs, -1900, 40); C(dy, ady)
    fw = N(ME.MaterialExpressionAdd, -1760, -20); C(adx, fw, 'A'); C(ady, fw, 'B')
    fwm = N(ME.MaterialExpressionMax, -1620, -20, const_b=0.0001); C(fw, fwm, 'A')
    px = N(ME.MaterialExpressionDivide, -1460, -160, desc='pixels from the silhouette'); C(andv, px, 'A'); C(fwm, px, 'B')
    # --- width in pixels
    tm = coll(MPC_PATH, P_THICK, -2600, 240)
    ti = N(ME.MaterialExpressionScalarParameter, -2600, 400, parameter_name=I_THICK, default_value=0.0, group=GROUP, slider_min=-3.0, slider_max=3.0)
    ts = N(ME.MaterialExpressionAdd, -2300, 300); C(tm, ts, 'A'); C(ti, ts, 'B')
    two = N(ME.MaterialExpressionConstant, -2300, 220, r=2.0)
    p2 = N(ME.MaterialExpressionPower, -2140, 260, desc='0 = base width, +1 doubles, -1 halves'); C(two, p2, 'Base'); C(ts, p2, 'Exp')
    vs = N(ME.MaterialExpressionViewSize, -2600, 540)
    vsy = N(ME.MaterialExpressionComponentMask, -2440, 540, r=False, g=True, b=False, a=False); C(vs, vsy)
    vsn = N(ME.MaterialExpressionDivide, -2300, 540, const_b=1080.0, desc='same look at any resolution'); C(vsy, vsn, 'A')
    w1 = N(ME.MaterialExpressionMultiply, -1960, 300); C(p2, w1, 'A'); C(vsn, w1, 'B')
    w = N(ME.MaterialExpressionMultiply, -1800, 300, const_b=BASE_WIDTH_PX, desc='base width in pixels at 1080p'); C(w1, w, 'A')
    e1 = N(ME.MaterialExpressionSubtract, -1280, 0); C(w, e1, 'A'); C(px, e1, 'B')
    e2 = N(ME.MaterialExpressionAdd, -1140, 0, const_b=0.5); C(e1, e2, 'A')
    edge = N(ME.MaterialExpressionSaturate, -1000, 0); C(e2, edge)
    # --- never on surfaces facing the camera
    c1 = N(ME.MaterialExpressionSubtract, -1460, -360, const_a=0.6); C(andv, c1, 'B')
    c2 = N(ME.MaterialExpressionMultiply, -1300, -360, const_b=8.0); C(c1, c2, 'A')
    cap = N(ME.MaterialExpressionSaturate, -1160, -360); C(c2, cap)
    # --- strong where the toon shading is lit, weak in its shadow (same N.L and threshold as the material)
    thr = N(ME.MaterialExpressionFunctionInput, -2600, -700, input_name='LitThreshold', input_type=ME.FunctionInputType.FUNCTION_INPUT_SCALAR, sort_priority=1, description='N.L above this is lit in the toon shading')
    lt = coll(LIGHT_MPC, 'DirectLight', -2600, -560)
    ltm = N(ME.MaterialExpressionComponentMask, -2380, -560, r=True, g=True, b=True, a=False); C(lt, ltm)
    ndl = N(ME.MaterialExpressionDotProduct, -2200, -520); C(ltm, ndl, 'A'); C(nrm, ndl, 'B')
    s0 = N(ME.MaterialExpressionSubtract, -2040, -620); C(ndl, s0, 'A'); C(thr, s0, 'B')
    s1 = N(ME.MaterialExpressionMultiply, -1900, -620, const_b=4.0, desc='softness of the lit/shadow gradient'); C(s0, s1, 'A')
    s2 = N(ME.MaterialExpressionAdd, -1760, -620, const_b=0.5); C(s1, s2, 'A')
    lit = N(ME.MaterialExpressionSaturate, -1620, -620, desc='1 where the toon shading is lit'); C(s2, lit)
    shp = N(ME.MaterialExpressionScalarParameter, -1620, -780, parameter_name=I_SHADE, default_value=0.04, group=GROUP, slider_min=0.0, slider_max=1.0)
    side = N(ME.MaterialExpressionLinearInterpolate, -1440, -660, const_b=1.0); C(shp, side, 'A'); C(lit, side, 'Alpha')
    # --- weaker towards the feet (height inside the mesh's own bounds)
    wp = N(ME.MaterialExpressionWorldPosition, -2600, -1100)
    wpz = N(ME.MaterialExpressionComponentMask, -2380, -1100, r=False, g=False, b=True, a=False); C(wp, wpz)
    op = N(ME.MaterialExpressionObjectPositionWS, -2600, -1000)
    opz = N(ME.MaterialExpressionComponentMask, -2380, -1000, r=False, g=False, b=True, a=False); C(op, opz)
    ob = N(ME.MaterialExpressionObjectBounds, -2600, -900)
    obz = N(ME.MaterialExpressionComponentMask, -2380, -900, r=False, g=False, b=True, a=False); C(ob, obz)
    obm = N(ME.MaterialExpressionMax, -2220, -900, const_b=1.0); C(obz, obm, 'A')
    h0 = N(ME.MaterialExpressionSubtract, -2220, -1060); C(wpz, h0, 'A'); C(opz, h0, 'B')
    h1 = N(ME.MaterialExpressionDivide, -2060, -1000); C(h0, h1, 'A'); C(obm, h1, 'B')
    h2 = N(ME.MaterialExpressionMultiply, -1920, -1000, const_b=0.5); C(h1, h2, 'A')
    h3 = N(ME.MaterialExpressionAdd, -1780, -1000, const_b=0.5); C(h2, h3, 'A')
    hgt = N(ME.MaterialExpressionSaturate, -1640, -1000, desc='0 at the feet, 1 at the top'); C(h3, hgt)
    lop = N(ME.MaterialExpressionScalarParameter, -1640, -1160, parameter_name=I_LOW, default_value=0.15, group=GROUP, slider_min=0.0, slider_max=1.0)
    hfade = N(ME.MaterialExpressionLinearInterpolate, -1440, -1040, const_b=1.0); C(lop, hfade, 'A'); C(hgt, hfade, 'Alpha')
    # --- on/off
    on_m = coll(MPC_PATH, P_ON, -2600, 680)
    on_i = N(ME.MaterialExpressionScalarParameter, -2600, 800, parameter_name=I_ON, default_value=0.0, group=GROUP, slider_min=0.0, slider_max=1.0)
    on_x = N(ME.MaterialExpressionMax, -2300, 720); C(on_m, on_x, 'A'); C(on_i, on_x, 'B')
    on = N(ME.MaterialExpressionSaturate, -2160, 720); C(on_x, on)
    # --- mask
    m1 = N(ME.MaterialExpressionMultiply, -840, -100); C(edge, m1, 'A'); C(cap, m1, 'B')
    m2 = N(ME.MaterialExpressionMultiply, -700, -100); C(m1, m2, 'A'); C(side, m2, 'B')
    m2b = N(ME.MaterialExpressionMultiply, -630, -200); C(m2, m2b, 'A'); C(hfade, m2b, 'B')
    m3 = N(ME.MaterialExpressionMultiply, -560, -100); C(m2b, m3, 'A'); C(on, m3, 'B')
    col = coll(MPC_PATH, P_COLOR, -840, 160)
    colm = N(ME.MaterialExpressionComponentMask, -620, 160, r=True, g=True, b=True, a=False); C(col, colm)
    rim = N(ME.MaterialExpressionMultiply, -400, 0); C(m3, rim, 'A'); C(colm, rim, 'B')
    # --- screen: Base + Rim * (1 - Base). Exactly Base when the rim is off.
    bs = N(ME.MaterialExpressionSaturate, -840, 700); C(base, bs)
    bi = N(ME.MaterialExpressionOneMinus, -700, 700); C(bs, bi)
    r2 = N(ME.MaterialExpressionMultiply, -240, 300); C(rim, r2, 'A'); C(bi, r2, 'B')
    res = N(ME.MaterialExpressionAdd, -80, 600, desc='screen blend: dark hair picks up the colour, bright hair barely changes'); C(base, res, 'A'); C(r2, res, 'B')
    out = N(ME.MaterialExpressionFunctionOutput, 120, 600, output_name='Result'); C(res, out)
    lib.update_material_function(mf)
    eal.save_loaded_asset(mf, False)
log['mf_created'] = mf_created

# ---------------------------------------------------------------- 2b. Height shade function
# Multiplies Base by a factor that is 1 from the chest up and eases down to (1 - darkness) at the feet.
HS_NAME = 'MF_VTGChara_HeightShade'
HS_VERSION = 'v1'
HS_DARK = 'HeightShade_Darkness(0-1)'
HS_START = 'HeightShade_StartHeight(0feet 1head)'
HS_GROUP = 'Height Shade'
hs = unreal.load_asset(BASE + HS_NAME)
hs_created = False
if not hs or HS_VERSION not in str(hs.get_editor_property('description')):
    hs_created = True
    if not hs:
        hs = unreal.AssetToolsHelpers.get_asset_tools().create_asset(HS_NAME, DIR, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    else:
        lib.delete_all_material_expressions_in_function(hs)
    hs.set_editor_property('description', 'Gently darkens Base towards the feet. Untouched from the start height (chest) up. Height is measured inside the mesh bounds. ' + HS_VERSION)
    ME = unreal

    def H(cls, x, y, **props):
        e = lib.create_material_expression_in_function(hs, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    base = H(ME.MaterialExpressionFunctionInput, -1800, 400, input_name='Base', input_type=ME.FunctionInputType.FUNCTION_INPUT_VECTOR3, description='Colour to darken')
    wp = H(ME.MaterialExpressionWorldPosition, -1800, -300)
    wpz = H(ME.MaterialExpressionComponentMask, -1580, -300, r=False, g=False, b=True, a=False); C(wp, wpz)
    op = H(ME.MaterialExpressionObjectPositionWS, -1800, -200)
    opz = H(ME.MaterialExpressionComponentMask, -1580, -200, r=False, g=False, b=True, a=False); C(op, opz)
    ob = H(ME.MaterialExpressionObjectBounds, -1800, -100)
    obz = H(ME.MaterialExpressionComponentMask, -1580, -100, r=False, g=False, b=True, a=False); C(ob, obz)
    obm = H(ME.MaterialExpressionMax, -1420, -100, const_b=1.0); C(obz, obm, 'A')
    h0 = H(ME.MaterialExpressionSubtract, -1420, -260); C(wpz, h0, 'A'); C(opz, h0, 'B')
    h1 = H(ME.MaterialExpressionDivide, -1260, -200); C(h0, h1, 'A'); C(obm, h1, 'B')
    h2 = H(ME.MaterialExpressionMultiply, -1120, -200, const_b=0.5); C(h1, h2, 'A')
    h3 = H(ME.MaterialExpressionAdd, -980, -200, const_b=0.5); C(h2, h3, 'A')
    hgt = H(ME.MaterialExpressionSaturate, -840, -200, desc='0 at the feet, 1 at the top'); C(h3, hgt)
    st = H(ME.MaterialExpressionScalarParameter, -1100, 0, parameter_name=HS_START, default_value=0.7, group=HS_GROUP, slider_min=0.0, slider_max=1.0)
    stm = H(ME.MaterialExpressionMax, -900, 0, const_b=0.001); C(st, stm, 'A')
    ss = H(ME.MaterialExpressionSmoothStep, -660, -120, const_min=0.0, desc='0 at the feet, 1 from the start height up'); C(stm, ss, 'Max'); C(hgt, ss, 'Value')
    dk = H(ME.MaterialExpressionScalarParameter, -900, 160, parameter_name=HS_DARK, default_value=0.25, group=HS_GROUP, slider_min=0.0, slider_max=1.0)
    dki = H(ME.MaterialExpressionOneMinus, -700, 160, desc='brightness at the feet'); C(dk, dki)
    f = H(ME.MaterialExpressionLinearInterpolate, -480, 0, const_b=1.0); C(dki, f, 'A'); C(ss, f, 'Alpha')
    res = H(ME.MaterialExpressionMultiply, -260, 300); C(base, res, 'A'); C(f, res, 'B')
    out = H(ME.MaterialExpressionFunctionOutput, -60, 300, output_name='Result'); C(res, out)
    lib.update_material_function(hs)
    eal.save_loaded_asset(hs, False)
log['hs_created'] = hs_created

def find_call(E, fn):
    found = None
    for n in ['MaterialExpressionMaterialFunctionCall_%d' % i for i in range(0, 80)]:
        e = E(n)
        if e and e.get_editor_property('material_function') == fn:
            found = e
    return found

def height_shade_call(m, E, done, x, y):
    # returns (call, created); a rebuilt function gets a fresh call because its pins are new
    c = find_call(E, hs)
    if c and hs_created:
        lib.delete_material_expression(m, c)
        c = None
        done.append('removed the old ' + HS_NAME + ' call')
    if c:
        return c, False
    c = lib.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, x, y)
    c.set_editor_property('material_function', hs)
    return c, True

# ---------------------------------------------------------------- 3. Materials
def all_nodes(name):
    txt = open(OUT + name + '.t3d', encoding='utf-8', errors='ignore').read()
    return sorted(set(re.findall(r'^   Begin Object Name="(MaterialExpression\w+)"', txt, re.M)))

def reach(m):
    seen = {}
    def visit(n):
        if not n or n.get_name() in seen:
            return
        seen[n.get_name()] = n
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

def clean(name, edit=None):
    m = unreal.load_asset(BASE + name)
    mpath = m.get_path_name()
    def E(n):
        return unreal.find_object(None, mpath + ':' + n)
    entry = {'stats_before': stats(m)}
    roots0, r0 = reach(m)
    if edit:
        entry['edit'] = edit(m, E)
    roots1, r1 = reach(m)
    removed = []
    for n in all_nodes(name):
        if n.startswith('MaterialExpressionComment') or n in r1:
            continue
        e = E(n)
        if e:
            lib.delete_material_expression(m, e)
            removed.append(n)
    roots2, r2 = reach(m)
    entry['roots_before'] = roots0
    entry['roots_after'] = roots2
    entry['reachable_before'] = len(r0)
    entry['reachable_after'] = len(r2)
    entry['no_longer_reachable'] = sorted(set(r0) - set(r2))
    entry['newly_reachable'] = sorted(set(r2) - set(r0))
    entry['removed'] = removed
    if removed or entry.get('edit'):
        lib.recompile_material(m)
        entry['stats_after'] = stats(m)
        if entry['stats_after']['num_pixel_shader_instructions'] <= 0:
            raise RuntimeError(name + ' did not compile - not saved')
        eal.save_loaded_asset(m, False)
    log[name] = entry
    return m

def edit_rim(m, E):
    done = []
    call = None
    rim_new = False
    for n in ['MaterialExpressionMaterialFunctionCall_%d' % i for i in range(0, 60)]:
        e = E(n)
        if e and e.get_editor_property('material_function') == mf:
            call = e
    if call and mf_created:                                    # function was rebuilt: its pins are new
        lib.delete_material_expression(m, call)
        call = None
        done.append('removed the old ' + MF_NAME + ' call')
    if not call:
        thr = E('MaterialExpressionStaticSwitchParameter_5')   # toon lit/shadow threshold (If_0.B)
        src = E('MaterialExpressionMaterialFunctionCall_2')    # CheapContrast_RGB
        dst = E('MaterialExpressionMultiply_8')                # * Overall Brightness on NPREmi
        if not src or not dst or not thr:
            raise RuntimeError('rim shader no longer has the nodes this script expects')
        call = lib.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, 1648, -1200)
        call.set_editor_property('material_function', mf)
        C(src, call, 'Base')
        C(thr, call, 'LitThreshold')
        C(call, dst, 'A')
        done.append('inserted ' + MF_NAME + ' between CheapContrast and brightness (replaces the no-op Desaturation)')
        rim_new = True
    hsc, hs_new = height_shade_call(m, E, done, 1648, -1420)
    if hs_new or rim_new:                                      # CheapContrast -> height shade -> rim
        C(E('MaterialExpressionMaterialFunctionCall_2'), hsc, 'Base')
        C(hsc, call, 'Base')
        done.append('height shade wired in front of the rim')
    op = E('MaterialExpressionIf_1')                           # feeds Opacity, ignored by a Masked material
    if op and lib.get_material_property_input_node(m, unreal.MaterialProperty.MP_OPACITY) == op:
        lib.delete_material_expression(m, op)
        done.append('disconnected the Opacity pin (ignored by Masked)')
    return done

def edit_unlit(m, E):
    done = []
    src = E('MaterialExpressionDesaturation_1')
    dst = E('MaterialExpressionMultiply_2')                    # * Overall Brightness on NPREmi
    if not src or not dst:
        raise RuntimeError('unlit shader no longer has the nodes this script expects')
    hsc, hs_new = height_shade_call(m, E, done, 1900, -1500)
    if hs_new:
        C(src, hsc, 'Base')
        C(hsc, dst, 'A')
        done.append('inserted ' + HS_NAME + ' between Desaturation and brightness')
    return done

rimmat = clean('MM_VTGChara_RimLightShadowMap', edit_rim)
clean('MM_VTGChara_Unlit', edit_unlit)
clean('MM_VTGChara_Hit_Unlit1')

# ---------------------------------------------------------------- 4. Sa hair on by default
mi = unreal.load_asset(HAIR)
h = {'stats_before_param': stats(mi)}
if abs(lib.get_material_instance_scalar_parameter_value(mi, I_ON) - 1.0) > 1e-4:
    lib.set_material_instance_scalar_parameter_value(mi, I_ON, 1.0)   # its return value is always False in 5.3
    lib.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)
    h['set'] = True
h['value'] = lib.get_material_instance_scalar_parameter_value(mi, I_ON)
if abs(h['value'] - 1.0) > 1e-4:
    raise RuntimeError('MM_Sa_Hair did not take %s' % I_ON)
h['stats_after'] = stats(mi)
log['MM_Sa_Hair'] = h
for p in ['/Game/Characters/Sa/AsylumSa/M_Sa_GreasyHair', '/Game/Characters/May/Materials/MM_May_Hair']:
    a = unreal.load_asset(p)
    log[p] = {'always_on': lib.get_material_instance_scalar_parameter_value(a, I_ON), 'stats': stats(a)}

json.dump(log, open(OUT + 'apply.json', 'w'), indent=1, default=str)
