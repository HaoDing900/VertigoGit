"""First fight, less interruption (2026-12-12): replaces fight_cards.py's three chained cards.
  Attack - ONE card, a few seconds after the first enemy appears: punch, kick and charge together
  Punch  - hint, after Attack is closed
  Kick   - hint, after Punch
  Charge - hint, after Kick
The old Tutorial.Punch / .Kick / .Charge pages and their key lines are removed. Every other row is kept,
Picture columns included. Timing here is the first pass; after this the live numbers are in the table.
Run: UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
"""
import unreal, os, json

DL = unreal.DataTableFunctionLibrary
IA = "/Game/ThirdPerson/Input/Actions/"
P = "VTG.InfoPage"
LOG = []

def loc(ns, key, text):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (ns, key, text.replace('"', '\\"').replace('\n', '\\n'))

def read_rows(dt, cols):
    names = [str(n) for n in DL.get_data_table_row_names(dt)]
    data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in cols}
    return [dict({"Name": n}, **{c: data[c][i] for c in cols}) for i, n in enumerate(names)]

def write(dt, path, rows):
    ok = DL.fill_data_table_from_json_string(dt, json.dumps(rows))
    unreal.EditorAssetLibrary.save_loaded_asset(dt, False)
    LOG.append("%s ok=%s rows=%s" % (path, ok, [str(n) for n in DL.get_data_table_row_names(dt)]))

def replace(path, cols, drop, new_rows, first=False):
    """Drop the named rows, then put new_rows in (updating any with the same name)."""
    dt = unreal.load_asset(path)
    rows = [r for r in read_rows(dt, cols) if r["Name"] not in drop]
    by = {r["Name"]: r for r in rows}
    added = []
    for r in new_rows:
        if r["Name"] in by:
            by[r["Name"]].update(r)
        else:
            added.append(r)
    rows = added + rows if first else rows + added
    write(dt, path, rows)
    return dt

# --- the one card page
PAGE_COLS = ["Breadcrumb", "Title", "Body", "Picture", "PictureWidth", "DismissLabel", "bReturnToMainMenu"]
K = "Tutorial.Attack"
replace("/Game/Widget/InfoPage/DT_InfoPages", PAGE_COLS, {"Tutorial.Punch", "Tutorial.Kick", "Tutorial.Charge"}, [{
    "Name": K,
    "Breadcrumb": loc(P, K + ".Breadcrumb", "TUTORIAL / ATTACK"),
    "Title": loc(P, K + ".Title", "Attack"),
    "Body": loc(P, K + ".Body", "Mix punches and kicks into combos - the last hit of a combo hits hardest. Hold attack to charge a heavy hit."),
    "DismissLabel": loc(P, K + ".DismissLabel", "Continue"),
    "bReturnToMainMenu": "False",
}])

# --- its three key lines
LINE_COLS = ["Page", "Order", "Action", "KeyOverride", "Label"]
def line(name, order, action, key, label):
    return {"Name": name, "Page": K, "Order": str(order), "Action": IA + action + "." + action, "KeyOverride": key,
            "Label": loc(P, name + ".Label", label)}
replace("/Game/Widget/InfoPage/DT_InfoPageLines", LINE_COLS,
        {"Tutorial.Punch.Key", "Tutorial.Kick.Key", "Tutorial.Charge.Key"}, [
    line(K + ".Punch", 0, "IA_Fire", "LeftMouseButton", "Punch"),
    line(K + ".Kick", 1, "IA_AttackRight", "RightMouseButton", "Kick"),
    line(K + ".Charge", 2, "IA_Fire", "LeftMouseButton", "Hold: charge, release when full"),
])

# --- tutorial rows: Attack card, then the three hints in turn
TUT = "/Game/Widget/InfoPage/DT_Tutorials"
TUT_COLS = ["Style", "HintText", "HintAction", "HintKeyOverride", "HintPicture", "HintPictureHeight", "HintSeconds",
            "bHideWhenActionPressed", "CardPage", "AutoTrigger", "After", "Delay", "bInManual"]
T = "VTG.Tutorial"
def hint(name, text, action, after, delay, hide_when_pressed):
    return {"Name": name, "Style": "Hint", "HintText": loc(T, name + ".Hint", text), "HintAction": IA + action + "." + action,
            "HintKeyOverride": "", "HintSeconds": "6.000000", "bHideWhenActionPressed": str(hide_when_pressed),
            "CardPage": "None", "AutoTrigger": "AfterTutorial", "After": after, "Delay": str(delay), "bInManual": "False"}
dt = replace(TUT, TUT_COLS, set(), [
    {"Name": "Attack", "Style": "Card", "HintText": "", "HintAction": "None", "HintKeyOverride": "", "CardPage": K,
     "AutoTrigger": "FirstEnemyAppears", "After": "None", "Delay": "3.0", "bInManual": "True"},
    hint("Punch", "Punch. Keep pressing to chain a combo.", "IA_Fire", "Attack", 2.0, True),
    hint("Kick", "Kick. Mix punches and kicks for longer combos.", "IA_AttackRight", "Punch", 1.5, True),
    # Not hidden on press: pressing attack is how a charge starts, so it would vanish before it is read.
    hint("Charge", "Hold attack to charge, release when full for a heavy hit.", "IA_Fire", "Kick", 1.5, False),
], first=True)

for c in ["Style", "CardPage", "AutoTrigger", "After", "Delay", "HintText", "bHideWhenActionPressed"]:
    LOG.append("Tut.%s: %s" % (c, list(DL.get_data_table_column_as_string(dt, c))))
open(os.path.join(os.path.dirname(__file__), "attack_card.log"), "w", encoding="utf-8").write("\n".join(LOG))
