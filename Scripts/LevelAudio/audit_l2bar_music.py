import unreal
import pathlib
import shutil

unreal.EditorLevelLibrary.load_level('/Game/ThirdPerson/Maps/L2Bar')
fix = '-FixL2BarMusic' in unreal.SystemLibrary.get_command_line()
changed = False
for actor in unreal.EditorLevelLibrary.get_all_level_actors():
    components = actor.get_components_by_class(unreal.AudioComponent)
    if 'BPLM' in actor.get_class().get_name() or 'AudioManager' in actor.get_class().get_name():
        unreal.log('BAR_MUSIC actor={} class={}'.format(actor.get_path_name(), actor.get_class().get_path_name()))
        for name in ['MusicFadeInEnabled', 'MusicFadeInDuration', 'AudioManagerRef']:
            try:
                unreal.log('BAR_MUSIC {}={}'.format(name, actor.get_editor_property(name)))
            except Exception:
                pass
    for audio in components:
        sound = audio.get_editor_property('sound')
        unreal.log('BAR_MUSIC component={} sound={} auto={} volume={} spatial={} pitch={}'.format(
            audio.get_path_name(), sound.get_path_name() if sound else None,
            audio.get_editor_property('auto_activate'), audio.get_editor_property('volume_multiplier'),
            audio.get_editor_property('allow_spatialization'), audio.get_editor_property('pitch_multiplier')))
        if sound and audio.get_name().startswith('AC_Music'):
            for name in ['duration', 'looping', 'volume', 'sound_class_object', 'virtualization_mode']:
                try:
                    unreal.log('BAR_MUSIC sound {}={}'.format(name, sound.get_editor_property(name)))
                except Exception:
                    pass
            if fix and 'AudioManager' in actor.get_class().get_name() and not audio.get_editor_property('auto_activate'):
                root = pathlib.Path(unreal.Paths.project_dir())
                source = root / 'Content/ThirdPerson/Maps/L2Bar.umap'
                backup = root / 'Saved/MusicStartupFade/Backup/L2Bar.before-music-autoplay.umap'
                backup.parent.mkdir(parents=True, exist_ok=True)
                if not backup.exists():
                    shutil.copy2(source, backup)
                actor.modify()
                audio.modify()
                audio.set_editor_property('auto_activate', True)
                changed = True
                unreal.log('BAR_MUSIC FIX enabled auto_activate only on {}'.format(audio.get_path_name()))
    if isinstance(actor, unreal.LevelSequenceActor):
        sequence = actor.get_sequence()
        unreal.log('BAR_MUSIC sequence_actor={} sequence={} settings={}'.format(
            actor.get_path_name(), sequence.get_path_name() if sequence else None,
            actor.get_editor_property('playback_settings')))
        if sequence:
            try:
                unreal.log('BAR_MUSIC sequence userdata={}'.format(sequence.get_editor_property('asset_user_data')))
            except Exception:
                pass

if changed:
    assert unreal.EditorLevelLibrary.save_current_level(), 'Could not save L2Bar'
    unreal.log('BAR_MUSIC FIX saved L2Bar')

blueprint = unreal.load_asset('/Game/LevelNSequence/In_Level/L2Bar/BPLM_BarBack')
task = unreal.AssetExportTask()
task.object = blueprint
task.filename = str(pathlib.Path(unreal.Paths.project_saved_dir()) / 'MusicStartupFade/BPLM_BarBack.audit.copy')
task.automated = True
task.prompt = False
unreal.Exporter.run_asset_export_task(task)
