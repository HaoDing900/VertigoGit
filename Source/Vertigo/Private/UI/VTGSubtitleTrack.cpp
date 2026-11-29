#include "UI/VTGSubtitleTrack.h"
#include "Styling/CoreStyle.h"
UMovieSceneVTGSubtitleTrack::UMovieSceneVTGSubtitleTrack(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer)
{
    SubtitleFont=FCoreStyle::GetDefaultFontStyle(TEXT("Regular"),28);
    SpeakerFont=FCoreStyle::GetDefaultFontStyle(TEXT("Regular"),22);
}
UMovieSceneSection* UMovieSceneVTGSubtitleTrack::CreateNewSection()
{
    auto* Section=NewObject<UMovieSceneVTGSubtitleSection>(this,NAME_None,RF_Transactional);
    // Unique localization keys are assigned when authoring sections in the editor.
    // ChangeKey is editor-only in UE 5.3; cooked sections retain their saved text.
#if WITH_EDITOR
    Section->Text=FText::ChangeKey(TEXT("VTG.Subtitles"),FGuid::NewGuid().ToString(),FText::FromString(TEXT("字幕文本")));
#else
    Section->Text=FText::FromString(TEXT("字幕文本"));
#endif
    return Section;
}
