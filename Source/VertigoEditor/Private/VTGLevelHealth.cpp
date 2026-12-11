#include "VTGLevelHealth.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_Knot.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_SwitchName.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Logging/MessageLog.h"
#include "Logging/TokenizedMessage.h"
#include "MessageLogModule.h"
#include "Modules/ModuleManager.h"
#include "Save/VTGSaveCoordinator.h"
#include "VTGLevelManagerBase.h"
#include "VTGSubStageStart.h"
#include "Engine/Level.h"

#define LOCTEXT_NAMESPACE "VTGLevelHealth"

namespace VTGLevelHealth
{
namespace
{
const FName LogName(TEXT("VTGLevelHealth"));

bool Suppressed(const UEdGraphNode* Node)
{
    return Node && Node->NodeComment.Contains(TEXT("VTG:OK"), ESearchCase::IgnoreCase);
}

FString Title(const UEdGraphNode* Node)
{
    return Node ? Node->GetNodeTitle(ENodeTitleType::ListView).ToString().Replace(TEXT("\n"), TEXT(" ")) : TEXT("?");
}

/** A stable, readable name for whatever feeds a pin: "Crate", "Door.Mesh", "self", "'Param'". */
FString Describe(const UEdGraphPin* Pin, int32 Depth = 0)
{
    if (!Pin) return TEXT("self");
    if (Pin->LinkedTo.IsEmpty())
    {
        if (Pin->DefaultObject) return Pin->DefaultObject->GetName();
        if (!Pin->DefaultValue.IsEmpty()) return FString::Printf(TEXT("'%s'"), *Pin->DefaultValue);
        return Pin->PinName == UEdGraphSchema_K2::PN_Self ? TEXT("self") : TEXT("-");
    }
    const UEdGraphNode* Source = Pin->LinkedTo[0]->GetOwningNode();
    if (const auto* Knot = Cast<UK2Node_Knot>(Source); Knot && Depth < 8)   // reroute dots are just wire
        return Describe(Knot->GetInputPin(), Depth + 1);
    if (const auto* Get = Cast<UK2Node_VariableGet>(Source))
    {
        const FString Name = Get->VariableReference.GetMemberName().ToString();
        const UEdGraphPin* Outer = Get->FindPin(UEdGraphSchema_K2::PN_Self);
        if (Outer && !Outer->LinkedTo.IsEmpty() && Depth < 3) return Describe(Outer, Depth + 1) + TEXT(".") + Name;
        return Name;
    }
    if (const auto* Call = Cast<UK2Node_CallFunction>(Source); Call && Depth < 3)
    {
        const UEdGraphPin* Outer = Call->FindPin(UEdGraphSchema_K2::PN_Self);
        const FString Inner = Outer && !Outer->LinkedTo.IsEmpty() ? Describe(Outer, Depth + 1) + TEXT(".") : FString();
        return Inner + Call->FunctionReference.GetMemberName().ToString() + TEXT("()");
    }
    return Title(Source) + TEXT(".") + Pin->LinkedTo[0]->PinName.ToString();
}

TArray<UEdGraph*> Graphs(UBlueprint* Blueprint)
{
    TArray<UEdGraph*> Out;
    Out.Append(Blueprint->UbergraphPages);
    Out.Append(Blueprint->FunctionGraphs);
    return Out;
}

/** Everything that can run after Root, following exec wires and calls into this Blueprint's own
    functions and custom events. Pure nodes are not on exec wires, so they are never included. */
void Reach(UEdGraphNode* Root, UBlueprint* Blueprint, TSet<UEdGraphNode*>& Seen)
{
    TArray<UEdGraphNode*> Stack{Root};
    while (Stack.Num())
    {
        UEdGraphNode* Node = Stack.Pop(false);
        if (!Node || Seen.Contains(Node)) continue;
        Seen.Add(Node);
        if (auto* Call = Cast<UK2Node_CallFunction>(Node))
        {
            const FName Callee = Call->FunctionReference.GetMemberName();
            const UEdGraphPin* Target = Call->FindPin(UEdGraphSchema_K2::PN_Self);
            const bool bOnSelf = Call->FunctionReference.IsSelfContext() || (Target && Target->LinkedTo.IsEmpty());
            if (bOnSelf)
                for (UEdGraph* Graph : Graphs(Blueprint))
                    for (UEdGraphNode* Candidate : Graph->Nodes)
                    {
                        if (auto* Entry = Cast<UK2Node_FunctionEntry>(Candidate); Entry && Graph->GetFName() == Callee)
                            Stack.Add(Entry);
                        if (auto* Custom = Cast<UK2Node_CustomEvent>(Candidate); Custom && Custom->CustomFunctionName == Callee)
                            Stack.Add(Custom);
                    }
        }
        for (UEdGraphPin* Pin : Node->Pins)
            if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
                for (UEdGraphPin* Linked : Pin->LinkedTo) Stack.Add(Linked->GetOwningNode());
    }
}

FName EventName(const UEdGraphNode* Node)
{
    if (const auto* Custom = Cast<UK2Node_CustomEvent>(Node)) return Custom->CustomFunctionName;
    if (const auto* Event = Cast<UK2Node_Event>(Node)) return Event->EventReference.GetMemberName();
    return NAME_None;
}

/** Calls that change what the player sees or bumps into, and that no save records. */
const TSet<FName>& VisualSetters()
{
    static const TSet<FName> Names{
        TEXT("SetVisibility"), TEXT("SetHiddenInGame"), TEXT("SetActorHiddenInGame"),
        TEXT("SetCollisionEnabled"), TEXT("SetActorEnableCollision"), TEXT("SetCollisionProfileName"),
        TEXT("SetCollisionResponseToChannel"), TEXT("SetCollisionResponseToAllChannels"),
        TEXT("SetScalarParameterValue"), TEXT("SetVectorParameterValue"),
        TEXT("SetScalarParameterValueOnMaterials"), TEXT("SetVectorParameterValueOnMaterials"),
        TEXT("SetMaterial"), TEXT("SetLightColor"), TEXT("SetIntensity"), TEXT("SetStaticMesh"),
        TEXT("K2_SetActorLocation"), TEXT("K2_SetActorTransform"), TEXT("K2_SetActorLocationAndRotation"),
        TEXT("K2_TeleportTo"), TEXT("DestroyActorNoSave")};
    return Names;
}

const FName NoSaveDestroy(TEXT("DestroyActorNoSave"));
const FName PlainDestroy(TEXT("K2_DestroyActor"));

/** Macros that keep a hidden "already happened" that the save never sees. */
const TSet<FName>& StatefulMacros()
{
    static const TSet<FName> Names{TEXT("DoOnce"), TEXT("DoN"), TEXT("FlipFlop"), TEXT("Gate"),
                                   TEXT("MultiGate"), TEXT("DoOnce MultiInput")};
    return Names;
}

/** What a setter acts on, readably: "Door.Mesh", or "MPC_Street.Fog" for a library call. */
FString SetterTarget(const UK2Node_CallFunction* Call)
{
    const UEdGraphPin* Self = Call->FindPin(UEdGraphSchema_K2::PN_Self);
    FString Target = Self && !Self->bHidden ? Describe(Self) : FString();
    for (const TCHAR* Extra : {TEXT("Actor"), TEXT("Collection"), TEXT("ParameterName"), TEXT("ElementIndex")})
        if (const UEdGraphPin* Pin = Call->FindPin(Extra))
            Target += (Target.IsEmpty() ? TEXT("") : TEXT(".")) + Describe(Pin).Replace(TEXT("'"), TEXT(""));
    return Target;
}

/** "Same thing set": the function, its target, and whichever parameter it addresses. */
FString SetterKey(const UK2Node_CallFunction* Call)
{
    // Either kind of destroy in Hard Initiate redoes a Destroy Actor (No Save) from an event.
    const FName Function = Call->FunctionReference.GetMemberName();
    const FString Name = Function == NoSaveDestroy || Function == PlainDestroy ? TEXT("Destroy") : Function.ToString();
    return Name + TEXT("|") + SetterTarget(Call);
}

/** Sa's own transform and pawn rides in the save already; moving her is not a lost change. */
bool TargetsPlayer(const UK2Node_CallFunction* Call)
{
    const UEdGraphPin* Pin = Call->FindPin(UEdGraphSchema_K2::PN_Self);
    for (int32 Hop = 0; Pin && !Pin->LinkedTo.IsEmpty() && Hop < 8; ++Hop)
    {
        const UEdGraphNode* Source = Pin->LinkedTo[0]->GetOwningNode();
        if (const auto* Knot = Cast<UK2Node_Knot>(Source)) { Pin = Knot->GetInputPin(); continue; }
        if (const auto* From = Cast<UK2Node_CallFunction>(Source))
            return From->FunctionReference.GetMemberName().ToString().StartsWith(TEXT("GetPlayer"));
        return false;
    }
    return false;
}

/** Every actor of every loaded level - works on a PIE world, the editor world, and a map a commandlet
    merely loaded (whose actors were never initialised for an actor iterator). */
template <typename TFn> void ForEachActor(const UWorld* World, TFn&& Fn)
{
    if (!World) return;
    TArray<ULevel*> Levels(World->GetLevels());
    if (Levels.IsEmpty() && World->PersistentLevel) Levels.Add(World->PersistentLevel);
    for (const ULevel* Level : Levels)
        if (Level)
            for (AActor* Actor : Level->Actors)
                if (IsValid(Actor)) Fn(Actor);
}

/** Each Blueprint in the chain of every level manager in World, once, with an instance of it. */
template <typename TFn> void ForEachManagerBlueprint(const UWorld* World, TFn&& Fn)
{
    TSet<UBlueprint*> Done;
    ForEachActor(World, [&](AActor* Actor) {
        if (!Actor->IsA<AVTGLevelManagerBase>()) return;
        for (UClass* Class = Actor->GetClass(); Class && !Class->IsNative(); Class = Class->GetSuperClass())
            if (auto* Blueprint = Cast<UBlueprint>(Class->ClassGeneratedBy); Blueprint && !Done.Contains(Blueprint))
            {
                Done.Add(Blueprint);
                Fn(Blueprint, Actor);
            }
    });
}

const UEdGraphNode* SelectionSource(const UK2Node_SwitchName* Switch)
{
    const UEdGraphPin* Pin = Switch->FindPin(TEXT("Selection"));
    for (int32 Hop = 0; Pin && !Pin->LinkedTo.IsEmpty() && Hop < 8; ++Hop)
    {
        const UEdGraphNode* Source = Pin->LinkedTo[0]->GetOwningNode();
        if (const auto* Knot = Cast<UK2Node_Knot>(Source)) { Pin = Knot->GetInputPin(); continue; }
        return Source;
    }
    return nullptr;
}

bool IsSubStageSwitch(const UK2Node_SwitchName* Switch)
{
    const auto* Call = Cast<UK2Node_CallFunction>(SelectionSource(Switch));
    return Call && Call->FunctionReference.GetMemberName() == FName(TEXT("GetSubStage"));
}

/** Reads the BPLM's stage (its Stage variable, Get Active Stage, the event's Stage pin...). */
bool IsStageSwitch(const UK2Node_SwitchName* Switch)
{
    const UEdGraphNode* Source = SelectionSource(Switch);
    if (!Source || IsSubStageSwitch(Switch)) return false;
    const UEdGraphPin* Pin = Switch->FindPin(TEXT("Selection"));
    FString Text = Title(Source);
    if (Pin && !Pin->LinkedTo.IsEmpty()) Text += Pin->LinkedTo[0]->PinName.ToString();
    return Text.Contains(TEXT("Stage"));
}

/** What runs on every level entry: the Hard Initiate (by its configured name) and BeginPlay. */
TSet<UEdGraphNode*> InitReach(UBlueprint* Blueprint);

/** The actor a self-member actor variable points at on this instance, if that is what feeds Pin. */
const AActor* Resolve(const UEdGraphPin* Pin, const AActor* Instance)
{
    if (!Instance || !Pin || Pin->LinkedTo.IsEmpty()) return nullptr;
    for (int32 Hop = 0; Hop < 8; ++Hop)
    {
        const auto* Knot = Cast<UK2Node_Knot>(Pin->LinkedTo[0]->GetOwningNode());
        if (!Knot) break;
        Pin = Knot->GetInputPin();
        if (!Pin || Pin->LinkedTo.IsEmpty()) return nullptr;
    }
    const auto* Get = Cast<UK2Node_VariableGet>(Pin->LinkedTo[0]->GetOwningNode());
    if (!Get) return nullptr;
    const UEdGraphPin* Outer = Get->FindPin(UEdGraphSchema_K2::PN_Self);
    if (Outer && !Outer->LinkedTo.IsEmpty()) return nullptr;
    const auto* Property = FindFProperty<FObjectPropertyBase>(Instance->GetClass(), Get->VariableReference.GetMemberName());
    return Property ? Cast<AActor>(Property->GetObjectPropertyValue_InContainer(Instance)) : nullptr;
}

TSet<UEdGraphNode*> InitReach(UBlueprint* Blueprint)
{
    FName HardName = TEXT("HardInitiate");
    if (const auto* Defaults = Blueprint->GeneratedClass ? Cast<AVTGLevelManagerBase>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
        Defaults && !Defaults->HardInitiateEvent.IsNone())
        HardName = Defaults->HardInitiateEvent;
    TSet<UEdGraphNode*> Init;
    for (UEdGraph* Graph : Graphs(Blueprint))
        for (UEdGraphNode* Node : Graph->Nodes)
            if (const FName Event = EventName(Node); Event == HardName || Event == FName(TEXT("ReceiveBeginPlay")))
                Reach(Node, Blueprint, Init);
    return Init;
}
}

TArray<FName> FStageTree::AllSubStages() const
{
    TArray<FName> Out;
    for (const auto& Pair : SubStages)
        for (FName Name : Pair.Value) Out.AddUnique(Name);
    return Out;
}

FStageTree GatherStages(const UWorld* World)
{
    FStageTree Tree;
    ForEachManagerBlueprint(World, [&](UBlueprint* Blueprint, AActor*) {
        const TSet<UEdGraphNode*> Init = InitReach(Blueprint);
        TSet<UEdGraphNode*> UnderAStage;
        for (UEdGraphNode* Node : Init)
        {
            auto* Switch = Cast<UK2Node_SwitchName>(Node);
            if (!Switch || !IsStageSwitch(Switch)) continue;
            for (const FName& Case : Switch->PinNames)
            {
                Tree.Stages.AddUnique(Case);
                TArray<FName>& Subs = Tree.SubStages.FindOrAdd(Case);
                const UEdGraphPin* Out = Switch->FindPin(Case);
                if (!Out) continue;
                TSet<UEdGraphNode*> Inside;
                for (const UEdGraphPin* Linked : Out->LinkedTo) Reach(Linked->GetOwningNode(), Blueprint, Inside);
                for (UEdGraphNode* Candidate : Inside)
                    if (auto* Sub = Cast<UK2Node_SwitchName>(Candidate); Sub && IsSubStageSwitch(Sub))
                    {
                        UnderAStage.Add(Sub);
                        for (const FName& SubCase : Sub->PinNames) Subs.AddUnique(SubCase);
                    }
            }
        }
        for (UEdGraphNode* Node : Init)
            if (auto* Sub = Cast<UK2Node_SwitchName>(Node); Sub && IsSubStageSwitch(Sub) && !UnderAStage.Contains(Sub))
                for (const FName& SubCase : Sub->PinNames) Tree.SubStages.FindOrAdd(NAME_None).AddUnique(SubCase);
    });
    return Tree;
}

TArray<FIssue> CheckStarts(const UWorld* World)
{
    TArray<FIssue> Issues;
    const TArray<FName> Known = GatherStages(World).AllSubStages();
    TMap<FName, TArray<AVTGSubStageStart*>> Starts;
    ForEachActor(World, [&](AActor* Actor) {
        if (auto* Start = Cast<AVTGSubStageStart>(Actor); Start && Start->bEnabled) Starts.FindOrAdd(Start->SubStage).Add(Start);
    });
    const FString Owner = World ? World->GetMapName() : FString();
    auto Add = [&](ESeverity Severity, AActor* Actor, const FString& Text) {
        FIssue Issue{Severity, Owner, Text, nullptr};
        Issue.Actor = Actor;
        Issues.Add(Issue);
    };
    for (const auto& Pair : Starts)
    {
        if (Pair.Key.IsNone())
            for (AVTGSubStageStart* Start : Pair.Value)
                Add(ESeverity::Look, Start, FString::Printf(TEXT("出生点 %s 没选 sub-stage，不会生效。"), *Start->GetActorNameOrLabel()));
        else if (Pair.Value.Num() > 1)
            for (AVTGSubStageStart* Start : Pair.Value)
                Add(ESeverity::Must, Start, FString::Printf(
                    TEXT("sub-stage \"%s\" 有 %d 个开着的出生点，只会用到其中一个。关掉或删掉多余的。"), *Pair.Key.ToString(), Pair.Value.Num()));
        else if (!Known.Contains(Pair.Key))
            Add(ESeverity::Look, Pair.Value[0], FString::Printf(
                TEXT("出生点 %s 选的 sub-stage \"%s\" 在 Hard Initiate 的 sub-stage switch 里找不到（改名了？）。"),
                *Pair.Value[0]->GetActorNameOrLabel(), *Pair.Key.ToString()));
    }
    // Gone In Sub-Stages on the smart actors: a misspelt or renamed name silently never matches.
    ForEachActor(World, [&](AActor* Actor) {
        const auto* Array = FindFProperty<FArrayProperty>(Actor->GetClass(), AVTGSubStageStart::GoneInSubStagesProperty);
        if (!Array || !Array->Inner->IsA<FNameProperty>()) return;
        FScriptArrayHelper Names(Array, Array->ContainerPtrToValuePtr<void>(Actor));
        for (int32 i = 0; i < Names.Num(); ++i)
            if (const FName Name = *reinterpret_cast<const FName*>(Names.GetRawPtr(i)); !Known.Contains(Name))
                Add(ESeverity::Look, Actor, FString::Printf(
                    TEXT("%s 的 Gone In Sub-Stages 里写了 \"%s\"，Hard Initiate 的 sub-stage switch 里没有这个名字（打错字？改过名？），它永远不会生效。"),
                    *Actor->GetActorNameOrLabel(), *Name.ToString()));
    });
    for (FName Name : Known)
        if (!Starts.Contains(Name))
            Add(ESeverity::Look, nullptr, FString::Printf(
                TEXT("sub-stage \"%s\" 没有出生点（VTG Sub-Stage Start）。读档后 Sa 会留在存档时站的地方；还原链里手写的传送可以换成一个出生点。"),
                *Name.ToString()));
    return Issues;
}

TArray<FIssue> Check(UBlueprint* Blueprint, const AActor* Instance)
{
    TArray<FIssue> Issues;
    if (!Blueprint) return Issues;
    const FString Owner = Blueprint->GetName();
    auto Add = [&](ESeverity Severity, UEdGraphNode* Node, const FString& Text)
    {
        if (Suppressed(Node)) return;
        Issues.Add({Severity, Owner, Text, Node});
    };

    // ---- what runs on every entry, and what runs at all ----------------------------------------
    FName HardName = TEXT("HardInitiate");
    if (const auto* Defaults = Blueprint->GeneratedClass ? Cast<AVTGLevelManagerBase>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
        Defaults && !Defaults->HardInitiateEvent.IsNone())
        HardName = Defaults->HardInitiateEvent;
    TSet<UEdGraphNode*> Init, Live;
    for (UEdGraph* Graph : Graphs(Blueprint))
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            const FName Event = EventName(Node);
            if (Event == HardName || Event == FName(TEXT("ReceiveBeginPlay"))) Reach(Node, Blueprint, Init);
            if (!Event.IsNone() || Node->IsA<UK2Node_FunctionEntry>()) Reach(Node, Blueprint, Live);
        }

