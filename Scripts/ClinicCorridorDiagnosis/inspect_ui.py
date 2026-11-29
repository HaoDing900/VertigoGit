import unreal
from pathlib import Path
out=Path(unreal.Paths.project_dir())/'Scripts/ClinicCorridorDiagnosis'
for p in ['/Game/Narrative/NarrativeUI/Widgets/W_NarrativeMenu_Dialogue','/Game/Narrative/BP_Dialogue_VTG']:
 a=unreal.load_asset(p)
 unreal.log('REQUEST '+p+' GOT '+str(a))
 t=unreal.AssetExportTask();t.object=a;t.filename=str(out/('Widget.t3d' if 'Widgets' in p else 'DialogueBase.t3d'));t.automated=True;t.prompt=False;t.exporter=unreal.ObjectExporterT3D();unreal.Exporter.run_asset_export_task(t)
c=unreal.load_class(None,'/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove_C')
d=unreal.get_default_object(c)
for prop in ['free_movement','default_line_duration','default_line_duration_seconds','default_line_reading_time_multiplier']:
 try: unreal.log('DEFAULT '+prop+'='+str(d.get_editor_property(prop)))
 except Exception as e: unreal.log(str(e))
