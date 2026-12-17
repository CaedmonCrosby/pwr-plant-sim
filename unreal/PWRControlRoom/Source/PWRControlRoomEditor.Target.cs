// Copyright Caedmon Crosby. PWR plant simulator.
using UnrealBuildTool;
using System.Collections.Generic;

public class PWRControlRoomEditorTarget : TargetRules
{
	public PWRControlRoomEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("PWRControlRoom");
	}
}
