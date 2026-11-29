using UnrealBuildTool;
using System.IO;

public class Vertigo : ModuleRules
{
	public Vertigo(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "UMG", "MovieScene", "Narrative", "InventorySystemX", "CommonUI", "NarrativeCommonUI" });
        PrivateDependencyModuleNames.Add("MovieSceneTracks");
        PrivateDependencyModuleNames.Add("MediaAssets");
        PublicDependencyModuleNames.Add("EnhancedInput");
        PrivateDependencyModuleNames.AddRange(new string[] { "CommonInput", "NavigationSystem", "AIModule" });
        PublicDependencyModuleNames.Add("DeveloperSettings");

		// "Narrative" lets the SaveCoordinator drive the Narrative plugin's own Save/Load in C++.
		// "InventorySystemX" lets it save the player's inventory (FInventorySaveData is in its public headers).
		// "MoviePlayer" (+ Slate/UMG) drives the tunnel loading-screen transitions.
		PrivateDependencyModuleNames.AddRange(new string[] { "Narrative", "MoviePlayer", "Slate", "SlateCore", "UMG", "DeveloperSettings", "InputCore", "LevelSequence", "MovieScene", "Niagara", "PhysicsCore", "AudioMixer", "AssetRegistry" });

        // ImgMedia reads original image files, not cooked Texture2D packages.
        // Keep their project-relative paths and stage only frames as physical files.
        string MediaManifest = Path.GetFullPath(Path.Combine(ModuleDirectory, "../../Config/DemoMediaSequences.txt"));
        ExternalDependencies.Add(MediaManifest);
        foreach (string Line in File.ReadAllLines(MediaManifest))
        {
            string DirectoryPath = Line.Trim();
            if (DirectoryPath.Length == 0 || DirectoryPath.StartsWith("#")) continue;
            if (!DirectoryPath.StartsWith("Content/") || DirectoryPath.Contains(".."))
                throw new BuildException("Invalid image sequence directory: {0}", DirectoryPath);
            RuntimeDependencies.Add("$(ProjectDir)/" + DirectoryPath + "/*.png", StagedFileType.NonUFS);
        }
	}
}
