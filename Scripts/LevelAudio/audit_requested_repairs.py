import unreal
from pathlib import Path
out=Path(unreal.Paths.project_saved_dir())/'RequestedRepairs';out.mkdir(parents=True,exist_ok=True)
paths=[
'/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay',
'/NarrativeCommonUI/Widgets/WBP_NarrativeHUD',
'/Game/LevelNSequence/In_Level/SaApartment/BPLM_AptAlley',
'/Game/LevelNSequence/In_Level/SaApartment/BPLM_SaApartment',
'/Game/Narrative/Dialogues/Levels/L3SaApartment_Day1/L3_SaApartmentD1',
'/Game/Narrative/Dialogues/Levels/L2BarNStreetOutside/L2_Bar_NPC',
'/Game/Characters/Monster/SeaMonsterBoss/BP_Boss_SeaMonster_L3Sewer',
'/Game/Characters/Monster/SeaMonsterBoss/BP_SeaMonster_Egg',
'/Game/ThirdPerson/Blueprints/BP_Player_Sa',
'/Game/LevelNSequence/In_Level/L3Apartment/PDA_L3_Apt_UlisesHistoryMessage',
'/Game/Inventory/InventoryXBased/UMG/TabSwitcher/InTabWidget/WB_TabWidget_Mail',
]
for path in paths:
    asset=unreal.load_asset(path);assert asset,path
    task=unreal.AssetExportTask();task.object=asset;task.filename=str(out/(asset.get_name()+'.copy'));task.automated=True;task.prompt=False
    assert unreal.Exporter.run_asset_export_task(task),path
    if isinstance(asset,unreal.Blueprint):
        cls=asset.generated_class()
        if cls:
            task.object=unreal.get_default_object(cls);task.filename=str(out/(asset.get_name()+'.defaults.copy'))
            unreal.Exporter.run_asset_export_task(task)
    unreal.log('REQUESTED_AUDIT '+path)
