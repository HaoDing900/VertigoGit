"""Combat tutorial pass (2026-12-15): what each row teaches after the review.
  Attack       card, 2 pages: combos -> stance
  Dodge        new hint: says outright what a perfect dodge is and that it heals
  ArmorStance  card: the crust only (stance moved to Attack's second page)
  AuxPump      card: prologue version, never names Leashed or Raw
  AuxPumpLeashed / AuxPumpRaw   new cards: after the prologue, one per state
  Guard        new hint: first time an enemy near him guards
Only the rows and cells named below are written; every other row and cell is kept as it is (Hammer's manual trigger and
EarlyEnding's wording are the user's). Running it again puts THIS wording back, so edit here or stop running it.
Run: UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
"""
import unreal, os, json, shutil

HERE = os.path.dirname(os.path.abspath(__file__))
DL = unreal.DataTableFunctionLibrary
IA = "/Game/ThirdPerson/Input/Actions/"
DIR = "/Game/Widget/InfoPage/"
LOG = []
COLS = {
    "DT_Tutorials": ["Style", "HintText", "HintAction", "HintKeyOverride", "HintPicture", "HintPictureHeight", "HintSeconds",
                     "bHideWhenActionPressed", "CardPage", "MorePages", "bShowDuringDialogue", "bIgnoreCardGap", "bShowEveryTime",
                     "AutoTrigger", "After", "Delay", "bInManual"],
    "DT_InfoPages": ["Breadcrumb", "Title", "Body", "Picture", "PictureWidth", "DismissLabel", "bReturnToMainMenu"],
    "DT_InfoPageLines": ["Page", "Order", "Action", "KeyOverride", "Label"],
}


def loc(ns, key, text):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (ns, key, text.replace('"', '\\"').replace('\n', '\\n'))


def as_list(text):
    return [p.strip().strip('"') for p in text.strip().strip("()").split(",") if p.strip().strip('"')]


def read(dt, cols):
    names = [str(n) for n in DL.get_data_table_row_names(dt)]
    data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in cols}
    return [dict([("Name", n)] + [(c, as_list(data[c][i]) if c == "MorePages" else data[c][i]) for c in cols]) for i, n in enumerate(names)]


def write(table, changes, new_base, drop=()):
    path, cols = DIR + table, COLS[table]
    src = os.path.join(unreal.Paths.project_content_dir(), path[len("/Game/"):] + ".uasset")
    keep = os.path.join(unreal.Paths.project_saved_dir(), "QA", "CombatPolishBefore")
    os.makedirs(keep, exist_ok=True)
    if not os.path.exists(os.path.join(keep, table + ".uasset")):
        shutil.copy2(src, keep)
    dt = unreal.load_asset(path)
    before = read(dt, cols)
    rows = [dict(r) for r in before if r["Name"] not in drop]
    by = {r["Name"]: r for r in rows}
    for name, cells in changes.items():
        if name not in by:
            by[name] = dict(new_base, Name=name)
            rows.append(by[name])
        by[name].update(cells)
    assert DL.fill_data_table_from_json_string(dt, json.dumps(rows)), table
    after = {r["Name"]: r for r in read(dt, cols)}
    assert list(after) == [r["Name"] for r in rows], table
    for r in before:
        if r["Name"] not in changes and r["Name"] not in drop:
            assert after[r["Name"]] == r, "%s.%s changed: %s -> %s" % (table, r["Name"], r, after[r["Name"]])
    for name, cells in changes.items():
        for c, v in cells.items():
            got = after[name][c].replace("\\'", "'") if isinstance(after[name][c], str) else after[name][c]
            if c in ("Delay", "HintSeconds"):
                assert abs(float(got) - float(v)) < 1e-4, (name, c, got, v)
            else:
                assert got == v, (name, c, got, v)
    assert unreal.EditorAssetLibrary.save_loaded_asset(dt, False), table
    LOG.append("%s ok: %s" % (table, list(after)))


def page(name, crumb, title, body):
    P = "VTG.InfoPage"
    return {"Breadcrumb": loc(P, name + ".Breadcrumb", "TUTORIAL / " + crumb), "Title": loc(P, name + ".Title", title),
            "Body": loc(P, name + ".Body", body), "DismissLabel": loc(P, name + ".DismissLabel", "Continue")}


def line(name, page_id, order, action, label):
    key = {"IA_Fire": "LeftMouseButton", "IA_AttackRight": "RightMouseButton", "IA_Dodge": "SpaceBar", "IA_SwitchWeapon": "E"}[action]
    return {"Page": page_id, "Order": str(order), "Action": IA + action + "." + action, "KeyOverride": key,
            "Label": loc("VTG.InfoPage", name + ".Label", label)}


