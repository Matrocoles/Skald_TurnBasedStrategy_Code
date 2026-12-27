// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class Skald : ModuleRules
{
        public Skald(ReadOnlyTargetRules Target) : base(Target)
        {
                PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

                RuntimeDependencies.Add("$(ProjectDir)/Content/SkaldHUD/Frame.jpg", StagedFileType.UFS);

                RuntimeDependencies.Add("$(ProjectDir)/Content/SkaldHUD/Commands.jpg", StagedFileType.UFS);
                if (System.IO.File.Exists(System.IO.Path.Combine(ModuleDirectory, "../../Content/SkaldHUD/SkaldRelics.png")))
                    RuntimeDependencies.Add("$(ProjectDir)/Content/SkaldHUD/SkaldRelics.png", StagedFileType.UFS);
                if (System.IO.File.Exists(System.IO.Path.Combine(ModuleDirectory, "../../Content/SkaldHUD/FateAtlas.png")))
                    RuntimeDependencies.Add("$(ProjectDir)/Content/SkaldHUD/FateAtlas.png", StagedFileType.UFS);
                if (System.IO.File.Exists(System.IO.Path.Combine(ModuleDirectory, "../../Content/SkaldHUD/SkaldLionIron.png")))
                    RuntimeDependencies.Add("$(ProjectDir)/Content/SkaldHUD/SkaldLionIron.png", StagedFileType.UFS);
                if (System.IO.File.Exists(System.IO.Path.Combine(ModuleDirectory, "../../Content/SkaldHUD/SkaldRunebound.png")))
                    RuntimeDependencies.Add("$(ProjectDir)/Content/SkaldHUD/SkaldRunebound.png", StagedFileType.UFS);
                if (System.IO.File.Exists(System.IO.Path.Combine(ModuleDirectory, "../../Content/SkaldHUD/SkaldOmenwood.png")))
                    RuntimeDependencies.Add("$(ProjectDir)/Content/SkaldHUD/SkaldOmenwood.png", StagedFileType.UFS);

                PublicDependencyModuleNames.AddRange(new string[]
                {
                        "Core",
                        "CoreUObject",
                        "Engine",
                        "InputCore",
                        "AIModule",
                        // Required for runtime widget construction/input helpers
                        "UMG",
                        "Slate",
                        "SlateCore",
                        // Required for ENetworkFailure enum used in USkaldGameInstance
                        "NetCore",
                        "GameplayCameras",
                        "SkaldDice"
                });

                PrivateDependencyModuleNames.AddRange(new string[]
                {
                        "CoreUObject",
                        "Engine",
                        "Slate",
                        "SlateCore",
                        "UMG",
                        // Required for LogHandshake and LogNetPartialBunch logging categories
                        "PacketHandler",
                        "RenderCore",
                        "RHI",
                        "OnlineSubsystem",
                        "OnlineSubsystemUtils",
                        "Landscape",
                        "AssetRegistry",
                        "Niagara",
                        "GameplayCameras"
                });

                PrivateIncludePaths.AddRange(new string[]
                {
                        ModuleDirectory
                });

                if (Target.bBuildEditor)
                {
                        PrivateDependencyModuleNames.Add("UnrealEd");
                }

                // To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
        }
}
