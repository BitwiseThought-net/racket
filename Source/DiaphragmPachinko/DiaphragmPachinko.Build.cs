using UnrealBuildTool;

public class DiaphragmPachinko : ModuleRules
{
	public DiaphragmPachinko(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore",
			"RenderCore",        // GWhiteTexture for filled rectangles
			"AudioCaptureCore"   // microphone capture (needs the AudioCapture plugin enabled)
		});
	}
}
