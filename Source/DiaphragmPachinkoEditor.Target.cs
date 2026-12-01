using UnrealBuildTool;
using System.Collections.Generic;

public class DiaphragmPachinkoEditorTarget : TargetRules
{
	public DiaphragmPachinkoEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("DiaphragmPachinko");
	}
}
