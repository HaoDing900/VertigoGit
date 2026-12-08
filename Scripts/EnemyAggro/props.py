import unreal,pathlib
out=pathlib.Path(unreal.Paths.project_dir())/'Scripts/EnemyAggro/props.txt'
lines=[]
names=['MeleeNextAttackDelay','MeleeAttackTransition','StrafeTransition','ApproachTransition','StrafeBehaviorConfig','MeleeAttackBehaviorConfig','ApproachBehaviorConfig','HitBehaviorConfig','MeleeAttackDistance','AttackCounter','AcceptanceDistance','WalkSpeed','JogSpeed','InitialBehavior']
def dump(tag,o):
  lines.append('### '+tag+' '+str(o))
  for n in names:
    try: lines.append('  %s = %s'%(n,o.get_editor_property(n)))
    except Exception as e: lines.append('  %s ERR %s'%(n,e))
comp=unreal.load_object(None,'/Game/AI/AIBehaviorSystem/Blueprint/Component/BP_AIBehaviorsComponent.Default__BP_AIBehaviorsComponent_C')
dump('component CDO',comp)
for p in ['/Game/AI/AIBehaviorSystem/Blueprint/AI/BP_AI_Base','/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter','/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon1Misto','/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon2Nara']:
  bp=unreal.load_asset(p); n=p.split('/')[-1]
  pkg=p+'.'+n+'_C'
  for sub in [':AIBehaviorsComponent_GEN_VARIABLE',':InheritableComponentHandler.AIBehaviorsComponent_GEN_VARIABLE',':InheritableComponentHandler_0.AIBehaviorsComponent_GEN_VARIABLE']:
    o=unreal.find_object(None,pkg+sub)
    if o: dump(n+sub,o); break
  else:
    lines.append('### '+n+' no template found')
out.write_text('\n'.join(lines),encoding='utf8')
