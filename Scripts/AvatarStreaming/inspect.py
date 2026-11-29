import json
import os
import unreal

root = os.path.join(unreal.Paths.project_dir(), 'Scripts', 'AvatarStreaming')
rows = []
for path in unreal.EditorAssetLibrary.list_assets('/Game/2DArt/AvatarArt', recursive=True):
    if not path.rsplit('/', 1)[-1].startswith('Avt_'):
        continue
    texture = unreal.load_asset(path)
    if not isinstance(texture, unreal.Texture2D):
        continue
    row = {'path': path, 'width': texture.blueprint_get_size_x(), 'height': texture.blueprint_get_size_y()}
    for prop in ['never_stream', 'lod_group', 'lod_bias', 'max_texture_size', 'mip_gen_settings', 'compression_settings', 'virtual_texture_streaming']:
        row[prop] = str(texture.get_editor_property(prop))
    rows.append(row)
with open(os.path.join(root, 'audit.json'), 'w', encoding='utf-8') as output:
    json.dump(rows, output, indent=2)
for folder in ['/Game/Narrative/NarrativeUI/Widgets', '/Game/NarrativeUI/Widgets']:
    bp = unreal.load_asset(folder + '/BP_Narrative3Overlay')
    if bp:
        task = unreal.AssetExportTask()
        task.object = bp
        task.filename = os.path.join(root, folder.split('/')[2] + '-overlay.copy')
        task.automated = True
        task.prompt = False
        unreal.Exporter.run_asset_export_task(task)
unreal.log('AVATAR_AUDIT_COMPLETE count=' + str(len(rows)))
