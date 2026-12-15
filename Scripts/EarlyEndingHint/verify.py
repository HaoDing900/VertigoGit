"""Read-only check of what install.py wrote, from the saved assets. Writes verify.result.txt.
Run: UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
"""
import unreal, os

DL = unreal.DataTableFunctionLibrary
L = []
try:
    for path, cols in [("/Game/Widget/InfoPage/DT_Tutorials", ["Style", "CardPage", "MorePages", "bShowDuringDialogue", "bIgnoreCardGap", "AutoTrigger", "After", "Delay", "HintText", "HintPicture", "HintPictureHeight", "HintSeconds"]),
                       ("/Game/Widget/InfoPage/DT_InfoPages", ["Title", "Body", "DismissLabel", "Picture", "PictureWidth"])]:
        dt = unreal.load_asset(path)
        names = [str(n) for n in DL.get_data_table_row_names(dt)]
        L.append("== %s" % path)
        data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in cols}
        for i, n in enumerate(names):
            L.append("  %s: %s" % (n, " | ".join("%s=%s" % (c, data[c][i][:110]) for c in cols)))

    D = "/Game/Narrative/Dialogues/Levels/L3PoliceStation/L3PoliceStation_Still"
    unreal.load_asset(D)
    for owner in ["L3PoliceStation_Still", "L3PoliceStation_Still_C"]:
        node = unreal.find_object(None, "%s.%s:DialogueTemplate.DialogueNode_NPC_147" % (D, owner))
        L.append("== NPC_147 on %s: %s" % (owner, node is not None))
        if node:
            for e in node.get_editor_property("events"):
                extra = ""
                if isinstance(e, unreal.VTGShowTutorialEvent):
                    extra = " id=%s timing=%s runtime=%s refire=%s" % (e.get_editor_property("tutorial_id"), e.get_editor_property("timing"),
                                                                       e.get_editor_property("event_runtime"), e.get_editor_property("refire_on_load"))
                L.append("    %s%s" % (e.get_class().get_name(), extra))
            L.append("    replies=%d" % len(node.get_editor_property("player_replies")))

    tex = unreal.load_asset("/Game/2DArt/UI/T_UI_Warning")
    L.append("== icon %s %sx%s group=%s compression=%s mips=%s" % (tex is not None, tex.blueprint_get_size_x(), tex.blueprint_get_size_y(), tex.get_editor_property("lod_group"), tex.get_editor_property("compression_settings"), tex.get_editor_property("mip_gen_settings")))

    unreal.EditorLevelLibrary.load_level("/Game/ThirdPerson/Maps/PoliceStation/L3_CentralPoliceStation_FrontDoor_DownStream")
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        if isinstance(a, unreal.VTGTutorialDirector):
            L.append("== director %s allowed=%s" % (a.get_actor_label(), [str(n) for n in a.get_editor_property("allowed_tutorials")]))
    L.append("OK")
except Exception as error:
    L.append("FAILED: %r" % (error,))
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "verify.result.txt"), "w", encoding="utf-8").write("\n".join(L))
