import unreal,time,traceback
state=0;deadline=0;started=time.monotonic()
def finish():
    unreal.unregister_slate_post_tick_callback(handle)
    unreal.EditorLevelLibrary.editor_end_play()
    unreal.SystemLibrary.execute_console_command(None,'QUIT_EDITOR')
def tick(dt):
    global state,deadline
    if time.monotonic()<deadline:return
    try:
        w=unreal.EditorLevelLibrary.get_game_world()
        if not w:
            if time.monotonic()-started>100:finish()
            return
        if state==0:state=1;deadline=time.monotonic()+.2;return
        commands=['VTG.RequestedProbe alley','VTG.RequestedProbe alley','VTG.RequestedProbe alley hard','VTG.RequestedProbe alley','VTG.RequestedProbe alley']
        if state<=len(commands):
            unreal.SystemLibrary.execute_console_command(w,commands[state-1]);state+=1;deadline=time.monotonic()+1;return
        finish()
    except Exception:
        unreal.log_error(traceback.format_exc());finish()
unreal.EditorLevelLibrary.load_level('/Game/ThirdPerson/Maps/SaApartment/Sa_AptDownAlley')
for actor in unreal.EditorLevelLibrary.get_all_level_actors():
    if 'BPLM_AptAlley' in actor.get_class().get_name():
        actor.set_editor_property('TestStage','L3Day1')
        actor.set_editor_property('bOverrideStageForTesting',True)
handle=unreal.register_slate_post_tick_callback(tick)
unreal.SystemLibrary.execute_console_command(unreal.EditorLevelLibrary.get_editor_world(),'VTG.TabSwitcherStartPIE')
