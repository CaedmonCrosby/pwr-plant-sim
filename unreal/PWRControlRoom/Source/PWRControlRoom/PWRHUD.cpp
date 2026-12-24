// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRHUD.h"
#include "PWRMenuWidget.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRNPC.h"
#include "PWRWeather.h"
#include "PWRSecurityPortal.h"
#include "PWRMultiplayer.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "ContentStreaming.h"
#include "ShaderCompiler.h"
#include "Sound/SoundWave.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundWaveProcedural.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SWeakWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace PWRMenuCams
{
	struct FShot
	{
		const TCHAR* Caption;
		FVector EyeStartB;   // Blender metres (+X ocean, +Y Unit 3, +Z up)
		FVector EyeEndB;
		FVector LookStartB;
		FVector LookEndB;
		float FovDeg;
		float DurationSec;
	};

	// Hand-framed cinematic shots composed with the hero station on the open right two-thirds
	// and generous Pacific sky/horizon headroom so the Title Screen feels like cinema key art.
	static const FShot Shots[] = {
		{
			TEXT("COASTAL STATION OVERVIEW"),
			FVector(-215.f, -255.f,  68.f), FVector(-175.f, -270.f,  60.f),
			FVector(  15.f,   -6.f,  26.f), FVector(  24.f,   12.f,  24.f),
			50.f, 18.f
		},
		{
			TEXT("TWIN CONTAINMENT DOMES"),
			FVector(-118.f, -188.f,  36.f), FVector( -88.f, -158.f,  34.f),
			FVector(  -4.f,  -10.f,  30.f), FVector(   6.f,   18.f,  31.f),
			52.f, 18.f
		},
		{
			TEXT("MAIN CONTROL ROOM  (LEVEL 2)"),
			FVector( -44.6f,  -7.2f, 23.35f), FVector( -44.6f,   7.2f, 23.35f),
			FVector( -30.5f,   2.2f, 22.30f), FVector( -30.5f,  -2.2f, 22.30f),
			62.f, 16.f
		},
		{
			TEXT("230 KV SWITCHYARD & PACIFIC COAST"),
			FVector(-190.f,  185.f,  62.f), FVector(-150.f,  205.f,  56.f),
			FVector(  14.f,  -12.f,  26.f), FVector(  24.f,  -28.f,  24.f),
			50.f, 18.f
		},
	};
	static constexpr int32 NumShots = UE_ARRAY_COUNT(Shots);

	static FVector BlenderToUE(const FVector& B)
	{
		return FVector(B.X * 100.f, -B.Y * 100.f, B.Z * 100.f);
	}
}

static FLinearColor HealthColor(float Damage01)
{
	if (Damage01 < 0.35f) return FLinearColor(0.22f, 0.85f, 0.35f, 0.95f);
	if (Damage01 < 0.70f) return FLinearColor(0.95f, 0.72f, 0.15f, 0.95f);
	return FLinearColor(0.95f, 0.20f, 0.15f, 0.95f);
}

APWRHUD::APWRHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void APWRHUD::BeginPlay()
{
	Super::BeginPlay();
	// Suppress all Unreal top-left debug/lighting/shader on-screen messages cleanly!
	GAreScreenMessagesEnabled = false;

	// Skip the Title Screen if we just launched/joined a Multiplayer shift, or if -nomenu / ExecCmds were passed
	bool bSkipFromMultiplayer = false;
	if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
	{
		if (GI->bSkipTitleMenuNextLoad)
		{
			GI->bSkipTitleMenuNextLoad = false;
			bSkipFromMultiplayer = true;
		}
	}
	if (GetWorld() && GetWorld()->GetNetMode() == NM_Client)
	{
		bSkipFromMultiplayer = true;
	}
	const TCHAR* Cmd = FCommandLine::Get();
	const bool bIsHeadlessOrShot = FParse::Param(Cmd, TEXT("nomenu")) || FString(Cmd).Contains(TEXT("ExecCmds="));
	const bool bSkipMenu = bSkipFromMultiplayer || bIsHeadlessOrShot;
	if (!bSkipMenu)
	{
		OpenMenu(true);
		// Hold a full-viewport pre-streaming loading curtain until terrain, textures & shaders finish loading
		// so the Main Menu opens straight onto crisp fully-rendered 3D visuals with ZERO checkerboard squares!
		StartLoadingCurtain();
	}
}

void APWRHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveLoadingCurtain();
	CloseChatInput();
	CloseMenu();
	if (MenuCamera && IsValid(MenuCamera))
	{
		MenuCamera->Destroy();
		MenuCamera = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void APWRHUD::StartLoadingCurtain()
{
	if (!GEngine || !GEngine->GameViewport || bLoadingCurtainActive) return;

	bLoadingCurtainActive = true;
	bLoadingCurtainFading = false;
	LoadingCurtainElapsed = 0.f;
	LoadingCurtainAlpha = 1.f;
	LoadingProgress = 0.20f;
	LoadingWarmupFrames = 0;
	LoadingPhaseText = FText::FromString(TEXT("STREAMING TERRAIN & FACILITY GEOMETRY..."));

	// Position the menu camera immediately so texture & World Partition streaming prioritizes the exact title vista!
	EnsureMenuCamera();
	UpdateMenuCameraTransform(0.f);

	// Kick synchronous async-load flush and full-res texture streaming around the title vista
	FlushAsyncLoading();
	IStreamingManager::Get().StreamAllResources(0.f);

	TWeakObjectPtr<APWRHUD> WeakThis(this);
	TSharedRef<SWidget> Overlay = UPWRGameInstance::BuildLiveLoadingOverlay(
		TAttribute<float>::CreateLambda([WeakThis]() {
			return WeakThis.IsValid() ? WeakThis->LoadingProgress : 1.f;
		}),
		TAttribute<FText>::CreateLambda([WeakThis]() {
			return WeakThis.IsValid() ? WeakThis->LoadingPhaseText : FText::GetEmpty();
		}),
		TAttribute<FLinearColor>::CreateLambda([WeakThis]() {
			const float A = WeakThis.IsValid() ? WeakThis->LoadingCurtainAlpha : 0.f;
			return FLinearColor(1.f, 1.f, 1.f, A);
		}));

	LoadingCurtainContainer = SNew(SBox)
		[
			Overlay
		];
	LoadingCurtainContainer->SetRenderOpacity(1.f);

	GEngine->GameViewport->AddViewportWidgetContent(LoadingCurtainContainer.ToSharedRef(), 999);
}

void APWRHUD::TickLoadingCurtain(float DeltaSeconds)
{
	if (!bLoadingCurtainActive) return;
	const float Dt = FMath::Clamp(DeltaSeconds, 0.001f, 0.1f);
	LoadingCurtainElapsed += Dt;
	++LoadingWarmupFrames;

	if (!bLoadingCurtainFading)
	{
		// Keep pumping resource streaming around the menu camera so every terrain tile & mipmap is sharp!
		if (LoadingWarmupFrames == 2 || LoadingWarmupFrames == 15 || LoadingWarmupFrames == 35)
		{
			IStreamingManager::Get().StreamAllResources(0.f);
		}

		int32 PendingShaders = 0;
#if WITH_EDITOR
		if (GShaderCompilingManager)
		{
			PendingShaders = GShaderCompilingManager->GetNumRemainingJobs();
		}
#endif
		const int32 WantingResources = IStreamingManager::Get().GetNumWantingResources();

		if (PendingShaders > 0)
		{
			LoadingPhaseText = FText::FromString(FString::Printf(TEXT("COMPILING SHADERS & MATERIALS (%d REMAINING)..."), PendingShaders));
			LoadingProgress = FMath::Clamp(0.30f + 0.35f * FMath::Min(1.f, LoadingCurtainElapsed / 5.f), 0.30f, 0.65f);
		}
		else if (WantingResources > 0 && LoadingCurtainElapsed < 6.5f)
		{
			LoadingPhaseText = FText::FromString(TEXT("STREAMING HIGH-RESOLUTION TERRAIN & FACILITY TEXTURES..."));
			LoadingProgress = FMath::Clamp(0.65f + 0.25f * FMath::Min(1.f, LoadingCurtainElapsed / 4.f), 0.65f, 0.90f);
		}
		else
		{
			LoadingPhaseText = FText::FromString(TEXT("FINALIZING LIGHTING & ATMOSPHERE..."));
			LoadingProgress = FMath::Clamp(0.85f + 0.15f * FMath::Min(1.f, LoadingCurtainElapsed / 2.6f), 0.85f, 1.0f);
		}

		const bool bMinWarmupDone = (LoadingCurtainElapsed >= 2.6f && LoadingWarmupFrames >= 20);
		const bool bGraphicsReady = (PendingShaders == 0 && WantingResources == 0);
		const bool bMaxTimeout = (LoadingCurtainElapsed >= 9.5f);

		if ((bMinWarmupDone && bGraphicsReady) || bMaxTimeout)
		{
			LoadingProgress = 1.0f;
			LoadingPhaseText = FText::FromString(TEXT("STATION READY"));
			bLoadingCurtainFading = true;
		}
	}
	else
	{
		LoadingCurtainAlpha = FMath::Max(0.f, LoadingCurtainAlpha - Dt * 2.2f);
		if (LoadingCurtainContainer.IsValid())
		{
			LoadingCurtainContainer->SetRenderOpacity(LoadingCurtainAlpha);
		}
		if (LoadingCurtainAlpha <= 0.001f)
		{
			RemoveLoadingCurtain();
		}
	}
}

void APWRHUD::RemoveLoadingCurtain()
{
	if (LoadingCurtainContainer.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(LoadingCurtainContainer.ToSharedRef());
	}
	LoadingCurtainContainer.Reset();
	bLoadingCurtainActive = false;
	bLoadingCurtainFading = false;
	LoadingCurtainAlpha = 0.f;
}

void APWRHUD::EnsureMenuCamera()
{
	UWorld* W = GetWorld();
	if (!W) return;
	if (!MenuCamera || !IsValid(MenuCamera))
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		MenuCamera = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
		if (MenuCamera && MenuCamera->GetCameraComponent())
		{
			MenuCamera->GetCameraComponent()->bConstrainAspectRatio = false;
			MenuCamera->GetCameraComponent()->SetFieldOfView(54.f);
		}
	}
}

