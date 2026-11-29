import os
import unreal

output = os.path.join(unreal.Paths.project_dir(), 'Saved', 'PackagingBranding')
os.makedirs(output, exist_ok=True)
for asset_path, filename in [
    ('/Game/2DArt/icon/Icon1', 'Icon1.png'),
    ('/Game/2DArt/icon/VTG_Logo_v1_copy5', 'VTG_Logo_v1_copy5.png'),
]:
    asset = unreal.load_asset(asset_path)
    if not isinstance(asset, unreal.Texture2D):
        raise RuntimeError('Expected Texture2D: ' + asset_path)
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = os.path.join(output, filename)
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    if not unreal.Exporter.run_asset_export_task(task):
        raise RuntimeError('Export failed: ' + asset_path)
    unreal.log('PACKAGING_BRANDING_EXPORTED ' + task.filename)
