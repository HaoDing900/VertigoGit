"""Tutorial pictures (2026-12-15): imports the chosen crops and puts them on the cards and hints.
Only Picture / PictureWidth (DT_InfoPages) and HintPicture / HintPictureHeight (DT_Tutorials) of the rows below are written;
every other cell is checked unchanged. To swap one picture: replace the PNG in Scripts/Tutorials/pictures (or reimport the
texture) and run again. The PNGs are not in git; the textures are.
Run: UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
"""
import unreal, os, sys, json, shutil, traceback

HERE = os.path.dirname(os.path.abspath(__file__))
PNG = os.path.join(HERE, "pictures")
TEX = "/Game/2DArt/UI/Tutorial/"
DL = unreal.DataTableFunctionLibrary
EAL = unreal.EditorAssetLibrary
LOG = []
SOURCES = {
    "T_Tut_Punch": "use_punch", "T_Tut_Kick": "use_kick", "T_Tut_Hammer": "use_hammer", "T_Tut_Hearts": "use_hearts",
    "T_Tut_PerfectDodge": "use_dodge", "T_Tut_PumpCharged": "use_pump", "T_Tut_PumpReleaseRaw": "use_release_raw",
    "T_Tut_CrustBar": "use_crust", "T_Tut_StanceBreak": "use_stance", "T_Tut_Pill": "use_pill", "T_Tut_PumpLeashed": "use_pump_leashed",
}
CARDS = {  # page: (texture, width). The long English cards get tall narrow pictures: wider ones push the text onto Continue.
    "Tutorial.Attack": ("T_Tut_Punch", 320), "Tutorial.Stance": ("T_Tut_StanceBreak", 200), "Tutorial.ArmorStance": ("T_Tut_CrustBar", 200),
    "Tutorial.AuxPump": ("T_Tut_PumpCharged", 200), "Tutorial.AuxPump.Leashed": ("T_Tut_PumpLeashed", 200),
    "Tutorial.AuxPump.Raw": ("T_Tut_PumpReleaseRaw", 320), "Tutorial.Apartment.Combat": ("T_Tut_Hearts", 320),
    "Tutorial.Apartment.Story": ("T_Tut_Pill", 240),
}
HINTS = {  # tutorial: (texture, height)
    "Punch": ("T_Tut_Punch", 120), "Kick": ("T_Tut_Kick", 120), "Hammer": ("T_Tut_Hammer", 120), "Dodge": ("T_Tut_PerfectDodge", 120),
}
ONLY = os.environ.get("VTG_TUT_PICTURE")  # texture names, comma separated: import and place just those
if ONLY:
    ONLY = ONLY.split(",")
    SOURCES = {t: SOURCES[t] for t in ONLY}
    CARDS = {p: v for p, v in CARDS.items() if v[0] in ONLY}
    HINTS = {p: v for p, v in HINTS.items() if v[0] in ONLY}
COLS = {
    "DT_Tutorials": ["Style", "HintText", "HintAction", "HintKeyOverride", "HintPicture", "HintPictureHeight", "HintSeconds",
                     "bHideWhenActionPressed", "CardPage", "MorePages", "bShowDuringDialogue", "bIgnoreCardGap", "bShowEveryTime",
                     "AutoTrigger", "After", "Delay", "bInManual"],
    "DT_InfoPages": ["Breadcrumb", "Title", "Body", "Picture", "PictureWidth", "DismissLabel", "bReturnToMainMenu"],
}


def as_list(text):
    return [p.strip().strip('"') for p in text.strip().strip("()").split(",") if p.strip().strip('"')]


def read(dt, cols):
    names = [str(n) for n in DL.get_data_table_row_names(dt)]
    data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in cols}
    return [dict([("Name", n)] + [(c, as_list(data[c][i]) if c == "MorePages" else data[c][i]) for c in cols]) for i, n in enumerate(names)]


def write(table, changes):
    path, cols = "/Game/Widget/InfoPage/" + table, COLS[table]
    keep = os.path.join(unreal.Paths.project_saved_dir(), "QA", "TutorialPicturesBefore")
    os.makedirs(keep, exist_ok=True)
    if not os.path.exists(os.path.join(keep, table + ".uasset")):
        shutil.copy2(os.path.join(unreal.Paths.project_content_dir(), "Widget/InfoPage", table + ".uasset"), keep)
    dt = unreal.load_asset(path)
    before = read(dt, cols)
    rows = json.loads(json.dumps(before))
    assert not set(changes) - {r["Name"] for r in rows}, "missing rows in " + table
    for r in rows:
        r.update(changes.get(r["Name"], {}))
    assert DL.fill_data_table_from_json_string(dt, json.dumps(rows)), table
    after = read(dt, cols)
    assert [r["Name"] for r in after] == [r["Name"] for r in before], table
    for old, new in zip(before, after):
        for c in cols:
            want = changes.get(old["Name"], {}).get(c)
            if want is None:
                assert new[c] == old[c], "%s.%s.%s changed: %s -> %s" % (table, old["Name"], c, old[c], new[c])
            elif c in ("PictureWidth", "HintPictureHeight"):
                assert abs(float(new[c]) - want) < .01, (old["Name"], c, new[c])
            else:
                assert new[c] == want, (old["Name"], c, new[c])
            if want is not None and new[c] != old[c]:
                LOG.append("%s.%s: %s -> %s" % (old["Name"], c, old[c], new[c]))
    assert EAL.save_loaded_asset(dt, False), table
    LOG.append("%s ok: %s" % (table, sorted(changes)))


try:
    # Interchange imports asynchronously and ignores destination_name; the old texture factory does neither.
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.Enable 0")
    tasks = []
    for name, source in SOURCES.items():
        task = unreal.AssetImportTask()
        task.filename = os.path.join(PNG, source + ".png")
        assert os.path.exists(task.filename), task.filename
        task.destination_path, task.destination_name = TEX.rstrip("/"), name
        task.automated, task.replace_existing, task.save = True, True, False
        task.factory = unreal.TextureFactory()
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name in SOURCES:
        tex = unreal.load_asset(TEX + name)
        assert tex, name
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property("never_stream", True)
        tex.set_editor_property("srgb", True)
        assert EAL.save_loaded_asset(tex, False), name
    LOG.append("textures ok: %d" % len(SOURCES))
    ref = lambda t: TEX + t + "." + t
    if CARDS:
        write("DT_InfoPages", {p: {"Picture": ref(t), "PictureWidth": w} for p, (t, w) in CARDS.items()})
    if HINTS:
        write("DT_Tutorials", {p: {"HintPicture": ref(t), "HintPictureHeight": h} for p, (t, h) in HINTS.items()})
    LOG.append("OK")
except Exception:
    LOG.append("FAILED\n" + traceback.format_exc())
open(os.path.join(HERE, "pictures.log"), "w", encoding="utf-8").write("\n".join(LOG))
