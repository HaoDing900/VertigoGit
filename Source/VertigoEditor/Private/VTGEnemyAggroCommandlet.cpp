#include "VTGEnemyAggroCommandlet.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BTCompositeNode.h"
#include "BehaviorTree/BTDecorator.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Combat/VTGPosture.h"
#include "Combat/VTGStateCue.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "Engine/InheritableComponentHandler.h"
#include "K2Node_CallFunction.h"
#include "Perception/AIPerceptionComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimMontage.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/MetaData.h"
#include "UObject/SavePackage.h"
#include "EdGraphSchema_K2.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "UObject/UnrealType.h"

namespace VTGEnemyAggro
{
const TCHAR* BaseBP = TEXT("/Game/AI/AIBehaviorSystem/Blueprint/AI/BP_AI_Base");
const TCHAR* Tree = TEXT("/Game/AI/AIBehaviorSystem/Blueprint/AI/BT_Main");
const TCHAR* Enemies[] = {
    TEXT("/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter"),
    TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon1Misto"),
    TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon2Nara"),
    TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_SteetGoon3_Brosky"),
};
const TCHAR* AIValues[] = {TEXT("MeleeNextAttackDelay"), TEXT("MeleeAttackDistance"), TEXT("MeleeAttackTransition"), TEXT("StrafeTransition"),
                           TEXT("ApproachTransition"),  TEXT("HitBehaviorConfig"),   TEXT("MeleeAttackBehaviorConfig"), TEXT("StrafeBehaviorConfig"),
                           TEXT("ApproachBehaviorConfig"), TEXT("IdleBehaviorConfig"), TEXT("InitialBehavior"), TEXT("RoamingWaitTime"),
                           TEXT("RoamingWaitTimeDeviation"), TEXT("UseHitAnimation?"), TEXT("WalkSpeed"), TEXT("JogSpeed")};

void Say(const FString& Line) { UE_LOG(LogTemp, Display, TEXT("AGGRO %s"), *Line); }

FString Value(const UObject* Object, const FProperty* Property)
{
    FString Out;
    Property->ExportTextItem_Direct(Out, Property->ContainerPtrToValuePtr<void>(Object), nullptr, nullptr, PPF_None);
    return Out;
}

void DumpNode(const UBTNode* Node, int32 Depth);

void DumpComposite(const UBTCompositeNode* Node, int32 Depth)
{
    const FString Pad = FString::ChrN(Depth * 2, TEXT(' '));
    Say(FString::Printf(TEXT("%s[%s] %s"), *Pad, *Node->GetClass()->GetName(), *Node->GetNodeName()));
    for (const UBTService* Service : Node->Services)
        Say(FString::Printf(TEXT("%s  (service %s: %s)"), *Pad, *Service->GetClass()->GetName(), *Service->GetStaticDescription().Replace(TEXT("\n"), TEXT(" | "))));
    for (const FBTCompositeChild& Child : Node->Children)
    {
        for (const UBTDecorator* Decorator : Child.Decorators)
            Say(FString::Printf(TEXT("%s  <if %s: %s>"), *Pad, *Decorator->GetClass()->GetName(), *Decorator->GetStaticDescription().Replace(TEXT("\n"), TEXT(" | "))));
        if (Child.ChildComposite)
            DumpComposite(Child.ChildComposite, Depth + 1);
        else if (Child.ChildTask)
            DumpNode(Child.ChildTask, Depth + 1);
    }
}

void DumpNode(const UBTNode* Node, int32 Depth)
{
    const FString Pad = FString::ChrN(Depth * 2, TEXT(' '));
    Say(FString::Printf(TEXT("%s%s: %s"), *Pad, *Node->GetClass()->GetName(), *Node->GetStaticDescription().Replace(TEXT("\n"), TEXT(" | "))));
    if (const UBTTaskNode* Task = Cast<UBTTaskNode>(Node))
        for (const UBTService* Service : Task->Services)
            Say(FString::Printf(TEXT("%s  (service %s: %s)"), *Pad, *Service->GetClass()->GetName(), *Service->GetStaticDescription().Replace(TEXT("\n"), TEXT(" | "))));
}

UObject* AITemplate(UBlueprint* BP)
{
    if (UInheritableComponentHandler* Handler = BP->GetInheritableComponentHandler(false))
    {
        TArray<UActorComponent*> Templates;
        Handler->GetAllTemplates(Templates);
        for (UActorComponent* Template : Templates)
            if (Template && Template->GetName().StartsWith(TEXT("AIBehaviorsComponent")))
                return Template;
    }
    return nullptr;
}

const TCHAR* Goons[] = {
    TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon1Misto"),
    TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_StreetGoon2Nara"),
    TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_SteetGoon3_Brosky"),
};

/** The Posture component a blueprint's actors get, inherited or its own. */
const UVTGPostureComponent* PostureOf(UBlueprint* BP)
{
    for (UClass* Class = BP ? BP->GeneratedClass : nullptr; Class; Class = Class->GetSuperClass())
        if (const auto* Generated = Cast<UBlueprintGeneratedClass>(Class); Generated && Generated->SimpleConstructionScript)
            for (USCS_Node* Node : Generated->SimpleConstructionScript->GetAllNodes())
                if (const auto* Posture = Cast<UVTGPostureComponent>(Node->ComponentTemplate))
                    return Posture;
    return nullptr;
}

const USkeleton* SkeletonOf(UBlueprint* BP)
{
    const ACharacter* Character = BP && BP->GeneratedClass ? Cast<ACharacter>(BP->GeneratedClass->GetDefaultObject()) : nullptr;
    const USkeletalMesh* Mesh = Character && Character->GetMesh() ? Character->GetMesh()->GetSkeletalMeshAsset() : nullptr;
    return Mesh ? Mesh->GetSkeleton() : nullptr;
}

void InspectHumans()
{
    const UDataTable* Types = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_EnemyTypes"));
    if (const FVTGEnemyTypeRow* Human = Types ? Types->FindRow<FVTGEnemyTypeRow>(TEXT("Human"), TEXT("aggro")) : nullptr)
        for (const TSoftObjectPtr<UAnimMontage>* Montage : {&Human->BreakMontage, &Human->GuardMontage, &Human->CounterMontage, &Human->HitFront, &Human->HitBack, &Human->HitLeft, &Human->HitRight})
            if (const UAnimMontage* Loaded = Montage->LoadSynchronous())
                Say(FString::Printf(TEXT("Human montage %s skeleton %s"), *Loaded->GetName(), *GetPathNameSafe(Loaded->GetSkeleton())));
    TArray<const TCHAR*> All(Enemies, UE_ARRAY_COUNT(Enemies));
    for (const TCHAR* Path : All)
    {
        UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Path);
        const UVTGPostureComponent* Posture = PostureOf(BP);
        Say(FString::Printf(TEXT("%s: parent %s, skeleton %s, posture %s"), Path, BP && BP->ParentClass ? *BP->ParentClass->GetName() : TEXT("?"),
                            *GetPathNameSafe(SkeletonOf(BP)), Posture ? *Posture->EnemyType.RowName.ToString() : TEXT("none")));
        UObject* AI = BP ? AITemplate(BP) : nullptr;
        if (const FProperty* Attacks = AI ? AI->GetClass()->FindPropertyByName(TEXT("MeleeAttackAnimation")) : nullptr)
            Say(TEXT("  attacks ") + Value(AI, Attacks).Left(700));
        if (const FProperty* Delay = AI ? AI->GetClass()->FindPropertyByName(TEXT("MeleeNextAttackDelay")) : nullptr)
            Say(TEXT("  MeleeNextAttackDelay ") + Value(AI, Delay));
    }
}

