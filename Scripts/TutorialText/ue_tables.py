"""Runs inside the editor, started by tutorial_text.py. VTG_TT_MODE=dump writes the three tutorial tables as JSON;
VTG_TT_MODE=apply writes changed cells back ({table: {row: {column: value}}}). Every other cell is checked unchanged."""
import unreal, os, json, shutil, traceback

DL = unreal.DataTableFunctionLibrary
DIR = "/Game/Widget/InfoPage/"
COLS = {
    "DT_Tutorials": ["Style", "HintText", "HintAction", "HintKeyOverride", "HintPicture", "HintPictureHeight", "HintSeconds",
                     "bHideWhenActionPressed", "CardPage", "MorePages", "bShowDuringDialogue", "bIgnoreCardGap", "bShowEveryTime",
                     "AutoTrigger", "After", "Delay", "bInManual"],
    "DT_InfoPages": ["Breadcrumb", "Title", "Body", "Picture", "PictureWidth", "DismissLabel", "bReturnToMainMenu"],
    "DT_InfoPageLines": ["Page", "Order", "Action", "KeyOverride", "Label"],
}


def as_list(text):
    return [p.strip().strip('"') for p in text.strip().strip("()").split(",") if p.strip().strip('"')]


def read(table):
    dt = unreal.load_asset(DIR + table)
    names = [str(n) for n in DL.get_data_table_row_names(dt)]
    data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in COLS[table]}
    return dt, [dict([("Name", n)] + [(c, as_list(data[c][i]) if c == "MorePages" else data[c][i]) for c in COLS[table]]) for i, n in enumerate(names)]


def apply(changes):
    for table, rows_changed in changes.items():
        dt, rows = read(table)
        before = json.loads(json.dumps(rows))
        for r in rows:
            r.update(rows_changed.get(r["Name"], {}))
        src = os.path.join(unreal.Paths.project_content_dir(), "Widget/InfoPage", table + ".uasset")
        keep = os.path.join(unreal.Paths.project_saved_dir(), "QA", "TutorialTextBefore")
        os.makedirs(keep, exist_ok=True)
        shutil.copy2(src, keep)
        assert DL.fill_data_table_from_json_string(dt, json.dumps(rows)), table
        after = read(table)[1]
        assert [r["Name"] for r in after] == [r["Name"] for r in before], table + ": rows changed"
        for old, new in zip(before, after):
            for c in COLS[table]:
                if c not in rows_changed.get(old["Name"], {}):
                    assert new[c] == old[c], "%s.%s.%s changed by itself" % (table, old["Name"], c)
        assert unreal.EditorAssetLibrary.save_loaded_asset(dt, False), "could not save " + table


out = os.environ["VTG_TT_OUT"]
try:
    if os.environ["VTG_TT_MODE"] == "apply":
        apply(json.load(open(os.environ["VTG_TT_IN"], encoding="utf-8")))
    result = {t: read(t)[1] for t in COLS}
except Exception:
    result = {"error": traceback.format_exc()}
json.dump(result, open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
