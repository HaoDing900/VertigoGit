#include "VTGWeaponDissolveCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Animation/AnimBlueprint.h"
#include "Combat/VTGCombatComponent.h"
#include "Combat/VTGCombatStatics.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Combat/VTGComboTree.h"
#include "Combat/VTGWeaponDissolve.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "MaterialDomain.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionTextureSampleParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace VTGWeaponDissolve
{
const TCHAR* MaterialPath = TEXT("/Game/VFX/M_Weapon_Dissolve1");
const TCHAR* PlayerPath = TEXT("/Game/ThirdPerson/Blueprints/BP_Player_Sa");
const TCHAR* HammerMaterial = TEXT("/Game/Weapon/Hammer/M_Hammer_Orange");
const TCHAR* ComponentName = TEXT("WeaponDissolve");

/**
 * The master every weapon's material instance derives from. The dissolve material's surface samplers
 * are copied from it - the same default texture and, above all, the same sampler type.
 *
 * Sampler type is not cosmetic: a sampler declared LinearColor whose texture is an sRGB one fails to
 * TRANSLATE, and a material that fails to translate is drawn as flat engine grey with every parameter
 * on it dead. That is exactly what "the hammer went grey and never dissolved" looks like. Guessing the
 * types from a hand-written table is what produced it; taking them from the master cannot be wrong,
 * because the textures that will arrive at runtime are that master's instances' textures.
 */
const TCHAR* WeaponMaster = TEXT("/Game/EnvArt/EnvMaterial/M_000ObjectMaterial");

/**
 * The surface parameters, named exactly as the weapons' own material instances name them. This list
 * IS the contract: copying a weapon's instance into the dissolve material carries over every value
 * whose name appears here and silently drops the rest, so a weapon whose material uses other names
 * dissolves as bare default surface. The tests check the hammer's names against this list.
 */
struct FSurface
{
    const TCHAR* Parameter;
    const TCHAR* Default; // only used for a parameter the weapons' master does not have
    EMaterialProperty Property;
    const TCHAR* Output; // "" = the RGB output, "R" = the red channel
};
const FSurface Surfaces[] = {
    {TEXT("BaseColor"), TEXT("/Game/Resource/0PureWhite"), MP_BaseColor, TEXT("")},
    {TEXT("Nrm"), TEXT("/Engine/EngineMaterials/0PureFlatNormal"), MP_Normal, TEXT("")},
    {TEXT("Metallic"), TEXT("/Game/Resource/0PureBlack"), MP_Metallic, TEXT("R")},
    {TEXT("Roughness"), TEXT("/Game/Resource/PureGrey"), MP_Roughness, TEXT("R")},
};

/** The same-named texture parameter on another material, so the dissolve can copy its setup. */
UMaterialExpressionTextureSampleParameter* FindSampler(UMaterial* Material, FName Parameter)
{
    if (Material)
        for (UMaterialExpression* Expression : Material->GetExpressions())
            if (auto* Sampler = Cast<UMaterialExpressionTextureSampleParameter>(Expression))
                if (Sampler->ParameterName == Parameter)
                    return Sampler;
    return nullptr;
}

/**
 * Every way this material can be silently dead, in one list. Empty means it renders.
 *
 * A translation failure is not reported anywhere a person would look - the asset saves, the commandlet
 * says it wrote it, and the weapon just turns grey in the game. So the check belongs here and in the
 * tests, where it fails loudly instead.
 */
TArray<FString> Trouble(UMaterial* Material)
{
    TArray<FString> Problems;
    if (!Material)
        return {TEXT("there is no material at all")};
    for (UMaterialExpression* Expression : Material->GetExpressions())
    {
        auto* Sampler = Cast<UMaterialExpressionTextureSampleParameter>(Expression);
        if (!Sampler)
            continue;
        if (!Sampler->Texture)
        {
            Problems.Add(FString::Printf(TEXT("'%s' has no texture"), *Sampler->ParameterName.ToString()));
            continue;
        }
        const EMaterialSamplerType Needed = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Sampler->Texture);
        if (Sampler->SamplerType != Needed)
            Problems.Add(FString::Printf(TEXT("'%s' samples %s as type %d, but that texture needs type %d"),
                                         *Sampler->ParameterName.ToString(), *Sampler->Texture->GetName(),
                                         int32(Sampler->SamplerType), int32(Needed)));
    }
    if (const FMaterialResource* Resource = Material->GetMaterialResource(ERHIFeatureLevel::SM5))
        for (const FString& Error : Resource->GetCompileErrors())
            Problems.Add(FString::Printf(TEXT("shader: %s"), *Error));
    return Problems;
}

