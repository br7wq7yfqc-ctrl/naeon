using UnrealBuildTool;

// Ways to play in the shared world and everything a player sees and controls.
public class NaeonGame : ModuleRules
{
	public NaeonGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Every file compiles alone: a missing include shows up here and not after the next new file.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "EnhancedInput", "NaeonCore", "NaeonUniverse" });
		PrivateDependencyModuleNames.AddRange(new string[] { "InputCore", "SlateCore", "ImageWriteQueue", "ImageWrapper" });
	}
}
