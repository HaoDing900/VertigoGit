import unreal
from pathlib import Path
out=Path(unreal.Paths.project_dir())/'Scripts/ClinicCorridorDiagnosis'
for p in ['/Game/LevelNSequence/In_Level/L5Clinic/BPLM_Clinic','/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove','/Game/Narrative/Core/BP_DialogueNode_NPC_VTG','/Game/Narrative/BP_Dialogue_VTG']:
 a=unreal.load_asset(p)
 t=unreal.AssetExportTask();t.object=a;t.filename=str(out/(a.get_name()+'.t3d'));t.automated=True;t.prompt=False;t.exporter=unreal.ObjectExporterT3D()
 unreal.Exporter.run_asset_export_task(t)
