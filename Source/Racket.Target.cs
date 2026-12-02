using UnrealBuildTool;
using System.Collections.Generic;

public class RacketTarget : TargetRules
{
	public RacketTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Racket");
	}
}
