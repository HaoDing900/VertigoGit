#include "VTGLeechReachCommandlet.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"

namespace VTGLeechReach
{
struct FReach
{
    float Max = 0.f;
    float P95 = 0.f;
};

/** Horizontal distance from Centre of every skinned vertex of Mesh's LOD0, in world units. */
FReach Measure(USkeletalMeshComponent* Mesh, const FVector& Centre)
{
    FReach Out;
    USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
    const FSkeletalMeshModel* Model = Asset ? Asset->GetImportedModel() : nullptr;
    if (!Model || Model->LODModels.IsEmpty())
        return Out;
    const TArray<FMatrix44f>& RefInv = Asset->GetRefBasesInvMatrix();
    const TArray<FTransform>& Space = Mesh->GetComponentSpaceTransforms();
    const FTransform World = Mesh->GetComponentTransform();
    TArray<float> Distances;
    for (const FSkelMeshSection& Section : Model->LODModels[0].Sections)
        for (const FSoftSkinVertex& Vertex : Section.SoftVertices)
        {
            FVector3f Skinned = FVector3f::ZeroVector;
            float Total = 0.f;
            for (int32 I = 0; I < MAX_TOTAL_INFLUENCES; ++I)
            {
                const float Weight = Vertex.InfluenceWeights[I] / 65535.f;
                if (Weight <= 0.f || !Section.BoneMap.IsValidIndex(Vertex.InfluenceBones[I]))
                    continue;
                const int32 Bone = Section.BoneMap[Vertex.InfluenceBones[I]];
                if (!Space.IsValidIndex(Bone) || !RefInv.IsValidIndex(Bone))
                    continue;
                const FMatrix44f Skin = RefInv[Bone] * FMatrix44f(Space[Bone].ToMatrixWithScale());
                Skinned += Skin.TransformPosition(Vertex.Position) * Weight;
                Total += Weight;
            }
            if (Total <= 0.f)
                continue;
            const FVector P = World.TransformPosition(FVector(Skinned / Total));
            Distances.Add(FVector::Dist2D(P, Centre));
        }
    if (Distances.IsEmpty())
        return Out;
    Distances.Sort();
    Out.Max = Distances.Last();
    Out.P95 = Distances[FMath::Clamp(int32(Distances.Num() * .95f), 0, Distances.Num() - 1)];
    return Out;
}

/** User-defined struct fields carry a mangled suffix (Modifier_68_9F62...): match the authored part. */
FProperty* Field(const UStruct* Struct, const TCHAR* Authored)
{
    const FString Prefix = FString(Authored) + TEXT("_");
    for (TFieldIterator<FProperty> It(Struct); Struct && It; ++It)
        if (It->GetName() == Authored || It->GetName().StartsWith(Prefix))
            return *It;
    return nullptr;
}

/**
 * One-off write of an Area ability's radius - Modifier.X, which is both the damage radius and the telegraph
 * circle - and Targeting.MaxDistance, so the AI does not throw it at someone it cannot reach. Every phase
 * row, every ability with that name. Backs the table up first.
 */
bool ApplyRadius(const FString& TablePath, const FName& AbilityName, double Radius)
{
    UDataTable* Table = LoadObject<UDataTable>(nullptr, *TablePath);
    const FArrayProperty* List = Table ? CastField<FArrayProperty>(Field(Table->RowStruct, TEXT("Abilities"))) : nullptr;
    const FStructProperty* Item = List ? CastField<FStructProperty>(List->Inner) : nullptr;
    const FNameProperty* NameField = Item ? CastField<FNameProperty>(Field(Item->Struct, TEXT("AbilityName"))) : nullptr;
    const FStructProperty* ModifierField = Item ? CastField<FStructProperty>(Field(Item->Struct, TEXT("Modifier"))) : nullptr;
    const FStructProperty* TargetingField = Item ? CastField<FStructProperty>(Field(Item->Struct, TEXT("Targeting"))) : nullptr;
    const FNumericProperty* MaxField = TargetingField ? CastField<FNumericProperty>(Field(TargetingField->Struct, TEXT("MaxDistance"))) : nullptr;
    if (!NameField || !ModifierField || !MaxField)
    {
        UE_LOG(LogTemp, Error, TEXT("REACH apply: %s does not look like a toolkit phase table"), *TablePath);
        return false;
    }
    const FString Source = FPackageName::LongPackageNameToFilename(Table->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
    IFileManager::Get().Copy(*(FPaths::ProjectDir() / TEXT("Scripts/LeechReach/Backup") / FPaths::GetCleanFilename(Source)), *Source);
    int32 Count = 0;
    for (const TPair<FName, uint8*>& Row : Table->GetRowMap())
    {
        FScriptArrayHelper Abilities(List, List->ContainerPtrToValuePtr<void>(Row.Value));
        for (int32 Index = 0; Index < Abilities.Num(); ++Index)
        {
            void* Entry = Abilities.GetRawPtr(Index);
            if (NameField->GetPropertyValue_InContainer(Entry) != AbilityName)
                continue;
            FVector& Modifier = *ModifierField->ContainerPtrToValuePtr<FVector>(Entry);
            void* Targeting = TargetingField->ContainerPtrToValuePtr<void>(Entry);
            UE_LOG(LogTemp, Display, TEXT("REACH apply: %s / %s radius %.0f -> %.0f, max distance %.0f -> %.0f"), *Row.Key.ToString(),
                   *AbilityName.ToString(), Modifier.X, Radius, MaxField->GetFloatingPointPropertyValue(MaxField->ContainerPtrToValuePtr<void>(Targeting)), Radius);
            Modifier.X = Radius;
            MaxField->SetFloatingPointPropertyValue(MaxField->ContainerPtrToValuePtr<void>(Targeting), Radius);
            ++Count;
        }
    }
    if (!Count)
    {
        UE_LOG(LogTemp, Error, TEXT("REACH apply: no ability named %s in %s"), *AbilityName.ToString(), *TablePath);
        return false;
    }
    Table->Modify();
    Table->PostEditChange();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Table->GetPackage(), Table, *Source, Args);
}
} // namespace VTGLeechReach