    TMap<FString, TArray<UEdGraphNode*>> CheckpointNames;
    TMap<FString, TArray<UEdGraphNode*>> UnmirroredSetters;
    TSet<FString> InitSetters;
    for (UEdGraphNode* Node : Init)
        if (const auto* Call = Cast<UK2Node_CallFunction>(Node);
            Call && (VisualSetters().Contains(Call->FunctionReference.GetMemberName()) || Call->FunctionReference.GetMemberName() == PlainDestroy))
            InitSetters.Add(SetterKey(Call));

    for (UEdGraph* Graph : Graphs(Blueprint))
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            // ---- Must: a stage / sub-stage switch that is silent when nothing matches ----------
            if (auto* Switch = Cast<UK2Node_SwitchName>(Node))
            {
                const UEdGraphPin* Selection = Switch->FindPin(TEXT("Selection"));
                const FString Source = Selection && !Selection->LinkedTo.IsEmpty()
                    ? Title(Selection->LinkedTo[0]->GetOwningNode()) + Selection->LinkedTo[0]->PinName.ToString()
                    : FString();
                const UEdGraphPin* Default = Switch->bHasDefaultPin ? Switch->FindPin(TEXT("Default")) : nullptr;
                const auto* Feeder = Selection && !Selection->LinkedTo.IsEmpty()
                    ? Cast<UK2Node_CallFunction>(Selection->LinkedTo[0]->GetOwningNode()) : nullptr;
                const bool bSubStage = Feeder && Feeder->FunctionReference.GetMemberName() == FName(TEXT("GetSubStage"));
                // Only where silence means "the level was not set up": the stage switch the Hard
                // Initiate builds the level with, and any sub-stage switch (its Default IS the stage's
                // normal flow). A stage switch in an ordinary event is usually a filter - "only in
                // stage X" - and an empty Default there is the point.
                if ((bSubStage || (Init.Contains(Node) && Source.Contains(TEXT("Stage")))) &&
                    (!Default || Default->LinkedTo.IsEmpty()))
                    Add(ESeverity::Must, Node, bSubStage
                        ? FString::Printf(TEXT("读 %s 的 Switch 没接 Default。没有匹配的 sub-stage 时（包括新开局），这个 stage 的正常流程不会跑。把 Default 接回原来的流程。"), *Describe(Selection))
                        : FString::Printf(TEXT("Hard Initiate 里读 %s 的 Switch 没接 Default。stage 对不上时关卡不会被布置，也不会有任何提示。接一个 Print String。"), *Describe(Selection)));
            }

