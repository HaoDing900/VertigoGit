#include "VTGAuxPumpFlareCommandlet.h"

#include "Misc/PackageName.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraScript.h"
#include "NiagaraSystem.h"
#include "UObject/SavePackage.h"
#include "ViewModels/NiagaraEmitterHandleViewModel.h"
#include "ViewModels/NiagaraSystemViewModel.h"
#include "ViewModels/Stack/NiagaraStackFunctionInput.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "ViewModels/Stack/NiagaraStackModuleItem.h"
#include "ViewModels/Stack/NiagaraStackViewModel.h"

namespace VTGAuxPumpFlare
{
const TCHAR* SystemPath = TEXT("/Game/VFX/SlashTrail_SoftTofu/Niagara/AuxPumpElectrictyLeakage/NS_Sa_ElectrictyCharged");
const TCHAR* SpinModule = TEXT("/Niagara/Modules/Update/Orientation/SpriteRotationRate.SpriteRotationRate");

void Modules(UNiagaraStackEntry* Entry, TArray<UNiagaraStackModuleItem*>& Out)
{
    if (auto* Module = Cast<UNiagaraStackModuleItem>(Entry))
    {
        Out.Add(Module);
        return;
    }
    TArray<UNiagaraStackEntry*> Children;
    Entry->GetUnfilteredChildren(Children);
    for (UNiagaraStackEntry* Child : Children)
        Modules(Child, Out);
}

UNiagaraStackModuleItem* FindModule(UNiagaraStackViewModel* Stack, const FString& Name)
{
    TArray<UNiagaraStackModuleItem*> All;
    Modules(Stack->GetRootEntry(), All);
    for (UNiagaraStackModuleItem* Module : All)
        if (Module->GetModuleNode().GetFunctionName() == Name)
            return Module;
    return nullptr;
}

bool SetExpression(UNiagaraStackModuleItem* Module, const FString& Input, const FString& Expression)
{
    TArray<UNiagaraStackFunctionInput*> Inputs;
    if (Module)
        Module->GetParameterInputs(Inputs);
    for (UNiagaraStackFunctionInput* Each : Inputs)
        if (Each->GetDisplayName().ToString() == Input)
        {
            Each->SetCustomExpression(Expression);
            UE_LOG(LogTemp, Display, TEXT("FLARE set %s = %s"), *Input, *Expression);
            return true;
        }
    UE_LOG(LogTemp, Error, TEXT("FLARE no input '%s' on %s"), *Input, Module ? *Module->GetDisplayName().ToString() : TEXT("<missing module>"));
    return false;
}
} // namespace VTGAuxPumpFlare

