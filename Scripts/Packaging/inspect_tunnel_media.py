import json
import os
from pathlib import Path
import unreal

project = Path(unreal.Paths.project_dir()).resolve()
delivery = project / 'Saved/ReleaseCandidates/Vertigo_2026-11-26_PlaytestFixes/Windows/Vertigo'
container_list = (project / 'Saved/QA/PackagedPlaytest-IoStoreList.csv').read_text(encoding='utf-8-sig')
result = {'sequences': [], 'media_sections': [], 'plane_bindings': [], 'sources': []}
seen = set()
sources = {}

def visit(sequence):
    path = sequence.get_path_name()
    if path in seen:
        return
    seen.add(path)
    result['sequences'].append(path)
    tracks = [(None, track) for track in sequence.get_master_tracks()]
    for binding in sequence.get_bindings():
        name = str(binding.get_name())
        if 'plane' in name.lower() or 'media' in name.lower():
            result['plane_bindings'].append({'sequence': path, 'binding': name})
        tracks.extend((name, track) for track in binding.get_tracks())
    for binding, track in tracks:
        for section in track.get_sections():
            if isinstance(section, unreal.MovieSceneSubSection):
                child = section.get_sequence()
                if child:
                    visit(child)
            if 'Media' in track.get_class().get_name():
                entry = {'sequence': path, 'binding': binding, 'track': track.get_class().get_name(),
                         'section': section.get_path_name()}
                for property_name in ['media_source', 'media_texture', 'external_media_player', 'use_external_media_player']:
                    try:
                        value = section.get_editor_property(property_name)
                        entry[property_name] = value.get_path_name() if isinstance(value, unreal.Object) else str(value)
                        if property_name == 'media_source' and value:
                            sources[value.get_path_name()] = value
                    except Exception:
                        pass
                result['media_sections'].append(entry)

root = unreal.load_asset('/Game/LevelNSequence/In_Level/L2Tunnel/LS_Tunnel_Driving/LS_TunnelDrivingWithFemaleClient_L2CineTunnel')
assert root
visit(root)
for path in ['/Game/Movie/TunnelMovie/mediaFormat/IMS_DoubleLightTunnel',
             '/Game/Movie/TunnelMovie/mediaFormat/IMS_DoubleLightTunnel_Reversed']:
    asset = unreal.load_asset(path)
    if asset:
        sources[asset.get_path_name()] = asset
for path, source in sorted(sources.items()):
    entry = {'asset': path, 'class': source.get_class().get_name()}
    if isinstance(source, unreal.ImgMediaSource):
        relative_path = source.get_sequence_path()
        folder = Path(source.get_url().removeprefix('img://'))
        frames = [p for p in folder.iterdir() if p.is_file() and p.suffix.lower() in ['.png', '.exr', '.jpg', '.jpeg', '.bmp', '.tif', '.tiff']] if folder.is_dir() else []
        runtime_folder = delivery / relative_path
        entry.update(sequence_path=relative_path, editor_url=source.get_url(), frame_count=len(frames),
                     frame_bytes=sum(p.stat().st_size for p in frames),
                     delivery_folder=str(runtime_folder), delivery_folder_exists=runtime_folder.is_dir(),
                     delivered_frames=len(list(runtime_folder.glob('*'))) if runtime_folder.is_dir() else 0)
    asset_package = path.split('.')[0]
    entry['cooked_source_present'] = ('../../../Vertigo/Content/' + asset_package.removeprefix('/Game/') + '.uasset') in container_list
    result['sources'].append(entry)
output = project / 'Saved/QA/TunnelMedia-Diagnosis.json'
output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
unreal.log('TUNNEL_MEDIA_DIAG sequences=%d media_sections=%d sources=%d' % (len(seen), len(result['media_sections']), len(sources)))
