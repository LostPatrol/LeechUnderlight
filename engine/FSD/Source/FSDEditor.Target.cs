// Compile the editor target under the project's stock script module name.
using UnrealBuildTool;

public class FSDEditorTarget : TargetRules
{
    // Build the UE 4.27 editor commandlet.
    public FSDEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("FSD");
    }
}
