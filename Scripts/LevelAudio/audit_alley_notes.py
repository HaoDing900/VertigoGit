import unreal
from pathlib import Path
out=Path(unreal.Paths.project_saved_dir())/'RequestedRepairs'
for path in ['/Game/LevelNSequence/BPLM','/InventorySystemX/Modules/Notes/Components/AC_NotesComponent','/Game/ThirdPerson/PC_Game_VTG','/Game/ThirdPerson/Blueprints/FixedCamera/BP_0FixedCamera']:
    asset=unreal.load_asset(path);assert asset,path
    task=unreal.AssetExportTask();task.object=asset;task.filename=str(out/(asset.get_name()+'.copy'));task.automated=True;task.prompt=False
    unreal.Exporter.run_asset_export_task(task)
unreal.EditorLevelLibrary.load_level('/Game/ThirdPerson/Maps/SaApartment/Sa_AptDownAlley')
for actor in unreal.EditorLevelLibrary.get_all_level_actors():
    if 'BPLM_AptAlley' in actor.get_class().get_name():
        for key in ['FixCam_Stair','FixCam_Alley','Stage','StageForTesting','bOverrideStageForTesting']:
            try:unreal.log('ALLEY_MAP {}={}'.format(key,actor.get_editor_property(key)))
            except Exception:pass
        unreal.log('ALLEY_MAP manager='+actor.get_path_name())