            auto* Call = Cast<UK2Node_CallFunction>(Node);
            if (Call)
            {
                const FName Function = Call->FunctionReference.GetMemberName();
                // ---- Must: checkpoint names are also save beats, so they must be unique -----------
                if (Function == FName(TEXT("StoryCheckpoint")) || Function == FName(TEXT("SaveFlagCheckpoint")))
                {
                    const UEdGraphPin* Name = Call->FindPin(Function == FName(TEXT("StoryCheckpoint")) ? TEXT("InSubStage") : TEXT("CheckpointId"));
                    if (Name && Name->LinkedTo.IsEmpty())
                    {
                        const FString Value = Name->DefaultValue.TrimStartAndEnd();
                        if (Value.IsEmpty() || Value == TEXT("None"))
                            Add(ESeverity::Must, Node, TEXT("检查点的名字是空的，这一次会被拒绝：既不记还原点，也不存档。"));
                        else
                            CheckpointNames.FindOrAdd(Value).Add(Node);
                    }
                }
                // ---- Look: destroyed in an event, and a load will not bring it back --------------
                if (Function == FName(TEXT("K2_DestroyActor")) && Live.Contains(Node) && !Init.Contains(Node))
                {
                    const UEdGraphPin* Target = Call->FindPin(UEdGraphSchema_K2::PN_Self);
                    if (Target && !Target->LinkedTo.IsEmpty())   // unlinked = the BPLM destroying itself
                    {
                        const AActor* Actor = Resolve(Target, Instance);
                        if (!Actor || !Actor->ActorHasTag(UVTGSaveCoordinator::NoSaveDestroyTag))
                            Add(ESeverity::Look, Node, FString::Printf(
                                TEXT("事件里用 Destroy Actor 删了 %s，这次删除会进存档，读档后它永远不会回来。如果它只是这个 stage / sub-stage 里暂时不要：换成 Destroy Actor (No Save)。确认就是永久删除，就在节点注释里写 VTG:OK。"),
                                Actor ? *FString::Printf(TEXT("%s（%s）"), *Describe(Target), *Actor->GetActorNameOrLabel()) : *Describe(Target)));
                    }
                }
                // ---- Look: a visible change Hard Initiate never redoes ---------------------------
                if (VisualSetters().Contains(Function) && Live.Contains(Node) && !Init.Contains(Node) && !Suppressed(Node) &&
                    !TargetsPlayer(Call))
                {
                    const FString Key = SetterKey(Call);
                    if (!InitSetters.Contains(Key)) UnmirroredSetters.FindOrAdd(Key).Add(Node);
                }
            }

