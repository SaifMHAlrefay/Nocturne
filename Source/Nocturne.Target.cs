using UnrealBuildTool;
using System.Collections.Generic;

public class NocturneTarget : TargetRules
{
	public NocturneTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Nocturne");
	}
}
