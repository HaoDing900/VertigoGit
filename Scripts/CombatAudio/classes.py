import unreal, os
out=[]
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for a in reg.get_assets(unreal.ARFilter(class_names=["SoundClass","SoundMix","SoundSubmix"], package_paths=["/Game"], recursive_paths=True)):
    out.append("%s %s" % (a.asset_class_path.asset_name, a.package_name))
for p in ["/Game/SFX/FootstepAndFoleySounds/ProSoundCollectionBonusSounds/StereoVersions/Wavs/punch_general_body_impact_01",
          "/Game/SFX/FootstepAndFoleySounds/ProSoundCollectionBonusSounds/MonoVersions/Wavs/punch_general_body_impact_02",
          "/Game/SFX/FootstepAndFoleySounds/ProSoundCollectionBonusSounds/StereoVersions/Cues/punch_general_body_impact_03_Cue",
          "/Game/SFX/Ovani/UI4/Signals/Update/Combat_PerfectDodge",
          "/Game/SFX/FootstepAndFoleySounds/Foley/MonoVersions/Wavs/foley_cloth_light_fast_movement_03",
          "/Game/SFX/FootstepAndFoleySounds/Foley/StereoVersions/Wavs/foley_cloth_light_fast_movement_11",
          "/Game/SFX/FootstepAndFoleySounds/ProSoundCollectionBonusSounds/MonoVersions/Cues/whoosh_swish_high_fast_01_Cue"]:
    s = unreal.load_asset(p)
    if not s: out.append("MISSING "+p); continue
    sc = s.get_editor_property("sound_class_object")
    att = s.get_editor_property("attenuation_settings")
    extra = ""
    if isinstance(s, unreal.SoundWave): extra = "vol=%s pitch=%s dur=%.2f" % (s.get_editor_property("volume"), s.get_editor_property("pitch"), s.get_editor_property("duration"))
    if isinstance(s, unreal.SoundCue): extra = "vol=%s pitch=%s" % (s.get_editor_property("volume_multiplier"), s.get_editor_property("pitch_multiplier"))
    out.append("%s class=%s att=%s %s" % (p, sc.get_path_name() if sc else None, att.get_path_name() if att else None, extra))
open(os.path.join(os.path.dirname(__file__), "classes.txt"), "w", encoding="utf-8").write("\n".join(out))
