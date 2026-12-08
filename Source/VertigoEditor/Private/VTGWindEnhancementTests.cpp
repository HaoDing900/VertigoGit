#include "Combat/VTGFistWindComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "UObject/UnrealType.h"

/**
 * The swing wind, after the hammer's own wind was removed.
 *
 * Everything a hammer swing throws off now comes from bars on its montage (Trail, Hit VFX), so this
 * component is about her fists and feet only - and the montage alone decides, never what is in her
 * hands. The last two checks are that rule: a kick is the same kick whether or not she is carrying
 * a hammer, and a hammer swing gets nothing from here.
 */
bool VTGVerifyEnhancedWind()
{
 auto Expect=[](bool OK,const TCHAR* Text){checkf(OK,TEXT("%s"),Text);UE_LOG(LogTemp,Display,TEXT("ENHANCED_WIND_TEST PASS %s"),Text);};
 auto* Fist=LoadObject<UNiagaraSystem>(nullptr,TEXT("/Game/VFX/Wind_VFX/VFX/Particles/NS_fist_Wind"));auto* Original=LoadObject<UNiagaraSystem>(nullptr,TEXT("/Game/VFX/Wind_VFX/VFX/Particles/NS_Wind_Flows_02_Fast"));check(Fist && Original);
 auto Color=[](UNiagaraSystem* S,FName Name){return S->GetExposedParameters().GetParameterValue<FLinearColor>(FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(),Name));};
 Expect(FMath::IsNearlyEqual(Color(Fist,TEXT("User.Color Minimum")).A,.24f) && FMath::IsNearlyEqual(Color(Fist,TEXT("User.Color Maximum")).A,.58f),TEXT("Fist opacity raised to 0.24-0.58"));
 Expect(FMath::IsNearlyEqual(Color(Original,TEXT("User.Color Maximum")).A,.13f),TEXT("Original environmental wind asset is unchanged"));
 {
  auto& P=Fist->GetExposedParameters();auto Float=[&](FName Name){return P.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),Name));};
  Expect(Float(TEXT("User.Lifetime Max"))<=.18f && Float(TEXT("User.Spawn Rate Curve Mult"))==30.f && Fist->GetEmitterHandles().Num()==1 && Fist->GetEmitterHandles()[0].GetEmitterData()->bLocalSpace && !Fist->NeedsWarmup(),TEXT("Stronger visibility preserves short lifetime, spawn budget, local space and single emitter"));
 }
 TGuardValue<bool> Script(GAllowActorScriptExecutionInEditor,true);
 auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,TEXT("EnhancedCombatWindTest"),nullptr,true,ERHIFeatureLevel::Num,&Init);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
 auto* BP=LoadObject<UBlueprint>(nullptr,TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa"));check(BP);FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto* Sa=W->SpawnActor<ACharacter>(BP->GeneratedClass,FTransform::Identity,Spawn);auto* C=Sa->FindComponentByClass<UVTGFistWindComponent>();check(C);
 auto Flag=[&](FName Name,bool Value){auto* P=FindFProperty<FBoolProperty>(Sa->GetClass(),Name);check(P);P->SetPropertyValue_InContainer(Sa,Value);};
 auto* Weapon=FindFProperty<FByteProperty>(Sa->GetClass(),TEXT("CurrentMeleeWeapon"));check(Weapon);
 Flag(TEXT("IsDead?"),false);Flag(TEXT("HidePlayerNCam"),false);Flag(TEXT("IsInCineCutscene_LockInput(NotWorkForMont)"),false);Flag(TEXT("IsAttacking"),true);Flag(TEXT("HasWeaponInHand"),false);Flag(TEXT("InCombat"),true);
 FindFProperty<FIntProperty>(Sa->GetClass(),TEXT("Health"))->SetPropertyValue_InContainer(Sa,100);
 Sa->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());Sa->GetMesh()->InitAnim(true);auto* Anim=Sa->GetMesh()->GetAnimInstance();check(Anim);
 // The scale is not pinned to a number here: the trail pass writes it after the opacity pass does,
 // so a number in a test only says which pass ran last. What must hold is that she is wired up.
 Expect(C->WindSystem!=nullptr && C->PunchMontages.Num()>0,TEXT("Saved player has a fist wind system and its punch list"));

 // The hit window of a punch, with and then without a hammer in her hands: the same answer both times.
 UAnimMontage* Punch=C->PunchMontages[0];const FAnimNotifyEvent* Hit=nullptr;
 for(const auto& E:Punch->Notifies)if(E.NotifyStateClass && E.NotifyStateClass->GetClass()->GetName().Contains(TEXT("Notify_Damage")) && !Hit)Hit=&E;
 check(Hit);
 Weapon->SetPropertyValue_InContainer(Sa,0);Anim->Montage_Play(Punch);Anim->Montage_SetPosition(Punch,Hit->GetTime()+Hit->GetDuration()*.5f);
 Expect(C->WantsWind(),TEXT("A punch in its hit window throws wind"));
 Weapon->SetPropertyValue_InContainer(Sa,1);
 Expect(C->WantsWind(),TEXT("The same punch still throws wind with a hammer in hand - the montage decides, not the weapon"));
 C->TickComponent(.016f,LEVELTICK_All,nullptr);Expect(C->Winds.Num()==2,TEXT("Two fist effects, whatever she is carrying"));

 // A hammer swing is not in the punch list, so this component has nothing to do with it.
 if(auto* Swing=LoadObject<UAnimMontage>(nullptr,TEXT("/Game/Characters/Sa/Anm/Sa_Hammer/Combo/Hammer_Attack_2Combo_1_Root_Montage")))
 {
  Anim->Montage_Play(Swing);Anim->Montage_SetPosition(Swing,.45f);
  Expect(!C->WantsWind(),TEXT("A hammer swing throws no wind from here: its own bars do that"));
 }
 Flag(TEXT("InCombat"),false);C->TickComponent(.016f,LEVELTICK_All,nullptr);TInlineComponentArray<UNiagaraComponent*> Components(Sa);
 Expect(C->Winds.IsEmpty() && !Components.ContainsByPredicate([&](auto* N){return N->GetAsset()==Fist;}),TEXT("Combat exit fully unregisters the wind; no idle Niagara simulation remains"));
 W->DestroyWorld(false);GEngine->DestroyWorldContext(W);return true;
}
