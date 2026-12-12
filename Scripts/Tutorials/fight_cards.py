"""First-fight tutorials as three chained cards (2026-12-12):
  Punch  - card, a few seconds after the first enemy appears
  Kick   - card, after Punch is closed
  Charge - card, after Kick is closed
The old Combo hint row becomes Punch (row renamed). Hammer / ArmorStance / AuxPump rows are left alone.
Pages and key lines are REPLACED by name; every other row is kept, Picture columns included.
Timing values here are only the first pass: the live numbers are in the table, and Docs/TutorialTiming.zh-CN.md
says what each one is."""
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

def upsert(path, cols, new_rows):
    dt = unreal.load_asset(path)
    rows = read_rows(dt, cols)
    by = {r["Name"]: r for r in rows}
    for r in new_rows:
        if r["Name"] in by:
            by[r["Name"]].update(r)
        else:
            rows.append(r)
    write(dt, path, rows)

# --- the three card pages
PAGE_COLS = ["Breadcrumb", "Title", "Body", "Picture", "PictureWidth", "DismissLabel", "bReturnToMainMenu"]
def page(name, crumb, title, body):
    k = "Tutorial." + name
    return {"Name": k, "Breadcrumb": loc(P, k + ".Breadcrumb", crumb), "Title": loc(P, k + ".Title", title),
            "Body": loc(P, k + ".Body", body), "DismissLabel": loc(P, k + ".DismissLabel", "Continue"),
            "bReturnToMainMenu": "False"}
upsert("/Game/Widget/InfoPage/DT_InfoPages", PAGE_COLS, [
    page("Punch", "TUTORIAL / PUNCH", "Punch",
         "Press to punch. Keep pressing and the punches chain into a combo - the last hit of a combo hits hardest."),
    page("Kick", "TUTORIAL / KICK", "Kick",
         "Kicks chain with punches. Mix the two to build longer combos."),
    page("Charge", "TUTORIAL / CHARGED ATTACK", "Charged Attack",
         "Hold attack to charge up. Release once it is full for a heavy hit."),
])

# --- one key line per card
LINE_COLS = ["Page", "Order", "Action", "KeyOverride", "Label"]
def line(name, page_id, action, key, label):
    return {"Name": name, "Page": page_id, "Order": "0", "Action": IA + action + "." + action, "KeyOverride": key,
            "Label": loc(P, name + ".Label", label)}
upsert("/Game/Widget/InfoPage/DT_InfoPageLines", LINE_COLS, [
    line("Tutorial.Punch.Key", "Tutorial.Punch", "IA_Fire", "LeftMouseButton", "Punch"),
    line("Tutorial.Kick.Key", "Tutorial.Kick", "IA_AttackRight", "RightMouseButton", "Kick"),
    line("Tutorial.Charge.Key", "Tutorial.Charge", "IA_Fire", "LeftMouseButton", "Hold, release when full"),
])

# --- the tutorial rows: Combo -> Punch, all three cards, chained
TUT = "/Game/Widget/InfoPage/DT_Tutorials"
TUT_COLS = ["Style", "HintText", "HintAction", "HintKeyOverride", "HintPicture", "HintPictureHeight", "HintSeconds",
            "bHideWhenActionPressed", "CardPage", "AutoTrigger", "After", "Delay", "bInManual"]
dt = unreal.load_asset(TUT)
rows = read_rows(dt, TUT_COLS)
for r in rows:
    if r["Name"] == "Combo":
        r["Name"] = "Punch"
def card(r, page_id, trigger, after, delay):
    r.update({"Style": "Card", "CardPage": page_id, "AutoTrigger": trigger, "After": after, "Delay": str(delay),
              "bInManual": "True"})
by = {r["Name"]: r for r in rows}
card(by["Punch"], "Tutorial.Punch", "FirstEnemyAppears", "None", 3.0)
card(by["Kick"], "Tutorial.Kick", "AfterTutorial", "Punch", 2.0)
card(by["Charge"], "Tutorial.Charge", "AfterTutorial", "Kick", 4.0)
write(dt, TUT, rows)

for c in ["Style", "CardPage", "AutoTrigger", "After", "Delay"]:
    LOG.append("Tut.%s: %s" % (c, list(DL.get_data_table_column_as_string(dt, c))))
open(os.path.join(os.path.dirname(__file__), "fight_cards.log"), "w", encoding="utf-8").write("\n".join(LOG))
