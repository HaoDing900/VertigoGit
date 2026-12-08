import unreal, os
out=[]
for p in ["/Game/OtherMaterials/Vefects/Stylized_Galaxy_Shader/Demo/Shared/Cam/Sudden_Cam_Shake_Slight.Sudden_Cam_Shake_Slight_C"]:
    c = unreal.load_class(None, p)
    cdo = unreal.get_default_object(c)
    out.append("%s parent=%s" % (p, c.get_super_class() if hasattr(c,"get_super_class") else "?"))
    for prop in ["oscillation_duration","oscillation_blend_in_time","oscillation_blend_out_time","rot_oscillation","loc_oscillation","fov_oscillation","root_shake_pattern","single_instance"]:
        try: out.append("  %s = %s" % (prop, cdo.get_editor_property(prop)))
        except Exception as e: out.append("  %s ? %s" % (prop, e))
    try:
        pat = cdo.get_editor_property("root_shake_pattern")
        out.append("  pattern class %s" % pat.get_class().get_name())
        for prop in ["duration","blend_in_time","blend_out_time","rot_oscillation","loc_oscillation","fov_oscillation","x","y","z","pitch","yaw","roll","fov","location_amplitude_multiplier","rotation_amplitude_multiplier"]:
            try: out.append("    %s = %s" % (prop, pat.get_editor_property(prop)))
            except Exception: pass
    except Exception as e: out.append(str(e))
open(os.path.join(os.path.dirname(__file__), "shake.txt"), "w", encoding="utf-8").write("\n".join(out))
