using UnrealBuildTool;

public class IronDunesEditorTarget : TargetRules
{
	public IronDunesEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("IronDunes");
	}
}
