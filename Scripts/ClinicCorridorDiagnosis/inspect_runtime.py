import unreal
from pathlib import Path
out=Path(unreal.Paths.project_dir())/'Scripts/ClinicCorridorDiagnosis'
c=unreal.load_class(None,'/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove_C')
objs=[(c,'RuntimeClass'),(unreal.get_default_object(c),'RuntimeDefaults'),(unreal.load_asset('/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay'),'Overlay')]
try: objs.append((c.get_editor_property('dialogue_template'),'RuntimeTemplate'))
except Exception as e: unreal.log(str(e))
for a,name in objs:
 t=unreal.AssetExportTask();t.object=a;t.filename=str(out/(name+'.t3d'));t.automated=True;t.prompt=False;t.exporter=unreal.ObjectExporterT3D();unreal.Exporter.run_asset_export_task(t)
