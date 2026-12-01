using UnrealBuildTool;
using System.Collections.Generic;

public class DiaphragmPachinkoTarget : TargetRules
{
	public DiaphragmPachinkoTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("DiaphragmPachinko");
	}
}
