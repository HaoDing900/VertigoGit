#include "VTGMontageHitboxPreview.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/DebugSkelMeshComponent.h"
#include "AnimPreviewInstance.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Combat/VTGHitboxDebug.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/ShapeComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataTable.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "Tickable.h"
#include "UObject/UObjectIterator.h"

namespace VTGMontageHitboxPreview
{
namespace
{
struct FShape
{
    FName Bone;
    FTransform Relative;
    bool bAbsoluteScale = false;
    enum EType { Sphere, Capsule, Box } Type = Sphere;
    FVector Size = FVector::ZeroVector; // sphere radius / capsule radius, half height / box extent
};

struct FMontageHitboxes
{
    TArray<FShape> Shapes;
    TArray<TPair<float, float>> DamageWindows;
};

FProperty* FieldOf(const UStruct* Struct, const TCHAR* Name)
{
    // Toolkit structs are Blueprint structs: their field names carry a GUID suffix, the authored name does not.
    for (TFieldIterator<FProperty> It(Struct); It; ++It)
        if (It->GetAuthoredName() == Name || It->GetName() == Name)
            return *It;
    return nullptr;
}

/** Tags of every phase-table ability that plays this montage, and the Blueprints that use those tables. */
void FindUsers(const UAnimMontage* Montage, TSet<FName>& OutTags, TArray<UBlueprint*>& OutBlueprints)
{
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    const FString MontagePath = Montage->GetPathName();
    TArray<FName> Referencers;
    Registry.GetReferencers(Montage->GetOutermost()->GetFName(), Referencers);
    TSet<FName> BlueprintPackages;
    for (const FName& Package : Referencers)
    {
        TArray<FAssetData> Assets;
        Registry.GetAssetsByPackageName(Package, Assets);
        for (const FAssetData& Asset : Assets)
        {
            if (Asset.AssetClassPath != UDataTable::StaticClass()->GetClassPathName())
                continue;
            auto* Table = Cast<UDataTable>(Asset.GetAsset());
            if (!Table || !Table->RowStruct)
                continue;
            bool bUses = false;
            for (const TPair<FName, uint8*>& Row : Table->GetRowMap())
                for (TFieldIterator<FArrayProperty> List(Table->RowStruct); List; ++List)
                {
                    const auto* Item = CastField<FStructProperty>(List->Inner);
                    const FProperty* TagField = Item ? FieldOf(Item->Struct, TEXT("ComponentTag")) : nullptr;
                    if (!TagField)
                        continue;
                    FScriptArrayHelper Entries(*List, List->ContainerPtrToValuePtr<void>(Row.Value));
                    for (int32 Index = 0; Index < Entries.Num(); ++Index)
                    {
                        FString Text;
                        Item->ExportTextItem_Direct(Text, Entries.GetRawPtr(Index), nullptr, nullptr, PPF_None);
                        if (!Text.Contains(MontagePath))
                            continue;
                        bUses = true;
                        FString Tag;
                        TagField->ExportTextItem_InContainer(Tag, Entries.GetRawPtr(Index), nullptr, nullptr, PPF_None);
                        // The ability splits it the same way (Parse Into Array) before Get Components by Tag.
                        TArray<FString> Parts;
                        Tag.TrimQuotes().ParseIntoArray(Parts, TEXT(","));
                        for (const FString& Part : Parts)
                            if (!Part.TrimStartAndEnd().IsEmpty() && Part.TrimStartAndEnd() != TEXT("None"))
                                OutTags.Add(FName(*Part.TrimStartAndEnd()));
                    }
                }
            if (!bUses)
                continue;
            // The Blueprints holding the table, and their children (a child Blueprint references its parent).
            TArray<FName> Holders;
            Registry.GetReferencers(Table->GetOutermost()->GetFName(), Holders);
            for (int32 Index = 0; Index < Holders.Num(); ++Index)
            {
                bool bBlueprint = false;
                TArray<FAssetData> HolderAssets;
                Registry.GetAssetsByPackageName(Holders[Index], HolderAssets);
                for (const FAssetData& HolderAsset : HolderAssets)
                    bBlueprint |= HolderAsset.AssetClassPath == UBlueprint::StaticClass()->GetClassPathName();
                if (!bBlueprint || BlueprintPackages.Contains(Holders[Index]))
                    continue;
                BlueprintPackages.Add(Holders[Index]);
                Registry.GetReferencers(Holders[Index], Holders);
            }
        }
    }
    TArray<FName> Sorted = BlueprintPackages.Array();
    Sorted.Sort(FNameLexicalLess());
    for (const FName& Package : Sorted)
    {
        TArray<FAssetData> Assets;
        Registry.GetAssetsByPackageName(Package, Assets);
        for (const FAssetData& Asset : Assets)
            if (auto* Blueprint = Cast<UBlueprint>(Asset.GetAsset()))
                OutBlueprints.Add(Blueprint);
    }
}

/** The tagged shapes a Blueprint ends up with (own and inherited, with its overrides), attached to bones. */
TArray<FShape> ShapesOf(UBlueprint* Blueprint, const TSet<FName>& Tags)
{
    TArray<FShape> Shapes;
    auto* Generated = Cast<UBlueprintGeneratedClass>(Blueprint->GeneratedClass);
    if (!Generated)
        return Shapes;
    for (const UClass* Class = Generated; Class; Class = Class->GetSuperClass())
    {
        const auto* Owner = Cast<UBlueprint>(Class->ClassGeneratedBy);
        if (!Owner || !Owner->SimpleConstructionScript)
            continue;
        for (USCS_Node* Node : Owner->SimpleConstructionScript->GetAllNodes())
        {
            const auto* Shape = Node ? Cast<UShapeComponent>(Node->GetActualComponentTemplate(Generated)) : nullptr;
            if (!Shape || Node->AttachToName.IsNone() || !Shape->ComponentTags.ContainsByPredicate([&](const FName& T) { return Tags.Contains(T); }))
                continue;
            FShape& Out = Shapes.AddDefaulted_GetRef();
            Out.Bone = Node->AttachToName;
            Out.Relative = Shape->GetRelativeTransform();
            Out.bAbsoluteScale = Shape->IsUsingAbsoluteScale();
            if (const auto* Sphere = Cast<USphereComponent>(Shape))
                Out.Size = FVector(Sphere->GetUnscaledSphereRadius());
            else if (const auto* Capsule = Cast<UCapsuleComponent>(Shape))
                Out.Type = FShape::Capsule, Out.Size = FVector(Capsule->GetUnscaledCapsuleRadius(), Capsule->GetUnscaledCapsuleHalfHeight(), 0.f);
            else if (const auto* Box = Cast<UBoxComponent>(Shape))
                Out.Type = FShape::Box, Out.Size = Box->GetUnscaledBoxExtent();
            else
                Shapes.Pop();
        }
    }
    return Shapes;
}

FMontageHitboxes Build(const UAnimMontage* Montage)
{
    FMontageHitboxes Result;
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
        if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().StartsWith(TEXT("Notify_Damage")))
            Result.DamageWindows.Emplace(Event.GetTriggerTime(), Event.GetEndTriggerTime());
    if (Result.DamageWindows.IsEmpty())
        return Result;
    TSet<FName> Tags;
    TArray<UBlueprint*> Blueprints;
    FindUsers(Montage, Tags, Blueprints);
    for (UBlueprint* Blueprint : Blueprints)
        if (!Blueprint->GetName().Contains(TEXT("BackUp"), ESearchCase::IgnoreCase))
            if (Result.Shapes = ShapesOf(Blueprint, Tags); !Result.Shapes.IsEmpty())
            {
                UE_LOG(LogTemp, Verbose, TEXT("[VTGMontageHitbox] %s: %d shapes from %s"), *Montage->GetName(), Result.Shapes.Num(), *Blueprint->GetName());
                break;
            }
    return Result;
}

class FPreview : public FTickableEditorObject
{
public:
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(FVTGMontageHitboxPreview, STATGROUP_Tickables); }
    virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Always; }

    virtual void Tick(float DeltaTime) override
    {
        TSet<ULineBatchComponent*> Used;
        if (UVTGHitboxDebug::IsHitboxKindVisible(EVTGHitboxKind::EnemyAttack))
            for (TObjectIterator<UDebugSkelMeshComponent> It; It; ++It)
            {
                UDebugSkelMeshComponent* Mesh = *It;
                UWorld* World = Mesh->GetWorld();
                UAnimPreviewInstance* Preview = Mesh->PreviewInstance;
                auto* Montage = Preview ? Cast<UAnimMontage>(Preview->GetCurrentAsset()) : nullptr;
                if (!Montage || !World || World->WorldType != EWorldType::EditorPreview || !Mesh->IsRegistered())
                    continue;
                // Looked up again every few seconds, so a changed tag, table or hitbox shows without reopening.
                FCached& Entry = Cache.FindOrAdd(Montage);
                if (FPlatformTime::Seconds() > Entry.BuiltAt + 3.0)
                {
                    Entry.Hitboxes = Build(Montage);
                    Entry.BuiltAt = FPlatformTime::Seconds();
                    if (Entry.Hitboxes.Shapes.Num() != Entry.Logged)
                        UE_LOG(LogTemp, Display, TEXT("[VTGMontageHitbox] %s"), *Describe(Montage));
                    Entry.Logged = Entry.Hitboxes.Shapes.Num();
                }
                Entry.Hitboxes.DamageWindows.Reset();
                for (const FAnimNotifyEvent& Event : Montage->Notifies) // live, so dragging a window shows at once
                    if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().StartsWith(TEXT("Notify_Damage")))
                        Entry.Hitboxes.DamageWindows.Emplace(Event.GetTriggerTime(), Event.GetEndTriggerTime());
                if (Entry.Hitboxes.Shapes.IsEmpty())
                    continue;
                ULineBatchComponent* Lines = BatcherFor(World);
                if (!Lines)
                    continue;
                if (!Used.Contains(Lines))
                    Lines->Flush();
                Used.Add(Lines);
                const float Time = Preview->GetCurrentTime();
                const bool bActive = Entry.Hitboxes.DamageWindows.ContainsByPredicate(
                    [Time](const TPair<float, float>& W) { return Time >= W.Key && Time <= W.Value; });
                Draw(*Lines, *Mesh, Entry.Hitboxes.Shapes, bActive);
            }
        // Whatever we drew last frame and nothing drew this frame (tab closed, switched off, other asset): clear.
        for (auto It = Batchers.CreateIterator(); It; ++It)
        {
            ULineBatchComponent* Lines = It->Value.Get();
            if (!It->Key.IsValid() || !Lines)
                It.RemoveCurrent();
            else if (!Used.Contains(Lines))
                Lines->Flush();
        }
    }

