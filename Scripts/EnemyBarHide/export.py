import unreal,pathlib
out=pathlib.Path(unreal.Paths.project_dir())/'Scripts/EnemyBarHide'
for p in ['/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter','/Game/AI/AIBehaviorSystem/Blueprint/Component/BP_AIBehaviorsComponent']:
 a=unreal.load_asset(p);t=unreal.AssetExportTask();t.object=a;t.filename=str(out/(a.get_name()+'.copy'));t.automated=True;t.prompt=False;t.replace_identical=True;unreal.Exporter.run_asset_export_task(t)