void APWRHUD::UpdateMenuCameraTransform(float DeltaSeconds)
{
	if (!bMenuVisible || !bShowingMainMenu || !MenuCamera || !IsValid(MenuCamera)) return;

	const PWRMenuCams::FShot& S = PWRMenuCams::Shots[MenuCameraIndex % PWRMenuCams::NumShots];
	MenuCameraShotTime += FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
	if (MenuCameraShotTime >= S.DurationSec)
	{
		MenuCameraShotTime = 0.f;
		MenuCameraIndex = (MenuCameraIndex + 1) % PWRMenuCams::NumShots;
	}

	const PWRMenuCams::FShot& Cur = PWRMenuCams::Shots[MenuCameraIndex % PWRMenuCams::NumShots];
	const float RawAlpha = FMath::Clamp(MenuCameraShotTime / FMath::Max(1.f, Cur.DurationSec), 0.f, 1.f);
	// Smooth cosine S-curve glide (zero harsh starts or stops)
	const float Alpha = 0.5f - 0.5f * FMath::Cos(RawAlpha * PI);

	const FVector Eye  = PWRMenuCams::BlenderToUE(FMath::Lerp(Cur.EyeStartB,  Cur.EyeEndB,  Alpha));
	const FVector Look = PWRMenuCams::BlenderToUE(FMath::Lerp(Cur.LookStartB, Cur.LookEndB, Alpha));
	const FRotator Rot = (Look - Eye).Rotation();

	MenuCamera->SetActorLocationAndRotation(Eye, Rot, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCameraComponent* CC = MenuCamera->GetCameraComponent())
	{
		CC->SetFieldOfView(Cur.FovDeg);
	}

	// Keep the player controller locked onto the live cinematic Title Screen camera & keep pawn unobtrusive
	if (PlayerOwner)
	{
		if (PlayerOwner->GetViewTarget() != MenuCamera)
		{
			PlayerOwner->SetViewTarget(MenuCamera);
		}
		if (APawn* P = PlayerOwner->GetPawn())
		{
			if (!P->IsHidden()) P->SetActorHiddenInGame(true);
		}
	}
}

void APWRHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	GAreScreenMessagesEnabled = false;
	if (bLoadingCurtainActive)
	{
		TickLoadingCurtain(DeltaSeconds);
	}
	if (bMenuVisible && bShowingMainMenu)
	{
		EnsureMenuCamera();
		UpdateMenuCameraTransform(DeltaSeconds);
	}
	if (PendingShotCountdown >= 0.f)
	{
		PendingShotCountdown -= FMath::Clamp(DeltaSeconds, 0.001f, 0.1f);
		if (PendingShotCountdown < 0.f && !PendingShotPath.IsEmpty())
		{
			FScreenshotRequest::RequestScreenshot(PendingShotPath, true, false);
			PendingShotPath.Empty();
		}
	}
}

void APWRHUD::RequestDelayedUIScreenshot(const FString& OutPath, float DelaySec)
{
	PendingShotPath = OutPath;
	PendingShotCountdown = FMath::Max(0.5f, DelaySec);
}

int32 APWRHUD::GetMenuCameraCount() const
{
	return PWRMenuCams::NumShots;
}

FString APWRHUD::GetMenuCameraCaption() const
{
	const int32 Idx = FMath::Clamp(MenuCameraIndex, 0, PWRMenuCams::NumShots - 1);
	return FString::Printf(TEXT("CAM %02d / %02d   •   %s"), Idx + 1, PWRMenuCams::NumShots, PWRMenuCams::Shots[Idx].Caption);
}

void APWRHUD::NextMenuCamera()
{
	MenuCameraIndex = (MenuCameraIndex + 1) % PWRMenuCams::NumShots;
	MenuCameraShotTime = 0.f;
	UpdateMenuCameraTransform(0.f);
	PlayMenuSound(false);
}

void APWRHUD::PrevMenuCamera()
{
	MenuCameraIndex = (MenuCameraIndex - 1 + PWRMenuCams::NumShots) % PWRMenuCams::NumShots;
	MenuCameraShotTime = 0.f;
	UpdateMenuCameraTransform(0.f);
	PlayMenuSound(false);
}

void APWRHUD::SetMenuCameraIndex(int32 Index)
{
	MenuCameraIndex = ((Index % PWRMenuCams::NumShots) + PWRMenuCams::NumShots) % PWRMenuCams::NumShots;
	MenuCameraShotTime = 0.f;
	UpdateMenuCameraTransform(0.f);
}

void APWRHUD::PlayMenuSound(bool bConfirm)
{
	PlayUISound(bConfirm ? EPWRUISound::Click : EPWRUISound::Hover);
}