private:
    struct FCached
    {
        FMontageHitboxes Hitboxes;
        double BuiltAt = -1e9;
        int32 Logged = -1;
    };
    TMap<TWeakObjectPtr<const UAnimMontage>, FCached> Cache;
    TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ULineBatchComponent>> Batchers;

    /** Our own batcher in that preview world: lines that stay until we flush them, so tick order does not matter. */
    ULineBatchComponent* BatcherFor(UWorld* World)
    {
        if (ULineBatchComponent* Existing = Batchers.FindRef(World).Get())
            return Existing;
        auto* Lines = NewObject<ULineBatchComponent>(World, NAME_None, RF_Transient);
        Lines->bCalculateAccurateBounds = false;
        Lines->RegisterComponentWithWorld(World);
        Batchers.Add(World, Lines);
        return Lines;
    }

    static void Draw(ULineBatchComponent& Lines, const UDebugSkelMeshComponent& Mesh, const TArray<FShape>& Shapes, bool bActive)
    {
        const FLinearColor Colour = UVTGHitboxDebug::HitboxKindColour(EVTGHitboxKind::EnemyAttack, bActive);
        const float Thickness = bActive ? 1.5f : .5f;
        for (const FShape& Shape : Shapes)
        {
            if (Mesh.GetBoneIndex(Shape.Bone) == INDEX_NONE)
                continue;
            FTransform World = Shape.Relative * Mesh.GetSocketTransform(Shape.Bone);
            if (Shape.bAbsoluteScale)
                World.SetScale3D(Shape.Relative.GetScale3D());
            const FVector Scale = World.GetScale3D().GetAbs();
            switch (Shape.Type)
            {
            case FShape::Sphere:
                Lines.DrawSphere(World.GetLocation(), Shape.Size.X * Scale.GetMax(), 16, Colour, 0.f, SDPG_World, Thickness);
                break;
            case FShape::Capsule:
                Lines.DrawCapsule(World.GetLocation(), Shape.Size.Y * Scale.Z, Shape.Size.X * FMath::Min(Scale.X, Scale.Y), World.GetRotation(),
                                  Colour, 0.f, SDPG_World, Thickness);
                break;
            case FShape::Box:
                Lines.DrawBox(World.GetLocation(), Shape.Size * Scale, World.GetRotation(), Colour, 0.f, SDPG_World, Thickness);
                break;
            }
        }
    }
};

TUniquePtr<FPreview> Instance;
} // namespace

FString Describe(const UAnimMontage* Montage)
{
    const FMontageHitboxes Found = Build(Montage);
    FString Line = FString::Printf(TEXT("%s: %d damage window(s), %d hitbox(es)"), *Montage->GetName(), Found.DamageWindows.Num(), Found.Shapes.Num());
    for (const FShape& Shape : Found.Shapes)
        Line += FString::Printf(TEXT(" [%s %s size %s%s]"), Shape.Type == FShape::Sphere ? TEXT("sphere") : Shape.Type == FShape::Capsule ? TEXT("capsule") : TEXT("box"),
                                *Shape.Bone.ToString(), *Shape.Size.ToCompactString(), Shape.bAbsoluteScale ? TEXT(" absolute scale") : TEXT(""));
    return Line;
}

void Startup()
{
    if (!IsRunningCommandlet())
        Instance = MakeUnique<FPreview>();
}

void Shutdown()
{
    Instance.Reset();
}
} // namespace VTGMontageHitboxPreview