UVTGAuxPumpFlareCommandlet::UVTGAuxPumpFlareCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGAuxPumpFlareCommandlet::Main(const FString& Params)
{
    using namespace VTGAuxPumpFlare;
    UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, SystemPath);
    UNiagaraScript* Spin = LoadObject<UNiagaraScript>(nullptr, SpinModule);
    if (!System || !Spin)
    {
        UE_LOG(LogTemp, Error, TEXT("FLARE cannot load the system or the rotation module"));
        return 1;
    }
    System->WaitForCompilationComplete();
    const bool bInspect = FParse::Param(*Params, TEXT("Inspect"));
    if (!bInspect)
    {
        // Only what is missing: a value tuned in the asset survives another run.
        auto Knob = [System](const TCHAR* Name, float Default) {
            const FNiagaraVariable Var(FNiagaraTypeDefinition::GetFloatDef(), FName(Name));
            FNiagaraUserRedirectionParameterStore& Store = System->GetExposedParameters();
            if (Store.IndexOf(Var) == INDEX_NONE)
            {
                Store.AddParameter(Var, true);
                Store.SetParameterValue(Default, Var);
            }
        };
        Knob(TEXT("User.FlareScaleMin"), .5f);
        Knob(TEXT("User.FlareScaleMax"), 1.4f);
        Knob(TEXT("User.FlareSpin"), 420.f);
    }

    TSharedPtr<FNiagaraSystemViewModel> View = MakeShared<FNiagaraSystemViewModel>();
    FNiagaraSystemViewModelOptions Options;
    Options.bCanModifyEmittersFromTimeline = false;
    Options.bCanSimulate = false;
    Options.bCanAutoCompile = false;
    Options.bIsForDataProcessingOnly = true;
    Options.MessageLogGuid = System->GetAssetGuid();
    View->Initialize(*System, Options);

    UNiagaraStackViewModel* Stack = nullptr;
    for (const TSharedRef<FNiagaraEmitterHandleViewModel>& Handle : View->GetEmitterHandleViewModels())
        if (Handle->GetName() == TEXT("Flare"))
            Stack = Handle->GetEmitterStackViewModel();
    if (!Stack)
    {
        UE_LOG(LogTemp, Error, TEXT("FLARE no emitter called Flare"));
        return 1;
    }

    bool bOk = true;
    if (!bInspect)
    {
        // Length and width roll separately, so a short fat flash and a long thin one both happen.
        const FString Roll = TEXT("lerp(User.FlareScaleMin, User.FlareScaleMax, rand(1.0))");
        bOk &= SetExpression(FindModule(Stack, TEXT("InitializeParticle")), TEXT("Sprite Size"),
                             FString::Printf(TEXT("User.Size_Flare * float2(%s, %s)"), *Roll, *Roll));
        // Longer than before on average (0.16s), or there are too few frames to see it turn.
        bOk &= SetExpression(FindModule(Stack, TEXT("InitializeParticle")), TEXT("Lifetime"),
                             TEXT("User.Lifetime_Flare * lerp(0.9, 1.9, rand(1.0))"));

        UNiagaraStackModuleItem* SpinItem = FindModule(Stack, TEXT("SpriteRotationRate"));
        if (!SpinItem)
        {
            UNiagaraStackModuleItem* State = FindModule(Stack, TEXT("ParticleState"));
            if (!State || !State->GetOutputNode())
            {
                UE_LOG(LogTemp, Error, TEXT("FLARE no ParticleState to add the rotation after"));
                return 1;
            }
            FNiagaraStackGraphUtilities::AddScriptModuleToStack(Spin, *State->GetOutputNode());
            View->RefreshAll();
            for (const TSharedRef<FNiagaraEmitterHandleViewModel>& Handle : View->GetEmitterHandleViewModels())
                if (Handle->GetName() == TEXT("Flare"))
                    Stack = Handle->GetEmitterStackViewModel();
            SpinItem = FindModule(Stack, TEXT("SpriteRotationRate"));
        }
        // The rate must stay the same for the whole flash, and rand() in an update script rolls every frame.
        // Lifetime was rolled once at spawn, so its low digits stand in for a per-flash random number:
        // direction from one half of it, speed (35-100% of FlareSpin) from the other.
        bOk &= SetExpression(SpinItem, TEXT("Rotation Rate"),
                             TEXT("User.FlareSpin * lerp(0.35, 1.0, frac(Particles.Lifetime * 7919.0)) * (frac(Particles.Lifetime * 3571.0) < 0.5 ? -1.0 : 1.0)"));
    }

    TArray<UNiagaraStackModuleItem*> All;
    Modules(Stack->GetRootEntry(), All);
    for (UNiagaraStackModuleItem* Module : All)
    {
        UE_LOG(LogTemp, Display, TEXT("FLARE module %s"), *Module->GetModuleNode().GetFunctionName());
        TArray<UNiagaraStackFunctionInput*> Inputs;
        Module->GetParameterInputs(Inputs);
        for (UNiagaraStackFunctionInput* Input : Inputs)
            UE_LOG(LogTemp, Display, TEXT("FLARE    %s : %s mode=%d"), *Input->GetDisplayName().ToString(),
                   *Input->GetInputType().GetName(), int32(Input->GetValueMode()));
    }
    if (bInspect)
        return 0;
    if (!bOk)
    {
        UE_LOG(LogTemp, Error, TEXT("FLARE not saved"));
        return 1;
    }

    System->RequestCompile(true);
    System->WaitForCompilationComplete(true, false);
    if (!System->IsValid())
    {
        UE_LOG(LogTemp, Error, TEXT("FLARE the system does not compile - not saved"));
        return 1;
    }
    View.Reset();
    UPackage* Package = System->GetOutermost();
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const bool bSaved = UPackage::SavePackage(Package, System, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
    UE_LOG(LogTemp, Display, TEXT("FLARE saved=%d"), bSaved);
    return bSaved ? 0 : 1;
}
