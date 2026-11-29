#include "Save/VTGSaveCoordinator.h"
#include "Kismet/GameplayStatics.h"
#include "NarrativeSaveGame.h"

UVTGSlotManifest* UVTGSaveCoordinator::ReadSlotManifest(int32 Slot) const
{
 for(const FString& Name:{ManifestSlotName(Slot),ManifestSlotName(Slot)+TEXT("_Previous")})
 {
  if(!UGameplayStatics::DoesSaveGameExist(Name,0))continue;
  auto* M=Cast<UVTGSlotManifest>(UGameplayStatics::LoadGameFromSlot(Name,0));
  if(!M || !M->Meta.bIsValid || M->Meta.SlotIndex!=Slot)continue;
  const FString Payload=M->PayloadSaveName.IsEmpty()?SaveSlotName(Slot):M->PayloadSaveName;
  auto* Data=Cast<UVTGSaveGame>(UGameplayStatics::LoadGameFromSlot(Payload,0));
  if(!Data || !Data->Meta.bIsValid || Data->Meta.SlotIndex!=Slot || Data->Meta.SaveTimeUtc!=M->Meta.SaveTimeUtc || Data->Meta.LevelName!=M->Meta.LevelName)continue;
  if(!M->NarrativePayloadSaveName.IsEmpty() && !UGameplayStatics::DoesSaveGameExist(M->NarrativePayloadSaveName,0))continue;
  return M;
 }
 return nullptr;
}

UVTGSaveGame* UVTGSaveCoordinator::ReadSlotSnapshot(int32 Slot) const
{
 if(auto* M=ReadSlotManifest(Slot))return Cast<UVTGSaveGame>(UGameplayStatics::LoadGameFromSlot(M->PayloadSaveName.IsEmpty()?SaveSlotName(Slot):M->PayloadSaveName,0));
 // Legacy true saves did not require a manifest for loading.
 return Cast<UVTGSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName(Slot),0));
}

FString UVTGSaveCoordinator::ReadNarrativeSaveName(int32 Slot) const
{
 if(auto* M=ReadSlotManifest(Slot);M && !M->PayloadSaveName.IsEmpty())return M->NarrativePayloadSaveName;
 return NarrativeSaveName(Slot);
}

