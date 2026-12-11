// Link the editor graph and registry modules used during authoring.
using UnrealBuildTool;

public class FSD : ModuleRules
{
    // Use only stock engine modules for authoring the Pak.
    public FSD(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "BlueprintGraph",
            "KismetCompiler", "AssetRegistry"
        });
    }
}
