"""The "this choice can end the story early" hint (2026-12-14): a small "!" line, not a pausing card, shown when the sign / refuse replies appear in the
police station (L3PoliceStation_Still, the line the three replies hang off: NPC_147).

Does three things (safe to run twice):
  1. imports T_UI_Warning.png (make_warning_icon.ps1 draws it) and writes DT_Tutorials row EarlyEnding as a Hint with
     that picture, shown over the dialogue. The DT_InfoPages row of the earlier card version is removed.
  2. a VTG Show Tutorial event (EarlyEnding, When Replies Appear) on NPC_147
  3. a VTG Tutorial Director in L3_CentralPoliceStation_FrontDoor_DownStream, allowed: EarlyEnding only
NOT done here (Python cannot edit Blueprint graphs): BPLM_PoliceStation's HardInitiate must call
Get Tutorial Director -> Open. Until it does, the hint never shows. (-run=VTGAlleyRepair -PoliceEarlyEnding does that.)

Wording is English source like the other tutorial rows; the Chinese goes in the localization panel.
Run: UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
"""
import unreal, os, json, shutil

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "install.result.txt")
DL = unreal.DataTableFunctionLibrary
EAL = unreal.EditorAssetLibrary
P = "VTG.InfoPage"
TUTORIAL = "EarlyEnding"
PAGE = "Tutorial.EarlyEnding"  # the card page of the first version; dropped now
ICON = "/Game/2DArt/UI/T_UI_Warning"
HINT = "Some choices end the story early. An early ending is not the whole story."
DIALOGUE = "/Game/Narrative/Dialogues/Levels/L3PoliceStation/L3PoliceStation_Still"
NODE = "DialogueNode_NPC_147"
MAP = "/Game/ThirdPerson/Maps/PoliceStation/L3_CentralPoliceStation_FrontDoor_DownStream"
LABEL = "VTG_TutorialDirector"
ARRAY_COLS = {"MorePages"}
LOG = []


def backup(package, ext):
    src = os.path.join(unreal.Paths.project_content_dir(), package[len("/Game/"):] + ext)
    dst_dir = os.path.join(unreal.Paths.project_saved_dir(), "QA", "EarlyEndingHintBefore")
    os.makedirs(dst_dir, exist_ok=True)
    dst = os.path.join(dst_dir, os.path.basename(src))
    if not os.path.exists(dst):
        shutil.copy2(src, dst)


def loc(key, text):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (P, key, text.replace('"', '\\"').replace('\n', '\\n'))


def as_list(text):
    inner = text.strip().strip("()")
    return [p.strip().strip('"') for p in inner.split(",") if p.strip().strip('"')]


def write_rows(path, cols, row=None, drop=None):
    """Put `row` in the table (replacing a row of that name) and/or drop the row named `drop`.
    Every other row is written back as read, in the same order."""
    dt = unreal.load_asset(path)
    names = [str(n) for n in DL.get_data_table_row_names(dt)]
    data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in cols}
    rows = []
    for i, n in enumerate(names):
        if n == drop:
            continue
        if row and n == row["Name"]:
            rows.append(row)
            continue
        r = {"Name": n}
        for c in cols:
            r[c] = as_list(data[c][i]) if c in ARRAY_COLS else data[c][i]
        rows.append(r)
    if row and row["Name"] not in names:
        rows.append(row)
    want = [r["Name"] for r in rows]
    if drop and drop not in names and not row:
        LOG.append("%s: no row %s, nothing to drop" % (path, drop))
        return
    backup(path, ".uasset")
    DL.fill_data_table_from_json_string(dt, json.dumps(rows))
    after = [str(n) for n in DL.get_data_table_row_names(dt)]
    assert after == want, "%s rows changed unexpectedly: %s" % (path, after)
    assert EAL.save_loaded_asset(dt, False), "could not save %s" % path
    LOG.append("%s: rows now %s" % (path, after))


def import_icon():
    if EAL.does_asset_exist(ICON):
        LOG.append("icon: %s already there" % ICON)
        return
    task = unreal.AssetImportTask()
    task.filename = os.path.join(HERE, "T_UI_Warning.png")
    assert os.path.exists(task.filename), "run make_warning_icon.ps1 first"
    task.destination_path = ICON.rsplit("/", 1)[0]
    task.destination_name = ICON.rsplit("/", 1)[1]
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(ICON)
    assert tex, "icon import failed"
    # A UI picture: no mips, no streaming, no block compression (it would smear the thin outline).
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("never_stream", True)
    assert EAL.save_loaded_asset(tex, False), "could not save the icon"
    LOG.append("icon: imported %s" % ICON)


