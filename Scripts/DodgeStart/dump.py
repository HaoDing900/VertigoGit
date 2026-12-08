import unreal
L = unreal.AnimationLibrary
out = []
for d in ["F2", "B", "L", "R"]:
    m = unreal.load_asset("/Game/Characters/Sa/Anm/Dodge/ANM_Sa_Dodge_%s_Montage" % d)
    out.append("-- %s len %.3f rate %.2f" % (m.get_name(), m.get_play_length(), m.get_editor_property("rate_scale")))
    for e in L.get_animation_notify_events(m):
        obj = e.get_editor_property("notify") or e.get_editor_property("notify_state_class")
        out.append("   %.3f dur %.3f %s %s" % (L.get_anim_notify_event_trigger_time(e), L.get_anim_notify_event_duration(e),
                                             obj.get_class().get_name() if obj else "?", e.get_editor_property("notify_name")))
open(unreal.Paths.project_dir() + "Scripts/DodgeStart/dump.txt", "w").write("\n".join(out))