UVTGLeechReachCommandlet::UVTGLeechReachCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGLeechReachCommandlet::Main(const FString& Params)
{
    FString ActorPath = TEXT("/Game/Characters/Monster/AbyssLeech/BP_Enm_AbyssLeech");
    FString MontagePath = TEXT("/Game/Characters/Monster/AbyssLeech/Montages/AM_AbyssLeech_ShrinkShoot");
    float Step = .05f;
    FParse::Value(*Params, TEXT("Actor="), ActorPath);
    FParse::Value(*Params, TEXT("Montage="), MontagePath);
    FParse::Value(*Params, TEXT("Step="), Step);
    double Radius = 0.0;
    if (FParse::Value(*Params, TEXT("ApplyRadius="), Radius))
    {
        FString Table = TEXT("/Game/Characters/Monster/AbyssLeech/DT_Enm_AbyssLeech_Phases");
        FString Ability = TEXT("Shrink Shoot");
        FParse::Value(*Params, TEXT("Table="), Table);
        FParse::Value(*Params, TEXT("Ability="), Ability);
        return Radius > 0.0 && VTGLeechReach::ApplyRadius(Table, FName(*Ability), Radius) ? 0 : 1;
    }

    UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, *ActorPath);
    UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, *MontagePath);
    if (!Blueprint || !Blueprint->GeneratedClass || !Montage || Montage->SlotAnimTracks.IsEmpty() ||
        Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
    {
        UE_LOG(LogTemp, Error, TEXT("REACH cannot load %s / %s"), *ActorPath, *MontagePath);
        return 1;
    }

    // Where the montage's notifies sit, so the numbers below can be read against the hit.
    for (const FAnimNotifyEvent& Notify : Montage->Notifies)
    {
        const UObject* Object = Notify.NotifyStateClass ? static_cast<UObject*>(Notify.NotifyStateClass) : Notify.Notify;
        UE_LOG(LogTemp, Display, TEXT("REACH notify %-40s at %.3fs  length %.3fs"), *GetNameSafe(Object ? Object->GetClass() : nullptr),
               Notify.GetTriggerTime(), Notify.GetDuration());
    }

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LeechReach"));
    FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
    Context.SetCurrentWorld(World);
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* Actor = World->SpawnActor<AActor>(Blueprint->GeneratedClass, FTransform::Identity, Spawn);
    const FVector Centre = Actor->GetActorLocation();

    // The mesh the montage is for; every other skeletal mesh of it is drawn too but only this one moves here.
    USkeletalMeshComponent* Mesh = nullptr;
    for (UActorComponent* Component : Actor->GetComponents())
        if (auto* Skeletal = Cast<USkeletalMeshComponent>(Component);
            Skeletal && Skeletal->GetSkeletalMeshAsset() && Skeletal->GetSkeletalMeshAsset()->GetSkeleton() == Montage->GetSkeleton())
        {
            Mesh = Skeletal;
            break;
        }
    if (!Mesh)
    {
        UE_LOG(LogTemp, Error, TEXT("REACH no mesh on %s uses the montage's skeleton"), *ActorPath);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("REACH mesh %s (%s) world scale %s"), *Mesh->GetName(), *GetNameSafe(Mesh->GetSkeletalMeshAsset()),
           *Mesh->GetComponentScale().ToString());

    const FAnimSegment& Segment = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0];
    UAnimSequenceBase* Sequence = Segment.GetAnimReference();
    Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    Mesh->PlayAnimation(Sequence, false);
    Mesh->Stop();

    VTGLeechReach::FReach Rest;
    float Biggest = 0.f, BiggestAt = 0.f;
    for (float Time = 0.f; Time <= Montage->GetPlayLength() + KINDA_SMALL_NUMBER; Time += Step)
    {
        const float SequenceTime = Segment.ConvertTrackPosToAnimPos(Time);
        Mesh->SetPosition(SequenceTime, false);
        Mesh->TickAnimation(0.f, false);
        Mesh->RefreshBoneTransforms();
        const VTGLeechReach::FReach Reach = VTGLeechReach::Measure(Mesh, Centre);
        if (Time == 0.f)
            Rest = Reach;
        if (Reach.Max > Biggest)
        {
            Biggest = Reach.Max;
            BiggestAt = Time;
        }
        UE_LOG(LogTemp, Display, TEXT("REACH t=%.2fs  max %6.1f  95%% %6.1f"), Time, Reach.Max, Reach.P95);
    }
    UE_LOG(LogTemp, Display, TEXT("REACH at rest %.1f, furthest %.1f at %.2fs (horizontal, from the actor's centre)"), Rest.Max, Biggest, BiggestAt);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return 0;
}
