// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRHUD.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRNPC.h"
#include "PWRSecurityPortal.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

static FLinearColor HealthColor(float Damage01)
{
	if (Damage01 < 0.35f) return FLinearColor(0.22f, 0.85f, 0.35f, 0.95f);
	if (Damage01 < 0.70f) return FLinearColor(0.95f, 0.72f, 0.15f, 0.95f);
	return FLinearColor(0.95f, 0.20f, 0.15f, 0.95f);
}

void APWRHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !PlayerOwner) return;

	APawn* P = PlayerOwner->GetPawn();
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : Font;

	// ---- Top-right Plant Security Alert Stars (GTA-style wanted indicator!)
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

	// ---- On-foot interact prompt + Equipment bar + Health bar
	if (APWRCharacter* Char = Cast<APWRCharacter>(P))
	{
		// Compact Equipment / Inventory bar at bottom-left (toggleable with keys 1-6, scanned at SAF!)
		const uint32 Mask = Char->GetEquippedItemMask();
		struct FSlotInfo { const TCHAR* Key; const TCHAR* Label; uint32 Bit; bool bMetal; bool bProhib; };
		static const FSlotInfo Slots[6] = {
			{TEXT("1"), TEXT("Badge"),      EPWRItem::Badge,      false, false},
			{TEXT("2"), TEXT("Wrench"),     EPWRItem::Wrench,     true,  false},
			{TEXT("3"), TEXT("Radio"),      EPWRItem::Radio,      true,  false},
			{TEXT("4"), TEXT("Geiger"),     EPWRItem::Geiger,     true,  false},
			{TEXT("5"), TEXT("MCR Key"),    EPWRItem::Keycard,    false, false},
			{TEXT("6"), TEXT("Contraband"), EPWRItem::Contraband, true,  true},
		};
		const float BarX = 22.f, BarY = H - 56.f, SlotW = 92.f, SlotH = 34.f;
		for (int32 i = 0; i < 6; ++i)
		{
			const bool bOn = (Mask & Slots[i].Bit) != 0;
			const float SX = BarX + i * (SlotW + 6.f);
			const FLinearColor Bg = bOn
				? (Slots[i].bProhib ? FLinearColor(0.45f, 0.08f, 0.08f, 0.88f)
				   : (Slots[i].bMetal ? FLinearColor(0.32f, 0.24f, 0.06f, 0.88f) : FLinearColor(0.08f, 0.30f, 0.18f, 0.88f)))
				: FLinearColor(0.04f, 0.05f, 0.07f, 0.62f);
			DrawRect(Bg, SX, BarY, SlotW, SlotH);
			if (bOn)
			{
				const FLinearColor TopBar = Slots[i].bProhib ? FLinearColor(1.f, 0.2f, 0.15f, 1.f)
					: (Slots[i].bMetal ? FLinearColor(1.f, 0.78f, 0.2f, 1.f) : FLinearColor(0.25f, 0.92f, 0.45f, 1.f));
				DrawRect(TopBar, SX, BarY, SlotW, 3.f);
			}
			const FLinearColor TxtCol = bOn ? FLinearColor::White : FLinearColor(0.55f, 0.60f, 0.66f, 0.85f);
			DrawText(FString::Printf(TEXT("[%s] %s"), Slots[i].Key, Slots[i].Label), TxtCol, SX + 7.f, BarY + 9.f, Font, 0.82f);
		}

		// Player Health bar (shown whenever injured < 100 HP)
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
			const float BoxW = FMath::Clamp(Prompt.Len() * 10.5f + 42.f, 300.f, 580.f);
			const float BoxH = 38.f;
			const float X = (W - BoxW) * 0.5f;
			const float Y = H - 108.f;
			DrawRect(FLinearColor(0.04f, 0.05f, 0.07f, 0.80f), X, Y, BoxW, BoxH);
			DrawRect(FLinearColor(0.20f, 0.75f, 0.95f, 0.92f), X, Y, 4.f, BoxH);
			DrawText(Prompt, FLinearColor::White, X + 18.f, Y + 10.f, Font, 1.1f);
		}
		return;
	}

	// ---- Vehicle driving HUD
	if (APWRVehicle* Car = Cast<APWRVehicle>(P))
	{
		const float PanelW = 310.f, PanelH = 148.f;
		const float X = W - PanelW - 26.f;
		const float Y = H - PanelH - 26.f;

		// Backing panel
		DrawRect(FLinearColor(0.03f, 0.04f, 0.06f, 0.82f), X, Y, PanelW, PanelH);
		DrawRect(FLinearColor(0.18f, 0.65f, 0.95f, 0.85f), X, Y, PanelW, 3.f);

		// Speed (MPH + km/h)
		const int32 Mph = FMath::RoundToInt(Car->SpeedMph());
		const int32 Kmh = FMath::RoundToInt(Car->SpeedKmh());
		DrawText(FString::Printf(TEXT("%3d"), Mph), FLinearColor::White, X + 16.f, Y + 12.f, LargeFont, 2.2f);
		DrawText(TEXT("MPH"), FLinearColor(0.7f, 0.78f, 0.88f, 1.f), X + 94.f, Y + 24.f, Font, 0.95f);
		DrawText(FString::Printf(TEXT("%d km/h"), Kmh), FLinearColor(0.6f, 0.68f, 0.78f, 1.f), X + 94.f, Y + 42.f, Font, 0.85f);

		// Gear indicator
		const FString GearStr = (Car->CurrentGear < 0) ? TEXT("R") : (Car->CurrentGear == 0) ? TEXT("N") : FString::FromInt(Car->CurrentGear);
		DrawRect(FLinearColor(0.12f, 0.16f, 0.22f, 0.95f), X + 168.f, Y + 14.f, 40.f, 42.f);
		DrawText(GearStr, FLinearColor(0.95f, 0.85f, 0.25f, 1.f), X + 181.f, Y + 20.f, LargeFont, 1.5f);

		// RPM bar
		const float RpmFrac = FMath::Clamp((Car->EngineRPM - 800.f) / 6000.f, 0.f, 1.f);
		const FLinearColor RpmCol = (RpmFrac > 0.85f) ? FLinearColor(0.95f, 0.2f, 0.15f, 1.f)
			: (RpmFrac > 0.65f) ? FLinearColor(0.95f, 0.72f, 0.15f, 1.f)
			: FLinearColor(0.22f, 0.82f, 0.45f, 1.f);
		DrawRect(FLinearColor(0.12f, 0.14f, 0.18f, 0.9f), X + 16.f, Y + 66.f, 192.f, 12.f);
		DrawRect(RpmCol, X + 16.f, Y + 66.f, 192.f * RpmFrac, 12.f);

		// Engine health bar
		const float EngFrac = FMath::Clamp(Car->EngineHealth, 0.f, 1.f);
		DrawText(TEXT("ENG"), FLinearColor(0.7f, 0.75f, 0.82f, 1.f), X + 16.f, Y + 86.f, Font, 0.8f);
		DrawRect(FLinearColor(0.12f, 0.14f, 0.18f, 0.9f), X + 52.f, Y + 89.f, 156.f, 10.f);
		DrawRect(HealthColor(1.f - EngFrac), X + 52.f, Y + 89.f, 156.f * EngFrac, 10.f);

		// Status badges
		FString Status = Car->bWrecked ? TEXT("WRECKED") : Car->bOnFire ? TEXT("FIRE! BAIL [E]")
			: Car->bHandbraking ? TEXT("DRIFT / HB") : Car->bHeadlightsOn ? TEXT("LIGHTS ON") : Car->Kind.ToUpper();
		FLinearColor StCol = (Car->bWrecked || Car->bOnFire) ? FLinearColor(1.f, 0.25f, 0.15f, 1.f) : FLinearColor(0.75f, 0.85f, 0.95f, 1.f);
		DrawText(Status, StCol, X + 16.f, Y + 106.f, Font, 0.9f);

		// Mini 4-zone + 4-wheel damage diagram on right side of panel
		const float DX = X + 236.f, DY = Y + 22.f;
		// Body zones: Front, Rear, Left, Right
		DrawRect(HealthColor(Car->ZoneDamage[0]), DX + 8.f, DY, 38.f, 16.f);          // Front
		DrawRect(HealthColor(Car->ZoneDamage[1]), DX + 8.f, DY + 76.f, 38.f, 16.f);  // Rear
		DrawRect(HealthColor(Car->ZoneDamage[2]), DX + 6.f, DY + 18.f, 14.f, 56.f);  // Left
		DrawRect(HealthColor(Car->ZoneDamage[3]), DX + 34.f, DY + 18.f, 14.f, 56.f); // Right
		DrawRect(FLinearColor(0.15f, 0.20f, 0.26f, 0.9f), DX + 21.f, DY + 18.f, 12.f, 56.f); // Cabin
		// 4 Wheels (FL, FR, RL, RR)
		const float WX[4] = {DX - 2.f, DX + 49.f, DX - 2.f, DX + 49.f};
		const float WY[4] = {DY + 14.f, DY + 14.f, DY + 62.f, DY + 62.f};
		for (int32 i = 0; i < 4; ++i)
		{
			const FLinearColor WCol = Car->IsWheelDetached(i)
				? FLinearColor(0.25f, 0.05f, 0.05f, 0.6f)
				: HealthColor(Car->GetWheelDamage(i));
			DrawRect(WCol, WX[i], WY[i], 7.f, 18.f);
		}

		// Controls hint
		DrawText(TEXT("WASD Drive | Space Drift | L Lights | H Horn | V Cam | R Flip | E Exit"),
			FLinearColor(0.65f, 0.72f, 0.80f, 0.9f), X - 210.f, H - 22.f, Font, 0.78f);
	}
}