void Inspect()
{
    InspectHumans();
    if (const UBehaviorTree* BT = LoadObject<UBehaviorTree>(nullptr, Tree); BT && BT->RootNode)
    {
        Say(TEXT("---- BT_Main ----"));
        DumpComposite(BT->RootNode, 0);
    }
    if (UBlueprint* Controller = LoadObject<UBlueprint>(nullptr, TEXT("/Game/AI/AIBehaviorSystem/Blueprint/AI/BP_EnmAIController")))
        for (USCS_Node* Node : Controller->SimpleConstructionScript->GetAllNodes())
            if (const auto* Perception = Cast<UAIPerceptionComponent>(Node->ComponentTemplate))
            {
                const FArrayProperty* Configs = CastField<FArrayProperty>(UAIPerceptionComponent::StaticClass()->FindPropertyByName(TEXT("SensesConfig")));
                FScriptArrayHelper Array(Configs, Configs->ContainerPtrToValuePtr<void>(Perception));
                for (int32 I = 0; I < Array.Num(); ++I)
                    if (const UObject* Sense = *reinterpret_cast<UObject* const*>(Array.GetRawPtr(I)))
                    {
                        FString Line;
                        for (TFieldIterator<FProperty> It(Sense->GetClass()); It; ++It)
                            if (It->GetOwnerClass() != UObject::StaticClass())
                                Line += FString::Printf(TEXT(" %s=%s"), *It->GetName(), *Value(Sense, *It));
                        Say(FString::Printf(TEXT("perception %s %s:%s"), *Node->GetVariableName().ToString(), *Sense->GetClass()->GetName(), *Line.Left(600)));
                    }
            }
    Say(TEXT("---- hit stop calls in BP_AI_Base ----"));
    if (UBlueprint* Base = LoadObject<UBlueprint>(nullptr, BaseBP))
        for (UEdGraph* Graph : Base->UbergraphPages)
            for (UEdGraphNode* Node : Graph->Nodes)
                if (const auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName().ToString().StartsWith(TEXT("HitStop")))
                {
                    const UEdGraphPin* Duration = Call->FindPin(TEXT("Duration"));
                    const UEdGraphPin* Exec = Call->FindPin(UEdGraphSchema_K2::PN_Execute);
                    FString From;
                    for (const UEdGraphPin* Link : Exec ? Exec->LinkedTo : TArray<UEdGraphPin*>())
                        From += Link->GetOwningNode()->GetNodeTitle(ENodeTitleType::ListView).ToString() + TEXT(" ");
                    Say(FString::Printf(TEXT("%s %s Duration=%s (from: %s)"), *Call->GetName(), *Call->FunctionReference.GetMemberName().ToString(),
                                        Duration ? *Duration->DefaultValue : TEXT("?"), *From));
                }
    for (const TCHAR* Path : Enemies)
    {
        UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Path);
        UObject* AI = BP ? AITemplate(BP) : nullptr;
        Say(FString::Printf(TEXT("---- %s AI component %s ----"), Path, *GetNameSafe(AI)));
        if (AI)
            for (const TCHAR* Name : AIValues)
                if (const FProperty* Property = AI->GetClass()->FindPropertyByName(Name))
                    Say(FString::Printf(TEXT("  %s = %s"), Name, *Value(AI, Property)));
    }
    if (const UDataTable* Types = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_EnemyTypes")))
        if (const FVTGEnemyTypeRow* Human = Types->FindRow<FVTGEnemyTypeRow>(TEXT("Human"), TEXT("aggro")))
        {
            FString Text;
            FVTGEnemyTypeRow::StaticStruct()->ExportText(Text, Human, nullptr, nullptr, PPF_None, nullptr);
            Say(TEXT("Human row: ") + Text);
        }
    if (const UDataTable* Cues = LoadObject<UDataTable>(nullptr, TEXT("/Game/Characters/DT_CombatStateCues")))
        for (const auto& Pair : Cues->GetRowMap())
        {
            FString Text;
            FVTGStateCueRow::StaticStruct()->ExportText(Text, Pair.Value, nullptr, nullptr, PPF_None, nullptr);
            Say(FString::Printf(TEXT("cue %s: %s"), *Pair.Key.ToString(), *Text));
        }
}

