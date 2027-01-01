using UnrealBuildTool;

public class NaeonEditorTarget : TargetRules
{
	public NaeonEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "NaeonCore", "NaeonUniverse", "NaeonGame" });
	}
}
