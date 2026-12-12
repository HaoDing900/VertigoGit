import unreal, os
out = os.path.join(os.path.dirname(__file__), "dump_level.txt")
L = []
world = unreal.EditorLoadingAndSavingUtils.load_map("/Game/ThirdPerson/Maps/Storage/L1StorageA")
skip = ("StaticMeshActor", "PointLight", "SpotLight", "RectLight", "DecalActor", "Note", "PostProcessVolume", "ExponentialHeightFog", "SkyLight", "DirectionalLight", "SphereReflectionCapture", "BoxReflectionCapture", "LightmassImportanceVolume", "WorldDataLayers", "WorldSettings", "Brush", "NavMeshBoundsVolume", "RecastNavMesh", "AbstractNavData", "NiagaraActor", "TextRenderActor", "SkyAtmosphere", "VolumetricCloud", "PlayerStart")
for a in unreal.EditorLevelLibrary.get_all_level_actors():
    cls = a.get_class().get_name()
    if any(cls == s or cls.startswith(s) for s in skip):
        continue
    loc = a.get_actor_location()
    L.append("%s | %s | %s | (%.0f,%.0f,%.0f)" % (a.get_actor_label(), a.get_name(), cls, loc.x, loc.y, loc.z))
    if cls == "VTGEncounter":
        for p in ["enemies", "start_hidden", "wake_after", "wake_delay", "hold_open"]:
            try:
                v = a.get_editor_property(p)
                if p == "enemies": v = [e.get_actor_label() if e else None for e in v]
                elif p == "wake_after": v = v.get_actor_label() if v else None
                L.append("    %s = %s" % (p, v))
            except Exception as e:
                L.append("    %s ? %s" % (p, e))
    if cls.startswith("BP_LeechWall") or cls == "VTGLeechWall":
        for p in ["encounter"]:
            try:
                v = a.get_editor_property(p); L.append("    %s = %s" % (p, v.get_actor_label() if v else None))
            except Exception as e: L.append("    %s ? %s" % (p, e))
open(out, "w", encoding="utf-8").write("\n".join(L))
