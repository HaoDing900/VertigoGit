# Builds M_/MI_BossHealth_SeaMonster from liquid.hlsl. ASSIGN=1 also puts it on the EggProducer boss.
import unreal, os, shutil, traceback
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); HERE = ROOT + 'Scripts/BossHealthSeaMonster/'
FOLDER = '/Game/Widget/BossHealthBar'; MAT = 'M_BossHealth_SeaMonster'; INST = 'MI_BossHealth_SeaMonster'
TEX = FOLDER + '/T_SeaMonsterCaustic'  # 512 copy of caustics_01_texture; never streamed, or UI only ever gets its blurry mips
BOSS = '/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer'
C = '1 - Color'; F = '2 - Flow'; W = '3 - Caustic Net'; B = '4 - Blood'; O = '5 - Output'
VEC = [('DeepColor', (.0004, .018, .022), C), ('WaterColor', (.000, .075, .090), C), ('WebColor', (.005, .20, .23), C),
       ('SparkColor', (.50, .85, .85), C), ('BloodDarkColor', (.034, .012, .013), C), ('BloodColor', (.50, .003, .008), C)]
SCA = [('Aspect', 91.5, F), ('CellScale', .065, F), ('FlowSpeed', 1., F), ('TimeOffset', 0., F), ('Refraction', .03, F),
       ('WebGain', .85, W), ('WebContrast', 1.5, W), ('SparkGain', 1.25, W), ('SparkSharpness', 4., W), ('HazeGain', 1.6, W),
       ('BloodAmount', .62, B), ('BloodSoftness', .45, B), ('BloodGain', .75, B), ('BottomShade', .25, O), ('LiquidOpacity', 1., O)]
L = unreal.MaterialEditingLibrary; E = unreal.EditorAssetLibrary; out = []

def texture():
    if not E.does_asset_exist(TEX):
        t = unreal.AssetImportTask(); t.filename = HERE + 'Reference/T_SeaMonsterCaustic.png'; t.destination_path = FOLDER; t.automated = True; t.save = False
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    t = unreal.load_asset(TEX); t.set_editor_property('never_stream', True); t.set_editor_property('srgb', True); t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT); assert E.save_loaded_asset(t, False)

def build():
    texture()
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    m = unreal.load_asset(FOLDER + '/' + MAT) if E.does_asset_exist(FOLDER + '/' + MAT) else tools.create_asset(MAT, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    L.delete_all_material_expressions(m)
    m.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mk = lambda c, x, y: L.create_material_expression(m, c, x, y)
    pins = [('UV', mk(unreal.MaterialExpressionTextureCoordinate, -1300, -700)), ('T', mk(unreal.MaterialExpressionTime, -1300, -600))]
    t = mk(unreal.MaterialExpressionTextureObjectParameter, -1300, -500)
    t.set_editor_property('parameter_name', 'CausticTexture'); t.set_editor_property('texture', unreal.load_asset(TEX)); t.set_editor_property('group', C)
    pins.append(('Tex', t)); y = -250
    def mask(src, rgb, x, yy):
        n = mk(unreal.MaterialExpressionComponentMask, x, yy)
        for ch in 'rgb': n.set_editor_property(ch, rgb)
        n.set_editor_property('a', not rgb)
        assert L.connect_material_expressions(src, '', n, ''); return n
    for i, (n, v, g) in enumerate(VEC + SCA):
        isv = isinstance(v, tuple)
        e = mk(unreal.MaterialExpressionVectorParameter if isv else unreal.MaterialExpressionScalarParameter, -1300, y)
        e.set_editor_property('parameter_name', n); e.set_editor_property('group', g); e.set_editor_property('sort_priority', i)
        e.set_editor_property('default_value', unreal.LinearColor(*v, 1.) if isv else v)
        pins.append((n, mask(e, True, -950, y) if isv else e)); y += 110 if isv else 80
    c = mk(unreal.MaterialExpressionCustom, -500, 0)
    c.set_editor_property('description', 'Sea Monster Blood'); c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n, _ in pins:
        i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
    c.set_editor_property('inputs', ins); c.set_editor_property('code', open(HERE + 'liquid.hlsl', encoding='utf-8').read())
    for n, e in pins: assert L.connect_material_expressions(e, '', c, n), n
    assert L.connect_material_property(mask(c, True, -150, -60), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert L.connect_material_property(mask(c, False, -150, 80), '', unreal.MaterialProperty.MP_OPACITY)
    L.recompile_material(m)
    for n, v, _ in SCA: assert abs(L.get_material_default_scalar_parameter_value(m, n) - v) < 1e-5, n
    assert E.save_loaded_asset(m, False)
    p = FOLDER + '/' + INST
    mi = unreal.load_asset(p) if E.does_asset_exist(p) else tools.create_asset(INST, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    L.set_material_instance_parent(mi, m); L.update_material_instance(mi); assert E.save_loaded_asset(mi, False)
    s = L.get_statistics(m); out.append('cost: %d pixel instructions, %d samplers' % (s.num_pixel_shader_instructions, s.num_samplers))
    return mi

def assign(mi):
    f = ROOT + 'Content' + BOSS[5:] + '.uasset'; b = HERE + 'Backup/BP_Boss_SeaMonster_L3Sewer.uasset'
    os.makedirs(HERE + 'Backup', exist_ok=True)
    if not os.path.exists(b): shutil.copy2(f, b)
    bp = unreal.load_asset(BOSS); c = unreal.load_object(None, BOSS + '.BP_Boss_SeaMonster_L3Sewer_C:BossHealthBar_GEN_VARIABLE'); assert c
    c.modify(); c.set_editor_property('CausticOverlayMaterial', mi); c.set_editor_property('CausticOverlayOpacity', 1.0)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp); assert E.save_loaded_asset(bp, False)
    c = unreal.load_object(None, BOSS + '.BP_Boss_SeaMonster_L3Sewer_C:BossHealthBar_GEN_VARIABLE')
    out.append('boss overlay: %s @ %s' % (c.get_editor_property('CausticOverlayMaterial').get_name(), c.get_editor_property('CausticOverlayOpacity')))

def render(mi):
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False); w = unreal.EditorLevelLibrary.get_editor_world(); R = unreal.RenderingLibrary
    for name, x, y, off in (('ref', 8192, 90, 0.), ('ref_later', 8192, 90, 8.), ('real', 1098, 12, 0.), ('real_150', 1647, 18, 0.)):
        rt = R.create_render_target2d(w, x, y, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
        mid = unreal.MaterialLibrary.create_dynamic_material_instance(w, mi); mid.set_scalar_parameter_value('TimeOffset', off)
        R.clear_render_target2d(w, rt, unreal.LinearColor(0, 0, 0, 1)); R.draw_material_to_render_target(w, rt, mid)
        R.export_render_target(w, rt, HERE + 'Shots', name + '.png')

try:
    mi = build()
    if os.environ.get('ASSIGN') == '1': assign(mi)
    render(mi); out.append('PASS')
except Exception: out.append(traceback.format_exc())
open(HERE + 'Shots/result.txt', 'w', encoding='utf-8').write('\n'.join(out))
