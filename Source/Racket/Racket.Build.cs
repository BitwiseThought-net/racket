using UnrealBuildTool;

public class Racket : ModuleRules
{
	public Racket(ReadOnlyTargetRules Target) : base(Target)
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
