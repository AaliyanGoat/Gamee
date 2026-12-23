using UnrealBuildTool;

public class Gamee : ModuleRules
{
	public Gamee(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "PhysicsCore", "Slate", "SlateCore", "ProceduralMeshComponent", "AudioMixer", "RenderCore", "RHI"
		});
	}
}
