"""Point the L1 tutorials at their automatic moments. Only the AutoTrigger column is touched."""
import unreal, os, json
DL = unreal.DataTableFunctionLibrary
TRIGGERS = {"Combo": "FirstCombat", "Charge": "FirstCombat", "Hammer": "FirstWeaponPickup",
            "ArmorStance": "FirstArmoredEnemy", "AuxPump": "FirstLeakageLeashed"}
cols = ["Style", "HintText", "HintAction", "HintKeyOverride", "HintSeconds", "bHideWhenActionPressed", "CardPage", "AutoTrigger", "bInManual"]
dt = unreal.load_asset("/Game/Widget/InfoPage/DT_Tutorials")
names = [str(n) for n in DL.get_data_table_row_names(dt)]
data = {c: list(DL.get_data_table_column_as_string(dt, c)) for c in cols}
rows = [dict({"Name": n}, **{c: data[c][i] for c in cols}) for i, n in enumerate(names)]
for r in rows:
    if r["Name"] in TRIGGERS: r["AutoTrigger"] = TRIGGERS[r["Name"]]
ok = DL.fill_data_table_from_json_string(dt, json.dumps(rows))
unreal.EditorAssetLibrary.save_loaded_asset(dt, False)
out = ["ok=%s" % ok]
for c in cols:
    out.append("%s: %s" % (c, list(DL.get_data_table_column_as_string(dt, c))))
open(os.path.join(os.path.dirname(__file__), "set_auto_triggers.log"), "w", encoding="utf-8").write("\n".join(out))
