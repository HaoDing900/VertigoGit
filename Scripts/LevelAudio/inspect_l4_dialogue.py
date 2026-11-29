import unreal
from pathlib import Path
out=Path(unreal.Paths.project_saved_dir())/'MusicStartupFade'
for path in ['/Game/Narrative/Dialogues/Levels/L4BlackMarket/L4Tunnel_BlackMarketToClinic/L4Tunnel_BlackMarketToClinic','/Game/LevelNSequence/In_Level/L4Tunnel_NearMarket/BPLM_Tunnel_NearMarket']:
    asset=unreal.load_asset(path)
    assert asset,path
    task=unreal.AssetExportTask();task.object=asset;task.filename=str(out/(asset.get_name()+'.audit.copy'));task.automated=True;task.prompt=False
    unreal.Exporter.run_asset_export_task(task)