            // ---- Likely: hidden one-shot state that the save does not keep ---------------------
            if (auto* Macro = Cast<UK2Node_MacroInstance>(Node))
                if (const UEdGraph* MacroGraph = Macro->GetMacroGraph(); MacroGraph && StatefulMacros().Contains(MacroGraph->GetFName()))
                    Add(ESeverity::Likely, Node, FString::Printf(
                        TEXT("用了 %s。它记住的状态不进存档，读档后会被重置。要跨存档生效，换成显式的 bool 变量。是故意的就在节点注释里写 VTG:OK。"),
                        *MacroGraph->GetName()));
        }

    for (const auto& Pair : CheckpointNames)
        if (Pair.Value.Num() > 1)
            for (UEdGraphNode* Node : Pair.Value)
                Add(ESeverity::Must, Node, FString::Printf(
                    TEXT("检查点名字 \"%s\" 用了 %d 次。名字同时是存档的 beat，同名的第二次会被直接拒绝。换成不同的名字。"),
                    *Pair.Key, Pair.Value.Num()));

    for (const auto& Pair : UnmirroredSetters)
    {
        const auto* Call = CastChecked<UK2Node_CallFunction>(Pair.Value[0]);
        if (Call->FunctionReference.GetMemberName() == NoSaveDestroy)
        {
            Add(ESeverity::Look, Pair.Value[0], FString::Printf(
                TEXT("事件里用 Destroy Actor (No Save) 删了 %s，读档后它会回来，但 Hard Initiate 里没有删它的地方。如果读档后它不该在，就在 Hard Initiate 里按变量再删一次。确认回来没问题，就在节点注释里写 VTG:OK。"),
                *SetterTarget(Call)));
            continue;
        }
        Add(ESeverity::Look, Pair.Value[0], FString::Printf(
            TEXT("事件里调了 %s（目标 %s），Hard Initiate 里没有对应的调用%s。这个变化不会进存档，读档后会变回原样。在 Hard Initiate 里按变量再设一次；确认不需要就在节点注释里写 VTG:OK。"),
            *Call->FunctionReference.GetMemberName().ToString(), *SetterTarget(Call),
            Pair.Value.Num() > 1 ? *FString::Printf(TEXT("（共 %d 处）"), Pair.Value.Num()) : TEXT("")));
    }

    Issues.StableSort([](const FIssue& A, const FIssue& B) { return A.Severity < B.Severity; });
    return Issues;
}

