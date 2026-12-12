"""Create DT_Tutorials and add the two tutorial card pages to the info page tables.
Re-runnable: existing rows are kept as they are; only missing rows are added.
The wording here is only the first draft. The current wording is set by rewrite_wording.py (run it after this)."""
import unreal, os, json

DL = unreal.DataTableFunctionLibrary
LOG = []
IA = "/Game/ThirdPerson/Input/Actions/"

def loc(ns, key, text):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (ns, key, text.replace('"', '\\"').replace('\n', '\\n'))

def read_rows(dt, cols):
    names = [str(n) for n in DL.get_data_table_row_names(dt)]
    data = {c: DL.get_data_table_column_as_string(dt, c) for c in cols}
    return [dict({"Name": n}, **{c: data[c][i] for c in cols}) for i, n in enumerate(names)]

def merge(path, cols, new_rows):
    dt = unreal.load_asset(path)
    rows = read_rows(dt, cols)
    have = {r["Name"] for r in rows}
    added = [r for r in new_rows if r["Name"] not in have]
    if not added:
        LOG.append("%s: nothing to add" % path); return
    ok = DL.fill_data_table_from_json_string(dt, json.dumps(rows + added))
    unreal.EditorAssetLibrary.save_loaded_asset(dt, False)
    LOG.append("%s: +%s ok=%s" % (path, [r["Name"] for r in added], ok))

# ---- card pages (wording + key lines live in the info page tables) -----------------------------------
P = "VTG.InfoPage"
merge("/Game/Widget/InfoPage/DT_InfoPages", ["Breadcrumb", "Title", "Body", "DismissLabel", "bReturnToMainMenu"], [
    {"Name": "Tutorial.ArmorStance",
     "Breadcrumb": loc(P, "Tutorial.ArmorStance.Breadcrumb", "TUTORIAL / ARMOR & STANCE"),
     "Title": loc(P, "Tutorial.ArmorStance.Title", "Crust and Stance"),
     "Body": loc(P, "Tutorial.ArmorStance.Body", "Some enemies wear a crust. Fists barely scratch it - the hammer cracks it (the blue bar).\nOnce the crust is gone, keep hitting to empty their stance bar. An empty stance bar breaks their guard."),
     "DismissLabel": loc(P, "Tutorial.ArmorStance.DismissLabel", "Continue"),
     "bReturnToMainMenu": "False"},
    {"Name": "Tutorial.AuxPump",
     "Breadcrumb": loc(P, "Tutorial.AuxPump.Breadcrumb", "TUTORIAL / AUXPUMP"),
     "Title": loc(P, "Tutorial.AuxPump.Title", "AuxPump"),
     "Body": loc(P, "Tutorial.AuxPump.Body", "Every hit you land charges the AuxPump. When it is full it starts leaking.\nWhile leaking, enemies that get close are shocked - and a perfect dodge discharges it into everything around you."),
     "DismissLabel": loc(P, "Tutorial.AuxPump.DismissLabel", "Continue"),
     "bReturnToMainMenu": "False"},
])
merge("/Game/Widget/InfoPage/DT_InfoPageLines", ["Page", "Order", "Action", "KeyOverride", "Label"], [
    {"Name": "Tutorial.ArmorStance.Hammer", "Page": "Tutorial.ArmorStance", "Order": "0", "Action": IA + "IA_Fire.IA_Fire", "KeyOverride": "LeftMouseButton",
     "Label": loc(P, "Tutorial.ArmorStance.Hammer.Label", "Hammer: crack the crust")},
    {"Name": "Tutorial.ArmorStance.Switch", "Page": "Tutorial.ArmorStance", "Order": "1", "Action": IA + "IA_SwitchWeapon.IA_SwitchWeapon", "KeyOverride": "E",
     "Label": loc(P, "Tutorial.ArmorStance.Switch.Label", "Switch weapon")},
    {"Name": "Tutorial.AuxPump.Dodge", "Page": "Tutorial.AuxPump", "Order": "0", "Action": IA + "IA_Dodge.IA_Dodge", "KeyOverride": "SpaceBar",
     "Label": loc(P, "Tutorial.AuxPump.Dodge.Label", "Perfect dodge while leaking: discharge")},
])

# ---- DT_Tutorials -------------------------------------------------------------------------------------
path = "/Game/Widget/InfoPage/DT_Tutorials"
row_struct = unreal.load_object(None, "/Script/Vertigo.VTGTutorialRow")
dt = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
if dt is None:
    factory = unreal.DataTableFactory()
    factory.set_editor_property("struct", row_struct)
    dt = unreal.AssetToolsHelpers.get_asset_tools().create_asset("DT_Tutorials", "/Game/Widget/InfoPage", unreal.DataTable, factory)
    LOG.append("created %s" % path)

T = "VTG.Tutorial"
def hint(name, text, action, key, seconds=8, hide=True, trigger="None"):
    return {"Name": name, "Style": "Hint", "HintText": loc(T, name + ".Hint", text), "HintAction": IA + action + "." + action,
            "HintKeyOverride": key, "HintSeconds": seconds, "bHideWhenActionPressed": hide, "CardPage": "None",
            "AutoTrigger": trigger, "bInManual": False}
def card(name, page, trigger="None"):
    return {"Name": name, "Style": "Card", "HintText": "", "HintAction": "None", "HintKeyOverride": "None", "HintSeconds": 8,
            "bHideWhenActionPressed": True, "CardPage": page, "AutoTrigger": trigger, "bInManual": True}

wanted = [
    hint("Combo", "Attack and kick - mix them for combos.", "IA_Fire", "LeftMouseButton", 9, False, "FirstCombat"),
    hint("Charge", "Hold attack to charge, release for a heavy hit.", "IA_Fire", "LeftMouseButton", 9, False, "FirstCombat"),
    hint("Hammer", "The hammer now swings on attack.", "IA_Fire", "LeftMouseButton", 8, False, "FirstWeaponPickup"),
    card("ArmorStance", "Tutorial.ArmorStance", "FirstArmoredEnemy"),
    card("AuxPump", "Tutorial.AuxPump", "FirstLeakageLeashed"),
]
existing = [str(n) for n in DL.get_data_table_row_names(dt)]
if existing:
    LOG.append("DT_Tutorials already has %s - left alone" % existing)
else:
    ok = DL.fill_data_table_from_json_string(dt, json.dumps(wanted))
    LOG.append("DT_Tutorials filled ok=%s rows=%s" % (ok, [str(n) for n in DL.get_data_table_row_names(dt)]))
unreal.EditorAssetLibrary.save_loaded_asset(dt, False)

# read back
for c in ["Style", "HintText", "HintAction", "CardPage", "AutoTrigger"]:
    LOG.append("%s: %s" % (c, DL.get_data_table_column_as_string(dt, c)))
open(os.path.join(os.path.dirname(__file__), "seed_tutorials.log"), "w", encoding="utf-8").write("\n".join(LOG))
