namespace VTGLevelAudio
{
void UpgradeMusicStartupDelay()
{
 auto* B=LoadObject<UBlueprint>(nullptr,*(Root+TEXT("BP_VTG_AudioManager")));check(B);
 const FString File=FPackageName::LongPackageNameToFilename(B->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
 const FString Copy=FPaths::ProjectSavedDir()/TEXT("MusicStartupFade/Backup/BP_VTG_AudioManager.before-delay.uasset");
 if(!IFileManager::Get().FileExists(*Copy))check(IFileManager::Get().Copy(*Copy,*File,false)==COPY_OK);
 if(FBlueprintEditorUtils::FindNewVariableIndex(B,TEXT("MusicStartDelay"))==INDEX_NONE)Member(B,TEXT("MusicStartDelay"),Float(),TEXT("1.5"));
 FBlueprintEditorUtils::SetBlueprintVariableCategory(B,TEXT("MusicStartDelay"),nullptr,FText::FromString(TEXT("Music")));
 FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,TEXT("MusicStartDelay"),nullptr,TEXT("DisplayName"),TEXT("音乐启动延迟（秒） / Music Start Delay"));
 FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,TEXT("MusicStartDelay"),nullptr,TEXT("ToolTip"),TEXT("开场自动播放音乐前等待的秒数，默认 1.5。0 为立即开始；淡入时长从延迟结束后计算。"));
 for(const TCHAR* Name:{TEXT("ClampMin"),TEXT("UIMin")})FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,TEXT("MusicStartDelay"),nullptr,Name,TEXT("0"));
 Compile(B);
 auto* G=FBlueprintEditorUtils::FindEventGraph(B);check(G);UK2Node_Event* Begin=nullptr;
 for(UEdGraphNode* Node:G->Nodes)if(auto* Event=Cast<UK2Node_Event>(Node))if(Event->EventReference.GetMemberName()==TEXT("ReceiveBeginPlay"))Begin=Event;
 check(Begin);auto* Seq=CastChecked<UK2Node_ExecutionSequence>(P(Begin,TEXT("then"))->LinkedTo[0]->GetOwningNode());
 auto* Old=P(Seq,TEXT("then_0"))->LinkedTo[0]->GetOwningNode();P(Seq,TEXT("then_0"))->BreakAllPinLinks();
 TSet<UEdGraphNode*> Retire;
 TFunction<void(UEdGraphNode*)> GatherOld=[&](UEdGraphNode* Node){
  if(Node==Seq || Retire.Contains(Node))return;Retire.Add(Node);
  for(auto* Pin:Node->Pins)
   if((Pin->Direction==EGPD_Output && Pin->PinType.PinCategory==UEdGraphSchema_K2::PC_Exec) ||
      (Pin->Direction==EGPD_Input && Pin->PinType.PinCategory!=UEdGraphSchema_K2::PC_Exec))
    for(auto* Link:Pin->LinkedTo)GatherOld(Link->GetOwningNode());
 };
 GatherOld(Old);for(auto* Node:Retire)FBlueprintEditorUtils::RemoveNode(B,Node,true);
 auto* Schedule=Call(G,UVTGMusicStartupLibrary::StaticClass(),TEXT("ScheduleStartupMusic"),Seq->NodePosX+300,Seq->NodePosY-300);
 L(Seq,TEXT("then_0"),Schedule,TEXT("execute"));
 const TPair<const TCHAR*,const TCHAR*> Inputs[]={{TEXT("AC_Music"),TEXT("Audio")},{TEXT("MusicStartDelay"),TEXT("Delay")},{TEXT("MusicFadeInEnabled"),TEXT("FadeEnabled")},{TEXT("MusicFadeInDuration"),TEXT("FadeDuration")}};
 int Y=Seq->NodePosY+100;for(const auto& Pair:Inputs){auto* V=Var(G,Pair.Key,Seq->NodePosX+100,Y);Y+=100;L(V,Pair.Key,Schedule,Pair.Value);}
 for(UEdGraph* Graph:B->FunctionGraphs)if(Graph->GetFName()==TEXT("Audio_PlayMusic") || Graph->GetFName()==TEXT("Audio_StopMusic"))
 {
  UK2Node_CallFunction* Action=nullptr;bool Installed=false;
  for(UEdGraphNode* Node:Graph->Nodes)if(auto* C=Cast<UK2Node_CallFunction>(Node))
  {if(C->FunctionReference.GetMemberName()==TEXT("CancelStartupMusic"))Installed=true;if(C->FunctionReference.GetMemberName()==(Graph->GetFName()==TEXT("Audio_PlayMusic")?TEXT("Stop"):TEXT("FadeOut")))Action=C;}
  if(Installed)continue;check(Action);
  auto* Cancel=Call(Graph,UVTGMusicStartupLibrary::StaticClass(),TEXT("CancelStartupMusic"),Action->NodePosX-200,Action->NodePosY-200);
  auto* Track=Var(Graph,TEXT("AC_Music"),Action->NodePosX-350,Action->NodePosY-100);L(Track,TEXT("AC_Music"),Cancel,TEXT("Audio"));
  const auto Previous=P(Action,TEXT("execute"))->LinkedTo;P(Action,TEXT("execute"))->BreakAllPinLinks();
  for(auto* Pin:Previous)check(S()->TryCreateConnection(Pin,P(Cancel,TEXT("execute"))));L(Cancel,TEXT("then"),Action,TEXT("execute"));
 }
 Compile(B);Save(B);UE_LOG(LogTemp,Display,TEXT("MUSIC_START_DELAY_UPGRADE PASS default=1.5; manual play/stop cancel pending startup"));
}
void RefreshMusicStartupFadeLabels()
{
    auto* B=LoadObject<UBlueprint>(nullptr,*(Root+TEXT("BP_VTG_AudioManager"))); check(B);
    for(FName Name:{FName(TEXT("MusicFadeInEnabled")),FName(TEXT("MusicFadeInDuration"))})
    {
        check(FBlueprintEditorUtils::FindNewVariableIndex(B,Name)!=INDEX_NONE);
        FBlueprintEditorUtils::SetBlueprintVariableCategory(B,Name,nullptr,FText::FromString(TEXT("Music")));
    }
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,TEXT("MusicFadeInEnabled"),nullptr,TEXT("DisplayName"),TEXT("开场音乐淡入 / Music Fade In"));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,TEXT("MusicFadeInDuration"),nullptr,TEXT("DisplayName"),TEXT("淡入时长（秒） / Fade In Duration"));
    Compile(B);Save(B);
}
// Only authors the manager Blueprint. Runtime playback uses standard engine nodes.
void SetupMusicStartupFade()
{
    auto* B=LoadObject<UBlueprint>(nullptr,*(Root+TEXT("BP_VTG_AudioManager"))); check(B);
    const FName Enabled=TEXT("MusicFadeInEnabled"), Duration=TEXT("MusicFadeInDuration");
    checkf(FBlueprintEditorUtils::FindNewVariableIndex(B,Enabled)==INDEX_NONE,
        TEXT("Music startup fade is already installed; use -MusicFadeVerify."));
    const FString File=FPackageName::LongPackageNameToFilename(B->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
    const FString Copy=FPaths::ProjectSavedDir()/TEXT("MusicStartupFade/Backup/BP_VTG_AudioManager.uasset");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Copy),true);
    if(!IFileManager::Get().FileExists(*Copy))check(IFileManager::Get().Copy(*Copy,*File,false)==COPY_OK);

    FEdGraphPinType Bool; Bool.PinCategory=UEdGraphSchema_K2::PC_Boolean;
    Member(B,*Enabled.ToString(),Bool,TEXT("true"));
    Member(B,*Duration.ToString(),Float(),TEXT("1.0"));
    for(FName Name:{Enabled,Duration})
        FBlueprintEditorUtils::SetBlueprintVariableCategory(B,Name,nullptr,FText::FromString(TEXT("VTG Audio|Music")));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,Enabled,nullptr,TEXT("DisplayName"),TEXT("Music Fade In Enabled"));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,Enabled,nullptr,TEXT("ToolTip"),TEXT("Fade in AC_Music when this manager begins play. Requires AC_Music Auto Activate. Does not change Audio_PlayMusic FadeTime."));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,Duration,nullptr,TEXT("ToolTip"),TEXT("Startup music fade duration in seconds. Zero plays immediately. Does not delay the start of music."));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,Duration,nullptr,TEXT("ClampMin"),TEXT("0.0"));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,Duration,nullptr,TEXT("UIMin"),TEXT("0.0"));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,Duration,nullptr,TEXT("Units"),TEXT("s"));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(B,Duration,nullptr,TEXT("EditCondition"),Enabled.ToString());
    Compile(B);

    auto* G=FBlueprintEditorUtils::FindEventGraph(B); check(G);
    UK2Node_Event* Begin=nullptr;
    for(UEdGraphNode* N:G->Nodes)if(auto* E=Cast<UK2Node_Event>(N))
        if(E->EventReference.GetMemberName()==TEXT("ReceiveBeginPlay"))Begin=E;
    if(!Begin)Begin=Event(G,AActor::StaticClass(),TEXT("ReceiveBeginPlay"));
    const auto Old=P(Begin,TEXT("then"))->LinkedTo;
    P(Begin,TEXT("then"))->BreakAllPinLinks();
    auto* Seq=Add<UK2Node_ExecutionSequence>(G,Begin->NodePosX+240,Begin->NodePosY); Seq->AllocateDefaultPins();
    L(Begin,TEXT("then"),Seq,TEXT("execute"));
    for(auto* Next:Old)check(S()->TryCreateConnection(P(Seq,TEXT("then_1")),Next));
    const int X=Seq->NodePosX+260, Y=Seq->NodePosY-500;
    auto* Toggle=Var(G,*Enabled.ToString(),X-100,Y+180);
    auto* Branch=Add<UK2Node_IfThenElse>(G,X,Y); Branch->AllocateDefaultPins();
    L(Seq,TEXT("then_0"),Branch,TEXT("execute")); L(Toggle,*Enabled.ToString(),Branch,TEXT("Condition"));
    auto* Track=Var(G,TEXT("AC_Music"),X,Y+400);
    auto* Auto=Add<UK2Node_VariableGet>(G,X+200,Y+180);
    Auto->VariableReference.SetExternalMember(TEXT("bAutoActivate"),UActorComponent::StaticClass()); Auto->AllocateDefaultPins();
    L(Track,TEXT("AC_Music"),Auto,TEXT("self"));
    auto* AutoBranch=Add<UK2Node_IfThenElse>(G,X+300,Y); AutoBranch->AllocateDefaultPins();
    L(Branch,TEXT("then"),AutoBranch,TEXT("execute")); L(Auto,TEXT("bAutoActivate"),AutoBranch,TEXT("Condition"));
    auto* Sound=Add<UK2Node_VariableGet>(G,X+400,Y+350);
    Sound->VariableReference.SetExternalMember(TEXT("Sound"),UAudioComponent::StaticClass()); Sound->AllocateDefaultPins();
    L(Track,TEXT("AC_Music"),Sound,TEXT("self"));
    auto* Valid=Gate(G,Sound,TEXT("Sound"),X+650,Y);
    L(AutoBranch,TEXT("then"),Valid,TEXT("execute"));
    auto* Stop=Call(G,UAudioComponent::StaticClass(),TEXT("Stop"),X+900,Y);
    L(Valid,TEXT("then"),Stop,TEXT("execute")); L(Track,TEXT("AC_Music"),Stop,TEXT("self"));
    auto* Fade=Call(G,UAudioComponent::StaticClass(),TEXT("FadeIn"),X+1150,Y);
    L(Stop,TEXT("then"),Fade,TEXT("execute")); L(Track,TEXT("AC_Music"),Fade,TEXT("self"));
    auto* Time=Var(G,*Duration.ToString(),X+650,Y+550);
    auto* Clamp=Call(G,UKismetMathLibrary::StaticClass(),TEXT("FMax"),X+900,Y+350);
    L(Time,*Duration.ToString(),Clamp,TEXT("A")); D(Clamp,TEXT("B"),TEXT("0"));
    L(Clamp,TEXT("ReturnValue"),Fade,TEXT("FadeInDuration")); D(Fade,TEXT("FadeVolumeLevel"),TEXT("1"));
    Branch->NodeComment=TEXT("Startup music only. Auto Activate off or no Sound: leave the channel alone. Existing BeginPlay logic continues on Then 1. Manual Audio_PlayMusic retains its FadeTime.");
    Branch->bCommentBubbleVisible=true;
    Compile(B); Save(B);
    UE_LOG(LogTemp,Display,TEXT("MUSIC_STARTUP_FADE installed: enabled=true duration=1 second"));
}