int32 CheckWorld(UWorld* World, bool bOnScreen)
{
    if (!World) return 0;
    TArray<FIssue> All;
    // The whole Blueprint chain: a child's map also runs whatever BPLM_C put in its own graphs.
    ForEachManagerBlueprint(World, [&](UBlueprint* Blueprint, AActor* Instance) { All.Append(Check(Blueprint, Instance)); });
    All.Append(CheckStarts(World));
    All.StableSort([](const FIssue& A, const FIssue& B) { return A.Severity < B.Severity; });

    int32 Counts[3] = {0, 0, 0};
    for (const FIssue& Issue : All) ++Counts[int32(Issue.Severity)];

    FMessageLog Log(LogName);
    Log.NewPage(FText::FromString(FString::Printf(TEXT("%s  —  必须修 %d / 多半要修 %d / 去看一眼 %d"),
                                                  *World->GetMapName(), Counts[0], Counts[1], Counts[2])));
    static const TCHAR* Headings[] = {TEXT("—— 必须修（一定错）——"), TEXT("—— 多半要修 ——"),
                                      TEXT("—— 去看一眼（工具猜的，可能是误报；看过没问题就在节点注释里写 VTG:OK）——")};
    int32 Shown = -1;
    for (const FIssue& Issue : All)
    {
        if (int32(Issue.Severity) != Shown)
        {
            Shown = int32(Issue.Severity);
            Log.Info(FText::FromString(Headings[Shown]));
        }
        const EMessageSeverity::Type Severity = Issue.Severity == ESeverity::Must     ? EMessageSeverity::Error
                                              : Issue.Severity == ESeverity::Likely ? EMessageSeverity::Warning
                                                                                    : EMessageSeverity::Info;
        TSharedRef<FTokenizedMessage> Message = FTokenizedMessage::Create(
            Severity, FText::FromString(FString::Printf(TEXT("[%s] %s"), *Issue.Owner, *Issue.Text)));
        TWeakObjectPtr<UEdGraphNode> Node = Issue.Node;
        if (TWeakObjectPtr<AActor> Actor = Issue.Actor; Actor.IsValid())
            Message->AddToken(FActionToken::Create(LOCTEXT("Select", "选中"), LOCTEXT("SelectTip", "在关卡里选中这个 actor"),
                                                   FOnActionTokenExecuted::CreateLambda([Actor]() {
                                                       AActor* Target = Actor.Get();
                                                       if (!Target || !GEditor) return;
                                                       if (AActor* InEditor = EditorUtilities::GetEditorWorldCounterpartActor(Target)) Target = InEditor;
                                                       GEditor->SelectNone(false, true);
                                                       GEditor->SelectActor(Target, true, true);
                                                       GEditor->MoveViewportCamerasToActor(*Target, false);
                                                   })));
        if (Node.IsValid())
        Message->AddToken(FActionToken::Create(LOCTEXT("Jump", "跳到节点"), LOCTEXT("JumpTip", "在蓝图编辑器里打开这个节点"),
                                               FOnActionTokenExecuted::CreateLambda([Node]() {
                                                   if (UEdGraphNode* Target = Node.Get())
                                                       FKismetEditorUtilities::BringKismetToFocusAttentionOnObject(Target);
                                               })));
        Log.AddMessage(Message);
        UE_LOG(LogTemp, Display, TEXT("VTG LEVEL HEALTH %s [%s] %s"),
               Issue.Severity == ESeverity::Must ? TEXT("MUST") : Issue.Severity == ESeverity::Likely ? TEXT("LIKELY") : TEXT("LOOK"),
               *Issue.Owner, *Issue.Text);
    }
    if (All.IsEmpty()) Log.Info(LOCTEXT("Clean", "没有发现问题。"));
    UE_LOG(LogTemp, Display, TEXT("VTG LEVEL HEALTH %s: must=%d likely=%d look=%d"), *World->GetMapName(), Counts[0], Counts[1], Counts[2]);

    // Only "certainly wrong" interrupts. Yellow and grey wait in the Message Log.
    if (Counts[0] > 0)
    {
        Log.Open(EMessageSeverity::Error);
        if (bOnScreen && GEngine)
            // English on purpose: the debug font has no CJK glyphs.
            GEngine->AddOnScreenDebugMessage(-1, 12.f, FColor::Red, FString::Printf(
                TEXT("VTG Level Health: %d must-fix issue(s) in this map - see Message Log > VTG Level Health"), Counts[0]));
    }
    return Counts[0];
}

