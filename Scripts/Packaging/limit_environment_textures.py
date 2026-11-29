"""Audit cooked environment textures; opt in with VTG_APPLY_ENV_2K=1.

MaxTextureSize affects derived/cooked data, retaining original imported pixels.
Only explicit environment libraries used by the last verified release qualify.
"""
import csv
import json
import os
from pathlib import Path
import unreal

project = Path(unreal.Paths.project_dir()).resolve()
roots = ('/Game/EnvArt/', '/Game/Cyberpunk_Gigapack/', '/Game/Vehicles/')
protected = ('/Game/EnvArt/AddedAssets/BlackMarket/AlleyBowerBird/',)
packages = set()
with (project / 'Saved/QA/MediaFix-IoStoreList.csv').open(encoding='utf-8-sig') as stream:
    for row in csv.DictReader(stream, skipinitialspace=True):
        filename = row['Filename'].strip()
        prefix = '../../../Vertigo/Content/'
        package = '/Game/' + filename[len(prefix):].rsplit('.', 1)[0] if filename.startswith(prefix) else ''
        if package.startswith(roots) and not package.startswith(protected):
            packages.add(package)
registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.wait_for_completion()
rows = []
apply = os.environ.get('VTG_APPLY_ENV_2K') == '1'
for package in sorted(packages):
    for data in registry.get_assets_by_package_name(package):
        if str(data.asset_class_path.asset_name) != 'Texture2D':
            continue
        texture = data.get_asset()
        width, height = texture.blueprint_get_size_x(), texture.blueprint_get_size_y()
        old_max = texture.get_editor_property('max_texture_size')
        group = str(texture.get_editor_property('lod_group'))
        if max(width, height) <= 2048 or (old_max and old_max <= 2048):
            continue
        # UI, character, FX, lightmaps and color lookup textures remain unchanged.
        eligible = any(('TextureGroup.' + name + ':') in group for name in (
            'TEXTUREGROUP_WORLD', 'TEXTUREGROUP_WORLD_NORMAL_MAP',
            'TEXTUREGROUP_WORLD_SPECULAR', 'TEXTUREGROUP_VEHICLE',
            'TEXTUREGROUP_VEHICLE_NORMAL_MAP', 'TEXTUREGROUP_VEHICLE_SPECULAR'))
        row = dict(path=texture.get_path_name(), width=width, height=height,
                   group=group, previous_max=old_max, eligible=eligible)
        if apply and eligible:
            texture.set_editor_property('max_texture_size', 2048)
            if not unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False):
                raise RuntimeError('Could not save ' + row['path'])
            row['applied'] = True
        rows.append(row)
        if len(rows) % 100 == 0:
            unreal.log('ENV_2K_PROGRESS ' + str(len(rows)))
output = project / ('Saved/QA/Environment2K-Applied.json' if apply else 'Saved/QA/Environment2K-Audit.json')
output.write_text(json.dumps(rows, ensure_ascii=False, indent=2), encoding='utf-8')
unreal.log('ENV_2K_COMPLETE candidates={} eligible={} applied={}'.format(
    len(rows), sum(r['eligible'] for r in rows), apply))