bool UVTGSaveCoordinator::SaveFakeManualSlot(int32 Slot,FText& Result)
{
 auto AllowWrite=[&](const FString& Name)
 {
#if WITH_DEV_AUTOMATION_TESTS
  if(FakeSaveFailWriteForTest && FakeSaveFailWriteForTest(Name))return false;
#endif
  return true;
 };
 // Inventory is already embedded in UVTGSaveGame. Unknown Blueprint save participants need a copy adapter.
 if(OnSaveSubsystems.IsBound() || OnLoadSubsystems.IsBound())
 {Result=NSLOCTEXT("VTGTerminal","FakeSaveExternalSubsystem","Saving is unavailable for this checkpoint.");return false;}
 UVTGSaveGame* Source=nullptr;int32 SourceSlot=INDEX_NONE;
 for(int32 Candidate=0;Candidate<MaxSlots;++Candidate)
 {
  if(Candidate!=AutoSaveSlot && !IsStoryAutoSaveSlot(Candidate))continue;
  auto* M=ReadSlotManifest(Candidate);if(!M)continue;
  auto* Data=ReadSlotSnapshot(Candidate);
  if(!Data || Data->Meta.SaveVersion>VTG_SAVE_VERSION || Data->Meta.LevelName.IsEmpty())continue;
  if(!CurrentRunId.IsValid() || Data->Meta.RunId!=CurrentRunId)continue;
  const FString Narrative=ReadNarrativeSaveName(Candidate);
  if(!Narrative.IsEmpty() && UGameplayStatics::DoesSaveGameExist(Narrative,0))
  {
   TArray<uint8> Bytes;
   if(!UGameplayStatics::LoadDataFromSlot(Bytes,Narrative,0) || !Cast<UNarrativeSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes)))continue;
  }
  if(!Source || Data->Meta.SaveTimeUtc>Source->Meta.SaveTimeUtc){Source=Data;SourceSlot=Candidate;}
 }
 if(!Source){Result=NSLOCTEXT("VTGTerminal","FakeSaveNoAuto","No automatic checkpoint is available yet. Reach a checkpoint before saving.");return false;}
 TArray<uint8> NarrativeBytes;
 const FString SourceNarrative=ReadNarrativeSaveName(SourceSlot);
 const bool HasNarrative=!SourceNarrative.IsEmpty() && UGameplayStatics::DoesSaveGameExist(SourceNarrative,0);
 if(HasNarrative && (!UGameplayStatics::LoadDataFromSlot(NarrativeBytes,SourceNarrative,0) || !Cast<UNarrativeSaveGame>(UGameplayStatics::LoadGameFromMemory(NarrativeBytes))))
 {Result=NSLOCTEXT("VTGTerminal","FakeSaveInvalidAuto","The automatic checkpoint could not be read. Please reach another checkpoint.");return false;}
 const FString Prefix=FString::Printf(TEXT("VTG_Manual_%d_%s"),Slot,*FGuid::NewGuid().ToString(EGuidFormats::Digits));
 auto* Copy=DuplicateObject<UVTGSaveGame>(Source,this);
 Copy->Meta.SlotIndex=Slot;Copy->Meta.DisplayLabel=FString::Printf(TEXT("Manual Save %02d"),Slot);
 Copy->Meta.bIsFakeManualSave=true;Copy->Meta.SourceAutoSlot=SourceSlot;
 auto* Manifest=NewObject<UVTGSlotManifest>();Manifest->Meta=Copy->Meta;Manifest->PayloadSaveName=Prefix;
 if(HasNarrative)Manifest->NarrativePayloadSaveName=Prefix+TEXT("_Narrative");
 auto Fail=[&](){UGameplayStatics::DeleteGameInSlot(Prefix,0);if(HasNarrative)UGameplayStatics::DeleteGameInSlot(Manifest->NarrativePayloadSaveName,0);Result=NSLOCTEXT("VTGTerminal","WriteFailed","The save could not be written. Please try again.");return false;};
 if(!AllowWrite(Prefix) || !UGameplayStatics::SaveGameToSlot(Copy,Prefix,0))return Fail();
 if(HasNarrative && (!AllowWrite(Manifest->NarrativePayloadSaveName) || !UGameplayStatics::SaveDataToSlot(NarrativeBytes,Manifest->NarrativePayloadSaveName,0)))return Fail();
 // Stage immutable payloads first. Keep the previous committed manifest as a recovery pointer:
 // a crash during either manifest write always leaves one complete, independent generation.
 auto* Old=ReadSlotManifest(Slot);
 const FString PreviousName=ManifestSlotName(Slot)+TEXT("_Previous");
 auto* Older=UGameplayStatics::DoesSaveGameExist(PreviousName,0)?Cast<UVTGSlotManifest>(UGameplayStatics::LoadGameFromSlot(PreviousName,0)):nullptr;
 if(Old && (!AllowWrite(ManifestSlotName(Slot)+TEXT("_Previous")) || !UGameplayStatics::SaveGameToSlot(Old,ManifestSlotName(Slot)+TEXT("_Previous"),0)))return Fail();
 if(!AllowWrite(ManifestSlotName(Slot)) || !UGameplayStatics::SaveGameToSlot(Manifest,ManifestSlotName(Slot),0))return Fail();
 if(Older && !Older->PayloadSaveName.IsEmpty() && (!Old || Older->PayloadSaveName!=Old->PayloadSaveName))
 {UGameplayStatics::DeleteGameInSlot(Older->PayloadSaveName,0);if(!Older->NarrativePayloadSaveName.IsEmpty())UGameplayStatics::DeleteGameInSlot(Older->NarrativePayloadSaveName,0);}
 UE_LOG(LogTemp,Display,TEXT("FAKE_MANUAL_SAVE slot=%d source=%d checkpoint=%s map=%s; world not sampled"),Slot,SourceSlot,*Copy->Meta.SaveTimeUtc.ToIso8601(),*Copy->Meta.LevelName);
 OnSlotSaved.Broadcast(Slot);
 Result=FText::Format(NSLOCTEXT("VTGTerminal","Success","Saved to slot {0}."),FText::AsNumber(Slot));return true;
}
