import unreal,pathlib
out=pathlib.Path(unreal.Paths.project_dir())/'Scripts/EnemyAggro/props2.txt'
lines=[]
names=['MeleeAttackTransition','StrafeTransition','ApproachTransition','StrafeBehaviorConfig','MeleeAttackBehaviorConfig','ApproachBehaviorConfig','HitBehaviorConfig','IdleBehaviorConfig','CurrentBehaviorConfig']
for path in ['/Game/AI/AIBehaviorSystem/Blueprint/Component/BP_AIBehaviorsComponent.Default__BP_AIBehaviorsComponent_C','/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter.BP_Enm_BarFighter_C:AIBehaviorsComponent_GEN_VARIABLE','/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon1Misto.BP_Enm_StreetGoon1Misto_C:AIBehaviorsComponent_GEN_VARIABLE']:
  if 'Default__' not in path: unreal.load_asset(path.split('.')[0])
  o=unreal.load_object(None,path) if 'Default__' in path else unreal.find_object(None,path)
  lines.append('### '+path)
  for n in names:
    v=o.get_editor_property(n)
    try: t=v.export_text()
    except Exception as e: t='ERR %s'%e
    lines.append('  %s = %s'%(n,t))
out.write_text('\n'.join(lines),encoding='utf8')
