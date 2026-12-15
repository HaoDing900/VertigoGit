#pragma once

#include "CoreMinimal.h"
#include "Engine/Font.h"

/**
 * The font of the terminal, the info / tutorial cards and the action HUD: Archivo, with Noto Sans SC underneath for
 * Chinese. One place, so those screens change together. Dialogue, menus and the weapon dial still use Noto directly.
 */
namespace VTGUIFont
{
/** Weight: Thin, Light, Regular, Medium, SemiBold, Bold or ExtraBold. */
inline UFont* Get(const TCHAR* Weight)
{
	return LoadObject<UFont>(nullptr, *FString::Printf(TEXT("/Game/Fonts/Archivo/Archivo-%s_Font"), Weight));
}
}
