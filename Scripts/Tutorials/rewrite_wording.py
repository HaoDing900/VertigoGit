"""Overwrite the tutorial / combat-page wording so it matches the real combat system.
Unlike seed_tutorials.py this REPLACES the rows named below (other rows are kept).
Combat.Block is removed: right mouse is kick, there is no block."""
import unreal, os, json

DL = unreal.DataTableFunctionLibrary
LOG = []
IA = "/Game/ThirdPerson/Input/Actions/"
P = "VTG.InfoPage"
T = "VTG.Tutorial"

def loc(ns, key, text):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (ns, key, text.replace('"', '\\"').replace('\n', '\\n'))

def read_rows(dt, cols):
    names = [str(n) for n in DL.get_data_table_row_names(dt)]
    data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in cols}
    return [dict({"Name": n}, **{c: data[c][i] for c in cols}) for i, n in enumerate(names)]

def replace(path, cols, rows_in, remove=()):
    dt = unreal.load_asset(path)
    rows = [r for r in read_rows(dt, cols) if r["Name"] not in remove]
    by = {r["Name"]: r for r in rows}
    for r in rows_in:
        if r["Name"] in by:
            by[r["Name"]].update(r)
        else:
            rows.append(r)
    ok = DL.fill_data_table_from_json_string(dt, json.dumps(rows))
    unreal.EditorAssetLibrary.save_loaded_asset(dt, False)
    LOG.append("%s ok=%s rows=%s" % (path, ok, [str(n) for n in DL.get_data_table_row_names(dt)]))

PAGE_COLS = ["Breadcrumb", "Title", "Body", "DismissLabel", "bReturnToMainMenu"]
replace("/Game/Widget/InfoPage/DT_InfoPages", PAGE_COLS, [
    {"Name": "Combat",
     "Body": loc(P, "Combat.Body", "Punches and kicks chain into each other - mix them to build combos. The last hit of a combo hits hardest.")},
    {"Name": "Tutorial.ArmorStance",
     "Body": loc(P, "Tutorial.ArmorStance.Body", "Some enemies wear a crust (the blue bar). Fists barely scratch it - the hammer cracks it fast.\nOnce the crust is gone, switch back to fists: they empty the stance bar faster. An empty stance bar breaks their guard.")},
    {"Name": "Tutorial.AuxPump",
     "Body": loc(P, "Tutorial.AuxPump.Body", "Landing hits and perfect dodges charge the AuxPump. When it is full it starts leaking - spend it before it drains away.\nWhile leaking, a perfect dodge discharges it into everyone around you, draining their stance. Any dodge that slips a hit also shocks the attacker.")},
])

LINE_COLS = ["Page", "Order", "Action", "KeyOverride", "Label"]
def line(name, page, order, action, key, label):
    return {"Name": name, "Page": page, "Order": str(order), "Action": IA + action + "." + action, "KeyOverride": key,
            "Label": loc(P, name + ".Label", label)}
replace("/Game/Widget/InfoPage/DT_InfoPageLines", LINE_COLS, [
    line("Combat.Attack", "Combat", 0, "IA_Fire", "LeftMouseButton", "Punch"),
    line("Combat.Kick", "Combat", 1, "IA_AttackRight", "RightMouseButton", "Kick"),
    line("Combat.Charge", "Combat", 2, "IA_Fire", "LeftMouseButton", "Hold: charge, release when full"),
    line("Combat.Dodge", "Combat", 3, "IA_Dodge", "SpaceBar", "Dodge - right before a hit lands for a perfect dodge"),
    line("Tutorial.ArmorStance.Hammer", "Tutorial.ArmorStance", 0, "IA_Fire", "LeftMouseButton", "Hammer: crack the crust"),
    line("Tutorial.ArmorStance.Switch", "Tutorial.ArmorStance", 1, "IA_SwitchWeapon", "E", "Switch between fists and hammer"),
], remove=("Combat.Block",))

TUT_COLS = ["Style", "HintText", "HintAction", "HintKeyOverride", "HintSeconds", "bHideWhenActionPressed", "CardPage", "AutoTrigger", "bInManual"]
replace("/Game/Widget/InfoPage/DT_Tutorials", TUT_COLS, [
    {"Name": "Combo", "HintText": loc(T, "Combo.Hint", "Punch, and kick with right mouse - mix them for combos.")},
    {"Name": "Charge", "HintText": loc(T, "Charge.Hint", "Hold attack to charge, release when full for a heavy hit.")},
    {"Name": "Hammer", "HintText": loc(T, "Hammer.Hint", "Hammer equipped. Switch between fists and hammer."),
     "HintAction": IA + "IA_SwitchWeapon.IA_SwitchWeapon", "HintKeyOverride": "E"},
])

dt = unreal.load_asset("/Game/Widget/InfoPage/DT_InfoPageLines")
for c in ["Page", "Action", "Label"]:
    LOG.append("Lines.%s: %s" % (c, list(DL.get_data_table_column_as_string(dt, c))))
dt = unreal.load_asset("/Game/Widget/InfoPage/DT_InfoPages")
LOG.append("Pages.Body: %s" % list(DL.get_data_table_column_as_string(dt, "Body")))
dt = unreal.load_asset("/Game/Widget/InfoPage/DT_Tutorials")
for c in ["HintText", "HintAction", "AutoTrigger"]:
    LOG.append("Tut.%s: %s" % (c, list(DL.get_data_table_column_as_string(dt, c))))
open(os.path.join(os.path.dirname(__file__), "rewrite_wording.log"), "w", encoding="utf-8").write("\n".join(LOG))
