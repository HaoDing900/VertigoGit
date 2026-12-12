"""Split the old Combo hint (punch + kick in one line, one icon) into two hints: Combo = punch (LMB icon),
Kick = kick (RMB icon), Kick placed right after Combo so they queue in that order on the first fight.
Text never names a key: the icon shows it, so a rebind or a gamepad needs no new wording."""
import unreal, os, json

DL = unreal.DataTableFunctionLibrary
IA = "/Game/ThirdPerson/Input/Actions/"
T = "VTG.Tutorial"
PATH = "/Game/Widget/InfoPage/DT_Tutorials"
COLS = ["Style", "HintText", "HintAction", "HintKeyOverride", "HintPicture", "HintPictureHeight", "HintSeconds",
        "bHideWhenActionPressed", "CardPage", "AutoTrigger", "bInManual"]

def loc(key, text):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (T, key, text.replace('"', '\\"').replace('\n', '\\n'))

dt = unreal.load_asset(PATH)
names = [str(n) for n in DL.get_data_table_row_names(dt)]
data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in COLS}
rows = [dict({"Name": n}, **{c: data[c][i] for c in COLS}) for i, n in enumerate(names)]
rows = [r for r in rows if r["Name"] != "Kick"]

combo = next(r for r in rows if r["Name"] == "Combo")
combo.update({"HintText": loc("Combo.Hint", "Punch. Keep pressing to chain a combo."),
              "HintAction": IA + "IA_Fire.IA_Fire", "HintKeyOverride": "LeftMouseButton"})
kick = dict(combo)
kick.update({"Name": "Kick", "HintText": loc("Kick.Hint", "Kick. Mix punches and kicks for longer combos."),
             "HintAction": IA + "IA_AttackRight.IA_AttackRight", "HintKeyOverride": "RightMouseButton"})
rows.insert(rows.index(combo) + 1, kick)

ok = DL.fill_data_table_from_json_string(dt, json.dumps(rows))
unreal.EditorAssetLibrary.save_loaded_asset(dt, False)
log = ["ok=%s rows=%s" % (ok, [str(n) for n in DL.get_data_table_row_names(dt)])]
for c in ["HintText", "HintAction", "AutoTrigger"]:
    log.append("%s: %s" % (c, list(DL.get_data_table_column_as_string(dt, c))))
open(os.path.join(os.path.dirname(__file__), "split_punch_kick.log"), "w", encoding="utf-8").write("\n".join(log))