/** The noise the burn eats along. A project copy, not the plugin's, so a cook never has to reach out. */
const TCHAR* NoisePath = TEXT("/Game/MSPresets/MSTextures/noise_mask");

/**
 * The burn itself, in one node so the whole shape of it is readable in one place.
 *
 * The threshold sweeps from just below the noise's darkest value to just above its brightest, so
 * Dissolve = 0 really is "every texel survives" and Dissolve = 1 really is "none does" - that is what
 * lets the dissolve instance stay on the weapon for good instead of being swapped in for the effect.
 * Edge falls to zero the moment M passes EdgeWidth, so a solid weapon glows nowhere at all.
 */
const TCHAR* BurnCode = TEXT(R"(
float W = max(EdgeWidth, 1e-4);
float T = lerp(-W, 1.0 + W, Dissolve);
float M = Noise - T;
float Edge = saturate(1.0 - M / W) * step(0.0, M);
return float4(EdgeColor * (EdgeBrightness * Edge), saturate(M * 100.0));
)");

struct FScalar
{
    const TCHAR* Parameter;
    float Default;
    const TCHAR* Pin;
};
const FScalar Scalars[] = {
    // 0 = the ordinary, solid weapon. The component drives this one and nothing else.
    {TEXT("Dissolve"), 0.f, TEXT("Dissolve")},
    {TEXT("EdgeWidth"), .09f, TEXT("EdgeWidth")},
    {TEXT("EdgeBrightness"), 14.f, TEXT("EdgeBrightness")},
};
const FLinearColor EdgeDefault(1.f, .42f, .08f);
constexpr float NoiseTilingDefault = 3.f;

FString Report;
void Say(const FString& Line)
{
    Report += Line + TEXT("\n");
    UE_LOG(LogTemp, Display, TEXT("DISSOLVE %s"), *Line);
}

template <class T> T* Load(const TCHAR* Path)
{
    return LoadObject<T>(nullptr, Path);
}

/** One copy of whatever was there before this pass first touched it, never overwritten afterwards. */
void Backup(UObject* Object)
{
    const FString From = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),
                                                                FPackageName::GetAssetPackageExtension());
    const FString To = FPaths::ProjectDir() / TEXT("Scripts/WeaponDissolve/Backup") / (Object->GetName() + TEXT(".uasset"));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
    if (IFileManager::Get().FileExists(*From) && !IFileManager::Get().FileExists(*To))
    {
        IFileManager::Get().Copy(*To, *From);
        Say(FString::Printf(TEXT("backed up %s"), *Object->GetName()));
    }
}

bool Save(UObject* Object)
{
    UPackage* Package = Object->GetOutermost();
    Package->FullyLoad();
    ResetLoaders(Package);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    return UPackage::SavePackage(
        Package, nullptr, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()),
        Args);
}

template <class T> T* Expression(UMaterial* Material, int32 X, int32 Y)
{
    return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
}

UMaterialExpressionComponentMask* Mask(UMaterial* Material, UMaterialExpression* Source, bool bAlphaOnly, int32 X, int32 Y)
{
    auto* Node = Expression<UMaterialExpressionComponentMask>(Material, X, Y);
    Node->R = Node->G = Node->B = !bAlphaOnly;
    Node->A = bAlphaOnly;
    Node->Input.Connect(0, Source);
    return Node;
}

