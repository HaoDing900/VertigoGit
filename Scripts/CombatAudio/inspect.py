# Read-only: where combat punch/kick sounds come from. Writes inspect.txt next to this file.
import unreal, os
out = []
def p(*a): out.append(" ".join(str(x) for x in a))
reg = unreal.AssetRegistryHelpers.get_asset_registry()
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)

combo = unreal.load_asset("/Game/Characters/Sa/Anm/Combat/DA_ComboTree_Unarmed")
montages = []
p("== combo moves")
try:
    for m in combo.get_editor_property("moves"):
        mon = m.get_editor_property("montage")
        names = [x for x in dir(m) if not x.startswith("_")]
        p(m.get_editor_property("name") if "name" in names else "?", mon.get_path_name() if mon else None)
        if mon: montages.append(mon)
except Exception as e:
    p("moves error", e, [x for x in dir(combo) if not x.startswith("_")][:80])

def dump_montage(mon):
    p("-- montage", mon.get_path_name(), "len", mon.get_play_length())
    for ev in mon.get_editor_property("notifies"):
        n = ev.get_editor_property("notify"); s = ev.get_editor_property("notify_state_class")
        obj = n or s
        extra = ""
        if n and isinstance(n, unreal.AnimNotify_PlaySound):
            snd = n.get_editor_property("sound")
            extra = "sound=%s vol=%s pitch=%s" % (snd.get_path_name() if snd else None, n.get_editor_property("volume_multiplier"), n.get_editor_property("pitch_multiplier"))
        p("   t=%.3f dur=%.3f track=%s %s %s" % (ev.get_editor_property("trigger_time_offset") + ev.get_time() if hasattr(ev,"get_time") else -1,
              ev.get_editor_property("duration"), ev.get_editor_property("track_index"), obj.get_class().get_name() if obj else ev.get_editor_property("notify_name"), extra))
    p("   tracks:", [t.get_editor_property("track_name") for t in mon.get_editor_property("anim_notify_tracks")] if hasattr(mon, "anim_notify_tracks") else "?")

for mon in montages:
    try: dump_montage(mon)
    except Exception as e: p("dump error", mon.get_name(), e)

p("== sounds named punch/hit/impact/kick/whoosh and who uses them")
ar = unreal.AssetRegistryHelpers
filt = unreal.ARFilter(class_names=["SoundWave", "SoundCue", "MetaSoundSource"], recursive_classes=True, package_paths=["/Game"], recursive_paths=True)
for a in reg.get_assets(filt):
    name = str(a.asset_name).lower()
    if not any(k in name for k in ("punch", "kick", "whoosh", "swing", "impact", "hit")):
        continue
    refs = reg.get_referencers(a.package_name, opts) or []
    refs = [str(r) for r in refs]
    if refs:
        p(str(a.package_name), str(a.asset_class_path.asset_name) if hasattr(a, "asset_class_path") else "", "<-", refs)

for bp in ["/Game/ThirdPerson/Blueprints/BP_Player_Sa", "/Game/AI/AIBehaviorSystem/Blueprint/AI/BP_AI_Base",
           "/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter"]:
    deps = reg.get_dependencies(bp, opts) or []
    p("== sound deps of", bp)
    for d in deps:
        d = str(d)
        for a in reg.get_assets_by_package_name(d):
            c = str(a.asset_class_path.asset_name)
            if "Sound" in c or "MetaSound" in c:
                p("   ", d, c)

open(os.path.join(os.path.dirname(__file__), "inspect.txt"), "w", encoding="utf-8").write("\n".join(out))
