import unreal
from pathlib import Path
out=Path(unreal.Paths.project_dir())/'Scripts/ClinicCorridorDiagnosis'
c=unreal.load_class(None,'/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove_C')
a=unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.Actor,unreal.Vector())
nc=unreal.new_object(unreal.NarrativeComponent,outer=a)
params=unreal.DialoguePlayParams();params.set_editor_property('start_from_id','L5Clinic_FreeMove_DialogueNode_NPC_29')
for label in ['original','modified_runtime_text']:
 if label!='original':
  n=unreal.find_object(None,'/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove.L5Clinic_FreeMove_C:DialogueTemplate.DialogueNode_NPC_29')
  line=n.get_editor_property('line');line.set_editor_property('text','DIAGNOSTIC temporary text');n.set_editor_property('line',line)
 try:
  result=nc.begin_dialogue(c,params)
  d=nc.get_current_dialogue()
  unreal.log('PLAYBACK '+label+' result='+str(result)+' dialogue='+str(d))
  if d:
   for prop in ['current_node','current_line','current_speaker']:
    v=d.get_editor_property(prop)
    unreal.log('PLAYBACK '+prop+'='+str(v))
   unreal.log('PLAYBACK TEXT='+str(d.get_editor_property('current_line').get_editor_property('text')))
   unreal.log('PLAYBACK PICTURE='+str(d.get_editor_property('current_speaker').get_editor_property('profile_picture')))
   nc.exit_dialogue()
 except Exception as e: unreal.log_error('DIAG '+str(e))
unreal.get_editor_subsystem(unreal.EditorActorSubsystem).destroy_actor(a)