UMaterial* BuildMaterial()
{
    UMaterial* Material = Load<UMaterial>(MaterialPath);
    if (Material)
        Backup(Material);
    else
    {
        Material = NewObject<UMaterial>(CreatePackage(MaterialPath), *FPaths::GetBaseFilename(MaterialPath),
                                        RF_Public | RF_Standalone);
        FAssetRegistryModule::AssetCreated(Material);
    }
    UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
    Material->MaterialDomain = MD_Surface;
    Material->BlendMode = BLEND_Masked;
    // Set by hand rather than left to the editor's "first time it is used" fixup: nothing opens this
    // material in an editor before a cook, and a missing usage flag is a black weapon in the build.
    Material->bUsedWithStaticLighting = true;
    Material->bUsedWithSkeletalMesh = true;

    UMaterial* Master = Load<UMaterial>(WeaponMaster);
    int32 Y = -520;
    for (const FSurface& Surface : Surfaces)
    {
        auto* Texture = Expression<UMaterialExpressionTextureSampleParameter2D>(Material, -900, Y);
        Texture->ParameterName = Surface.Parameter;
        // The weapons' master supplies the default texture, so this material starts from the same
        // surface they do. It does NOT supply the sampler type: the master declares 0PureBlack, an
        // sRGB texture, as linear, and gets away with it only because a static switch keeps that
        // branch from ever being compiled. Here it would be compiled, and the material would die. The
        // texture itself is the only thing that can answer this, so let the engine read it.
        const UMaterialExpressionTextureSampleParameter* Theirs = FindSampler(Master, Surface.Parameter);
        Texture->Texture = Theirs && Theirs->Texture ? Theirs->Texture : Load<UTexture2D>(Surface.Default);
        Texture->AutoSetSampleType();
        if (!Theirs)
            Say(FString::Printf(TEXT("  %s is not on %s - using the fallback texture"), Surface.Parameter,
                                *FPaths::GetBaseFilename(WeaponMaster)));
        Texture->Group = TEXT("1 - Surface");
        UMaterialEditingLibrary::ConnectMaterialProperty(Texture, Surface.Output, Surface.Property);
        Y += 220;
    }

    auto* Tiling = Expression<UMaterialExpressionScalarParameter>(Material, -1500, Y);
    Tiling->ParameterName = TEXT("NoiseTiling");
    Tiling->DefaultValue = NoiseTilingDefault;
    Tiling->Group = TEXT("2 - Dissolve");
    auto* Coordinate = Expression<UMaterialExpressionTextureCoordinate>(Material, -1500, Y + 80);
    auto* Scaled = Expression<UMaterialExpressionMultiply>(Material, -1240, Y + 40);
    Scaled->A.Connect(0, Coordinate);
    Scaled->B.Connect(0, Tiling);
    auto* Noise = Expression<UMaterialExpressionTextureSampleParameter2D>(Material, -900, Y + 40);
    Noise->ParameterName = TEXT("DissolveNoise");
    Noise->Texture = Load<UTexture2D>(NoisePath);
    Noise->AutoSetSampleType(); // whatever this texture actually is - a wrong guess here kills the material
    Noise->Group = TEXT("2 - Dissolve");
    Noise->Coordinates.Connect(0, Scaled);

    TArray<TPair<FName, UMaterialExpression*>> Pins;
    Pins.Emplace(TEXT("Noise"), Noise); // its red channel: the Custom node takes output 1 below
    Y += 180;
    int32 Priority = 0;
    for (const FScalar& Scalar : Scalars)
    {
        auto* Parameter = Expression<UMaterialExpressionScalarParameter>(Material, -900, Y);
        Parameter->ParameterName = Scalar.Parameter;
        Parameter->DefaultValue = Scalar.Default;
        Parameter->Group = TEXT("2 - Dissolve");
        Parameter->SortPriority = Priority++;
        Pins.Emplace(Scalar.Pin, Parameter);
        Y += 80;
    }
    auto* Colour = Expression<UMaterialExpressionVectorParameter>(Material, -1240, Y);
    Colour->ParameterName = TEXT("EdgeColor");
    Colour->DefaultValue = EdgeDefault;
    Colour->Group = TEXT("2 - Dissolve");
    Colour->SortPriority = Priority;
    Pins.Emplace(TEXT("EdgeColor"), Mask(Material, Colour, false, -900, Y));

    auto* Burn = Expression<UMaterialExpressionCustom>(Material, -520, -200);
    Burn->Description = TEXT("Weapon Dissolve");
    Burn->OutputType = CMOT_Float4;
    Burn->Code = BurnCode;
    Burn->Inputs.Empty();
    for (const TPair<FName, UMaterialExpression*>& Pin : Pins)
    {
        FCustomInput& In = Burn->Inputs.AddDefaulted_GetRef();
        In.InputName = Pin.Key;
        // The noise is a texture sample, so take its red channel (output 1); everything else is output 0.
        In.Input.Connect(Pin.Key == FName(TEXT("Noise")) ? 1 : 0, Pin.Value);
    }
    UMaterialEditingLibrary::ConnectMaterialProperty(Mask(Material, Burn, false, -220, -240), TEXT(""), MP_EmissiveColor);
    UMaterialEditingLibrary::ConnectMaterialProperty(Mask(Material, Burn, true, -220, -120), TEXT(""), MP_OpacityMask);

    UMaterialEditingLibrary::RecompileMaterial(Material);
    // Parameter lookups - ours, a material instance's, the editor's - read the material's cached
    // expression data, not its expressions, and the recompile leaves that cache holding whatever the
    // package loaded with. Rebuild it here or every default this pass writes reaches disk a run late.
    Material->UpdateCachedExpressionData();
    Say(FString::Printf(TEXT("material %s: masked, %d surface + %d dissolve parameters"), *Material->GetName(),
                        UE_ARRAY_COUNT(Surfaces), UE_ARRAY_COUNT(Scalars) + 2));
    for (const FString& Problem : Trouble(Material))
        UE_LOG(LogTemp, Error, TEXT("DISSOLVE   BROKEN: %s"), *Problem);
    return Save(Material) ? Material : nullptr;
}

