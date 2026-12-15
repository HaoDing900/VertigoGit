"""The pill choice in SaApartment: ONE card with two pages, made for that moment only.
  LeashOrRaw -> page 1 Tutorial.Apartment.Story   (what Leashed / Raw means in the story)
             -> page 2 Tutorial.Apartment.Combat  (that it also changes how she fights)
Asked for by the SaApartment dialogue (NPC_22), VTG Show Tutorial, Timing = When Replies Appear.
The wording below is PLACEHOLDER, only used to create the two pages. Once they exist the table is the truth:
running this again leaves the two pages and the tutorial row (its switches) alone.
Every other row is kept, all columns included (the older scripts in this folder do not list the 2026-12-14
columns, and would reset them on the rows they rewrite).
Run: UnrealEditor-Cmd.exe Vertigo.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
"""
import unreal, os, json

DL = unreal.DataTableFunctionLibrary
P = "VTG.InfoPage"
LOG = []
ARRAY_COLS = {"MorePages"}

def loc(ns, key, text):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (ns, key, text.replace('"', '\\"').replace('\n', '\\n'))

def as_list(text):
    """("A","B") as the column export prints it -> ["A", "B"]; the JSON importer wants a real array."""
    inner = text.strip().strip("()")
    return [p.strip().strip('"') for p in inner.split(",") if p.strip().strip('"')]

def read_rows(dt, cols):
    names = [str(n) for n in DL.get_data_table_row_names(dt)]
    data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in cols}
    rows = []
    for i, n in enumerate(names):
        row = {"Name": n}
        for c in cols:
            row[c] = as_list(data[c][i]) if c in ARRAY_COLS else data[c][i]
        rows.append(row)
    return rows

def upsert(path, cols, new_rows, keep_existing=False, drop=()):
    """keep_existing: a row that is already there is left exactly as it is."""
    dt = unreal.load_asset(path)
    rows = [r for r in read_rows(dt, cols) if r["Name"] not in drop]
    by = {r["Name"]: r for r in rows}
    for r in new_rows:
        if r["Name"] not in by:
            rows.append(r)
        elif not keep_existing:
            by[r["Name"]].update(r)
    ok = DL.fill_data_table_from_json_string(dt, json.dumps(rows))
    unreal.EditorAssetLibrary.save_loaded_asset(dt, False)
    LOG.append("%s ok=%s rows=%s" % (path, ok, [str(n) for n in DL.get_data_table_row_names(dt)]))
    return dt

# --- the two pages
PAGE_COLS = ["Breadcrumb", "Title", "Body", "Picture", "PictureWidth", "DismissLabel", "bReturnToMainMenu"]
def page(name, title, body, dismiss):
    return {"Name": name, "Breadcrumb": loc(P, name + ".Breadcrumb", "TUTORIAL / THE PILL"),
            "Title": loc(P, name + ".Title", title), "Body": loc(P, name + ".Body", body),
            "DismissLabel": loc(P, name + ".DismissLabel", dismiss), "bReturnToMainMenu": "False"}
pages = upsert("/Game/Widget/InfoPage/DT_InfoPages", PAGE_COLS, [
    page("Tutorial.Apartment.Story", "Leashed or Raw",
         "Take the pill and Sa is Leashed: calm, steady, easier for others to deal with.\n"
         "Skip it and she is Raw: on edge, honest, harder to hold back.\n"
         "Your choice can change how the story unfolds.",
         "Continue"),
    page("Tutorial.Apartment.Combat", "It changes how you fight, too",
         "Leashed: full health. Rewards patience and well-timed dodges.\n"
         "Raw: less health. Rewards staying on the attack.",
         "Continue"),
], keep_existing=True,
   # The first version of this card: one page per option. Replaced by the two above.
   drop=("Tutorial.Leashed", "Tutorial.Raw"))

# --- the tutorial row
TUT = "/Game/Widget/InfoPage/DT_Tutorials"
TUT_COLS = ["Style", "HintText", "HintAction", "HintKeyOverride", "HintPicture", "HintPictureHeight", "HintSeconds",
            "bHideWhenActionPressed", "CardPage", "MorePages", "bShowDuringDialogue", "bIgnoreCardGap", "bShowEveryTime",
            "AutoTrigger", "After", "Delay", "bInManual"]
dt = upsert(TUT, TUT_COLS, [{
    "Name": "LeashOrRaw", "Style": "Card", "HintText": "", "HintAction": "None", "HintKeyOverride": "",
    "CardPage": "Tutorial.Apartment.Story", "MorePages": ["Tutorial.Apartment.Combat"],
    # On, so it shows over the dialogue even if the event's Timing is left on Follow Row.
    "bShowDuringDialogue": "True", "bIgnoreCardGap": "False", "bShowEveryTime": "False",
    "AutoTrigger": "None", "After": "None", "Delay": "0.0", "bInManual": "True",
}], keep_existing=True)

for c in ["Style", "CardPage", "MorePages", "bShowDuringDialogue", "bIgnoreCardGap", "bShowEveryTime", "AutoTrigger", "After", "Delay", "HintText"]:
    LOG.append("Tut.%s: %s" % (c, list(DL.get_data_table_column_as_string(dt, c))))
for c in ["Title", "Body", "DismissLabel"]:
    LOG.append("Page.%s: %s" % (c, list(DL.get_data_table_column_as_string(pages, c))))
open(os.path.join(os.path.dirname(__file__), "leash_raw_card.log"), "w", encoding="utf-8").write("\n".join(LOG))
