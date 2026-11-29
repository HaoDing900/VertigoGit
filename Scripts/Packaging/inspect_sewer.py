import os
import unreal

asset = unreal.load_asset('/Game/LevelNSequence/In_Level/SewerUnderApt/BPLM_SewerUnderApt')
task = unreal.AssetExportTask()
task.object = asset
task.filename = os.path.join(unreal.Paths.project_dir(), 'Saved/QA/Playtest-Sewer.copy')
task.automated = True
task.prompt = False
task.replace_identical = True
assert unreal.Exporter.run_asset_export_task(task)
for path, name in [('/Game/Widget/Loading/WBP_VTGLoadingScreen', 'LoadingWidget'),
                   ('/Game/Widget/Loading/DA_LevelLoadingInfo', 'LoadingInfo')]:
    task.object = unreal.load_asset(path)
    task.filename = os.path.join(unreal.Paths.project_dir(), 'Saved/QA/Playtest-' + name + '.copy')
    assert unreal.Exporter.run_asset_export_task(task)
