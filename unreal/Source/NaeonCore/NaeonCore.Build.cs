using UnrealBuildTool;

// Rules of the game without engine headers. Also built by CMake, see unreal/Tests/NaeonCore.
public class NaeonCore : ModuleRules
{
	public NaeonCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		// A Linux server and a Windows client have to build the same ground.
		FPSemantics = FPSemanticsMode.Precise;
		PrivateDependencyModuleNames.Add("Core");
	}
}
