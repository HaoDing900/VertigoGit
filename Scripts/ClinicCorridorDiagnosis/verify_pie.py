import unreal,time,json,traceback
from pathlib import Path
out=Path('G:/Epic/Unreal projects/VertigoGit/Scripts/ClinicCorridorDiagnosis/live-trace-after.json')
old=getattr(unreal,'_clinic_trace_handle',None)
if old: unreal.unregister_slate_post_tick_callback(old)
state={'started':time.monotonic(),'world_seen':None,'triggered':False,'last':None,'rows':[],'error':None}
ui_class=unreal.load_class(None,'/Game/Narrative/NarrativeUI/Widgets/BP_Narrative3Overlay.BP_Narrative3Overlay_C')
manager_class=unreal.load_class(None,'/Game/LevelNSequence/In_Level/L5Clinic/BPLM_Clinic.BPLM_Clinic_C')
def prop(o,p):
 try: return o.get_editor_property(p)
 except: return None
def snapshot(w):
 ds=[]
 for nc in unreal.ObjectIterator(unreal.NarrativeComponent):
  if nc.get_world()!=w: continue
  d=nc.get_current_dialogue()
  if not d:continue
  n=prop(d,'current_node');line=prop(d,'current_line');speaker=prop(d,'current_speaker')
  ds.append({'component':nc.get_path_name(),'dialogue':d.get_path_name(),'node':n.get_name() if n else None,'id':str(prop(n,'id')) if n else None,'text':str(prop(line,'text')),'picture':str(prop(speaker,'profile_picture'))})
 widgets=[]
 for ui in unreal.ObjectIterator(unreal.UserWidget):
  if ui.get_world()!=w or ui.get_class()!=ui_class:continue
  item={'ui':ui.get_path_name(),'visibility':str(ui.get_visibility()),'opacity':ui.get_render_opacity()}
  for name in ['Line_Side','Line_Main','DialogueBox_Side']:
   obj=prop(ui,name)
   if not obj:continue
   val={'visibility':str(obj.get_visibility()),'opacity':obj.get_render_opacity()}
   if name.startswith('Line'):val['text']=str(obj.get_text())
   parents=[];parent=obj.get_parent()
   while parent:
    parents.append([parent.get_name(),str(parent.get_visibility()),parent.get_render_opacity()]);parent=parent.get_parent()
   val['parents']=parents;item[name]=val
  widgets.append(item)
 return {'dialogues':ds,'widgets':widgets}
def finish():
 unreal.unregister_slate_post_tick_callback(unreal._clinic_trace_handle);unreal._clinic_trace_handle=None
 out.write_text(json.dumps(state,ensure_ascii=False,indent=2),encoding='utf-8');unreal.log('CLINIC LIVE TRACE FINISHED '+str(out));unreal.EditorLevelLibrary.editor_end_play()
def tick(dt):
 try:
  now=time.monotonic()
  w=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
  if not w:
   if now-state['started']>120:finish()
   return
  if state['world_seen'] is None:state['world_seen']=now
  if not state['triggered'] and now-state['world_seen']>4:
   managers=unreal.GameplayStatics.get_all_actors_of_class(w,manager_class)
   if managers:
    state['triggered']=True;unreal.log('CLINIC LIVE TRIGGER '+managers[0].get_path_name());managers[0].call_method('L5_Corridor_FreemovConv')
  snap=snapshot(w)
  sig=json.dumps(snap,ensure_ascii=False)
  if sig!=state['last']:
   state['last']=sig;state['rows'].append({'time':now-state['world_seen'],**snap});out.write_text(json.dumps(state,ensure_ascii=False,indent=2),encoding='utf-8');unreal.log('CLINIC LIVE '+sig)
  if now-state['world_seen']>35:finish()
 except Exception:
  state['error']=traceback.format_exc();unreal.log_error(state['error']);finish()
unreal._clinic_trace_handle=unreal.register_slate_post_tick_callback(tick)
unreal.log('CLINIC LIVE TRACE ARMED')
if not unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world(): unreal.SystemLibrary.execute_console_command(unreal.EditorLevelLibrary.get_editor_world(),'VTG.TabSwitcherStartPIE')


