import unreal,time,traceback
state=0
deadline=0
started=time.monotonic()
component=None

def finish():
    unreal.unregister_slate_post_tick_callback(handle)
    unreal.EditorLevelLibrary.editor_end_play()
    unreal.SystemLibrary.execute_console_command(unreal.EditorLevelLibrary.get_editor_world(),'QUIT_EDITOR')

def report(world,label):
    unreal.log('L4_RUNTIME '+label)
    unreal.SystemLibrary.execute_console_command(world,'VTG.BarLocalizationProbe inspect')

def tick(dt):
    global state,deadline,component
    if time.monotonic()<deadline:return
    try:
        world=unreal.EditorLevelLibrary.get_game_world()
        if not world:
            if time.monotonic()-started>100:finish()
            return
        if state==0:state=1;deadline=time.monotonic()+3;return
        if state==1:
            report(world,'natural')
            unreal.SystemLibrary.execute_console_command(world,'VTG.BarLocalizationProbe start-l4')
            report(world,'node12-before-language-reapply')
            state=2;deadline=time.monotonic()+.2;return
        if state==2:
            report(world,'node12-next-tick')
            unreal.SystemLibrary.execute_console_command(world,'vtg.Language en')
            report(world,'node12-after-language-reapply')
            state=3;deadline=time.monotonic()+.2;return
        finish()
    except Exception:
        unreal.log_error(traceback.format_exc());finish()

unreal.EditorLevelLibrary.load_level('/Game/ThirdPerson/Maps/Tunnel/Tunnel_NearBlackMarket')
handle=unreal.register_slate_post_tick_callback(tick)
unreal.SystemLibrary.execute_console_command(unreal.EditorLevelLibrary.get_editor_world(),'VTG.TabSwitcherStartPIE')