// ---- apply ---------------------------------------------------------------------------------------

const TCHAR* TypesPath = TEXT("/Game/Characters/DT_EnemyTypes");
const TCHAR* CuesPath = TEXT("/Game/Characters/DT_CombatStateCues");
const TCHAR* Hologram = TEXT("/Game/VFX/MI_Defense_Hologram.MI_Defense_Hologram");
const FName ArmorRow(TEXT("AttackArmor"));
const FName GuardRow(TEXT("GuardBlock"));
const TCHAR* SeededKey = TEXT("VTG.AggroSeeded");
const FName BatRow(TEXT("HumanBat"));
const TCHAR* BatCounter = TEXT("/Game/AI/AIBehaviorSystem/Demo/Animation/Bat/PrimaryAttack_C_Slow_Montage.PrimaryAttack_C_Slow_Montage");
/** What -Apply writes, each only over the value it replaces. */
constexpr float OldHitStop = .3f, NewHitStop = .15f;
constexpr float OldAttackDelay = .5f, NewAttackDelay = .2f;
constexpr float SeedGuardChance = .35f, SeedGuardChanceStep = .25f;
/** The guard's shove, the counter combo and the hit-stun limit: seeded once into Human and HumanBat. */
const TCHAR* ComboSeededKey = TEXT("VTG.ComboSeeded");
const FName PushOffRow(TEXT("PushOff"));
const FName PoiseRow(TEXT("Poise"));
const TCHAR* FighterBP = TEXT("/Game/Characters/NPC/GenericOnes/DrunkBarFightGuy/BP_Enm_BarFighter");
const TCHAR* BroskyBP = TEXT("/Game/Characters/NPC/StreetGoons/BP_Enm_SteetGoon3_Brosky");