/** Put the component on the player and point it at the material. Values already tuned are left alone. */
bool WirePlayer(UMaterial* Material)
{
    UBlueprint* Blueprint = Load<UBlueprint>(PlayerPath);
    if (!Blueprint || !Material)
        return false;
    UVTGWeaponDissolveComponent* Component = nullptr;
    for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
        if (Node->GetVariableName() == FName(ComponentName))
            Component = Cast<UVTGWeaponDissolveComponent>(Node->ComponentTemplate);
    if (!Component)
    {
        Backup(Blueprint);
        USCS_Node* Node = Blueprint->SimpleConstructionScript->CreateNode(UVTGWeaponDissolveComponent::StaticClass(),
                                                                         FName(ComponentName));
        Blueprint->SimpleConstructionScript->AddNode(Node);
        Component = CastChecked<UVTGWeaponDissolveComponent>(Node->ComponentTemplate);
        Say(TEXT("added the dissolve component to the player"));
    }
    if (Component->DissolveMaterial == Material)
    {
        Say(TEXT("player already wired - timings left as they are"));
        return true;
    }
    Component->DissolveMaterial = Material;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Log);
    if (Log.NumErrors != 0)
        return false;
    Say(TEXT("player wired to the dissolve material"));
    return Save(Blueprint);
}

// =================================================================================================
//  Her pose
// =================================================================================================

const TCHAR* AnimPath = TEXT("/Game/Characters/Sa/ABP_Sa");
const TCHAR* PoseVariable = TEXT("WeaponInHand");
const FString PoseMarker(TEXT("VTG weapon pose follows the hand, not the inventory"));

UEdGraph* GraphNamed(const TArray<TObjectPtr<UEdGraph>>& Graphs, const TCHAR* Name)
{
    for (UEdGraph* Graph : Graphs)
        if (Graph && Graph->GetName() == Name)
            return Graph;
    return nullptr;
}

UEdGraphNode* NodeNamed(UEdGraph* Graph, const TCHAR* Name)
{
    for (UEdGraphNode* Node : Graph->Nodes)
        if (Node->GetName() == Name)
            return Node;
    return nullptr;
}

bool Wired(const UEdGraph* Graph)
{
    for (const UEdGraphNode* Node : Graph->Nodes)
        if (Node->NodeComment.Contains(PoseMarker))
            return true;
    return false;
}

void Join(UEdGraphPin* From, UEdGraphPin* To)
{
    check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To));
}

/** The one output a variable get has. Asked by shape, so the variable's name is not a dependency. */
UEdGraphPin* OnlyOutput(UEdGraphNode* Node)
{
    UEdGraphPin* Found = nullptr;
    for (UEdGraphPin* P : Node->Pins)
        if (P->Direction == EGPD_Output && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec)
        {
            check(!Found);
            Found = P;
        }
    check(Found);
    return Found;
}

