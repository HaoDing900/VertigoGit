"""Builds the two UI materials of the AuxPump bar from trim.hlsl and caustic.hlsl into /Game/2DArt/UI/Combat.
Run it through build_materials.sh: the materials are deleted first, because rebuilding one in place leaves its
parameter defaults one build behind. Anything tuned by hand in the two materials is lost, so change it here.
"""
import unreal, os, traceback
HERE = os.path.dirname(os.path.abspath(__file__)) + "/"
FOLDER = "/Game/2DArt/UI/Combat"
L, E, out = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, []
SIZE = [("Width", 228.), ("Height", 15.)]  # Box drawn by UVTGPlayerHearts::PaintAuxPump


def build(name, code, vectors, scalars, texture=None):
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mk = lambda c, x, y: L.create_material_expression(m, c, x, y)

    def mask(src, rgb, x, y):
        n = mk(unreal.MaterialExpressionComponentMask, x, y)
        for ch in "rgb":
            n.set_editor_property(ch, rgb)
        n.set_editor_property("a", not rgb)
        assert L.connect_material_expressions(src, "", n, "")
        return n

    pins = [("UV", mk(unreal.MaterialExpressionTextureCoordinate, -1200, -400))]
    if texture:
        pins.append(("T", mk(unreal.MaterialExpressionTime, -1200, -300)))
        tex = mk(unreal.MaterialExpressionTextureObjectParameter, -1200, -200)
        tex.set_editor_property("parameter_name", "CausticTexture")
        tex.set_editor_property("texture", unreal.load_asset(texture))
        pins.append(("Tex", tex))
    y = 0
    for n, v in vectors:
        e = mk(unreal.MaterialExpressionVectorParameter, -1200, y)
        e.set_editor_property("parameter_name", n)
        e.set_editor_property("default_value", unreal.LinearColor(*v, 1.))
        pins.append((n, mask(e, True, -900, y)))
        y += 200
    for n, v in scalars:
        e = mk(unreal.MaterialExpressionScalarParameter, -1200, y)
        e.set_editor_property("parameter_name", n)
        e.set_editor_property("default_value", v)
        pins.append((n, e))
        y += 100
    c = mk(unreal.MaterialExpressionCustom, -500, 0)
    c.set_editor_property("description", name)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n, _ in pins:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        ins.append(i)
    c.set_editor_property("inputs", ins)
    c.set_editor_property("code", open(HERE + code, encoding="utf-8").read())
    for n, e in pins:
        assert L.connect_material_expressions(e, "", c, n), n
    assert L.connect_material_property(mask(c, True, -150, -60), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert L.connect_material_property(mask(c, False, -150, 80), "", unreal.MaterialProperty.MP_OPACITY)
    L.recompile_material(m)
    for n, v in scalars:
        assert abs(L.get_material_default_scalar_parameter_value(m, n) - v) < 1e-5, n
    assert E.save_loaded_asset(m, False)
    s = L.get_statistics(m)
    out.append("%s: %d pixel instructions, %d samplers" % (name, s.num_pixel_shader_instructions, s.num_samplers))


try:
    build("M_AuxPump_Trim", "trim.hlsl",
          [("LightColor", (.62, .72, .70)), ("DarkColor", (.030, .042, .042))],
          SIZE + [("Thickness", 1.7), ("TrackOpacity", .65)])
    build("M_AuxPump_Caustic", "caustic.hlsl",
          [("WebColor", (.80, 1., 1.)), ("DeepColor", (.020, .22, .55))],
          [("Width", 215.), ("Height", 7.), ("TileSize", 165.), ("FlowSpeed", 1.), ("Strength", .48)],
          "/Game/Widget/BossHealthBar/T_SeaMonsterCaustic")
    out.append("PASS")
except Exception:
    out.append(traceback.format_exc())
open(HERE + "build_materials.log", "w", encoding="utf-8").write("\n".join(out))