void APWRHUD::PlayUISound(EPWRUISound Sound)
{
	if (!GetWorld()) return;

	// Prevent rapid hover spam when sweeping the mouse quickly across adjacent buttons
	if (Sound == EPWRUISound::Hover || Sound == EPWRUISound::Slider)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now - LastHoverSoundTime < 0.042) return;
		LastHoverSoundTime = Now;
	}

	float VolMult = 0.85f;
	if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
	{
		VolMult = GI->GetEffectiveSfxVolume();
	}
	if (VolMult <= 0.005f) return;

	const TCHAR* AssetName = TEXT("ui_p2_hover");
	float Gain = 0.65f;
	switch (Sound)
	{
	case EPWRUISound::Hover:      AssetName = TEXT("ui_p2_hover");  Gain = 0.55f; break;
	case EPWRUISound::Click:      AssetName = TEXT("ui_p2_click");  Gain = 0.82f; break;
	case EPWRUISound::Back:       AssetName = TEXT("ui_p2_back");   Gain = 0.78f; break;
	case EPWRUISound::PanelOpen:  AssetName = TEXT("ui_p2_open");   Gain = 0.72f; break;
	case EPWRUISound::PanelClose: AssetName = TEXT("ui_p2_close");  Gain = 0.68f; break;
	case EPWRUISound::Tab:        AssetName = TEXT("ui_p2_tab");    Gain = 0.74f; break;
	case EPWRUISound::Slider:     AssetName = TEXT("ui_p2_slider"); Gain = 0.42f; break;
	}

	static TMap<FString, TWeakObjectPtr<USoundWave>> GUISoundCache;
	USoundWave* Loaded = nullptr;
	if (const TWeakObjectPtr<USoundWave>* Found = GUISoundCache.Find(AssetName))
	{
		if (Found->IsValid()) Loaded = Found->Get();
	}
	if (!Loaded)
	{
		const FString Path = FString::Printf(TEXT("/Game/PWRSite/Audio/SFX/%s.%s"), AssetName, AssetName);
		Loaded = LoadObject<USoundWave>(nullptr, *Path);
		if (Loaded) GUISoundCache.Add(AssetName, Loaded);
	}

	if (Loaded)
	{
		if (UAudioComponent* AC = UGameplayStatics::SpawnSound2D(this, Loaded, Gain * VolMult, 1.f, 0.f, nullptr, false, true))
		{
			AC->bIsUISound = true;
			AC->Play();
		}
		return;
	}

	// Fallback tactile micro-click if WAV asset not yet imported
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	if (!Wave) return;
	const bool bConfirm = (Sound == EPWRUISound::Click || Sound == EPWRUISound::Tab);
	const int32 SR = 22050;
	const int32 Samples = bConfirm ? (SR * 58 / 1000) : (SR * 20 / 1000);
	Wave->SetSampleRate(SR);
	Wave->NumChannels = 1;
	Wave->Duration = (float)Samples / (float)SR;
	Wave->SoundGroup = SOUNDGROUP_UI;
	Wave->bLooping = false;
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(Samples);
	const float F1 = bConfirm ? 340.f : 1480.f;
	const float F2 = bConfirm ? 1720.f : 2960.f;
	for (int32 i = 0; i < Samples; ++i)
	{
		const float t = (float)i / (float)SR;
		const float Env = FMath::Min(1.f, t * 500.f) * FMath::Exp(-t * (bConfirm ? 52.f : 210.f));
		const float Sig = 0.60f * FMath::Sin(2.f * PI * F1 * t) + 0.40f * FMath::Sin(2.f * PI * F2 * t);
		Pcm[i] = (int16)FMath::Clamp(Sig * Env * Gain * VolMult * 0.35f * 32767.f, -32767.f, 32767.f);
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	if (UAudioComponent* AC = UGameplayStatics::SpawnSound2D(this, Wave, 1.f, 1.f, 0.f, nullptr, false, true))
	{
		AC->bIsUISound = true;
		AC->Play();
	}
}

void APWRHUD::OpenMenu(bool bMainMenu)
{
	if (!GEngine || !GEngine->GameViewport || !PlayerOwner) return;
	CloseChatInput();

	bShowingMainMenu = bMainMenu;
	if (!MenuWidget.IsValid())
	{
		MenuWidget = SNew(SPWRMenuWidget)
			.OwnerHUD(this)
			.bIsMainMenu(bMainMenu);
	}
	else
	{
		MenuWidget->RefreshMode(bMainMenu);
	}

	if (!bMenuVisible)
	{
		GEngine->GameViewport->AddViewportWidgetContent(
			SAssignNew(MenuViewportContainer, SWeakWidget).PossiblyNullContent(MenuWidget.ToSharedRef()),
			50);
		bMenuVisible = true;
	}

	if (bMainMenu)
	{
		// Title Screen: keep the coastal world LIVE (ocean, clouds, sun, traffic) with our cinematic camera!
		UGameplayStatics::SetGamePaused(GetWorld(), false);
		PlayerOwner->SetIgnoreMoveInput(true);
		PlayerOwner->SetIgnoreLookInput(true);
		if (APawn* P = PlayerOwner->GetPawn())
		{
			P->SetActorHiddenInGame(true);
		}
		EnsureMenuCamera();
		UpdateMenuCameraTransform(0.f);
		if (MenuCamera && IsValid(MenuCamera))
		{
			PlayerOwner->SetViewTarget(MenuCamera);
		}
	}
	else
	{
		// Pause Menu: freeze simulation in Solo, keep world live in Multiplayer (just lock local movement!)
		const bool bIsMultiplayer = GetWorld() && (GetWorld()->GetNetMode() != NM_Standalone);
		if (bIsMultiplayer)
		{
			PlayerOwner->SetIgnoreMoveInput(true);
			PlayerOwner->SetIgnoreLookInput(true);
		}
		else
		{
			UGameplayStatics::SetGamePaused(GetWorld(), true);
		}
	}

	PlayerOwner->SetShowMouseCursor(true);
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(MenuWidget);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	PlayerOwner->SetInputMode(Mode);
}

void APWRHUD::RestorePlayerViewAndInput()
{
	if (!PlayerOwner) return;
	PlayerOwner->SetIgnoreMoveInput(false);
	PlayerOwner->SetIgnoreLookInput(false);
	if (APawn* P = PlayerOwner->GetPawn())
	{
		P->SetActorHiddenInGame(false);
		PlayerOwner->SetViewTarget(P);
	}
}

void APWRHUD::CloseMenu()
{
	if (bMenuVisible && GEngine && GEngine->GameViewport && MenuViewportContainer.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(MenuViewportContainer.ToSharedRef());
	}
	MenuViewportContainer.Reset();
	bMenuVisible = false;
	bShowingMainMenu = false;

	if (GetWorld())
	{
		UGameplayStatics::SetGamePaused(GetWorld(), false);
	}
	RestorePlayerViewAndInput();
	if (PlayerOwner)
	{
		PlayerOwner->SetShowMouseCursor(false);
		FInputModeGameOnly GameMode;
		PlayerOwner->SetInputMode(GameMode);
	}
}

void APWRHUD::ReturnToMainMenu()
{
	PlayMenuSound(true);
	MenuCameraIndex = 0;
	MenuCameraShotTime = 0.f;
	OpenMenu(true);
}

void APWRHUD::OpenMenuDrawer(int32 DrawerId)
{
	if (MenuWidget.IsValid())
	{
		MenuWidget->SetActiveDrawer(DrawerId);
	}
}

void APWRHUD::TogglePauseMenu()
{
	if (bChatOpen)
	{
		CloseChatInput();
		return;
	}
	if (bMenuVisible)
	{
		if (!bShowingMainMenu)
		{
			PlayMenuSound(false);
			CloseMenu();
		}
	}
	else
	{
		PlayMenuSound(false);
		OpenMenu(false);
	}
}