template <class T> T* AddNode(UEdGraph* Graph, int32 X, int32 Y)
{
    T* Node = NewObject<T>(Graph);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->NodePosX = X;
    Node->NodePosY = Y;
    return Node;
}

UK2Node_CallFunction* CallNode(UEdGraph* Graph, UClass* Owner, const TCHAR* Function, int32 X, int32 Y)
{
    UFunction* Target = Owner->FindFunctionByName(Function);
    check(Target);
    UK2Node_CallFunction* Node = AddNode<UK2Node_CallFunction>(Graph, X, Y);
    Node->SetFromFunction(Target);
    Node->AllocateDefaultPins();
    return Node;
}

void Compile(UBlueprint* Blueprint)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave, &Log);
    checkf(Log.NumErrors == 0, TEXT("%s failed to compile"), *Blueprint->GetName());
}

/**
 * Hang the hammer stance on "it is in her hand", not on "she owns one".
 *
 * ABP_Sa chose the weapon pose from  Is Aiming OR (EquippedMeleeWeapon == hammer AND no gun in hand),
 * and that second term never asked whether there was a fight on. So from the moment a story pickup
 * set CurrentMeleeWeapon, Sa stood in the hammer stance holding nothing - peace had already burnt the
 * hammer off her hand - and stayed that way until the first fight. One AND closes it.
 *
 * The AND reads UVTGCombatStatics::IsMeleeWeaponInHand rather than a combat flag on purpose: the
 * stance then cannot outlive the hammer by so much as a frame, whatever reason takes it away next.
 */
