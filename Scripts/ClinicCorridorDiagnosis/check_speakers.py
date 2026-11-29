import unreal
from pathlib import Path
out=Path(unreal.Paths.project_dir())/'Scripts/ClinicCorridorDiagnosis'
c=unreal.load_class(None,'/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove_C')
d=unreal.get_default_object(c)
speakers=d.get_editor_property('speakers')
unreal.log('SPEAKER_COUNT '+str(len(speakers)))
for s in speakers:
 unreal.log('SPEAKER '+str(s.get_editor_property('speaker_id'))+' picture='+str(s.get_editor_property('profile_picture')))
for path in ['/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove_C:DialogueTemplate.DialogueNode_NPC_29','/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove_C:DialogueTemplate.DialogueNode_NPC_21']:
 n=unreal.find_object(None,path)
 unreal.log('NODE '+str(n))
 if n:
  line=n.get_editor_property('line')
  unreal.log('LINE '+str(line.get_editor_property('text'))+' expression='+str(line.get_editor_property('profile_picture_expression')))
for p in ['/Game/ThirdPerson/Blueprints/BP_Player_Sa']:
 a=unreal.load_asset(p)
 t=unreal.AssetExportTask();t.object=a;t.filename=str(out/'Player.t3d');t.automated=True;t.prompt=False;t.exporter=unreal.ObjectExporterT3D();unreal.Exporter.run_asset_export_task(t)