void APWRHUD::OpenChatInput()
{
	if (bChatOpen || bMenuVisible || !GEngine || !GEngine->GameViewport || !PlayerOwner) return;

	static FSlateRoundedBoxBrush ChatBgBrush(FLinearColor::White, 6.f, FLinearColor(0.24f, 0.78f, 0.98f, 0.65f), 1.2f);
	TWeakObjectPtr<APWRHUD> WeakThis(this);

	TSharedRef<SWidget> ChatOverlay =
		SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(22.f, 0.f, 0.f, 96.f))
		[
			SNew(SBox)
			.WidthOverride(480.f)
			[
				SNew(SBorder)
				.BorderImage(&ChatBgBrush)
				.BorderBackgroundColor(FLinearColor(0.012f, 0.020f, 0.034f, 0.92f))
				.Padding(FMargin(12.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("RADIO:")))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(FLinearColor(0.18f, 0.78f, 0.98f, 1.f))
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SAssignNew(ChatInputBox, SEditableTextBox)
						.HintText(FText::FromString(TEXT("Type message to station crew  (Enter to send, Esc to cancel)")))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.ClearKeyboardFocusOnCommit(true)
						.OnTextCommitted_Lambda([WeakThis](const FText& Text, ETextCommit::Type CommitType)
						{
							APWRHUD* Self = WeakThis.Get();
							if (!Self) return;
							if (CommitType == ETextCommit::OnEnter)
							{
								const FString Msg = Text.ToString().TrimStartAndEnd();
								if (!Msg.IsEmpty() && Self->PlayerOwner)
								{
									if (APWRCharacter* Ch = Cast<APWRCharacter>(Self->PlayerOwner->GetPawn()))
									{
										Ch->ServerSendChat(Msg);
									}
									else if (UWorld* W = Self->GetWorld())
									{
										for (TActorIterator<APWRCharacter> It(W); It; ++It)
										{
											if (It->IsLocallyControlled())
											{
												It->ServerSendChat(Msg);
												break;
											}
										}
									}
								}
							}
							Self->CloseChatInput();
						})
					]
				]
			]
		];

	ChatViewportContainer = ChatOverlay;
	GEngine->GameViewport->AddViewportWidgetContent(ChatViewportContainer.ToSharedRef(), 45);
	bChatOpen = true;

	PlayerOwner->SetIgnoreMoveInput(true);
	PlayerOwner->SetIgnoreLookInput(true);
	PlayerOwner->SetShowMouseCursor(false);
	FInputModeUIOnly UIOnly;
	UIOnly.SetWidgetToFocus(ChatInputBox);
	UIOnly.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PlayerOwner->SetInputMode(UIOnly);
	if (FSlateApplication::IsInitialized() && ChatInputBox.IsValid())
	{
		FSlateApplication::Get().SetKeyboardFocus(ChatInputBox, EFocusCause::SetDirectly);
	}
}

void APWRHUD::CloseChatInput()
{
	if (!bChatOpen) return;
	if (GEngine && GEngine->GameViewport && ChatViewportContainer.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ChatViewportContainer.ToSharedRef());
	}
	ChatViewportContainer.Reset();
	ChatInputBox.Reset();
	bChatOpen = false;

	if (PlayerOwner && !bMenuVisible)
	{
		PlayerOwner->SetIgnoreMoveInput(false);
		PlayerOwner->SetIgnoreLookInput(false);
		PlayerOwner->SetShowMouseCursor(false);
		FInputModeGameOnly GameMode;
		PlayerOwner->SetInputMode(GameMode);
	}
}

void APWRHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !PlayerOwner || bMenuVisible || bHideHUD) return;

	APawn* P = PlayerOwner->GetPawn();
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : Font;

	// ---- Top-left compact Station Telemetry Badge (Role, Clock, Flashlight [T], [Esc] Menu)
	FString ClockStr = TEXT("12:00");
	for (TActorIterator<APWRWeather> It(GetWorld()); It; ++It)
	{
		const int32 Mins = FMath::FloorToInt(FMath::Fmod(It->TimeOfDay, 24.f) * 60.f);
		const TCHAR* WStr = (It->Rain > 0.65f) ? TEXT("STORM") : (It->Rain > 0.15f) ? TEXT("RAIN")
			: (It->Fog > 0.35f) ? TEXT("FOG") : (It->Overcast > 0.45f) ? TEXT("CLOUDY") : TEXT("CLEAR");
		ClockStr = FString::Printf(TEXT("%02d:%02d  %s"), (Mins / 60) % 24, Mins % 60, WStr);
		break;
	}
	APWRCharacter* ActiveChar = Cast<APWRCharacter>(P);
	if (!ActiveChar)
	{
		for (TActorIterator<APWRCharacter> It(GetWorld()); It; ++It) { ActiveChar = *It; break; }
	}
	if (ActiveChar)
	{
		const FPWRRoleDescriptor& RD = PWRGetRoleDescriptor(ActiveChar->GetPlayerRole());
		const bool bLight = ActiveChar->IsFlashlightOn();
		const float BX = 22.f, BY = 20.f, BW = 368.f, BH = 44.f;
		DrawRect(FLinearColor(0.03f, 0.045f, 0.07f, 0.78f), BX, BY, BW, BH);
		DrawRect(FLinearColor(0.18f, 0.76f, 0.96f, 0.90f), BX, BY, 3.f, BH);
		DrawText(FString::Printf(TEXT("%s   |   %s"), RD.ShortCode, *ClockStr),
			FLinearColor(0.95f, 0.97f, 1.f, 1.f), BX + 12.f, BY + 6.f, Font, 0.88f);
		DrawText(FString::Printf(TEXT("[T] Light: %s   |   [Enter] Radio   |   [Esc] Menu"), bLight ? TEXT("ON") : TEXT("OFF")),
			bLight ? FLinearColor(1.f, 0.92f, 0.55f, 1.f) : FLinearColor(0.65f, 0.73f, 0.82f, 0.95f),
			BX + 12.f, BY + 24.f, Font, 0.76f);

		// Compact Multiplayer Session Pill directly beneath telemetry badge when hosting or joined!
		if (UPWRGameInstance* GI = Cast<UPWRGameInstance>(GetGameInstance()))
		{
			if (GI->IsInMultiplayer())
			{
				const int32 Players = GI->GetConnectedPlayerCount();
				const bool bHosting = GI->IsHostingListenServer();
				const FString RoomCode = GI->GetActiveRoomCode();
				const FString MpLine = bHosting
					? (!RoomCode.IsEmpty()
						? FString::Printf(TEXT("HOST LIVE  •  ROOM CODE: %s  •  %d / 16 CREW"), *RoomCode, Players)
						: FString::Printf(TEXT("HOST LIVE  •  %d / 16 CREW  •  %s"), Players, *GI->GetBestJoinAddress()))
					: FString::Printf(TEXT("MULTIPLAYER  •  %d / 16 CREW ONLINE  •  [Enter] CHAT"), Players);
				const float MY = BY + BH + 6.f;
				DrawRect(FLinearColor(0.025f, 0.055f, 0.070f, 0.82f), BX, MY, BW, 24.f);
				DrawRect(bHosting ? FLinearColor(0.12f, 0.86f, 0.48f, 0.95f) : FLinearColor(0.20f, 0.78f, 0.98f, 0.95f), BX, MY, 3.f, 24.f);
				DrawText(MpLine, FLinearColor(0.86f, 0.96f, 1.f, 1.f), BX + 12.f, MY + 5.f, Font, 0.78f);
			}
		}
	}

	// ---- Station Radio / Multiplayer Chat Feed (bottom-left above equipment bar)
	if (APWRGameState* GS = GetWorld() ? GetWorld()->GetGameState<APWRGameState>() : nullptr)
	{
		const TArray<FPWRChatEntry>& History = GS->GetChatHistory();
		if (History.Num() > 0)
		{
			const double Now = FPlatformTime::Seconds();
			TArray<const FPWRChatEntry*> Visible;
			for (int32 i = History.Num() - 1; i >= 0 && Visible.Num() < 6; --i)
			{
				const FPWRChatEntry& E = History[i];
				if (bChatOpen || (Now - E.ReceivedTime) < 16.0)
				{
					Visible.Insert(&E, 0);
				}
			}
			if (Visible.Num() > 0)
			{
				const float LineH = 20.f;
				const float BoxH = Visible.Num() * LineH + 10.f;
				const float BoxW = 480.f;
				const float CX = 22.f;
				const float CY = H - (bChatOpen ? 148.f : 110.f) - BoxH;
				DrawRect(FLinearColor(0.02f, 0.032f, 0.052f, 0.72f), CX, CY, BoxW, BoxH);
				DrawRect(FLinearColor(0.16f, 0.74f, 0.96f, 0.85f), CX, CY, 3.f, BoxH);
				for (int32 i = 0; i < Visible.Num(); ++i)
				{
					const FPWRChatEntry& E = *Visible[i];
					const float Age = static_cast<float>(Now - E.ReceivedTime);
					const float Alpha = bChatOpen ? 1.f : FMath::Clamp(1.f - FMath::Max(0.f, Age - 12.f) / 4.f, 0.f, 1.f);
					const FLinearColor Col = E.bSystem
						? FLinearColor(0.98f, 0.80f, 0.28f, Alpha)
						: FLinearColor(0.92f, 0.96f, 1.0f, Alpha);
					const FString Line = E.bSystem
						? FString::Printf(TEXT("[STATION] %s"), *E.Message)
						: FString::Printf(TEXT("[%s] %s: %s"), *E.RoleCode, *E.Sender, *E.Message);
					DrawText(Line, Col, CX + 10.f, CY + 5.f + i * LineH, Font, 0.82f);
				}
			}
		}
	}

	// ---- Top-right Plant Security Alert Stars
	const int32 Alert = APWRNPC::GetSecurityAlertLevel();
	if (Alert > 0)
	{
		const float Pulse = 0.65f + 0.35f * FMath::Sin(GetWorld()->GetTimeSeconds() * 9.f);
		const float AX = W - 245.f, AY = 24.f;
		DrawRect(FLinearColor(0.08f, 0.03f, 0.03f, 0.82f), AX, AY, 220.f, 38.f);
		DrawRect(FLinearColor(1.0f, 0.15f, 0.10f, Pulse), AX, AY, 220.f, 3.f);
		FString Stars;
		for (int32 i = 0; i < 3; ++i) Stars += (i < Alert) ? TEXT("* ") : TEXT("- ");
		DrawText(FString::Printf(TEXT("SECURITY ALERT  %s"), *Stars), FLinearColor(1.f, 0.35f, 0.22f, 1.f), AX + 14.f, AY + 10.f, Font, 1.0f);
	}

	// ---- On-foot HUD: Equipment Bar + Health Bar + Contextual Prompt
	if (APWRCharacter* Char = Cast<APWRCharacter>(P))
	{
		// ---- Immersive Multi-Stage Arrest & SAF Holding Cell 01 HUD!
		const EPWRArrestStage Stage = Char->GetArrestStage();
		if (Stage != EPWRArrestStage::None)
		{
			const float T = GetWorld()->GetTimeSeconds();
			const bool bRedPhase = FMath::Fmod(T, 0.7f) < 0.35f;

			if (Stage == EPWRArrestStage::Cuffing)
			{
				// Compact top-center tactical bar so you clearly see the officer snapping cuffs onto your wrists!
				const float BW = 660.f, BH = 96.f;
				const float BX = (W - BW) * 0.5f, BY = 32.f;
				DrawRect(FLinearColor(0.04f, 0.05f, 0.09f, 0.90f), BX, BY, BW, BH);
				DrawRect(bRedPhase ? FLinearColor(0.95f, 0.16f, 0.16f, 1.f) : FLinearColor(0.18f, 0.54f, 1.0f, 1.f), BX, BY, BW, 4.f);
				DrawText(TEXT("HANDCUFFED BY PLANT SECURITY"), bRedPhase ? FLinearColor(1.f, 0.35f, 0.28f, 1.f) : FLinearColor(0.42f, 0.78f, 1.f, 1.f), BX + 165.f, BY + 14.f, Font, 1.35f);
				DrawText(FString::Printf(TEXT("CHARGE: %s"), *Char->GetArrestReason()), FLinearColor(0.94f, 0.96f, 1.0f, 1.f), BX + 24.f, BY + 48.f, Font, 0.95f);
				DrawText(TEXT("Escorting to SAF Security Detention — Holding Cell 01..."), FLinearColor(0.70f, 0.82f, 0.94f, 1.f), BX + 24.f, BY + 70.f, Font, 0.88f);
			}
			else if (Stage == EPWRArrestStage::EscortFade)
			{
				// Smooth cinematic dark transition while escorting into Holding Cell 01
				const float FadeA = Char->GetEscortFadeAlpha();
				DrawRect(FLinearColor(0.01f, 0.015f, 0.025f, FadeA), 0.f, 0.f, W, H);
				if (FadeA > 0.35f)
				{
					const float TextA = FMath::Clamp((FadeA - 0.35f) / 0.65f, 0.f, 1.f);
					DrawText(TEXT("ESCORTING TO SAF SECURITY DETENTION — CELL 01"), FLinearColor(0.88f, 0.94f, 1.0f, TextA), W * 0.5f - 255.f, H * 0.46f, Font, 1.25f);
					DrawText(FString::Printf(TEXT("Charge: %s   |   Confiscated: %s"), *Char->GetArrestReason(), *Char->GetConfiscatedSummary()),
						FLinearColor(0.65f, 0.78f, 0.92f, TextA), W * 0.5f - 240.f, H * 0.46f + 34.f, Font, 0.95f);
				}
			}
			else if (Stage == EPWRArrestStage::InHoldingCell)
			{
				// Clean, non-intrusive top status strip leaving the entire 3D cell, bars, cuffs & guard visible!
				const float BW = 680.f, BH = 98.f;
				const float BX = (W - BW) * 0.5f, BY = 26.f;
				DrawRect(FLinearColor(0.04f, 0.05f, 0.08f, 0.86f), BX, BY, BW, BH);
				DrawRect(FLinearColor(0.95f, 0.22f, 0.18f, 0.95f), BX, BY, BW, 3.f);
				DrawText(TEXT("SAF SECURITY DETENTION — HOLDING CELL 01   [LOCKED]"), FLinearColor(1.0f, 0.42f, 0.35f, 1.f), BX + 20.f, BY + 12.f, Font, 1.08f);
				DrawText(FString::Printf(TEXT("RELEASE IN: %.1fs"), FMath::Max(0.f, Char->GetArrestTimer())), FLinearColor(0.95f, 0.88f, 0.55f, 1.f), BX + BW - 165.f, BY + 12.f, Font, 1.05f);
				DrawText(FString::Printf(TEXT("CHARGE: %s"), *Char->GetArrestReason()), FLinearColor(0.92f, 0.95f, 0.99f, 1.f), BX + 20.f, BY + 42.f, Font, 0.92f);
				DrawText(FString::Printf(TEXT("PROPERTY HELD: %s   |   DETENTION ORANGE • HANDCUFFED"), *Char->GetConfiscatedSummary()), FLinearColor(0.98f, 0.72f, 0.36f, 1.f), BX + 20.f, BY + 66.f, Font, 0.84f);

				// Subtle bottom prompt explaining interactive controls inside the cell
				const FString CellHint = Char->HasCooperatedWithGuard()
					? TEXT("Walk freely inside Cell 01  •  [E] Speak to Guard  •  [F] Rattle Bars  •  [C] Sit on Cot / Bench")
					: TEXT("Walk freely inside Cell 01  •  [E] Cooperate with Guard (-6s)  •  [F] Rattle Bars  •  [C] Sit on Cot / Bench");
				DrawRect(FLinearColor(0.03f, 0.04f, 0.07f, 0.80f), W * 0.5f - 365.f, H - 96.f, 730.f, 30.f);
				DrawText(CellHint, FLinearColor(0.84f, 0.93f, 1.0f, 1.f), W * 0.5f - 348.f, H - 88.f, Font, 0.86f);
			}
			else if (Stage == EPWRArrestStage::Released)
			{
				const float BW = 680.f, BH = 64.f;
				const float BX = (W - BW) * 0.5f, BY = 28.f;
				DrawRect(FLinearColor(0.04f, 0.10f, 0.06f, 0.90f), BX, BY, BW, BH);
				DrawRect(FLinearColor(0.18f, 0.95f, 0.42f, 1.f), BX, BY, BW, 3.f);
				DrawText(TEXT("DETENTION COMPLETE — CUFFS OFF • GEAR RETURNED • CELL DOOR OPEN"), FLinearColor(0.35f, 1.0f, 0.55f, 1.f), BX + 20.f, BY + 12.f, Font, 0.98f);
				DrawText(TEXT("Walk out through the open cell door onto SAF Security Plaza."), FLinearColor(0.86f, 0.96f, 0.90f, 1.f), BX + 20.f, BY + 36.f, Font, 0.90f);
			}
		}

		// ---- Restricted Zone Access Warning Banner (role-based clearance enforcement)
		const int32 ZoneSev = Char->GetRestrictedZoneSeverity();
		if (ZoneSev > 0 && !Char->GetRestrictedZoneWarning().IsEmpty() && Stage == EPWRArrestStage::None)
		{
			const float Pulse = 0.65f + 0.35f * FMath::Sin(GetWorld()->GetTimeSeconds() * (ZoneSev >= 3 ? 11.f : 6.f));
			const float BW = 660.f, BH = 58.f;
			const float BX = (W - BW) * 0.5f, BY = 28.f;
			const FLinearColor Accent = (ZoneSev >= 3) ? FLinearColor(1.f, 0.16f, 0.14f, Pulse)
				: (ZoneSev == 2) ? FLinearColor(1.f, 0.52f, 0.12f, Pulse)
				: FLinearColor(0.98f, 0.82f, 0.22f, Pulse);
			DrawRect(FLinearColor(0.06f, 0.03f, 0.03f, 0.88f), BX, BY, BW, BH);
			DrawRect(Accent, BX, BY, BW, 3.f);
			const TCHAR* Header = (ZoneSev >= 3) ? TEXT("RESTRICTED AREA BREACH  —  SECURITY DISPATCHED")
				: (ZoneSev == 2) ? TEXT("FINAL WARNING  —  EXIT RESTRICTED AREA IMMEDIATELY")
				: TEXT("RESTRICTED AREA  —  CLEARANCE REQUIRED");
			DrawText(Header, Accent, BX + 18.f, BY + 10.f, Font, 1.02f);
			DrawText(Char->GetRestrictedZoneWarning(), FLinearColor(0.95f, 0.96f, 0.98f, 1.f), BX + 18.f, BY + 33.f, Font, 0.88f);
		}

		// ---- GTA-Style Bottom-Center Audio Captions (readable centered subtitles with drop-shadow)
		if (Char->GetOfficerSubtitleTimer() > 0.f && !Char->GetOfficerSubtitleText().IsEmpty())
		{
			const float Alpha = FMath::Clamp(Char->GetOfficerSubtitleTimer() * 2.2f, 0.f, 1.f);
			const FString Speaker = Char->GetOfficerSubtitleSpeaker().TrimStartAndEnd();
			const FString Body = Char->GetOfficerSubtitleText().TrimStartAndEnd();
			const FString FullLine = Speaker.IsEmpty()
				? Body
				: FString::Printf(TEXT("%s: %s"), *Speaker, *Body);

			const float CaptionScale = 1.08f;
			const float MaxWrapW = FMath::Clamp(W - 220.f, 420.f, 760.f);

			// Word-wrap into centered lines (up to 3 lines)
			TArray<FString> Words;
			FullLine.ParseIntoArrayWS(Words);
			TArray<FString> Lines;
			FString Cur;
			for (const FString& Word : Words)
			{
				const FString Cand = Cur.IsEmpty() ? Word : (Cur + TEXT(" ") + Word);
				float CW = 0.f, CH = 0.f;
				GetTextSize(Cand, CW, CH, Font, CaptionScale);
				if (!Cur.IsEmpty() && CW > MaxWrapW && Lines.Num() < 2)
				{
					Lines.Add(Cur);
					Cur = Word;
				}
				else
				{
					Cur = Cand;
				}
			}
			if (!Cur.IsEmpty()) Lines.Add(Cur);

			float LineH = 22.f;
			float MaxLineW = 0.f;
			TArray<float> LineWidths;
			LineWidths.Reserve(Lines.Num());
			for (const FString& L : Lines)
			{
				float LW = 0.f, LH = 0.f;
				GetTextSize(L, LW, LH, Font, CaptionScale);
				LineWidths.Add(LW);
				MaxLineW = FMath::Max(MaxLineW, LW);
				LineH = FMath::Max(LineH, LH + 4.f);
			}

			// Sit cleanly near bottom-center like GTA; lift slightly if an interact prompt or cell hint is active
			const bool bHasBottomPrompt = !Char->GetInteractPrompt().IsEmpty() || (Char->GetArrestStage() == EPWRArrestStage::InHoldingCell);
			const float BaseBottomY = bHasBottomPrompt ? (H - 122.f) : (H - 72.f);
			const float TotalH = Lines.Num() * LineH + 14.f;
			const float BoxW = MaxLineW + 34.f;
			const float BoxX = (W - BoxW) * 0.5f;
			const float BoxY = BaseBottomY - TotalH;

			// Soft translucent dark scrim for crisp readability over sky, ocean, or sunlit concrete
			DrawRect(FLinearColor(0.01f, 0.015f, 0.025f, 0.52f * Alpha), BoxX, BoxY, BoxW, TotalH);

			const FLinearColor ShadowCol(0.f, 0.f, 0.f, 0.92f * Alpha);
			const FLinearColor SpeakerCol = Speaker.Equals(TEXT("You"), ESearchCase::IgnoreCase)
				? FLinearColor(0.55f, 0.85f, 1.0f, Alpha)
				: FLinearColor(0.98f, 0.82f, 0.36f, Alpha);
			const FLinearColor TextCol(0.97f, 0.98f, 1.0f, Alpha);

			for (int32 li = 0; li < Lines.Num(); ++li)
			{
				const float LX = (W - LineWidths[li]) * 0.5f;
				const float LY = BoxY + 7.f + li * LineH;
				// Crisp 1.5px drop shadow (GTA subtitle readability)
				DrawText(Lines[li], ShadowCol, LX + 1.5f, LY + 1.5f, Font, CaptionScale);

				if (li == 0 && !Speaker.IsEmpty())
				{
					const FString Prefix = Speaker + TEXT(":");
					float PW = 0.f, PH = 0.f;
					GetTextSize(Prefix, PW, PH, Font, CaptionScale);
					const FString Rest = Lines[li].Mid(Prefix.Len());
					DrawText(Prefix, SpeakerCol, LX, LY, Font, CaptionScale);
					DrawText(Rest, TextCol, LX + PW, LY, Font, CaptionScale);
				}
				else
				{
					DrawText(Lines[li], TextCol, LX, LY, Font, CaptionScale);
				}
			}
		}

		const uint32 Mask = Char->GetEquippedItemMask();
		const int32 ActiveSlot = Char->GetActiveItemSlot();
		const float BarX = 22.f, BarY = H - 56.f, SlotW = 92.f, SlotH = 34.f;
		if (Char->IsWearingPrisonClothes())
		{
			// Shift equipment & hard hat are logged into Security Property at the booking desk while detained!
			DrawRect(FLinearColor(0.18f, 0.09f, 0.03f, 0.88f), BarX, BarY, 410.f, SlotH);
			DrawRect(FLinearColor(1.0f, 0.52f, 0.12f, 1.f), BarX, BarY, 410.f, 3.f);
			DrawText(TEXT("SHIFT GEAR & HARD HAT LOGGED AT BOOKING DESK"), FLinearColor(1.0f, 0.82f, 0.60f, 1.f), BarX + 12.f, BarY + 9.f, Font, 0.84f);
		}
		else
		{
			struct FSlotInfo { const TCHAR* Key; const TCHAR* Label; uint32 Bit; bool bMetal; bool bProhib; };
			static const FSlotInfo Slots[6] = {
				{TEXT("1"), TEXT("Badge"),      EPWRItem::Badge,      false, false},
				{TEXT("2"), TEXT("Wrench"),     EPWRItem::Wrench,     true,  false},
				{TEXT("3"), TEXT("Radio"),      EPWRItem::Radio,      true,  false},
				{TEXT("4"), TEXT("Geiger"),     EPWRItem::Geiger,     true,  false},
				{TEXT("5"), TEXT("MCR Key"),    EPWRItem::Keycard,    false, false},
				{TEXT("6"), TEXT("Case"),       EPWRItem::Contraband, true,  true},
			};
			for (int32 i = 0; i < 6; ++i)
			{
				const bool bOn = (Mask & Slots[i].Bit) != 0;
				const bool bHeld = (ActiveSlot == (i + 1)) && bOn;
				const float SX = BarX + i * (SlotW + 6.f);
				const FLinearColor Bg = bHeld
					? FLinearColor(0.10f, 0.32f, 0.44f, 0.94f)
					: (bOn
						? (Slots[i].bProhib ? FLinearColor(0.45f, 0.08f, 0.08f, 0.88f)
						   : (Slots[i].bMetal ? FLinearColor(0.32f, 0.24f, 0.06f, 0.88f) : FLinearColor(0.08f, 0.30f, 0.18f, 0.88f)))
						: FLinearColor(0.04f, 0.05f, 0.07f, 0.62f));
				DrawRect(Bg, SX, BarY, SlotW, SlotH);
				if (bOn)
				{
					const FLinearColor TopBar = bHeld ? FLinearColor(0.22f, 0.85f, 1.0f, 1.f)
						: (Slots[i].bProhib ? FLinearColor(1.f, 0.2f, 0.15f, 1.f)
						   : (Slots[i].bMetal ? FLinearColor(1.f, 0.78f, 0.2f, 1.f) : FLinearColor(0.25f, 0.92f, 0.45f, 1.f)));
					DrawRect(TopBar, SX, BarY, SlotW, bHeld ? 4.f : 3.f);
				}
				const FLinearColor TxtCol = bOn ? FLinearColor::White : FLinearColor(0.55f, 0.60f, 0.66f, 0.85f);
				DrawText(FString::Printf(TEXT("[%s] %s"), Slots[i].Key, Slots[i].Label), TxtCol, SX + 7.f, BarY + 9.f, Font, 0.82f);
			}
		}

		const float HP = Char->GetPlayerHealth();
		if (HP < 99.5f)
		{
			const float HX = 22.f, HY = H - 86.f, HW = 200.f, HH = 18.f;
			DrawRect(FLinearColor(0.05f, 0.06f, 0.08f, 0.80f), HX, HY, HW, HH);
			DrawRect(HealthColor(1.f - HP / 100.f), HX + 2.f, HY + 2.f, (HW - 4.f) * (HP / 100.f), HH - 4.f);
			DrawText(FString::Printf(TEXT("HP %d"), FMath::RoundToInt(HP)), FLinearColor::White, HX + HW + 10.f, HY + 1.f, Font, 0.88f);
		}

		const FString Prompt = Char->GetInteractPrompt();
		if (!Prompt.IsEmpty())
		{
			const float BoxW = FMath::Clamp(Prompt.Len() * 10.2f + 42.f, 300.f, 640.f);
			const float BoxH = 38.f;
			const float X = (W - BoxW) * 0.5f;
			const float Y = H - 108.f;
			DrawRect(FLinearColor(0.04f, 0.05f, 0.07f, 0.82f), X, Y, BoxW, BoxH);
			DrawRect(FLinearColor(0.20f, 0.75f, 0.95f, 0.95f), X, Y, 4.f, BoxH);
			DrawText(Prompt, FLinearColor::White, X + 18.f, Y + 10.f, Font, 1.05f);
		}

		// ---- Live Ludlum Model 3 Geiger-Mueller Survey Meter Readout (when holding [4] Geiger)
		if (Char->IsGeigerActive())
		{
			const float Dose = Char->GetRadiationMremHr();
			const FLinearColor DoseCol = (Dose >= 5.0f) ? FLinearColor(1.0f, 0.22f, 0.16f, 1.f)
				: (Dose >= 0.5f) ? FLinearColor(1.0f, 0.76f, 0.14f, 1.f)
				: FLinearColor(0.28f, 0.95f, 0.48f, 1.f);
			const float GX = W - 292.f, GY = H - 108.f, GW = 270.f, GH = 86.f;
			DrawRect(FLinearColor(0.03f, 0.045f, 0.065f, 0.86f), GX, GY, GW, GH);
			DrawRect(DoseCol, GX, GY, GW, 3.f);
			DrawText(TEXT("LUDLUM MODEL 3  —  GM SURVEY"), FLinearColor(0.75f, 0.82f, 0.90f, 0.95f), GX + 12.f, GY + 8.f, Font, 0.76f);
			const FString DoseStr = (Dose < 1.0f)
				? FString::Printf(TEXT("%.3f mrem/hr"), Dose)
				: FString::Printf(TEXT("%.1f mrem/hr"), Dose);
			DrawText(DoseStr, DoseCol, GX + 12.f, GY + 24.f, LargeFont, 1.25f);
			const float LogFrac = FMath::Clamp((FMath::LogX(10.f, FMath::Max(Dose, 0.01f)) + 2.f) / 4.f, 0.f, 1.f);
			DrawRect(FLinearColor(0.10f, 0.13f, 0.18f, 0.95f), GX + 12.f, GY + 54.f, GW - 24.f, 8.f);
			DrawRect(DoseCol, GX + 12.f, GY + 54.f, (GW - 24.f) * LogFrac, 8.f);
			DrawText(Char->GetRadiationZoneName(), FLinearColor(0.86f, 0.90f, 0.95f, 0.95f), GX + 12.f, GY + 66.f, Font, 0.76f);
		}
		return;
	}

	// ---- Vehicle driving HUD
	if (APWRVehicle* Car = Cast<APWRVehicle>(P))
	{
		const float PanelW = 310.f, PanelH = 166.f;
		const float X = W - PanelW - 26.f;
		const float Y = H - PanelH - 26.f;

		DrawRect(FLinearColor(0.03f, 0.04f, 0.06f, 0.84f), X, Y, PanelW, PanelH);
		DrawRect(FLinearColor(0.18f, 0.65f, 0.95f, 0.85f), X, Y, PanelW, 3.f);

		const int32 Mph = FMath::RoundToInt(Car->SpeedMph());
		const int32 Kmh = FMath::RoundToInt(Car->SpeedKmh());
		DrawText(FString::Printf(TEXT("%3d"), Mph), FLinearColor::White, X + 16.f, Y + 12.f, LargeFont, 2.2f);
		DrawText(TEXT("MPH"), FLinearColor(0.7f, 0.78f, 0.88f, 1.f), X + 94.f, Y + 24.f, Font, 0.95f);
		DrawText(FString::Printf(TEXT("%d km/h"), Kmh), FLinearColor(0.6f, 0.68f, 0.78f, 1.f), X + 94.f, Y + 42.f, Font, 0.85f);

		const FString GearStr = (Car->CurrentGear < 0) ? TEXT("R") : (Car->CurrentGear == 0) ? TEXT("N") : FString::FromInt(Car->CurrentGear);
		DrawRect(FLinearColor(0.12f, 0.16f, 0.22f, 0.95f), X + 168.f, Y + 14.f, 40.f, 42.f);
		DrawText(GearStr, FLinearColor(0.95f, 0.85f, 0.25f, 1.f), X + 181.f, Y + 20.f, LargeFont, 1.5f);

		const float RpmFrac = FMath::Clamp((Car->EngineRPM - 800.f) / 6000.f, 0.f, 1.f);
		const FLinearColor RpmCol = (RpmFrac > 0.85f) ? FLinearColor(0.95f, 0.2f, 0.15f, 1.f)
			: (RpmFrac > 0.65f) ? FLinearColor(0.95f, 0.72f, 0.15f, 1.f)
			: FLinearColor(0.22f, 0.82f, 0.45f, 1.f);
		DrawRect(FLinearColor(0.12f, 0.14f, 0.18f, 0.9f), X + 16.f, Y + 66.f, 192.f, 11.f);
		DrawRect(RpmCol, X + 16.f, Y + 66.f, 192.f * RpmFrac, 11.f);

		const float EngFrac = FMath::Clamp(Car->EngineHealth, 0.f, 1.f);
		DrawText(TEXT("ENG"), FLinearColor(0.7f, 0.75f, 0.82f, 1.f), X + 16.f, Y + 83.f, Font, 0.78f);
		DrawRect(FLinearColor(0.12f, 0.14f, 0.18f, 0.9f), X + 52.f, Y + 86.f, 156.f, 9.f);
		DrawRect(HealthColor(1.f - EngFrac), X + 52.f, Y + 86.f, 156.f * EngFrac, 9.f);

		// Fuel (cars) or Battery Power + Charging Stall status (EUCs)
		const float EFrac = FMath::Clamp(Car->EnergyLevel, 0.f, 1.f);
		const TCHAR* ELabel = Car->bIsElectricCart ? TEXT("BAT") : TEXT("FUEL");
		const FLinearColor ECol = Car->bIsRecharging
			? FLinearColor(0.22f, 0.96f, 0.78f, 1.f)
			: (EFrac < 0.18f ? FLinearColor(1.0f, 0.24f, 0.18f, 1.f)
			: (Car->bIsElectricCart ? FLinearColor(0.20f, 0.82f, 1.0f, 1.f) : FLinearColor(0.95f, 0.74f, 0.20f, 1.f)));
		DrawText(ELabel, FLinearColor(0.7f, 0.75f, 0.82f, 1.f), X + 16.f, Y + 101.f, Font, 0.78f);
		DrawRect(FLinearColor(0.12f, 0.14f, 0.18f, 0.9f), X + 52.f, Y + 104.f, 156.f, 9.f);
		DrawRect(ECol, X + 52.f, Y + 104.f, 156.f * EFrac, 9.f);

		const FString KindDisp = Car->Kind.Equals(TEXT("cart"), ESearchCase::IgnoreCase) ? TEXT("ELECTRIC CART") : Car->Kind.ToUpper();
		FString Status = Car->bWrecked ? TEXT("WRECKED") : Car->bOnFire ? TEXT("FIRE! BAIL [E]")
			: Car->bIsRecharging ? FString::Printf(TEXT("CHARGING  %d%%"), FMath::RoundToInt(EFrac * 100.f))
			: (EFrac <= 0.005f ? (Car->bIsElectricCart ? TEXT("BATTERY DEAD — CHARGE AT STALL") : TEXT("OUT OF FUEL"))
			: (Car->bSirenActive ? TEXT("POLICE SIREN ACTIVE")
			: (Car->bHandbraking ? TEXT("DRIFT / HB") : (Car->bHeadlightsOn ? TEXT("LIGHTS ON") : KindDisp))));
		FLinearColor StCol = (Car->bWrecked || Car->bOnFire || EFrac <= 0.005f) ? FLinearColor(1.f, 0.25f, 0.15f, 1.f)
			: (Car->bIsRecharging ? FLinearColor(0.25f, 0.98f, 0.78f, 1.f) : FLinearColor(0.75f, 0.85f, 0.95f, 1.f));
		DrawText(Status, StCol, X + 16.f, Y + 122.f, Font, 0.88f);

		const float DX = X + 236.f, DY = Y + 22.f;
		DrawRect(HealthColor(Car->ZoneDamage[0]), DX + 8.f, DY, 38.f, 16.f);
		DrawRect(HealthColor(Car->ZoneDamage[1]), DX + 8.f, DY + 76.f, 38.f, 16.f);
		DrawRect(HealthColor(Car->ZoneDamage[2]), DX + 6.f, DY + 18.f, 14.f, 56.f);
		DrawRect(HealthColor(Car->ZoneDamage[3]), DX + 34.f, DY + 18.f, 14.f, 56.f);
		DrawRect(FLinearColor(0.15f, 0.20f, 0.26f, 0.9f), DX + 21.f, DY + 18.f, 12.f, 56.f);
		const float WX[4] = {DX - 2.f, DX + 49.f, DX - 2.f, DX + 49.f};
		const float WY[4] = {DY + 14.f, DY + 14.f, DY + 62.f, DY + 62.f};
		for (int32 i = 0; i < 4; ++i)
		{
			const FLinearColor WCol = Car->IsWheelDetached(i)
				? FLinearColor(0.25f, 0.05f, 0.05f, 0.6f)
				: HealthColor(Car->GetWheelDamage(i));
			DrawRect(WCol, WX[i], WY[i], 7.f, 18.f);
		}

		DrawText(TEXT("WASD Drive | Space Drift | V 1st-Person Cabin / Chase | L Lights | H Horn | R Flip | E Exit | Esc Menu"),
			FLinearColor(0.72f, 0.78f, 0.86f, 0.92f), X - 380.f, H - 22.f, Font, 0.78f);
	}
}