bool WirePose(bool bApply)
{
    UBlueprint* Blueprint = Load<UBlueprint>(AnimPath);
    if (!Blueprint)
    {
        Say(TEXT("pose: no ABP_Sa"));
        return false;
    }
    UEdGraph* Anim = GraphNamed(Blueprint->FunctionGraphs, TEXT("AnimGraph"));
    UEdGraph* Events = GraphNamed(Blueprint->UbergraphPages, TEXT("EventGraph"));
    if (!Anim || !Events)
    {
        Say(TEXT("pose: ABP_Sa has no AnimGraph / EventGraph"));
        return false;
    }
    if (Wired(Anim))
    {
        Say(TEXT("pose: already follows the hand"));
        return true;
    }
    if (!bApply)
    {
        Say(TEXT("pose: BROKEN: the hammer stance still comes from owning a hammer, not holding one"));
        return false;
    }

    // The stance is read from the AnimGraph, which can call nothing impure, so the answer is carried
    // across on a variable of the Anim Blueprint's own - set beside the other flags it copies.
    if (!FindFProperty<FBoolProperty>(Blueprint->SkeletonGeneratedClass, PoseVariable))
    {
        FEdGraphPinType Type;
        Type.PinCategory = UEdGraphSchema_K2::PC_Boolean;
        check(FBlueprintEditorUtils::AddMemberVariable(Blueprint, PoseVariable, Type));
        FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(Blueprint, PoseVariable, true);
        Compile(Blueprint);
    }
    FBoolProperty* Property = FindFProperty<FBoolProperty>(Blueprint->SkeletonGeneratedClass, PoseVariable);
    check(Property);

    Backup(Blueprint);

    // ---- set it where the update event already copies the player's flags ------------------------
    auto* Sequence = Cast<UK2Node_ExecutionSequence>(NodeNamed(Events, TEXT("K2Node_ExecutionSequence_0")));
    UEdGraphNode* Player = NodeNamed(Events, TEXT("K2Node_VariableGet_24"));
    checkf(Sequence && Player, TEXT("ABP_Sa's update event is not shaped the way this expects"));
    const int32 Before = Sequence->Pins.Num();
    Sequence->AddInputPin();
    UEdGraphPin* Step = nullptr;
    for (UEdGraphPin* P : Sequence->Pins)
        if (P->Direction == EGPD_Output && P->LinkedTo.IsEmpty())
        {
            check(!Step);
            Step = P;
        }
    checkf(Step && Sequence->Pins.Num() == Before + 1, TEXT("could not add a step to the update event"));

    auto* Set = AddNode<UK2Node_VariableSet>(Events, Sequence->NodePosX + 700, Sequence->NodePosY + 1400);
    Set->SetFromProperty(Property, true, Blueprint->SkeletonGeneratedClass);
    Set->AllocateDefaultPins();
    Set->NodeComment = PoseMarker;
    auto* Ask = CallNode(Events, UVTGCombatStatics::StaticClass(), TEXT("IsMeleeWeaponInHand"),
                         Sequence->NodePosX + 380, Sequence->NodePosY + 1480);
    Ask->NodeComment = PoseMarker;
    Join(OnlyOutput(Player), Ask->FindPinChecked(TEXT("Actor")));
    Join(Ask->FindPinChecked(TEXT("ReturnValue")), Set->FindPinChecked(PoseVariable));
    Join(Step, Set->FindPinChecked(UEdGraphSchema_K2::PN_Execute));

    // ---- and AND it into the stance's condition --------------------------------------------------
    auto* Or = Cast<UK2Node_CallFunction>(NodeNamed(Anim, TEXT("K2Node_CallFunction_7")));
    checkf(Or && Or->FunctionReference.GetMemberName() == TEXT("BooleanOR"),
           TEXT("ABP_Sa's pose condition is not the OR this expects"));
    UEdGraphPin* Owns = Or->FindPinChecked(TEXT("B"));
    checkf(Owns->LinkedTo.Num() == 1, TEXT("the pose condition's weapon term is not wired as expected"));
    UEdGraphPin* Previous = Owns->LinkedTo[0];
    Owns->BreakAllPinLinks();
    auto* Gate = CallNode(Anim, UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"), Or->NodePosX - 230,
                          Or->NodePosY + 200);
    Join(Previous, Gate->FindPinChecked(TEXT("A")));
    auto* InHand = AddNode<UK2Node_VariableGet>(Anim, Or->NodePosX - 470, Or->NodePosY + 260);
    InHand->SetFromProperty(Property, true, Blueprint->SkeletonGeneratedClass);
    InHand->AllocateDefaultPins();
    InHand->NodeComment = PoseMarker;
    Join(OnlyOutput(InHand), Gate->FindPinChecked(TEXT("B")));
    Join(Gate->FindPinChecked(TEXT("ReturnValue")), Owns);
    Gate->NodeComment = PoseMarker + TEXT(": owning a hammer is not holding one - out of a fight it is on her back");

    Compile(Blueprint);
    if (!Save(Blueprint))
    {
        Say(TEXT("pose: could not save ABP_Sa"));
        return false;
    }
    Say(TEXT("pose: the hammer stance now follows her hand"));
    return true;
}

void Inspect()
{
    UMaterial* Material = Load<UMaterial>(MaterialPath);
    if (!Material)
    {
        Say(TEXT("no dissolve material on disk"));
        return;
    }
    Say(FString::Printf(TEXT("%s %s"), *Material->GetName(),
                        Material->BlendMode == BLEND_Masked ? TEXT("masked") : TEXT("NOT MASKED - it cannot dissolve")));
    for (const FScalar& Scalar : Scalars)
    {
        float Value = -1.f;
        Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Scalar.Parameter), Value);
        Say(FString::Printf(TEXT("  %s = %.2f"), Scalar.Parameter, Value));
    }
    for (const FSurface& Surface : Surfaces)
    {
        UTexture* Texture = nullptr;
        Material->GetTextureParameterValue(FHashedMaterialParameterInfo(Surface.Parameter), Texture);
        const UMaterialExpressionTextureSampleParameter* Mine = FindSampler(Material, Surface.Parameter);
        const UMaterialExpressionTextureSampleParameter* Theirs = FindSampler(Load<UMaterial>(WeaponMaster), Surface.Parameter);
        Say(FString::Printf(TEXT("  %s = %s (sampler type %d, the weapons' master uses %s)"), Surface.Parameter,
                            Texture ? *Texture->GetName() : TEXT("(none)"), Mine ? int32(Mine->SamplerType) : -1,
                            Theirs ? *FString::FromInt(int32(Theirs->SamplerType)) : TEXT("no such parameter")));
    }
    const TArray<FString> Problems = Trouble(Material);
    for (const FString& Problem : Problems)
        Say(FString::Printf(TEXT("  BROKEN: %s"), *Problem));
    if (Problems.IsEmpty())
        Say(TEXT("  nothing wrong with it - it renders"));
    if (UBlueprint* Anim = Load<UBlueprint>(AnimPath))
        Say(GraphNamed(Anim->FunctionGraphs, TEXT("AnimGraph")) && Wired(GraphNamed(Anim->FunctionGraphs, TEXT("AnimGraph")))
                ? TEXT("pose: the hammer stance follows her hand")
                : TEXT("pose: BROKEN: the hammer stance still comes from owning a hammer"));
    if (UBlueprint* Blueprint = Load<UBlueprint>(PlayerPath))
        for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
            if (auto* Component = Cast<UVTGWeaponDissolveComponent>(Node->ComponentTemplate))
                Say(FString::Printf(TEXT("player component %s: material=%s hide=%.2fs show=%.2fs mesh=%s"),
                                    *Node->GetVariableName().ToString(),
                                    Component->DissolveMaterial ? *Component->DissolveMaterial->GetName() : TEXT("(none)"),
                                    Component->HideSeconds, Component->ShowSeconds, *Component->WeaponMeshComponent.ToString()));
}

