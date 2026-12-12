import unreal, os
out = os.path.join(os.path.dirname(__file__), "dump_info_tables.txt")
L = []
DL = unreal.DataTableFunctionLibrary
spec = {"/Game/Widget/InfoPage/DT_InfoPages": ["Breadcrumb", "Title", "Body", "DismissLabel", "bReturnToMainMenu"],
        "/Game/Widget/InfoPage/DT_InfoPageLines": ["Page", "Order", "Action", "KeyOverride", "Label"]}
for path, cols in spec.items():
    dt = unreal.load_asset(path)
    L.append("== " + path)
    rows = DL.get_data_table_row_names(dt)
    data = {c: DL.get_data_table_column_as_string(dt, c) for c in cols}
    for i, r in enumerate(rows):
        L.append(str(r) + " | " + " | ".join("%s=%s" % (c, v[i] if i < len(v) else "?") for c, v in data.items()))
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for a in reg.get_assets_by_class(unreal.TopLevelAssetPath("/Script/EnhancedInput", "InputAction")):
    L.append("IA " + str(a.package_name))
open(out, "w", encoding="utf-8").write("\n".join(L))
