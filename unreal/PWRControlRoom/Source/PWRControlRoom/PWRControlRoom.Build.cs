// Copyright Caedmon Crosby. PWR plant simulator.
using UnrealBuildTool;

public class PWRControlRoom : ModuleRules
{
	public PWRControlRoom(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AIModule", "NavigationSystem", "UMG", "Slate", "SlateCore", "ApplicationCore", "MoviePlayer", "RHI", "ProceduralMeshComponent", "Sockets", "Networking", "HTTP", "WebSockets", "Json", "JsonUtilities"
		});
	}
}
