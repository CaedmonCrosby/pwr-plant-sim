// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRHUD.h"
#include "PWRMenuWidget.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRNPC.h"
#include "PWRWeather.h"
#include "PWRSecurityPortal.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundWaveProcedural.h"
#include "UnrealClient.h"
#include "Widgets/SWeakWidget.h"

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
	// Open the full-screen live 3D Title Screen on startup unless -nomenu or automated screenshot flags were passed
	const TCHAR* Cmd = FCommandLine::Get();
	const bool bSkipMenu = FParse::Param(Cmd, TEXT("nomenu")) || FString(Cmd).Contains(TEXT("ExecCmds="));
	if (!bSkipMenu)
	{
		OpenMenu(true);
	}
}

void APWRHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseMenu();
	if (MenuCamera && IsValid(MenuCamera))
	{
		MenuCamera->Destroy();
		MenuCamera = nullptr;
	}
	Super::EndPlay(EndPlayReason);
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
	if (!GetWorld()) return;
	// Subtle tactile studio UI click / soft harmonic confirm tone (works even while paused via bIsUISound)
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	if (!Wave) return;
	const int32 SR = 22050;
	const int32 Samples = bConfirm ? (SR * 58 / 1000) : (SR * 22 / 1000);
	Wave->SetSampleRate(SR);
	Wave->NumChannels = 1;
	Wave->Duration = (float)Samples / (float)SR;
	Wave->SoundGroup = SOUNDGROUP_UI;
	Wave->bLooping = false;

	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(Samples);
	const float F1 = bConfirm ? 520.f : 940.f;
	const float F2 = bConfirm ? 780.f : 1420.f;
	for (int32 i = 0; i < Samples; ++i)
	{
		const float t = (float)i / (float)SR;
		const float Env = FMath::Min(1.f, t * 400.f) * FMath::Exp(-t * (bConfirm ? 48.f : 135.f));
		const float Sig = 0.62f * FMath::Sin(2.f * PI * F1 * t) + 0.38f * FMath::Sin(2.f * PI * F2 * t);
		Pcm[i] = (int16)FMath::Clamp(Sig * Env * (bConfirm ? 0.30f : 0.20f) * 32767.f, -32767.f, 32767.f);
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
		// Pause Menu: truly freeze gameplay simulation beneath the frosted left rail
		UGameplayStatics::SetGamePaused(GetWorld(), true);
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
		const float BX = 22.f, BY = 20.f, BW = 340.f, BH = 44.f;
		DrawRect(FLinearColor(0.03f, 0.045f, 0.07f, 0.78f), BX, BY, BW, BH);
		DrawRect(FLinearColor(0.18f, 0.76f, 0.96f, 0.90f), BX, BY, 3.f, BH);
		DrawText(FString::Printf(TEXT("%s   |   %s"), RD.ShortCode, *ClockStr),
			FLinearColor(0.95f, 0.97f, 1.f, 1.f), BX + 12.f, BY + 6.f, Font, 0.88f);
		DrawText(FString::Printf(TEXT("[T] Flashlight: %s   |   [Esc] Pause / Menu"), bLight ? TEXT("ON") : TEXT("OFF")),
			bLight ? FLinearColor(1.f, 0.92f, 0.55f, 1.f) : FLinearColor(0.65f, 0.73f, 0.82f, 0.95f),
			BX + 12.f, BY + 24.f, Font, 0.78f);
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
		const uint32 Mask = Char->GetEquippedItemMask();
		const int32 ActiveSlot = Char->GetActiveItemSlot();
		struct FSlotInfo { const TCHAR* Key; const TCHAR* Label; uint32 Bit; bool bMetal; bool bProhib; };
		static const FSlotInfo Slots[6] = {
			{TEXT("1"), TEXT("Badge"),      EPWRItem::Badge,      false, false},
			{TEXT("2"), TEXT("Wrench"),     EPWRItem::Wrench,     true,  false},
			{TEXT("3"), TEXT("Radio"),      EPWRItem::Radio,      true,  false},
			{TEXT("4"), TEXT("Geiger"),     EPWRItem::Geiger,     true,  false},
			{TEXT("5"), TEXT("MCR Key"),    EPWRItem::Keycard,    false, false},
			{TEXT("6"), TEXT("Case"),       EPWRItem::Contraband, true,  true},
		};
		const float BarX = 22.f, BarY = H - 56.f, SlotW = 92.f, SlotH = 34.f;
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
		const float PanelW = 310.f, PanelH = 148.f;
		const float X = W - PanelW - 26.f;
		const float Y = H - PanelH - 26.f;

		DrawRect(FLinearColor(0.03f, 0.04f, 0.06f, 0.82f), X, Y, PanelW, PanelH);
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
		DrawRect(FLinearColor(0.12f, 0.14f, 0.18f, 0.9f), X + 16.f, Y + 66.f, 192.f, 12.f);
		DrawRect(RpmCol, X + 16.f, Y + 66.f, 192.f * RpmFrac, 12.f);

		const float EngFrac = FMath::Clamp(Car->EngineHealth, 0.f, 1.f);
		DrawText(TEXT("ENG"), FLinearColor(0.7f, 0.75f, 0.82f, 1.f), X + 16.f, Y + 86.f, Font, 0.8f);
		DrawRect(FLinearColor(0.12f, 0.14f, 0.18f, 0.9f), X + 52.f, Y + 89.f, 156.f, 10.f);
		DrawRect(HealthColor(1.f - EngFrac), X + 52.f, Y + 89.f, 156.f * EngFrac, 10.f);

		const FString KindDisp = Car->Kind.Equals(TEXT("cart"), ESearchCase::IgnoreCase) ? TEXT("ELECTRIC CART") : Car->Kind.ToUpper();
		FString Status = Car->bWrecked ? TEXT("WRECKED") : Car->bOnFire ? TEXT("FIRE! BAIL [E]")
			: Car->bHandbraking ? TEXT("DRIFT / HB") : Car->bHeadlightsOn ? TEXT("LIGHTS ON") : KindDisp;
		FLinearColor StCol = (Car->bWrecked || Car->bOnFire) ? FLinearColor(1.f, 0.25f, 0.15f, 1.f) : FLinearColor(0.75f, 0.85f, 0.95f, 1.f);
		DrawText(Status, StCol, X + 16.f, Y + 106.f, Font, 0.9f);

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