namespace
{
FDelegateHandle PIEStarted;
IConsoleObject* Command = nullptr;
}

void Startup()
{
    if (IsRunningCommandlet()) return;
    FMessageLogModule& MessageLog = FModuleManager::LoadModuleChecked<FMessageLogModule>("MessageLog");
    FMessageLogInitializationOptions Options;
    Options.bShowFilters = true;
    Options.bShowPages = true;
    MessageLog.RegisterLogListing(LogName, LOCTEXT("Label", "VTG Level Health"), Options);

    PIEStarted = FEditorDelegates::PostPIEStarted.AddLambda([](bool) {
        if (GEditor && GEditor->PlayWorld) CheckWorld(GEditor->PlayWorld, true);
    });
    Command = IConsoleManager::Get().RegisterConsoleCommand(
        TEXT("VTG.LevelHealth"),
        TEXT("Check every level manager in the current world for save/load problems (Message Log > VTG Level Health)."),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) {
            UWorld* Target = GEditor && GEditor->PlayWorld ? GEditor->PlayWorld.Get() : World;
            CheckWorld(Target, true);
            FMessageLog(LogName).Open(EMessageSeverity::Info, true);
        }));
}

void Shutdown()
{
    FEditorDelegates::PostPIEStarted.Remove(PIEStarted);
    if (Command) IConsoleManager::Get().UnregisterConsoleObject(Command);
    Command = nullptr;
    if (FModuleManager::Get().IsModuleLoaded("MessageLog"))
        FModuleManager::GetModuleChecked<FMessageLogModule>("MessageLog").UnregisterLogListing(LogName);
}
}

#undef LOCTEXT_NAMESPACE