/** An enemy's own attack list: AIBehaviorsComponent.MeleeAttackAnimation's montage array, on its ICH template. */
TArray<TSoftObjectPtr<UAnimMontage>> AttackList(UBlueprint* BP)
{
    TArray<TSoftObjectPtr<UAnimMontage>> Out;
    UObject* AI = BP ? AITemplate(BP) : nullptr;
    const FStructProperty* Struct = AI ? CastField<FStructProperty>(AI->GetClass()->FindPropertyByName(TEXT("MeleeAttackAnimation"))) : nullptr;
    if (!Struct)
        return Out;
    const void* Value = Struct->ContainerPtrToValuePtr<void>(AI);
    for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It)
        if (const FArrayProperty* Array = CastField<FArrayProperty>(*It))
            if (const FObjectPropertyBase* Inner = CastField<FObjectPropertyBase>(Array->Inner))
            {
                FScriptArrayHelper Helper(Array, Array->ContainerPtrToValuePtr<void>(Value));
                for (int32 I = 0; I < Helper.Num(); ++I)
                    if (UAnimMontage* Montage = Cast<UAnimMontage>(Inner->GetObjectPropertyValue(Helper.GetRawPtr(I))))
                        Out.Add(Montage);
            }
    return Out;
}

void SeedCombo(FVTGEnemyTypeRow& Row, const TArray<TSoftObjectPtr<UAnimMontage>>& Moves, UDataTable* Cues)
{
    Row.PushOffAbove = .5f;
    Row.PushOffAfterBlocks = 1;
    Row.PushOffDistance = 120.f;
    Row.PushOffStun = .35f;
    Row.FollowUps = Moves;
    Row.FollowUpsMin = 1;
    Row.FollowUpsMax = 2;
    Row.FollowUpGap = .1f;
    Row.ComboReach = 60.f;
    Row.ComboStepSpeed = 500.f;
    Row.PoiseAfterReactions = 3;
    Row.PoiseWindow = 3.f;
    Row.PoiseSeconds = 2.f;
    if (Cues)
    {
        Row.PushOffCue.DataTable = Cues;
        Row.PushOffCue.RowName = PushOffRow;
        Row.PoiseCue.DataTable = Cues;
        Row.PoiseCue.RowName = PoiseRow;
    }
}

