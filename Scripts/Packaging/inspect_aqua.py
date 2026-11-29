import json
import os
import unreal

source = unreal.load_asset('/Game/VFX/BarAquarium/IMS_BarAqua2')
player = unreal.load_asset('/Game/VFX/BarAquarium/MP_BarAqua2')
result = {'source_class': source.get_class().get_name(),
          'sequence_path': source.get_sequence_path(),
          'url': source.get_url(),
          'valid_in_editor': source.validate()}
for name in ['sequence_path', 'is_path_relative_to_project_root', 'play_on_open', 'loop']:
    for label, asset in [('source', source), ('player', player)]:
        try:
            result[label + '.' + name] = str(asset.get_editor_property(name))
        except Exception:
            pass
output = os.path.join(unreal.Paths.project_dir(), 'Saved/QA/AquaMedia-Source.json')
with open(output, 'w', encoding='utf-8') as file:
    json.dump(result, file, ensure_ascii=False, indent=2)
unreal.log('AQUA_MEDIA_DIAG ' + json.dumps(result, ensure_ascii=False))
asset = unreal.load_asset('/Game/VFX/BarAquarium/BP_BarAqua2')
task = unreal.AssetExportTask()
task.object = asset
task.filename = os.path.join(unreal.Paths.project_dir(), 'Saved/QA/AquaMedia-Blueprint.copy')
task.automated = True
task.prompt = False
task.replace_identical = True
assert unreal.Exporter.run_asset_export_task(task)
