#pragma once
#include "CoreMinimal.h"

class UTexture2D;

/**
 * Dialogue portraits (textures named "Avt_...") must be fully loaded the moment they show,
 * otherwise a packaged build draws a blurry low mip first. Every freshly imported Avt_ texture
 * gets: Texture Group = UI, Never Stream, No Mipmaps, Maximum Texture Size = 1024.
 * Only textures still on the default "World" group are touched, so a reimport keeps hand edits.
 */
namespace VTGPortraitImport
{
/** True if the settings were changed. */
bool Apply(UTexture2D* Texture);

void Startup();
void Shutdown();
}