void Backup(UObject* Object)
{
    const FString File = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/EnemyAggro/Backup") / FPaths::GetCleanFilename(File);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*File) && !IFileManager::Get().FileExists(*To))
        IFileManager::Get().Copy(*To, *File);
}

bool Save(UObject* Object)
{
    UPackage* Package = Object->GetOutermost();
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
    const bool bSaved = UPackage::SavePackage(Package, Object, *File, Args);
    Say(FString::Printf(TEXT("%s %s"), bSaved ? TEXT("saved") : TEXT("COULD NOT SAVE"), *Package->GetName()));
    return bSaved;
}

/** The plain HitStop call (the one without the camera shake) in BP_AI_Base's event graph. */
UK2Node_CallFunction* PlainHitStop(UBlueprint* Base)
{
    for (UEdGraph* Graph : Base->UbergraphPages)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName() == TEXT("HitStop"))
                return Call;
    return nullptr;
}

int32 Apply()
{
    int32 Changed = 0;
    // 1. The freeze on every ordinary hit.
    if (UBlueprint* Base = LoadObject<UBlueprint>(nullptr, BaseBP))
    {
        UK2Node_CallFunction* Call = PlainHitStop(Base);
        UEdGraphPin* Duration = Call ? Call->FindPin(TEXT("Duration")) : nullptr;
        const float Now = Duration ? FCString::Atof(*Duration->DefaultValue) : -1.f;
        if (Duration && FMath::IsNearlyEqual(Now, OldHitStop))
        {
            Backup(Base);
            Duration->GetSchema()->TrySetDefaultValue(*Duration, FString::SanitizeFloat(NewHitStop));
            FBlueprintEditorUtils::MarkBlueprintAsModified(Base);
            FKismetEditorUtilities::CompileBlueprint(Base);
            Save(Base);
            ++Changed;
            Say(FString::Printf(TEXT("hit stop %.2f -> %.2f"), Now, NewHitStop));
        }
        else
            Say(FString::Printf(TEXT("hit stop left at %.2f"), Now));
    }
    // 2. The pause after each attack.
    for (const TCHAR* Path : Enemies)
    {
        UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Path);
        UObject* AI = BP ? AITemplate(BP) : nullptr;
        const FDoubleProperty* Delay = AI ? CastField<FDoubleProperty>(AI->GetClass()->FindPropertyByName(TEXT("MeleeNextAttackDelay"))) : nullptr;
        const FFloatProperty* DelayF = AI ? CastField<FFloatProperty>(AI->GetClass()->FindPropertyByName(TEXT("MeleeNextAttackDelay"))) : nullptr;
        const double Now = Delay ? Delay->GetPropertyValue_InContainer(AI) : DelayF ? DelayF->GetPropertyValue_InContainer(AI) : -1.0;
        if (FMath::IsNearlyEqual(Now, double(OldAttackDelay)))
        {
            Backup(BP);
            AI->Modify();
            if (Delay)
                Delay->SetPropertyValue_InContainer(AI, NewAttackDelay);
            else
                DelayF->SetPropertyValue_InContainer(AI, NewAttackDelay);
            Save(BP);
            ++Changed;
            Say(FString::Printf(TEXT("%s attack delay %.2f -> %.2f"), Path, Now, NewAttackDelay));
        }
        else
            Say(FString::Printf(TEXT("%s attack delay left at %.2f"), Path, Now));
    }
    // 3. Cue rows: the hologram on a block, an (empty) row for the armor's first shrug.
    UDataTable* Cues = LoadObject<UDataTable>(nullptr, CuesPath);
    bool bCuesChanged = false;
    if (Cues)
    {
        if (FVTGStateCueRow* Block = Cues->FindRow<FVTGStateCueRow>(GuardRow, TEXT("aggro"), false); Block && Block->Overlay.IsNull())
        {
            Block->Overlay = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(Hologram));
            bCuesChanged = true;
            Say(TEXT("GuardBlock overlay = MI_Defense_Hologram"));
        }
        for (const FName Row : {ArmorRow, PushOffRow, PoiseRow})
            if (!Cues->FindRow<FVTGStateCueRow>(Row, TEXT("aggro"), false))
            {
                Cues->AddRow(Row, FVTGStateCueRow());
                bCuesChanged = true;
                Say(FString::Printf(TEXT("added empty cue row %s"), *Row.ToString()));
            }
        if (bCuesChanged)
        {
            Backup(Cues);
            Save(Cues);
            ++Changed;
        }
    }
    // 4. The Human row, seeded once: armor on its attacks, the early-guard ramp, the armor cue.
    if (UDataTable* Types = LoadObject<UDataTable>(nullptr, TypesPath))
    {
        UMetaData* Meta = Types->GetOutermost()->GetMetaData();
        FVTGEnemyTypeRow* Human = Types->FindRow<FVTGEnemyTypeRow>(TEXT("Human"), TEXT("aggro"), false);
        if (Human && !Meta->HasValue(Types, SeededKey))
        {
            Backup(Types);
            Human->bAttackArmor = true;
            Human->GuardChance = SeedGuardChance;
            Human->GuardChanceStep = SeedGuardChanceStep;
            if (Cues)
            {
                Human->AttackArmorCue.DataTable = Cues;
                Human->AttackArmorCue.RowName = ArmorRow;
            }
            Meta->SetValue(Types, SeededKey, TEXT("1"));
            Save(Types);
            ++Changed;
            Say(TEXT("Human row seeded: attack armor on, guard chance ramp"));
        }
        else
            Say(TEXT("Human row already seeded, left alone"));
    }
    // 5. The street goons get the bar, guard and armor too. Brosky swings a bat: his own row, so his counter is a swing.
    if (UDataTable* Types = LoadObject<UDataTable>(nullptr, TypesPath))
    {
        const FVTGEnemyTypeRow* Human = Types->FindRow<FVTGEnemyTypeRow>(TEXT("Human"), TEXT("aggro"), false);
        bool bTypesChanged = false;
        if (Human && !Types->FindRow<FVTGEnemyTypeRow>(BatRow, TEXT("aggro"), false))
        {
            Backup(Types);
            FVTGEnemyTypeRow Bat = *Human;
            Bat.CounterMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(BatCounter));
            Types->AddRow(BatRow, Bat);
            bTypesChanged = true;
            Say(TEXT("added row HumanBat (Human with a bat swing as the counter)"));
        }
        if (bTypesChanged)
        {
            Save(Types);
            ++Changed;
        }
        for (const TCHAR* Path : Goons)
        {
            UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Path);
            if (!BP || PostureOf(BP))
            {
                Say(FString::Printf(TEXT("%s already has Posture, left alone"), Path));
                continue;
            }
            Backup(BP);
            BP->Modify();
            USCS_Node* Node = BP->SimpleConstructionScript->CreateNode(UVTGPostureComponent::StaticClass(), TEXT("Posture"));
            auto* Template = CastChecked<UVTGPostureComponent>(Node->ComponentTemplate);
            Template->EnemyType.DataTable = Types;
            Template->EnemyType.RowName = FString(Path).Contains(TEXT("Brosky")) ? BatRow : FName(TEXT("Human"));
            BP->SimpleConstructionScript->AddNode(Node);
            FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
            FKismetEditorUtilities::CompileBlueprint(BP);
            Save(BP);
            ++Changed;
            Say(FString::Printf(TEXT("%s: Posture on row %s"), Path, *Template->EnemyType.RowName.ToString()));
        }
    }
    // 6. Seeded once: the guard shoves while the bar is healthy, the counter runs on into the enemy's own attacks,
    //    and hit stun has a limit. Each row's follow-ups are the attack list of the enemy that uses it.
    if (UDataTable* Types = LoadObject<UDataTable>(nullptr, TypesPath))
    {
        UMetaData* Meta = Types->GetOutermost()->GetMetaData();
        FVTGEnemyTypeRow* Human = Types->FindRow<FVTGEnemyTypeRow>(TEXT("Human"), TEXT("aggro"), false);
        FVTGEnemyTypeRow* Bat = Types->FindRow<FVTGEnemyTypeRow>(BatRow, TEXT("aggro"), false);
        const TArray<TSoftObjectPtr<UAnimMontage>> Fists = AttackList(LoadObject<UBlueprint>(nullptr, FighterBP));
        const TArray<TSoftObjectPtr<UAnimMontage>> Swings = AttackList(LoadObject<UBlueprint>(nullptr, BroskyBP));
        if (Human && Bat && !Meta->HasValue(Types, ComboSeededKey) && Fists.Num() > 0 && Swings.Num() > 0)
        {
            Backup(Types);
            SeedCombo(*Human, Fists, Cues);
            SeedCombo(*Bat, Swings, Cues);
            Meta->SetValue(Types, ComboSeededKey, TEXT("1"));
            Save(Types);
            ++Changed;
            Say(FString::Printf(TEXT("Human (%d follow-ups) and HumanBat (%d) seeded: push off, combo, poise"), Fists.Num(), Swings.Num()));
        }
        else
            Say(FString::Printf(TEXT("combo already seeded or attack lists missing (%d / %d), left alone"), Fists.Num(), Swings.Num()));
    }
    Say(FString::Printf(TEXT("APPLY changed=%d"), Changed));
    return 0;
}

