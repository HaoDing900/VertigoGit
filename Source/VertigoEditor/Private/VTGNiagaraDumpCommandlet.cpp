#include "VTGNiagaraDumpCommandlet.h"

#include "Materials/MaterialInterface.h"
#include "NiagaraEmitter.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraSystem.h"

namespace VTGNiagaraDump
{
FString Value(const FNiagaraParameterStore& Store, const FNiagaraVariable& Var)
{
    const FNiagaraTypeDefinition& Type = Var.GetType();
    if (Type == FNiagaraTypeDefinition::GetFloatDef())
        return FString::SanitizeFloat(Store.GetParameterValue<float>(Var));
    if (Type == FNiagaraTypeDefinition::GetIntDef())
        return FString::FromInt(Store.GetParameterValue<int32>(Var));
    if (Type == FNiagaraTypeDefinition::GetBoolDef())
        return Store.GetParameterValue<FNiagaraBool>(Var).GetValue() ? TEXT("true") : TEXT("false");
    if (Type == FNiagaraTypeDefinition::GetColorDef())
        return Store.GetParameterValue<FLinearColor>(Var).ToString();
    if (Type == FNiagaraTypeDefinition::GetVec4Def())
        return Store.GetParameterValue<FVector4f>(Var).ToString();
    if (Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetPositionDef())
        return Store.GetParameterValue<FVector3f>(Var).ToString();
    if (Type == FNiagaraTypeDefinition::GetVec2Def())
        return Store.GetParameterValue<FVector2f>(Var).ToString();
    if (Type.IsEnum())
        return FString::FromInt(Store.GetParameterValue<int32>(Var));
    if (const UObject* Object = Store.GetUObject(Var))
        return Object->GetPathName();
    return TEXT("<") + Type.GetName() + TEXT(">");
}

void DumpStore(const TCHAR* Prefix, const FNiagaraParameterStore& Store)
{
    TArray<FNiagaraVariable> Vars;
    Store.GetParameters(Vars);
    for (const FNiagaraVariable& Var : Vars)
        UE_LOG(LogTemp, Display, TEXT("NSDUMP %s %s : %s = %s"), Prefix, *Var.GetName().ToString(), *Var.GetType().GetName(), *Value(Store, Var));
}

void Dump(const FString& Path)
{
    UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, *Path);
    if (!System)
    {
        UE_LOG(LogTemp, Error, TEXT("NSDUMP cannot load %s"), *Path);
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("NSDUMP ===== %s"), *System->GetPathName());
    DumpStore(TEXT("user"), System->GetExposedParameters());
    for (UNiagaraScript* Script : {System->GetSystemSpawnScript(), System->GetSystemUpdateScript()})
        if (Script)
            DumpStore(TEXT("system-rapid"), Script->RapidIterationParameters);
    for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
    {
        FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
        UE_LOG(LogTemp, Display, TEXT("NSDUMP --- emitter %s enabled=%d sim=%s"), *Handle.GetName().ToString(), Handle.GetIsEnabled(),
               Data ? (Data->SimTarget == ENiagaraSimTarget::GPUComputeSim ? TEXT("GPU") : TEXT("CPU")) : TEXT("?"));
        if (!Data)
            continue;
        for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
        {
            TArray<UMaterialInterface*> Materials;
            Renderer->GetUsedMaterials(nullptr, Materials);
            FString Names;
            for (UMaterialInterface* Material : Materials)
                Names += GetPathNameSafe(Material) + TEXT(" ");
            UE_LOG(LogTemp, Display, TEXT("NSDUMP   renderer %s enabled=%d materials=%s"), *Renderer->GetClass()->GetName(), Renderer->GetIsEnabled(), *Names);
            // Which particle attribute the renderer reads its color from.
            for (TFieldIterator<FStructProperty> It(Renderer->GetClass()); It; ++It)
                if (It->Struct->GetName() == TEXT("NiagaraVariableAttributeBinding") && It->GetName().Contains(TEXT("Color")))
                {
                    FString Text;
                    It->ExportTextItem_Direct(Text, It->ContainerPtrToValuePtr<void>(Renderer), nullptr, nullptr, PPF_None);
                    UE_LOG(LogTemp, Display, TEXT("NSDUMP     %s = %s"), *It->GetName(), *Text.Left(300));
                }
        }
        TArray<UNiagaraScript*> Scripts;
        Data->GetScripts(Scripts, false);
        for (UNiagaraScript* Script : Scripts)
            if (Script)
            {
                const FString Usage = UEnum::GetValueAsString(Script->GetUsage());
                DumpStore(*FString::Printf(TEXT("rapid[%s]"), *Usage), Script->RapidIterationParameters);
                // What the compiled script actually reads from outside: user parameters by name AND type.
                for (const FNiagaraVariable& Var : Script->GetVMExecutableData().Parameters.Parameters)
                    if (Var.GetName().ToString().StartsWith(TEXT("User.")))
                        UE_LOG(LogTemp, Display, TEXT("NSDUMP   reads[%s] %s : %s"), *Usage, *Var.GetName().ToString(), *Var.GetType().GetName());
                UE_LOG(LogTemp, Display, TEXT("NSDUMP   compiled[%s] valid=%d"), *Usage, Script->GetVMExecutableData().IsValid());
            }
    }
}
} // namespace VTGNiagaraDump

UVTGNiagaraDumpCommandlet::UVTGNiagaraDumpCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UVTGNiagaraDumpCommandlet::Main(const FString& Params)
{
    FString List;
    FParse::Value(*Params, TEXT("System="), List, false);
    TArray<FString> Paths;
    List.ParseIntoArray(Paths, TEXT(","));
    for (const FString& Path : Paths)
        VTGNiagaraDump::Dump(Path);
    return Paths.Num() ? 0 : 1;
}
