import unreal
unreal.EditorLevelLibrary.editor_end_play()
def close_after_pie(dt):
 if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world(): return
 unreal.unregister_slate_post_tick_callback(unreal._clinic_close_handle)
 a=unreal.load_asset('/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_FreeMove')
 unreal.BlueprintEditorLibrary.compile_blueprint(a)
 if not unreal.EditorAssetLibrary.save_loaded_asset(a):
  unreal.log_error('CLINIC: Could not save current authored graph; editor left open.');return
 unreal.SystemLibrary.execute_console_command(unreal.EditorLevelLibrary.get_editor_world(),'QUIT_EDITOR')
unreal._clinic_close_handle=unreal.register_slate_post_tick_callback(close_after_pie)