bool VerifyMusicStartupFade()
{
    auto* B=LoadObject<UBlueprint>(nullptr,*(Root+TEXT("BP_VTG_AudioManager"))); check(B);
    auto* Child=LoadObject<UBlueprint>(nullptr,*(Root+TEXT("Example/BP_VTG_AudioManager_Example"))); check(Child);
    for(auto* BP:{B,Child})
    {
        FCompilerResultsLog Log;
        FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipGarbageCollection,&Log);
        checkf(Log.NumErrors==0 && Log.NumWarnings==0,TEXT("Music manager must compile cleanly: %s"),*BP->GetPathName());
        auto* Toggle=FindFProperty<FBoolProperty>(BP->GeneratedClass,TEXT("MusicFadeInEnabled"));
        auto* Time=FindFProperty<FFloatProperty>(BP->GeneratedClass,TEXT("MusicFadeInDuration"));
        check(Toggle && Time && Toggle->GetPropertyValue_InContainer(BP->GeneratedClass->GetDefaultObject()));
        check(Time->GetPropertyValue_InContainer(BP->GeneratedClass->GetDefaultObject())==1.f);
        check(!Toggle->HasAnyPropertyFlags(CPF_DisableEditOnInstance) && !Time->HasAnyPropertyFlags(CPF_DisableEditOnInstance));
    }
    auto* G=FBlueprintEditorUtils::FindEventGraph(B); check(G);
    UK2Node_Event* Begin=nullptr; UK2Node_CallFunction* Fade=nullptr;
    for(UEdGraphNode* N:G->Nodes)
    {
        if(auto* E=Cast<UK2Node_Event>(N))if(E->EventReference.GetMemberName()==TEXT("ReceiveBeginPlay"))Begin=E;
        if(auto* C=Cast<UK2Node_CallFunction>(N))if(C->FunctionReference.GetMemberName()==TEXT("ScheduleStartupMusic"))Fade=C;
    }
    check(Begin && Fade && P(Begin,TEXT("then"))->LinkedTo.Num()==1);
    auto* Seq=CastChecked<UK2Node_ExecutionSequence>(P(Begin,TEXT("then"))->LinkedTo[0]->GetOwningNode());
    check(P(Seq,TEXT("then_0"))->LinkedTo[0]->GetOwningNode()==Fade);
    auto* Delay=FindFProperty<FFloatProperty>(B->GeneratedClass,TEXT("MusicStartDelay"));
    check(Delay && Delay->GetPropertyValue_InContainer(B->GeneratedClass->GetDefaultObject())==1.5f);
    check(P(Fade,TEXT("Delay"))->LinkedTo.Num()==1 && P(Fade,TEXT("FadeEnabled"))->LinkedTo.Num()==1 && P(Fade,TEXT("FadeDuration"))->LinkedTo.Num()==1);
    UE_LOG(LogTemp,Display,TEXT("MUSIC_STARTUP_FADE PASS defaults, instance editing, delayed startup and fade wiring"));
    return true;
}
}