// =================================================================================================
//  Her back - the numbers BackTransform is worked out from
// =================================================================================================

/** Print, in her mesh's component space (ref pose), everything needed to place the hammer on her back. */
void InspectBack()
{
    UBlueprint* Blueprint = Load<UBlueprint>(PlayerPath);
    const ACharacter* Character = Blueprint && Blueprint->GeneratedClass ? Cast<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
    const USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
    const USkeletalMesh* Mesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
    if (!Mesh)
    {
        Say(TEXT("BACK no body mesh"));
        return;
    }
    Say(FString::Printf(TEXT("BACK body %s relative %s"), *Mesh->GetName(), *Body->GetRelativeTransform().ToString()));
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    auto ComponentSpace = [&Ref](int32 Index)
    {
        FTransform T = FTransform::Identity;
        for (; Index != INDEX_NONE; Index = Ref.GetParentIndex(Index))
            T = T * Ref.GetRefBonePose()[Index];
        return T;
    };
    for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
    {
        const FString Name = Ref.GetBoneName(Index).ToString();
        if (!(Name.Contains(TEXT("spine")) || Name.Contains(TEXT("clavicle")) || Name.Contains(TEXT("pelvis")) ||
              Name.Contains(TEXT("thigh")) || Name.Contains(TEXT("neck")) || Name.Contains(TEXT("upperarm")) || Name.Contains(TEXT("head"))))
            continue;
        const FTransform T = ComponentSpace(Index);
        Say(FString::Printf(TEXT("BACK bone %s loc %s rot %s X %s Y %s Z %s"), *Name, *T.GetLocation().ToString(),
                            *T.Rotator().ToString(), *T.GetUnitAxis(EAxis::X).ToString(), *T.GetUnitAxis(EAxis::Y).ToString(),
                            *T.GetUnitAxis(EAxis::Z).ToString()));
    }
    // The sketch (2026-12-07): slung diagonally across her back, head low on her right by the hip, the
    // handle running up and out past her left shoulder. Her mesh's space: +Y is her front, +X her LEFT,
    // +Z up. The hammer's own space: +Z is the handle towards the head, the head is wide along X and
    // thin along Y. HeadAt is where the Head socket goes; Up is the handle's direction from there.
    // Seen from her side the handle leans forward over her shoulder and the head sits further back
    // (second pass, 2026-12-07: halfway between the first numbers and the sketch, ~8 degrees more).
    const FVector HeadAt(-16.f, -26.f, 85.f);
    const FVector Up = FVector(0.5f, 0.12f, 0.866f).GetSafeNormal();
    const float HeadOnHandle = 80.74f; // the hammer's Head socket, along its Z
    const int32 Spine = Ref.FindBoneIndex(TEXT("spine_03_x"));
    if (Spine != INDEX_NONE)
    {
        // Flat against her back: the hammer's thin Y axis points out of her back (-Y).
        const FMatrix Axes = FRotationMatrix::MakeFromZY(-Up, FVector(0.f, -1.f, 0.f));
        const FTransform Hammer(Axes.ToQuat(), HeadAt + Up * HeadOnHandle);
        const FTransform Relative = Hammer.GetRelativeTransform(ComponentSpace(Spine));
        Say(FString::Printf(TEXT("BACK sketch -> BackTransform loc %s rot %s (pommel at %s)"),
                            *Relative.GetLocation().ToString(), *Relative.Rotator().ToString(),
                            *(HeadAt + Up * (HeadOnHandle + 37.7f)).ToString()));
    }
    for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
    {
        if (auto* Dissolve = Cast<UVTGWeaponDissolveComponent>(Node->ComponentTemplate))
            Say(FString::Printf(TEXT("BACK component bone=%s transform=%s"), *Dissolve->BackBone.ToString(), *Dissolve->BackTransform.ToString()));
        if (Node->GetVariableName() == TEXT("MeleeWeapon"))
            if (auto* Weapon = Cast<UStaticMeshComponent>(Node->ComponentTemplate))
            {
                const UStaticMesh* Hammer = Weapon->GetStaticMesh();
                const FBox Box = Hammer ? Hammer->GetBoundingBox() : FBox(ForceInit);
                Say(FString::Printf(TEXT("BACK weapon %s socket=%s parent=%s relative=%s box min=%s max=%s"),
                                    Hammer ? *Hammer->GetName() : TEXT("(none)"), *Node->AttachToName.ToString(),
                                    *Node->ParentComponentOrVariableName.ToString(), *Weapon->GetRelativeTransform().ToString(),
                                    *Box.Min.ToString(), *Box.Max.ToString()));
            }
    }
    // The meshes the hand gets at runtime (the template's MeleeWeapon is empty): WeaponDataMap's values.
    if (auto* Map = FindFProperty<FMapProperty>(Blueprint->GeneratedClass, TEXT("WeaponDataMap")))
    {
        FScriptMapHelper Helper(Map, Map->ContainerPtrToValuePtr<void>(Blueprint->GeneratedClass->GetDefaultObject()));
        auto* Value = CastField<FStructProperty>(Map->ValueProp);
        for (int32 I = 0; Value && I < Helper.GetMaxIndex(); ++I)
            if (Helper.IsValidIndex(I))
                for (TFieldIterator<FObjectProperty> It(Value->Struct); It; ++It)
                    if (auto* Hammer = Cast<UStaticMesh>(It->GetObjectPropertyValue_InContainer(Helper.GetValuePtr(I))))
                    {
                        const FBox Box = Hammer->GetBoundingBox();
                        Say(FString::Printf(TEXT("BACK hammer %s box min=%s max=%s"), *Hammer->GetPathName(), *Box.Min.ToString(), *Box.Max.ToString()));
                        for (const UStaticMeshSocket* Socket : Hammer->Sockets)
                            if (Socket)
                                Say(FString::Printf(TEXT("BACK   socket %s at %s"), *Socket->SocketName.ToString(), *Socket->RelativeLocation.ToString()));
                    }
    }
}
} // namespace VTGWeaponDissolve

/** For the tests: every reason this material could be dead on arrival. Empty means it renders. */
TArray<FString> VTGWeaponDissolveTrouble(UMaterial* Material)
{
    return VTGWeaponDissolve::Trouble(Material);
}

extern bool VTGVerifyWeaponDissolve();

UVTGWeaponDissolveCommandlet::UVTGWeaponDissolveCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGWeaponDissolveCommandlet::Main(const FString& Params)
{
    using namespace VTGWeaponDissolve;
    Report.Reset();
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    if (bApply)
    {
        UMaterial* Material = BuildMaterial();
        if (!Material || !WirePlayer(Material) || !WirePose(true))
        {
            UE_LOG(LogTemp, Error, TEXT("DISSOLVE apply failed"));
            return 1;
        }
    }
    if (FParse::Param(*Params, TEXT("Back")))
    {
        InspectBack();
        return 0;
    }
    Inspect();
    return VTGVerifyWeaponDissolve() ? 0 : 2;
}