def hint(name, text, action, trigger, after, delay, seconds):
    return {"Style": "Hint", "HintText": loc("VTG.Tutorial", name + ".Hint", text),
            "HintAction": IA + action + "." + action if action else "None", "HintSeconds": str(seconds),
            # The wording matters more than the key here, so a press does not take it away.
            "bHideWhenActionPressed": "False", "AutoTrigger": trigger, "After": after, "Delay": str(delay)}


def card(page_id, trigger):
    return {"Style": "Card", "CardPage": page_id, "AutoTrigger": trigger, "bInManual": "True"}


try:
    write("DT_InfoPages", {
        "Tutorial.Attack": page("Tutorial.Attack", "ATTACK", "Combos",
            "Punches and kicks chain into each other.\n"
            "See a combo through to its last hit: it wears down an enemy's stance the most."),
        "Tutorial.Stance": page("Tutorial.Stance", "STANCE", "Break their stance",
            "The thin bar is an enemy's stance. Every hit drains it. Stop attacking and it refills.\n"
            "Empty it and they are left open for a few seconds. That is your chance to hit hard."),
        "Tutorial.ArmorStance": page("Tutorial.ArmorStance", "CRUST", "Crack the crust",
            "Some enemies wear a crust (the blue bar). Fists barely scratch it.\n"
            "Switch to the hammer to crack it. Once it is gone, it stays gone."),
        "Tutorial.AuxPump": page("Tutorial.AuxPump", "AUXPUMP", "AuxPump",
            "Landing hits and perfect dodges charge Sa's AuxPump. When it is full, it starts leaking electricity.\n"
            "While it leaks, a perfect dodge releases it all at once and drains the stance of everyone around him."),
        "Tutorial.AuxPump.Leashed": page("Tutorial.AuxPump.Leashed", "AUXPUMP", "AuxPump: Leashed",
            "Leashed, the AuxPump waits for your timing.\n"
            "While it leaks, a perfect dodge releases it and drains the stance of everyone around you. Landing hits will not spend it."),
        "Tutorial.AuxPump.Raw": page("Tutorial.AuxPump.Raw", "AUXPUMP", "AuxPump: Raw",
            "Raw, the AuxPump goes off on contact.\n"
            "While it leaks, your next hit releases it and drains the stance of everyone around you. It leaks away faster, so stay on the attack."),
    }, {"Breadcrumb": "", "Title": "", "Body": "", "Picture": "None", "PictureWidth": "300.0", "DismissLabel": "", "bReturnToMainMenu": "False"})

    write("DT_InfoPageLines", {
        "Tutorial.Stance.Charge": line("Tutorial.Stance.Charge", "Tutorial.Stance", 0, "IA_Fire", "Hold, release when full: drains the most stance"),
        "Tutorial.ArmorStance.Switch": {"Order": "0"},
        "Tutorial.ArmorStance.Hammer": {"Order": "1"},
        "Tutorial.AuxPump.Leashed.Dodge": line("Tutorial.AuxPump.Leashed.Dodge", "Tutorial.AuxPump.Leashed", 0, "IA_Dodge", "Perfect dodge while leaking: discharge"),
        "Tutorial.AuxPump.Raw.Hit": line("Tutorial.AuxPump.Raw.Hit", "Tutorial.AuxPump.Raw", 0, "IA_Fire", "Land a hit while leaking: discharge"),
    }, {}, drop=("Tutorial.Attack.Charge",))

    write("DT_Tutorials", {
        "Attack": {"MorePages": ["Tutorial.Stance"]},
        "Dodge": hint("Dodge", "Dodge just before a hit lands for a perfect dodge. It restores health.", "IA_Dodge", "AfterTutorial", "Kick", 1.5, 8),
        "Charge": {"After": "Dodge"},
        "AuxPump": {"AutoTrigger": "FirstLeakagePrologue"},
        "AuxPumpLeashed": card("Tutorial.AuxPump.Leashed", "FirstLeakageLeashed"),
        "AuxPumpRaw": card("Tutorial.AuxPump.Raw", "FirstLeakageRaw"),
        "Guard": hint("Guard", "Guarding enemies take no damage, but their stance still drains. Finish combos to break it, and watch for the counter.",
                      "", "FirstEnemyGuard", "None", 0, 8),
    }, {"Style": "Hint", "HintText": "", "HintAction": "None", "HintKeyOverride": "None", "HintPicture": "None", "HintPictureHeight": "120.000000",
        "HintSeconds": "8.000000", "bHideWhenActionPressed": "True", "CardPage": "None", "MorePages": [], "bShowDuringDialogue": "False",
        "bIgnoreCardGap": "False", "bShowEveryTime": "False", "AutoTrigger": "None", "After": "None", "Delay": "0.000000", "bInManual": "False"})
    LOG.append("OK")
except Exception as error:
    LOG.append("FAILED: %r" % (error,))
open(os.path.join(HERE, "combat_polish.log"), "w", encoding="utf-8").write("\n".join(LOG))
