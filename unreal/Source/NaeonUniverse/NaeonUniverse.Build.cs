using UnrealBuildTool;

// The star system in an Unreal world: planets, sky, locations.
public class NaeonUniverse : ModuleRules
{
	public NaeonUniverse(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Every file compiles alone: a missing include shows up here and not after the next new file.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "NaeonCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ProceduralMeshComponent", "RenderCore", "RHI" });
	}
}
