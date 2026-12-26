using UnrealBuildTool;

public class IronDunesTarget : TargetRules
{
	public IronDunesTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("IronDunes");
	}
}