// ---- tests (the behaviour is tested in -run=VTGPosture -Test; this checks the assets are wired) ----

int32 Test()
{
    int32 Failures = 0;
    auto Expect = [&Failures](bool bOk, const FString& What) {
        Failures += !bOk;
        UE_LOG(LogTemp, Display, TEXT("AGGRO TEST %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What);
    };
    UBlueprint* Base = LoadObject<UBlueprint>(nullptr, BaseBP);
    const UK2Node_CallFunction* Call = Base ? PlainHitStop(Base) : nullptr;
    const UEdGraphPin* Duration = Call ? Call->FindPin(TEXT("Duration")) : nullptr;
    Expect(Duration && FCString::Atof(*Duration->DefaultValue) > 0.f, TEXT("BP_AI_Base still calls HitStop with a duration"));
    for (const TCHAR* Path : Enemies)
    {
        UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Path);
        const UObject* AI = BP ? AITemplate(BP) : nullptr;
        Expect(AI && AI->GetClass()->FindPropertyByName(TEXT("MeleeNextAttackDelay")), FString::Printf(TEXT("%s: AI kit still has MeleeNextAttackDelay"), Path));
    }
    const UDataTable* Cues = LoadObject<UDataTable>(nullptr, CuesPath);
    const FVTGStateCueRow* Block = Cues ? Cues->FindRow<FVTGStateCueRow>(GuardRow, TEXT("aggro"), false) : nullptr;
    Expect(Block && Block->Overlay.LoadSynchronous(), TEXT("GuardBlock has an overlay that loads"));
    const UDataTable* Types = LoadObject<UDataTable>(nullptr, TypesPath);
    const FVTGEnemyTypeRow* Human = Types ? Types->FindRow<FVTGEnemyTypeRow>(TEXT("Human"), TEXT("aggro"), false) : nullptr;
    Expect(Human && Human->bAttackArmor && Human->AttackArmorCue.DataTable == Cues &&
               Cues->FindRow<FVTGStateCueRow>(Human->AttackArmorCue.RowName, TEXT("aggro"), false),
           TEXT("Human: attack armor on, its cue names a real row"));
    // The shove, the combo and the poise: every follow-up is a real attack, every cue a real row.
    for (const FName RowName : {FName(TEXT("Human")), BatRow})
    {
        const FVTGEnemyTypeRow* Row = Types ? Types->FindRow<FVTGEnemyTypeRow>(RowName, TEXT("aggro"), false) : nullptr;
        bool bMoves = Row && Row->FollowUps.Num() > 0 && Row->FollowUpsMax >= Row->FollowUpsMin;
        if (Row)
            for (const TSoftObjectPtr<UAnimMontage>& Move : Row->FollowUps)
            {
                const UAnimMontage* Loaded = Move.LoadSynchronous();
                bMoves &= Loaded && UVTGPostureComponent::HitWindowStart(Loaded) < Loaded->GetPlayLength();
            }
        Expect(bMoves, FString::Printf(TEXT("%s: follow-ups load and each has a hit window"), *RowName.ToString()));
        Expect(Row && Row->PushOffAbove > 0.f && Row->PoiseAfterReactions > 0 && Cues &&
                   Cues->FindRow<FVTGStateCueRow>(Row->PushOffCue.RowName, TEXT("aggro"), false) &&
                   Cues->FindRow<FVTGStateCueRow>(Row->PoiseCue.RowName, TEXT("aggro"), false),
               FString::Printf(TEXT("%s: shoves off its guard, has a hit-stun limit, both cues are real rows"), *RowName.ToString()));
    }
    {
        UBlueprint* Fighter = LoadObject<UBlueprint>(nullptr, FighterBP);
        const UObject* AI = Fighter ? AITemplate(Fighter) : nullptr;
        const UFunction* Reset = AI ? AI->GetClass()->FindFunctionByName(UVTGPostureComponent::KitAIResetState) : nullptr;
        Expect(Reset && Reset->NumParms == 0, TEXT("AI kit still has ResetState() with no parameters (a cut attack calls it)"));
    }
    // The goons carry the bar too, on a row whose animations their skeleton can actually play.
    {
        auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true)
                        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
        UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("AggroTest"), nullptr, true, ERHIFeatureLevel::Num, &Init);
        FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
        Context.SetCurrentWorld(World);
        auto* GameInstance = NewObject<UGameInstance>();
        World->SetGameInstance(GameInstance);
        Context.OwningGameInstance = GameInstance;
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        for (const TCHAR* Path : Goons)
        {
            UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Path);
            ACharacter* Goon = BP ? World->SpawnActor<ACharacter>(BP->GeneratedClass, FTransform::Identity, Spawn) : nullptr;
            const UVTGPostureComponent* Posture = Goon ? Goon->FindComponentByClass<UVTGPostureComponent>() : nullptr;
            const FVTGEnemyTypeRow* Row = Posture ? Posture->GetEnemyType() : nullptr;
            Expect(Row && Row->GuardAfterHits > 0, FString::Printf(TEXT("%s: Posture component on row %s"), Path,
                                                                   Posture ? *Posture->EnemyType.RowName.ToString() : TEXT("none")));
            if (!Row || !Goon)
                continue;
            FString Failed;
            TArray<const TSoftObjectPtr<UAnimMontage>*> Montages = {&Row->BreakMontage, &Row->GuardMontage, &Row->CounterMontage, &Row->HitFront,
                                                                    &Row->HitBack,      &Row->HitLeft,      &Row->HitRight};
            for (const TSoftObjectPtr<UAnimMontage>& Move : Row->FollowUps)
                Montages.Add(&Move);
            for (const TSoftObjectPtr<UAnimMontage>* Montage : Montages)
                if (UAnimMontage* Loaded = Montage->LoadSynchronous())
                {
                    if (Goon->PlayAnimMontage(Loaded) <= 0.f)
                        Failed += Loaded->GetName() + TEXT(" ");
                    Goon->StopAnimMontage();
                }
            Expect(Failed.IsEmpty(), FString::Printf(TEXT("%s: every animation of its row plays on it %s"), Path, *Failed));
        }
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    }
    UE_LOG(LogTemp, Display, TEXT("AGGRO TEST failures=%d"), Failures);
    return Failures;
}
} // namespace VTGEnemyAggro

UVTGEnemyAggroCommandlet::UVTGEnemyAggroCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGEnemyAggroCommandlet::Main(const FString& Params)
{
    using namespace VTGEnemyAggro;
    if (Params.Contains(TEXT("-Inspect")))
    {
        Inspect();
        return 0;
    }
    if (Params.Contains(TEXT("-Apply")))
        return Apply();
    return Test();
}
