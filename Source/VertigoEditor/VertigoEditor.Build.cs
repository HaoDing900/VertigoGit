using UnrealBuildTool;

public class VertigoEditor : ModuleRules
{
	public VertigoEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false; // Editor commandlets have independent file-local helpers.
        PrivateDependencyModuleNames.Add("MaterialEditor");
        PrivateDependencyModuleNames.Add("CinematicCamera");

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.Add("Sequencer");
        PrivateDependencyModuleNames.Add("MovieSceneTools");
        PrivateDependencyModuleNames.Add("Json");
        PrivateDependencyModuleNames.Add("ContentBrowser");
        PrivateDependencyModuleNames.Add("ToolMenus");
        PrivateDependencyModuleNames.Add("WorkspaceMenuStructure");
        PrivateDependencyModuleNames.Add("GraphEditor");
        PrivateDependencyModuleNames.AddRange(new string[] { "Kismet", "Settings", "DeveloperSettings" });
        PrivateDependencyModuleNames.Add("MessageLog");
        PrivateDependencyModuleNames.Add("LevelEditor");
        PrivateDependencyModuleNames.Add("InventorySystemX");
        PrivateDependencyModuleNames.Add("NarrativeDialogueEditor");
        PrivateDependencyModuleNames.Add("NarrativeQuestEditor");
        PrivateDependencyModuleNames.Add("ApplicationCore");
        PrivateDependencyModuleNames.Add("AudioEditor");
        PrivateDependencyModuleNames.AddRange(new string[] { "NiagaraAnimNotifies", "NiagaraCore", "NiagaraEditor" });
        PrivateDependencyModuleNames.AddRange(new string[] { "SkeletalMeshUtilitiesCommon", "TargetPlatform" });
		PrivateDependencyModuleNames.AddRange(new string[] { "CommonUI", "CommonInput", "GameplayTags", "NarrativeCommonUI", "InputCore", "Slate", "SlateCore", "UnrealEd", "EditorSubsystem", "PropertyEditor", "Vertigo", "Narrative", "ImageCore", "BlueprintGraph", "KismetCompiler", "EnhancedInput", "UMG", "UMGEditor", "MovieScene", "LevelSequence", "MovieSceneTracks", "Niagara", "AssetTools", "AssetRegistry", "AIModule", "RenderCore", "SlateRHIRenderer", "AnimGraph", "AnimGraphRuntime", "NavigationSystem" });
	}
}
