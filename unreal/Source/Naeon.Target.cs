using UnrealBuildTool;

public class NaeonTarget : TargetRules
{
	public NaeonTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "NaeonCore", "NaeonUniverse", "NaeonGame" });
	}
}