try:
    # ---- 1. the "!" picture and the tutorial row (a Hint; the card page of the first version goes away)
    import_icon()
    write_rows("/Game/Widget/InfoPage/DT_Tutorials",
               ["Style", "HintText", "HintAction", "HintKeyOverride", "HintPicture", "HintPictureHeight", "HintSeconds",
                "bHideWhenActionPressed", "CardPage", "MorePages", "bShowDuringDialogue", "bIgnoreCardGap", "bShowEveryTime",
                "AutoTrigger", "After", "Delay", "bInManual"],
               row={"Name": TUTORIAL, "Style": "Hint",
                    "HintText": 'NSLOCTEXT("VTG.Tutorial", "EarlyEnding.Hint", "%s")' % HINT,
                    "HintAction": "None", "HintKeyOverride": "",
                    "HintPicture": "%s.%s" % (ICON, ICON.rsplit("/", 1)[1]), "HintPictureHeight": "80.0",
                    "HintSeconds": "10.0", "bHideWhenActionPressed": "True",
                    "CardPage": "None", "MorePages": [], "bShowDuringDialogue": "True", "bIgnoreCardGap": "False",
                    "bShowEveryTime": "False", "AutoTrigger": "None", "After": "None", "Delay": "0.0", "bInManual": "False"})
    write_rows("/Game/Widget/InfoPage/DT_InfoPages",
               ["Breadcrumb", "Title", "Body", "Picture", "PictureWidth", "DismissLabel", "bReturnToMainMenu"],
               drop=PAGE)

    # ---- 2. the dialogue line the sign / refuse replies hang off
    bp = unreal.load_asset(DIALOGUE)
    node = unreal.find_object(None, "%s.%s:DialogueTemplate.%s" % (DIALOGUE, DIALOGUE.split("/")[-1], NODE))
    assert node, "node %s not found" % NODE
    replies = list(node.get_editor_property("player_replies"))
    assert len(replies) == 3, "%s has %d player replies, expected read on / sign / refuse" % (NODE, len(replies))
    events = list(node.get_editor_property("events"))
    mine = [e for e in events if isinstance(e, unreal.VTGShowTutorialEvent)
            and str(e.get_editor_property("tutorial_id")) == TUTORIAL]
    if mine:
        LOG.append("dialogue: %s already asks for %s" % (NODE, TUTORIAL))
    else:
        backup(DIALOGUE, ".uasset")
        ev = unreal.new_object(unreal.VTGShowTutorialEvent, node)
        ev.set_editor_property("tutorial_id", TUTORIAL)
        ev.set_editor_property("timing", unreal.VTGTutorialDialogueTiming.WHEN_REPLIES_APPEAR)
        ev.set_editor_property("event_runtime", unreal.EventRuntime.START)
        ev.set_editor_property("refire_on_load", False)
        node.modify()
        node.set_editor_property("events", events + [ev])
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        assert EAL.save_loaded_asset(bp, False), "could not save the dialogue"
        LOG.append("dialogue: added VTG Show Tutorial (%s, when replies appear) to %s; events now %s" % (
            TUTORIAL, NODE, [e.get_class().get_name() for e in node.get_editor_property("events")]))

    # ---- 3. the director in the map
    assert unreal.EditorLevelLibrary.load_level(MAP), "could not load the map"
    actors = unreal.EditorLevelLibrary.get_all_level_actors()
    directors = [a for a in actors if isinstance(a, unreal.VTGTutorialDirector)]
    if directors:
        allowed = [str(n) for n in directors[0].get_editor_property("allowed_tutorials")]
        LOG.append("map: director already placed (%s), allowed=%s" % (directors[0].get_actor_label(), allowed))
        assert not allowed or TUTORIAL in allowed, "the director's Allowed Tutorials leaves %s out" % TUTORIAL
    else:
        managers = [a for a in actors if a.get_class().get_name().startswith("BPLM_PoliceStation")]
        assert len(managers) == 1, "expected one BPLM_PoliceStation in the map, found %d" % len(managers)
        backup(MAP, ".umap")
        where = managers[0].get_actor_location() + unreal.Vector(0, 0, 120)
        actor = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.VTGTutorialDirector, where)
        assert actor, "spawn failed"
        actor.set_actor_label(LABEL)
        # Only this card: the combat tutorials have nothing to do in the police station.
        actor.set_editor_property("allowed_tutorials", [TUTORIAL])
        assert unreal.EditorLevelLibrary.save_current_level(), "could not save the map"
        LOG.append("map: placed %s at %s, allowed=[%s]" % (LABEL, where, TUTORIAL))
    LOG.append("OK")
except Exception as error:  # the commandlet swallows tracebacks; this file is the only witness
    LOG.append("FAILED: %r" % (error,))
open(OUT, "w", encoding="utf-8").write("\n".join(LOG))
