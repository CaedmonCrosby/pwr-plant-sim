// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRHUD.h"
#include "PWRMenuWidget.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRNPC.h"
#include "PWRWeather.h"
#include "PWRSecurityPortal.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SWeakWidget.h"

static FLinearColor HealthColor(float Damage01)
{
	if (Damage01 < 0.35f) return FLinearColor(0.22f, 0.85f, 0.35f, 0.95f);
	if (Damage01 < 0.70f) return FLinearColor(0.95f, 0.72f, 0.15f, 0.95f);
	return FLinearColor(0.95f, 0.20f, 0.15f, 0.95f);
}

void APWRHUD::BeginPlay()
{
	Super::BeginPlay();
	// Open the Role-Selection Main Menu on startup unless -nomenu or automated screenshot flags were passed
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
	Super::EndPlay(EndPlayReason);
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

	// Truly pause the entire simulation (vehicles, NPCs, weather, physics) while Menu is open!
	UGameplayStatics::SetGamePaused(GetWorld(), true);
	PlayerOwner->SetShowMouseCursor(true);
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(MenuWidget);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	PlayerOwner->SetInputMode(Mode);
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
	if (PlayerOwner)
	{
		PlayerOwner->SetShowMouseCursor(false);
		FInputModeGameOnly GameMode;
		PlayerOwner->SetInputMode(GameMode);
	}
}

void APWRHUD::TogglePauseMenu()
{
	if (bMenuVisible)
	{
		if (!bShowingMainMenu)
		{
			CloseMenu();
		}
	}
	else
	{
		OpenMenu(false);
	}
}

void APWRHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !PlayerOwner || bMenuVisible) return;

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
