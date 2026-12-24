// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRMenuWidget.h"
#include "PWRHUD.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRWeather.h"
#include "PWRSecurityPortal.h"
#include "PWRMultiplayer.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PWRUI
{
	// Linear-space calibrated cinema palette: deep architectural obsidian glass, warm tungsten gold & crisp marine cyan
	static const FLinearColor RailBg          (0.0045f, 0.0070f, 0.0120f, 0.84f);
	static const FLinearColor DrawerBg        (0.0055f, 0.0085f, 0.0145f, 0.90f);
	static const FLinearColor PauseVeil       (0.0030f, 0.0050f, 0.0090f, 0.52f);
	static const FLinearColor Hairline        (0.32f,   0.46f,   0.62f,   0.22f);
	static const FLinearColor Divider         (0.24f,   0.36f,   0.50f,   0.18f);

	static const FLinearColor Surface         (0.016f,  0.024f,  0.038f,  0.76f);
	static const FLinearColor SurfaceHover    (0.036f,  0.056f,  0.088f,  0.92f);
	static const FLinearColor SurfaceSelected (0.024f,  0.085f,  0.140f,  0.94f);

	static const FLinearColor PrimaryBg       (0.024f,  0.185f,  0.320f,  0.96f);
	static const FLinearColor PrimaryHover    (0.042f,  0.265f,  0.440f,  1.00f);

	static const FLinearColor Gold            (0.92f,   0.60f,   0.10f,   1.00f);
	static const FLinearColor Cyan            (0.14f,   0.68f,   0.95f,   1.00f);
	static const FLinearColor Emerald         (0.10f,   0.76f,   0.36f,   1.00f);
	static const FLinearColor DangerSoft      (0.84f,   0.22f,   0.18f,   0.95f);

	static const FLinearColor TextPrimary     (0.96f,   0.97f,   0.99f,   1.00f);
	static const FLinearColor TextSecondary   (0.68f,   0.75f,   0.84f,   1.00f);
	static const FLinearColor TextMuted       (0.42f,   0.50f,   0.60f,   1.00f);

	static const FSlateBrush* WhiteBrush()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}

	static const FSlateBrush* Rounded4()
	{
		static FSlateRoundedBoxBrush B(FLinearColor::White, 4.0f);
		return &B;
	}

	static const FSlateBrush* Rounded8()
	{
		static FSlateRoundedBoxBrush B(FLinearColor::White, 8.0f);
		return &B;
	}

	static const FSlateBrush* Rounded8Outlined()
	{
		static FSlateRoundedBoxBrush B(FLinearColor::White, 8.0f, FLinearColor(0.65f, 0.80f, 0.95f, 0.14f), 1.0f);
		return &B;
	}

	static const FSlateBrush* Rounded8Selected()
	{
		static FSlateRoundedBoxBrush B(FLinearColor::White, 8.0f, FLinearColor(0.26f, 0.82f, 1.00f, 0.72f), 1.5f);
		return &B;
	}

	static const FSlateBrush* Pill()
	{
		static FSlateRoundedBoxBrush B(FLinearColor::White, 14.0f, FLinearColor(0.65f, 0.80f, 0.95f, 0.16f), 1.0f);
		return &B;
	}

	static const FSlateBrush* Dot()
	{
		static FSlateRoundedBoxBrush B(FLinearColor::White, 3.5f);
		return &B;
	}

	static bool IsBtnHovered(const TWeakPtr<SButton>& W)
	{
		TSharedPtr<SButton> P = W.Pin();
		return P.IsValid() && P->IsHovered();
	}

	static FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	static FSlateFontInfo FontTracked(int32 Size, int32 Tracking, bool bBold = false)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
		F.LetterSpacing = Tracking;
		return F;
	}

	static const FButtonStyle& NoBorderBtn()
	{
		return FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
	}
}

static APWRCharacter* FindMenuPlayerChar(APWRHUD* HUD)
{
	if (!HUD || !HUD->GetWorld()) return nullptr;
	if (APlayerController* PC = HUD->PlayerOwner)
	{
		if (APWRCharacter* C = Cast<APWRCharacter>(PC->GetPawn())) return C;
	}
	for (TActorIterator<APWRCharacter> It(HUD->GetWorld()); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

static APWRWeather* FindMenuWeatherActor(APWRHUD* HUD)
{
	if (!HUD || !HUD->GetWorld()) return nullptr;
	for (TActorIterator<APWRWeather> It(HUD->GetWorld()); It; ++It) return *It;
	return nullptr;
}

static UPWRGameInstance* FindMenuGameInstance(APWRHUD* HUD)
{
	if (!HUD || !HUD->GetWorld()) return nullptr;
	return Cast<UPWRGameInstance>(HUD->GetWorld()->GetGameInstance());
}

void SPWRMenuWidget::Construct(const FArguments& InArgs)
{
	OwnerHUD = InArgs._OwnerHUD;
	bIsMainMenu = InArgs._bIsMainMenu;
	ActiveDrawer = 0; // Always open onto the clean, unobstructed Title Screen / Pause rail

	if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
	{
		SelectedRole = C->GetPlayerRole();
		CurrentFovDeg = C->GetCameraFOV();
	}
	if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		ActiveTimeSpeed = W->TimeSpeed;
	}
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		ActiveGraphicsPreset = GI->GetActiveGraphicsPreset();
		ActiveUpscalerMode   = GI->GetActiveUpscalerMode();
		CurrentResScalePct   = GI->GetActiveResScalePct();
	}

	ChildSlot
	[
		SAssignNew(RootHost, SBox)
		[
			BuildRootLayout()
		]
	];
}

void SPWRMenuWidget::RefreshMode(bool bMainMenu)
{
	bIsMainMenu = bMainMenu;
	ActiveDrawer = 0;
	if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
	{
		SelectedRole = C->GetPlayerRole();
		CurrentFovDeg = C->GetCameraFOV();
	}
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		ActiveGraphicsPreset = GI->GetActiveGraphicsPreset();
		ActiveUpscalerMode   = GI->GetActiveUpscalerMode();
		CurrentResScalePct   = GI->GetActiveResScalePct();
	}
	RebuildAll();
}

void SPWRMenuWidget::SetActiveDrawer(int32 DrawerId)
{
	ActiveDrawer = FMath::Clamp(DrawerId, 0, 6);
	RebuildAll();
}

void SPWRMenuWidget::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (ActiveDrawer == 6)
	{
		MpRefreshAccum += InDeltaTime;
		if (MpRefreshAccum >= 1.1f)
		{
			MpRefreshAccum = 0.f;
			RefreshMultiplayerLists();
		}
	}
}

void SPWRMenuWidget::RebuildAll()
{
	if (RootHost.IsValid())
	{
		RootHost->SetContent(BuildRootLayout());
	}
}

void SPWRMenuWidget::PlayClick(bool bConfirm) const
{
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		HUD->PlayMenuSound(bConfirm);
	}
}

FReply SPWRMenuWidget::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	if (K == EKeys::Escape || K == EKeys::Tab || K == EKeys::P)
	{
		if (ActiveDrawer != 0)
		{
			PlayClick(false);
			ActiveDrawer = 0;
			RebuildAll();
			return FReply::Handled();
		}
		if (!bIsMainMenu)
		{
			return OnResumeClicked();
		}
	}
	return FReply::Unhandled();
}

// =========================================================================
// Live text / slider bindings
// =========================================================================

FText SPWRMenuWidget::GetLiveStatusText() const
{
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		if (GI->IsHostingListenServer())
		{
			return FText::FromString(FString::Printf(TEXT("HOST LIVE  •  %d / 16 CREW  •  %s"),
				GI->GetConnectedPlayerCount(), *GI->GetBestJoinAddress()));
		}
		if (GI->IsConnectedClient())
		{
			return FText::FromString(FString::Printf(TEXT("MULTIPLAYER  •  %d / 16 CREW ONLINE"),
				GI->GetConnectedPlayerCount()));
		}
	}
	if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		const int32 TotalMin = FMath::FloorToInt(FMath::Fmod(W->TimeOfDay + 24.f, 24.f) * 60.f);
		const TCHAR* WStr = (W->Rain > 0.65f) ? TEXT("STORM") : (W->Rain > 0.15f) ? TEXT("RAIN")
			: (W->Fog > 0.35f) ? TEXT("MARINE FOG") : (W->Overcast > 0.45f) ? TEXT("CLOUDY") : TEXT("CLEAR");
		return FText::FromString(FString::Printf(TEXT("ONLINE  •  2,254 MWe  •  %02d:%02d %s"), (TotalMin / 60) % 24, TotalMin % 60, WStr));
	}
	return FText::FromString(TEXT("ONLINE  •  2,254 MWe  •  UNIT 2 & 3"));
}

FText SPWRMenuWidget::GetMultiplayerHintText() const
{
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		if (GI->IsHostingListenServer())
		{
			return FText::FromString(FString::Printf(TEXT("HOST %d/16"), GI->GetConnectedPlayerCount()));
		}
		if (GI->IsConnectedClient())
		{
			return FText::FromString(FString::Printf(TEXT("LIVE %d/16"), GI->GetConnectedPlayerCount()));
		}
		const int32 LanCount = GI->GetDiscoveredLanSessions().Num();
		if (LanCount > 0)
		{
			return FText::FromString(FString::Printf(TEXT("%d LAN"), LanCount));
		}
	}
	return FText::FromString(TEXT("HOST / LAN"));
}

FText SPWRMenuWidget::GetShortClockText() const
{
	if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		const int32 TotalMin = FMath::FloorToInt(FMath::Fmod(W->TimeOfDay + 24.f, 24.f) * 60.f);
		return FText::FromString(FString::Printf(TEXT("%02d:%02d"), (TotalMin / 60) % 24, TotalMin % 60));
	}
	return FText::FromString(TEXT("10:30"));
}

FText SPWRMenuWidget::GetLargeClockText() const
{
	if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		const float H = FMath::Fmod(W->TimeOfDay + 24.f, 24.f);
		const int32 TotalMin = FMath::FloorToInt(H * 60.f);
		const TCHAR* Phase = (H < 5.2f || H >= 20.0f) ? TEXT("NIGHT OPS")
			: (H < 7.0f) ? TEXT("DAWN")
			: (H < 11.5f) ? TEXT("MORNING")
			: (H < 16.5f) ? TEXT("DAYLIGHT")
			: (H < 18.2f) ? TEXT("GOLDEN HOUR")
			: TEXT("TWILIGHT");
		return FText::FromString(FString::Printf(TEXT("%02d:%02d   %s"), (TotalMin / 60) % 24, TotalMin % 60, Phase));
	}
	return FText::FromString(TEXT("10:30   MORNING"));
}

FText SPWRMenuWidget::GetCameraCaptionText() const
{
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		return FText::FromString(HUD->GetMenuCameraCaption());
	}
	return FText::FromString(TEXT("CAM 01 / 04   •   COASTAL STATION OVERVIEW"));
}

FText SPWRMenuWidget::GetRoleSubText() const
{
	const FPWRRoleDescriptor& D = PWRGetRoleDescriptor(SelectedRole);
	return FText::FromString(FString::Printf(TEXT("%s  (%s)"), D.Title, D.ShortCode));
}

FText SPWRMenuWidget::GetFovValueText() const
{
	return FText::FromString(FString::Printf(TEXT("%d°"), FMath::RoundToInt(CurrentFovDeg)));
}

FText SPWRMenuWidget::GetResScaleValueText() const
{
	return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(CurrentResScalePct)));
}

float SPWRMenuWidget::GetTimeSliderValue() const
{
	if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		return FMath::Clamp(FMath::Fmod(W->TimeOfDay + 24.f, 24.f) / 24.f, 0.f, 1.f);
	}
	return 10.5f / 24.f;
}

float SPWRMenuWidget::GetFovSliderValue() const
{
	return FMath::Clamp((CurrentFovDeg - 75.f) / 35.f, 0.f, 1.f);
}

float SPWRMenuWidget::GetResScaleSliderValue() const
{
	return FMath::Clamp((CurrentResScalePct - 38.f) / 62.f, 0.f, 1.f);
}

// =========================================================================
// Full-Screen Root Composition — Minimalist Cinematic Menu (Image #1 Style)
// 100% open full-bleed live 3D San Onofre world + soft left-edge atmospheric
// vignette + wide-tracked typography + borderless vertical menu + quiet footer
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildLeftVignette()
{
	// Smooth multi-band horizontal atmospheric scrim along the left ~540px so crisp
	// white typography pops cleanly over sunlit sky, ocean, or concrete with ZERO hard box edge!
	static const float BandWidths[9] = { 90.f, 70.f, 65.f, 60.f, 60.f, 55.f, 55.f, 50.f, 45.f };
	static const float BandAlphas[9] = { 0.54f, 0.46f, 0.37f, 0.28f, 0.20f, 0.13f, 0.08f, 0.04f, 0.015f };

	TSharedRef<SHorizontalBox> Grad = SNew(SHorizontalBox);
	for (int32 i = 0; i < 9; ++i)
	{
		Grad->AddSlot().AutoWidth()
		[
			SNew(SBox).WidthOverride(BandWidths[i])
			[
				SNew(SBorder)
				.BorderImage(PWRUI::WhiteBrush())
				.BorderBackgroundColor(FLinearColor(0.004f, 0.007f, 0.012f, BandAlphas[i]))
			]
		];
	}
	return Grad;
}

TSharedRef<SWidget> SPWRMenuWidget::BuildRootLayout()
{
	TSharedRef<SOverlay> Root = SNew(SOverlay);

	// Layer 0: Pause Menu gets a gentle frosted glass veil; Main Menu is 100% open live 3D world!
	if (!bIsMainMenu)
	{
		Root->AddSlot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SBackgroundBlur)
			.BlurStrength(6.5f)
			[
				SNew(SBorder)
				.BorderImage(PWRUI::WhiteBrush())
				.BorderBackgroundColor(PWRUI::PauseVeil)
			]
		];
	}

	// Layer 1: Soft left-edge atmospheric vignette (no opaque box, no hard vertical border)
	Root->AddSlot()
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Fill)
	[
		BuildLeftVignette()
	];

	// Layer 2: Minimalist left hero title + borderless vertical menu + optional sleek side drawer
	TSharedRef<SHorizontalBox> Columns = SNew(SHorizontalBox);

	Columns->AddSlot().AutoWidth()
	[
		BuildLeftRail()
	];

	if (ActiveDrawer != 0)
	{
		Columns->AddSlot().AutoWidth().Padding(FMargin(16.f, 0.f, 0.f, 0.f))
		[
			BuildDrawerShell()
		];
	}

	Root->AddSlot()
	.HAlign(HAlign_Fill)
	.VAlign(VAlign_Fill)
	[
		Columns
	];

	// Layer 3: Ultra-minimal translucent bottom bar (bottom-left hint + bottom-right cam & colophon)
	Root->AddSlot()
	.HAlign(HAlign_Fill)
	.VAlign(VAlign_Bottom)
	.Padding(FMargin(74.f, 0.f, 36.f, 24.f))
	[
		BuildBottomBar()
	];

	return Root;
}

// =========================================================================
// Minimalist Left Hero Title + Borderless Vertical Menu List (Image #1 Style)
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildLeftRail()
{
	// Helper: Borderless minimalist menu item with subtle leading dash on hover/active
	auto MakeMinimalItem = [this](const TCHAR* Label, bool bActive, bool bIsPrimary, bool bDanger, FOnClicked OnClick) -> TSharedRef<SWidget>
	{
		TSharedPtr<SButton> Btn;
		SAssignNew(Btn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f, 6.f, 24.f, 6.f))
			.OnClicked(OnClick);
		TWeakPtr<SButton> WBtn = Btn;

		Btn->SetContent(
			SNew(SHorizontalBox)
			// Leading crisp horizontal dash "—" shown when active, hovered, or primary item with no drawer open
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
			[
				SNew(SBox).WidthOverride(18.f).HeightOverride(1.5f)
				[
					SNew(SBorder)
					.BorderImage(PWRUI::WhiteBrush())
					.BorderBackgroundColor_Lambda([WBtn, bActive, bIsPrimary, bDanger, this]() {
						const bool bHov = PWRUI::IsBtnHovered(WBtn);
						const bool bShow = bActive || bHov || (bIsPrimary && ActiveDrawer == 0);
						if (!bShow) return FLinearColor(1.f, 1.f, 1.f, 0.f);
						if (bDanger && bHov) return FLinearColor(0.98f, 0.45f, 0.40f, 0.95f);
						return bActive ? PWRUI::Cyan : FLinearColor(0.96f, 0.97f, 0.99f, bHov ? 1.0f : 0.85f);
					})
				]
			]
			// Clean wide-tracked uppercase label with subtle drop-shadow for readability over bright 3D scenes
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(PWRUI::FontTracked(12, 160, false))
				.ShadowOffset(FVector2D(0.f, 1.5f))
				.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.72f))
				.ColorAndOpacity_Lambda([WBtn, bActive, bIsPrimary, bDanger, this]() {
					const bool bHov = PWRUI::IsBtnHovered(WBtn);
					if (bDanger && bHov) return FLinearColor(1.0f, 0.62f, 0.56f, 1.0f);
					if (bActive) return PWRUI::Cyan;
					if (bHov || (bIsPrimary && ActiveDrawer == 0)) return FLinearColor(0.98f, 0.99f, 1.0f, 1.0f);
					return FLinearColor(0.86f, 0.90f, 0.94f, 0.56f);
				})
			]
		);
		return Btn.ToSharedRef();
	};

	TSharedRef<SVerticalBox> MenuItems = SNew(SVerticalBox);

	// 1) Primary Action: START SHIFT (Main Menu) or RESUME (Paused)
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		MakeMinimalItem(
			bIsMainMenu ? TEXT("START SHIFT") : TEXT("RESUME"),
			false,
			true,
			false,
			FOnClicked::CreateSP(this, &SPWRMenuWidget::OnPrimaryActionClicked))
	];

	// 2) Core Station Navigation
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		MakeMinimalItem(TEXT("ASSIGNMENT"), ActiveDrawer == 1, false, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(1); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		MakeMinimalItem(TEXT("MULTIPLAYER"), ActiveDrawer == 6, false, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(6); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		MakeMinimalItem(TEXT("FACILITY TRAVEL"), ActiveDrawer == 2, false, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(2); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		MakeMinimalItem(TEXT("TIME & WEATHER"), ActiveDrawer == 3, false, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(3); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		MakeMinimalItem(TEXT("SETTINGS"), ActiveDrawer == 4, false, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(4); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		MakeMinimalItem(TEXT("CONTROLS"), ActiveDrawer == 5, false, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(5); return FReply::Handled(); }))
	];

	if (!bIsMainMenu)
	{
		MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 4.f))
		[
			MakeMinimalItem(TEXT("MAIN MENU"), false, false, false,
				FOnClicked::CreateSP(this, &SPWRMenuWidget::OnReturnToMainMenuClicked))
		];
	}

	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, bIsMainMenu ? 10.f : 2.f, 0.f, 0.f))
	[
		MakeMinimalItem(TEXT("QUIT"), false, false, true,
			FOnClicked::CreateSP(this, &SPWRMenuWidget::OnQuitClicked))
	];

	return SNew(SBox)
		.WidthOverride(440.f)
		.Padding(FMargin(74.f, 0.f, 24.f, 56.f))
		[
			SNew(SVerticalBox)
			// Top flexible spacer positions the title block cleanly at ~36% from top (matching Image #1)
			+ SVerticalBox::Slot().FillHeight(0.42f)
			[
				SNew(SSpacer)
			]
			// Wide-tracked ultra-clean title ("PWR SIM" / "PAUSED")
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(bIsMainMenu ? TEXT("PWR SIM") : TEXT("PAUSED")))
				.Font(PWRUI::FontTracked(46, 300, false))
				.ShadowOffset(FVector2D(0.f, 2.f))
				.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.62f))
				.ColorAndOpacity(FLinearColor(0.98f, 0.99f, 1.0f, 0.98f))
			]
			// Thin horizontal dash + wide-tracked subtitle ("—  SAN ONOFRE NUCLEAR STATION")
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(3.f, 8.f, 0.f, 42.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
				[
					SNew(SBox).WidthOverride(26.f).HeightOverride(1.5f)
					[
						SNew(SBorder)
						.BorderImage(PWRUI::WhiteBrush())
						.BorderBackgroundColor(FLinearColor(0.94f, 0.96f, 0.99f, 0.78f))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(bIsMainMenu
						? TEXT("SAN ONOFRE NUCLEAR STATION")
						: ((FindMenuGameInstance(OwnerHUD.Get()) && FindMenuGameInstance(OwnerHUD.Get())->IsInMultiplayer())
							? TEXT("LIVE MULTIPLAYER SHIFT")
							: TEXT("SIMULATION SUSPENDED"))))
					.Font(PWRUI::FontTracked(9, 200, false))
					.ShadowOffset(FVector2D(0.f, 1.f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.68f))
					.ColorAndOpacity(FLinearColor(0.90f, 0.93f, 0.97f, 0.84f))
				]
			]
			// Minimalist borderless menu list
			+ SVerticalBox::Slot().AutoHeight()
			[
				MenuItems
			]
			// Bottom flexible spacer
			+ SVerticalBox::Slot().FillHeight(0.58f)
			[
				SNew(SSpacer)
			]
		];
}

// =========================================================================
// Minimalist Bottom Edge Bar (Bottom-Left Hint + Bottom-Right Cam & Build)
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildBottomBar()
{
	auto MakeSubtleArrow = [this](const TCHAR* Sym, FOnClicked Cb) -> TSharedRef<SWidget>
	{
		TSharedPtr<SButton> B;
		SAssignNew(B, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(6.f, 2.f))
			.OnClicked(Cb);
		TWeakPtr<SButton> WB = B;
		B->SetContent(
			SNew(STextBlock)
			.Text(FText::FromString(Sym))
			.Font(PWRUI::FontTracked(9, 80, false))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.72f))
			.ColorAndOpacity_Lambda([WB]() {
				return PWRUI::IsBtnHovered(WB) ? FLinearColor(1.f, 1.f, 1.f, 1.f) : FLinearColor(0.86f, 0.90f, 0.95f, 0.65f);
			})
		);
		return B.ToSharedRef();
	};

	TSharedRef<SHorizontalBox> RightSide = SNew(SHorizontalBox);
	if (bIsMainMenu)
	{
		RightSide->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeSubtleArrow(TEXT("<"), FOnClicked::CreateLambda([this]() {
				PlayClick(false);
				if (APWRHUD* HUD = OwnerHUD.Get()) HUD->PrevMenuCamera();
				return FReply::Handled();
			}))
		];
		RightSide->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.f, 0.f))
		[
			SNew(STextBlock)
			.Text(this, &SPWRMenuWidget::GetCameraCaptionText)
			.Font(PWRUI::FontTracked(8, 130, false))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f))
			.ColorAndOpacity(FLinearColor(0.90f, 0.93f, 0.97f, 0.74f))
		];
		RightSide->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 18.f, 0.f))
		[
			MakeSubtleArrow(TEXT(">"), FOnClicked::CreateLambda([this]() {
				PlayClick(false);
				if (APWRHUD* HUD = OwnerHUD.Get()) HUD->NextMenuCamera();
				return FReply::Handled();
			}))
		];
	}

	RightSide->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		SNew(STextBlock)
		.Text(FText::FromString(TEXT("v0.0.5   ·   SAN ONOFRE   ·   UNREAL ENGINE 5.8")))
		.Font(PWRUI::FontTracked(8, 140, false))
		.ShadowOffset(FVector2D(0.f, 1.f))
		.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f))
		.ColorAndOpacity(FLinearColor(0.86f, 0.90f, 0.95f, 0.62f))
	];

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(this, &SPWRMenuWidget::GetLiveStatusText)
			.Font(PWRUI::FontTracked(8, 140, false))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f))
			.ColorAndOpacity(FLinearColor(0.88f, 0.92f, 0.96f, 0.68f))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SSpacer)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			RightSide
		];
}

// =========================================================================
// Full-Height Flush Frosted Side Drawer (580 px wide, leaves right 3D scene live!)
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildDrawerShell()
{
	const TCHAR* Title = TEXT("");
	const TCHAR* Sub   = TEXT("");
	TSharedRef<SWidget> Body = SNullWidget::NullWidget;

	switch (ActiveDrawer)
	{
	case 1:
		Title = TEXT("ASSIGNMENT & ROLES");
		Sub   = TEXT("Choose your station role — sets authentic uniform, PPE, 3D equipment & starting post");
		Body  = BuildRolesDrawer();
		break;
	case 2:
		Title = TEXT("FACILITY TRAVEL");
		Sub   = TEXT("Instant transport across the Nuclear Island, Turbine Deck, Switchyard & Coast");
		Body  = BuildTravelDrawer();
		break;
	case 3:
		Title = TEXT("TIME & WEATHER");
		Sub   = TEXT("Live atmosphere — watch the Pacific sun, twilight & marine layer transform in real time");
		Body  = BuildEnvironmentDrawer();
		break;
	case 4:
		Title = TEXT("DISPLAY & GRAPHICS");
		Sub   = TEXT("Live Lumen GI scalability, Field of View & render scale — zero restart required");
		Body  = BuildGraphicsDrawer();
		break;
	case 5:
		Title = TEXT("CONTROLS & FIELD GUIDE");
		Sub   = TEXT("On-foot plant operations, 3D survey tools, ladders & vehicles");
		Body  = BuildControlsDrawer();
		break;
	case 6:
		Title = TEXT("MULTIPLAYER SHIFT");
		Sub   = TEXT("Zero-backend Listen Server — host up to 16 crew, auto-discover LAN shifts, or direct IP connect");
		Body  = BuildMultiplayerDrawer();
		break;
	default:
		break;
	}

	TSharedPtr<SButton> CloseBtn;
	SAssignNew(CloseBtn, SButton)
		.ButtonStyle(&PWRUI::NoBorderBtn())
		.ContentPadding(FMargin(0.f))
		.OnClicked_Lambda([this]() { PlayClick(false); ActiveDrawer = 0; RebuildAll(); return FReply::Handled(); });
	TWeakPtr<SButton> WClose = CloseBtn;

	CloseBtn->SetContent(
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8())
		.BorderBackgroundColor_Lambda([WClose]() {
			return PWRUI::IsBtnHovered(WClose) ? PWRUI::SurfaceHover : PWRUI::Surface;
		})
		.Padding(FMargin(12.f, 7.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("CLOSE  [ESC]")))
			.Font(PWRUI::Font(9, true))
			.ColorAndOpacity(PWRUI::TextSecondary)
		]
	);

	return SNew(SBox)
		.WidthOverride(596.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBackgroundBlur)
				.BlurStrength(16.f)
				[
					SNew(SBorder)
					.BorderImage(PWRUI::WhiteBrush())
					.BorderBackgroundColor(PWRUI::DrawerBg)
					.Padding(FMargin(28.f, 32.f, 28.f, 24.f))
					[
						SNew(SVerticalBox)
						// Drawer Header
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 16.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock)
									.Text(FText::FromString(Title))
									.Font(PWRUI::Font(17, true))
									.ColorAndOpacity(PWRUI::TextPrimary)
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
								[
									SNew(STextBlock)
									.Text(FText::FromString(Sub))
									.Font(PWRUI::Font(9, false))
									.ColorAndOpacity(PWRUI::TextMuted)
									.AutoWrapText(true)
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(12.f, 0.f, 0.f, 0.f))
							[
								CloseBtn.ToSharedRef()
							]
						]
						// Divider
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 16.f))
						[
							SNew(SBox).HeightOverride(1.f)
							[
								SNew(SBorder).BorderImage(PWRUI::WhiteBrush()).BorderBackgroundColor(PWRUI::Divider)
							]
						]
						// Drawer Scrollable Body
						+ SVerticalBox::Slot().FillHeight(1.f)
						[
							Body
						]
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(1.f)
				[
					SNew(SBorder).BorderImage(PWRUI::WhiteBrush()).BorderBackgroundColor(PWRUI::Hairline)
				]
			]
		];
}

// =========================================================================
// Drawer 1: Roles & Loadouts
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildRolesDrawer()
{
	const TArray<FPWRRoleDescriptor>& Roles = PWRGetAllPlayerRoles();
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);

	auto MakeTag = [](const TCHAR* Text, FLinearColor Tint) -> TSharedRef<SWidget>
	{
		return SNew(SBorder)
			.BorderImage(PWRUI::Rounded4())
			.BorderBackgroundColor(FLinearColor(Tint.R * 0.16f, Tint.G * 0.16f, Tint.B * 0.16f, 0.92f))
			.Padding(FMargin(7.f, 2.5f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Text))
				.Font(PWRUI::Font(8, true))
				.ColorAndOpacity(Tint)
			];
	};

	for (const FPWRRoleDescriptor& R : Roles)
	{
		const bool bSel = (SelectedRole == R.Role);
		const EPWRPlayerRole RoleEnum = R.Role;

		TSharedRef<SHorizontalBox> Tags = SNew(SHorizontalBox);
		auto AddItemTag = [&](uint32 Bit, const TCHAR* Name, FLinearColor Col) {
			if (R.DefaultItemMask & Bit)
			{
				Tags->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 6.f, 0.f))[ MakeTag(Name, Col) ];
			}
		};
		AddItemTag(EPWRItem::Badge,   TEXT("SITE BADGE"),   PWRUI::Emerald);
		AddItemTag(EPWRItem::Keycard, TEXT("MCR KEY"),      PWRUI::Cyan);
		AddItemTag(EPWRItem::Radio,   TEXT("PLANT RADIO"),  FLinearColor(0.72f, 0.84f, 0.96f, 1.f));
		AddItemTag(EPWRItem::Wrench,  TEXT("PIPE WRENCH"),  PWRUI::Gold);
		AddItemTag(EPWRItem::Geiger,  TEXT("LUDLUM GM-3"),  FLinearColor(1.0f, 0.78f, 0.24f, 1.f));

		TSharedPtr<SButton> CardBtn;
		SAssignNew(CardBtn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([this, RoleEnum]() { SelectRole(RoleEnum); return FReply::Handled(); });
		TWeakPtr<SButton> WCard = CardBtn;

		CardBtn->SetContent(
			SNew(SBorder)
			.BorderImage(bSel ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WCard, bSel]() {
				if (bSel) return PWRUI::SurfaceSelected;
				return PWRUI::IsBtnHovered(WCard) ? PWRUI::SurfaceHover : PWRUI::Surface;
			})
			.Padding(FMargin(16.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(R.Title))
						.Font(PWRUI::Font(12, true))
						.ColorAndOpacity(PWRUI::TextPrimary)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBorder)
						.BorderImage(PWRUI::Rounded4())
						.BorderBackgroundColor(bSel ? FLinearColor(0.08f, 0.34f, 0.46f, 1.f) : FLinearColor(0.09f, 0.13f, 0.19f, 0.95f))
						.Padding(FMargin(8.f, 3.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(R.Clearance))
							.Font(PWRUI::Font(8, true))
							.ColorAndOpacity(bSel ? PWRUI::Cyan : PWRUI::Gold)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 7.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(R.Description))
					.Font(PWRUI::Font(9, false))
					.ColorAndOpacity(PWRUI::TextSecondary)
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						Tags
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(R.SpawnLabel))
						.Font(PWRUI::Font(8, true))
						.ColorAndOpacity(PWRUI::TextMuted)
					]
				]
			]
		);

		List->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 6.f, 10.f))[ CardBtn.ToSharedRef() ];
	}

	const FPWRRoleDescriptor& SelDesc = PWRGetRoleDescriptor(SelectedRole);
	TSharedPtr<SButton> DeployBtn;
	SAssignNew(DeployBtn, SButton)
		.ButtonStyle(&PWRUI::NoBorderBtn())
		.ContentPadding(FMargin(0.f))
		.OnClicked(this, &SPWRMenuWidget::OnDeployRoleClicked);
	TWeakPtr<SButton> WDeploy = DeployBtn;

	DeployBtn->SetContent(
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8())
		.BorderBackgroundColor_Lambda([WDeploy]() {
			return PWRUI::IsBtnHovered(WDeploy) ? PWRUI::PrimaryHover : PWRUI::PrimaryBg;
		})
		.Padding(FMargin(18.f, 13.f))
		.HAlign(HAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("DEPLOY AS %s"), *FString(SelDesc.Title).ToUpper())))
			.Font(PWRUI::Font(11, true))
			.ColorAndOpacity(PWRUI::TextPrimary)
		]
	);

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[ List ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))
		[
			DeployBtn.ToSharedRef()
		];
}

// =========================================================================
// Drawer 2: Facility Travel (Grouped by Station Sector)
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildTravelDrawer()
{
	struct FDest { const TCHAR* Code; const TCHAR* Name; const TCHAR* Desc; };

	auto MakeSector = [this](const TCHAR* SectorTitle, const FDest* Items, int32 Count) -> TSharedRef<SWidget>
	{
		TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f));
		for (int32 i = 0; i < Count; ++i)
		{
			const FString Code(Items[i].Code);
			TSharedPtr<SButton> Btn;
			SAssignNew(Btn, SButton)
				.ButtonStyle(&PWRUI::NoBorderBtn())
				.ContentPadding(FMargin(0.f))
				.OnClicked_Lambda([this, Code]() { return OnTravelClicked(Code); });
			TWeakPtr<SButton> WBtn = Btn;

			Btn->SetContent(
				SNew(SBorder)
				.BorderImage(PWRUI::Rounded8Outlined())
				.BorderBackgroundColor_Lambda([WBtn]() {
					return PWRUI::IsBtnHovered(WBtn) ? PWRUI::SurfaceHover : PWRUI::Surface;
				})
				.Padding(FMargin(14.f, 11.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(Items[i].Name))
						.Font(PWRUI::Font(10, true))
						.ColorAndOpacity_Lambda([WBtn]() { return PWRUI::IsBtnHovered(WBtn) ? PWRUI::Cyan : PWRUI::TextPrimary; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Items[i].Desc))
						.Font(PWRUI::Font(8, false))
						.ColorAndOpacity(PWRUI::TextMuted)
					]
				]
			);
			Grid->AddSlot(i % 2, i / 2)[ Btn.ToSharedRef() ];
		}

		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 0.f, 0.f, 6.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(SectorTitle))
				.Font(PWRUI::Font(9, true))
				.ColorAndOpacity(PWRUI::Gold)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
			[
				Grid
			];
	};

	static const FDest NuclearIsland[6] = {
		{TEXT("control"),  TEXT("Main Control Room (L2)"),    TEXT("Unit 2 & 3 horseshoe reactor consoles")},
		{TEXT("cont1"),    TEXT("Unit 3 Containment"),        TEXT("RPV, CRDMs, SGs, RCPs & Polar Crane")},
		{TEXT("cont2"),    TEXT("Unit 2 Containment"),        TEXT("Twin CE PWR reactor vessel bay")},
		{TEXT("fuel1"),    TEXT("Fuel Handling Building"),    TEXT("Cherenkov Spent Fuel Pool & racks")},
		{TEXT("aux1"),     TEXT("Auxiliary Building"),        TEXT("Switchback stairs, pumps & piping")},
		{TEXT("rca2"),     TEXT("Unit 2 RCA Vestibule"),      TEXT("HP desk & portal contamination monitors")},
	};
	static const FDest PowerGrid[3] = {
		{TEXT("turb1"),      TEXT("Unit 2 Turbine Hall"),     TEXT("HP/LP turbine-generator & governor")},
		{TEXT("switchyard"), TEXT("230 kV Switchyard"),       TEXT("HV breakers, towers & GSU feeds")},
		{TEXT("ctrlobby"),   TEXT("Control Bldg Lobby"),      TEXT("West main entrance & MCR access")},
	};
	static const FDest SecurityYard[3] = {
		{TEXT("saf"),   TEXT("SAF Security Plaza"),           TEXT("Metal portals & security officers")},
		{TEXT("carts"), TEXT("Protected Area Carts"),         TEXT("Drivable electric plant utility carts")},
		{TEXT("gate"),  TEXT("Main Gate & I-5 Coastal"),      TEXT("Station entrance, fleet & traffic")},
	};

	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ MakeSector(TEXT("NUCLEAR ISLAND"), NuclearIsland, 6) ]
			+ SVerticalBox::Slot().AutoHeight()[ MakeSector(TEXT("POWER CONVERSION & GRID"), PowerGrid, 3) ]
			+ SVerticalBox::Slot().AutoHeight()[ MakeSector(TEXT("SECURITY & EXTERIOR YARD"), SecurityYard, 3) ]
		];
}

// =========================================================================
// Drawer 3: Live Time & Coastal Weather (Real-Time Interactive Slider!)
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildEnvironmentDrawer()
{
	auto MakePillBtn = [this](const TCHAR* Label, bool bActive, FOnClicked Cb) -> TSharedRef<SWidget>
	{
		TSharedPtr<SButton> Btn;
		SAssignNew(Btn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnClicked(Cb);
		TWeakPtr<SButton> WBtn = Btn;

		Btn->SetContent(
			SNew(SBorder)
			.BorderImage(bActive ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WBtn, bActive]() {
				if (bActive) return PWRUI::SurfaceSelected;
				return PWRUI::IsBtnHovered(WBtn) ? PWRUI::SurfaceHover : PWRUI::Surface;
			})
			.Padding(FMargin(12.f, 11.f))
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(PWRUI::Font(10, true))
				.ColorAndOpacity(bActive ? PWRUI::Cyan : PWRUI::TextPrimary)
			]
		);
		return Btn.ToSharedRef();
	};

	// Live Time-of-Day presets
	TSharedRef<SUniformGridPanel> TimeGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f));
	struct FTimeOpt { const TCHAR* Label; float H; };
	static const FTimeOpt Times[6] = {
		{TEXT("05:45  Dawn"),         5.75f},
		{TEXT("09:30  Morning"),      9.50f},
		{TEXT("13:00  Midday"),      13.00f},
		{TEXT("17:45  Golden Hour"), 17.75f},
		{TEXT("18:35  Twilight"),    18.58f},
		{TEXT("22:30  Night Ops"),   22.50f},
	};
	for (int32 i = 0; i < 6; ++i)
	{
		const float H = Times[i].H;
		TimeGrid->AddSlot(i % 3, i / 3)
		[
			MakePillBtn(Times[i].Label, false, FOnClicked::CreateLambda([this, H]() { return OnTimeClicked(H); }))
		];
	}

	// Coastal Weather Presets
	TSharedRef<SUniformGridPanel> WeatherGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f));
	static const TCHAR* WNames[5]  = {TEXT("clear"), TEXT("cloudy"), TEXT("rain"), TEXT("storm"), TEXT("fog")};
	static const TCHAR* WLabels[5] = {TEXT("Clear Sky"), TEXT("Coastal Clouds"), TEXT("Pacific Rain"), TEXT("Coastal Storm"), TEXT("Marine Fog")};
	for (int32 i = 0; i < 5; ++i)
	{
		const FString P(WNames[i]);
		const bool bAct = ActiveWeatherPreset.Equals(P, ESearchCase::IgnoreCase);
		WeatherGrid->AddSlot(i % 3, i / 3)
		[
			MakePillBtn(WLabels[i], bAct, FOnClicked::CreateLambda([this, P]() { return OnWeatherClicked(P); }))
		];
	}

	// Clock Flow Speed
	TSharedRef<SUniformGridPanel> SpeedGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(5.f));
	struct FSpd { const TCHAR* L; float V; };
	static const FSpd Spds[4] = {{TEXT("Freeze"), 0.f}, {TEXT("Real-Time 1x"), 0.0167f}, {TEXT("Sim Normal"), 0.5f}, {TEXT("Fast 6x"), 6.f}};
	for (int32 i = 0; i < 4; ++i)
	{
		const float V = Spds[i].V;
		const bool bAct = FMath::IsNearlyEqual(ActiveTimeSpeed, V, 0.02f);
		SpeedGrid->AddSlot(i % 2, i / 2)
		[
			MakePillBtn(Spds[i].L, bAct, FOnClicked::CreateLambda([this, V]() { return OnTimeSpeedClicked(V); }))
		];
	}

	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			SNew(SVerticalBox)
			// Live Solar Clock Card + Real-Time Slider
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 16.f))
			[
				SNew(SBorder)
				.BorderImage(PWRUI::Rounded8Outlined())
				.BorderBackgroundColor(PWRUI::Surface)
				.Padding(FMargin(18.f, 16.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("SOLAR TIME OF DAY  (DRAG TO SCRUB LIVE SKY)")))
							.Font(PWRUI::Font(9, true))
							.ColorAndOpacity(PWRUI::Gold)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 10.f))
					[
						SNew(STextBlock)
						.Text(this, &SPWRMenuWidget::GetLargeClockText)
						.Font(PWRUI::Font(20, true))
						.ColorAndOpacity(PWRUI::TextPrimary)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SSlider)
						.Value(this, &SPWRMenuWidget::GetTimeSliderValue)
						.OnValueChanged(this, &SPWRMenuWidget::OnTimeSliderChanged)
						.SliderBarColor(FLinearColor(0.18f, 0.28f, 0.40f, 1.f))
						.SliderHandleColor(PWRUI::Cyan)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 0.f, 0.f, 6.f))
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("QUICK TIME PRESETS"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 18.f))[ TimeGrid ]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 0.f, 0.f, 6.f))
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("COASTAL WEATHER"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 18.f))[ WeatherGrid ]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 0.f, 0.f, 6.f))
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("CLOCK FLOW SPEED"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
			]
			+ SVerticalBox::Slot().AutoHeight()[ SpeedGrid ]
		];
}

// =========================================================================
// Drawer 4: Display, Graphics, FOV & Resolution Scale
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildGraphicsDrawer()
{
	struct FPreset { int32 Id; const TCHAR* Name; const TCHAR* Desc; };
	static const FPreset Presets[4] = {
		{0, TEXT("PERFORMANCE  (LOW GPU)"),   TEXT("TSR Performance (50%), lighter Lumen & shadows for laptops / integrated GPUs.")},
		{1, TEXT("BALANCED  (RECOMMENDED)"),  TEXT("Nanite + TSR Quality (67%), Lumen GI & budgeted VSM shadows (~45% lower GPU load, native clarity).")},
		{2, TEXT("HIGH REALISM"),             TEXT("TSR High (75%), full Lumen GI + Reflections, crisp VSM shadows & volumetric clouds.")},
		{3, TEXT("ULTRA CINEMATIC"),          TEXT("Native 100% TSR, maximum Lumen GI precision, shadow resolution & post-process realism.")},
	};

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	// Automatic Graphics Hardware Detection Card + Re-Run Auto-Detect Button
	UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get());
	const FString GpuSummary = (GI && !GI->GetAutoGraphicsSummary().IsEmpty())
		? GI->GetAutoGraphicsSummary()
		: TEXT("Hardware automatically profiled on startup");

	TSharedPtr<SButton> AutoBtn;
	SAssignNew(AutoBtn, SButton)
		.ButtonStyle(&PWRUI::NoBorderBtn())
		.ContentPadding(FMargin(0.f))
		.OnClicked(this, &SPWRMenuWidget::OnAutoDetectGraphicsClicked);
	TWeakPtr<SButton> WAutoBtn = AutoBtn;

	AutoBtn->SetContent(
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded4())
		.BorderBackgroundColor_Lambda([WAutoBtn]() {
			return PWRUI::IsBtnHovered(WAutoBtn) ? PWRUI::PrimaryHover : PWRUI::PrimaryBg;
		})
		.Padding(FMargin(14.f, 7.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("AUTO-DETECT")))
			.Font(PWRUI::Font(9, true))
			.ColorAndOpacity(PWRUI::TextPrimary)
		]
	);

	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
	[
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Outlined())
		.BorderBackgroundColor(PWRUI::Surface)
		.Padding(FMargin(15.f, 11.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("AUTOMATIC GRAPHICS PROFILE")))
					.Font(PWRUI::Font(9, true))
					.ColorAndOpacity(PWRUI::Gold)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(GpuSummary))
					.Font(PWRUI::Font(8, false))
					.ColorAndOpacity(PWRUI::TextSecondary)
					.AutoWrapText(true)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				AutoBtn.ToSharedRef()
			]
		]
	];

	Box->AddSlot().AutoHeight().Padding(FMargin(4.f, 0.f, 0.f, 8.f))
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("RENDER QUALITY PRESET"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
	];

	for (const FPreset& P : Presets)
	{
		const bool bAct = (ActiveGraphicsPreset == P.Id);
		const int32 Id = P.Id;
		TSharedPtr<SButton> Btn;
		SAssignNew(Btn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([this, Id]() { return OnGraphicsPresetClicked(Id); });
		TWeakPtr<SButton> WBtn = Btn;

		Btn->SetContent(
			SNew(SBorder)
			.BorderImage(bAct ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WBtn, bAct]() {
				if (bAct) return PWRUI::SurfaceSelected;
				return PWRUI::IsBtnHovered(WBtn) ? PWRUI::SurfaceHover : PWRUI::Surface;
			})
			.Padding(FMargin(15.f, 11.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(P.Name)).Font(PWRUI::Font(10, true)).ColorAndOpacity(bAct ? PWRUI::Cyan : PWRUI::TextPrimary)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
				[
					SNew(STextBlock).Text(FText::FromString(P.Desc)).Font(PWRUI::Font(8, false)).ColorAndOpacity(PWRUI::TextSecondary).AutoWrapText(true)
				]
			]
		);
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ Btn.ToSharedRef() ];
	}

	// Built-In Upscaling Selector (UE5 TSR built-in on all GPUs + automatic DLSS/FSR hook if installed)
	const bool bHasDLSS = (IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable")) != nullptr);
	const bool bHasFSR  = (IConsoleManager::Get().FindConsoleVariable(TEXT("r.FidelityFX.FSR3.Enabled")) != nullptr);
	const FString UpscalerLabel = bHasDLSS
		? TEXT("BUILT-IN UPSCALING  (NVIDIA DLSS + UE5 TSR)")
		: (bHasFSR ? TEXT("BUILT-IN UPSCALING  (AMD FSR + UE5 TSR)") : TEXT("BUILT-IN UPSCALING  (UE5 TSR  •  ALL GPUs)"));

	Box->AddSlot().AutoHeight().Padding(FMargin(4.f, 6.f, 0.f, 6.f))
	[
		SNew(STextBlock).Text(FText::FromString(UpscalerLabel)).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
	];

	struct FUpscaleMode { int32 Id; const TCHAR* Name; const TCHAR* Pct; };
	static const FUpscaleMode Modes[5] = {
		{0, TEXT("NATIVE"),     TEXT("100%")},
		{1, TEXT("QUALITY"),    TEXT("67%")},
		{2, TEXT("BALANCED"),   TEXT("58%")},
		{3, TEXT("PERF"),       TEXT("50%")},
		{4, TEXT("ULTRA"),      TEXT("38%")},
	};
	TSharedRef<SHorizontalBox> UpscaleRow = SNew(SHorizontalBox);
	for (const FUpscaleMode& M : Modes)
	{
		const bool bAct = (ActiveUpscalerMode == M.Id);
		const int32 Mid = M.Id;
		TSharedPtr<SButton> UBtn;
		SAssignNew(UBtn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([this, Mid]() { return OnUpscalerModeClicked(Mid); });
		TWeakPtr<SButton> WUBtn = UBtn;
		UBtn->SetContent(
			SNew(SBorder)
			.BorderImage(bAct ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WUBtn, bAct]() {
				if (bAct) return PWRUI::SurfaceSelected;
				return PWRUI::IsBtnHovered(WUBtn) ? PWRUI::SurfaceHover : PWRUI::Surface;
			})
			.Padding(FMargin(6.f, 8.f))
			.HAlign(HAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(M.Name)).Font(PWRUI::Font(8, true)).ColorAndOpacity(bAct ? PWRUI::Cyan : PWRUI::TextPrimary)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(M.Pct)).Font(PWRUI::Font(8, false)).ColorAndOpacity(PWRUI::TextMuted)
				]
			]
		);
		UpscaleRow->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, (M.Id < 4) ? 6.f : 0.f, 0.f))[ UBtn.ToSharedRef() ];
	}
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UpscaleRow ];

	// Live Sliders Card (Field of View + Resolution Scale)
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 12.f))
	[
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Outlined())
		.BorderBackgroundColor(PWRUI::Surface)
		.Padding(FMargin(16.f, 14.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(STextBlock).Text(FText::FromString(TEXT("FIELD OF VIEW (GAMEPLAY)"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::TextSecondary) ]
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Text(this, &SPWRMenuWidget::GetFovValueText).Font(PWRUI::Font(10, true)).ColorAndOpacity(PWRUI::Cyan) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 14.f))
			[
				SNew(SSlider)
				.Value(this, &SPWRMenuWidget::GetFovSliderValue)
				.OnValueChanged(this, &SPWRMenuWidget::OnFovSliderChanged)
				.SliderBarColor(FLinearColor(0.18f, 0.28f, 0.40f, 1.f))
				.SliderHandleColor(PWRUI::Cyan)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(STextBlock).Text(FText::FromString(TEXT("TSR RESOLUTION SCALE"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::TextSecondary) ]
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Text(this, &SPWRMenuWidget::GetResScaleValueText).Font(PWRUI::Font(10, true)).ColorAndOpacity(PWRUI::Cyan) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
			[
				SNew(SSlider)
				.Value(this, &SPWRMenuWidget::GetResScaleSliderValue)
				.OnValueChanged(this, &SPWRMenuWidget::OnResScaleSliderChanged)
				.SliderBarColor(FLinearColor(0.18f, 0.28f, 0.40f, 1.f))
				.SliderHandleColor(PWRUI::Cyan)
			]
		]
	];

	// Camera & FPS Toggles
	const bool bFirst = FindMenuPlayerChar(OwnerHUD.Get()) ? FindMenuPlayerChar(OwnerHUD.Get())->IsFirstPerson() : false;
	TSharedPtr<SButton> CamBtn;
	SAssignNew(CamBtn, SButton)
		.ButtonStyle(&PWRUI::NoBorderBtn())
		.ContentPadding(FMargin(0.f))
		.OnClicked(this, &SPWRMenuWidget::OnToggleCameraClicked);
	TWeakPtr<SButton> WCam = CamBtn;
	CamBtn->SetContent(
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Outlined())
		.BorderBackgroundColor_Lambda([WCam]() { return PWRUI::IsBtnHovered(WCam) ? PWRUI::SurfaceHover : PWRUI::Surface; })
		.Padding(FMargin(14.f, 12.f))
		.HAlign(HAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(bFirst ? TEXT("CAMERA:  1ST PERSON  [V]") : TEXT("CAMERA:  3RD PERSON  [V]")))
			.Font(PWRUI::Font(9, true))
			.ColorAndOpacity(PWRUI::TextPrimary)
		]
	);

	TSharedPtr<SButton> FpsBtn;
	SAssignNew(FpsBtn, SButton)
		.ButtonStyle(&PWRUI::NoBorderBtn())
		.ContentPadding(FMargin(0.f))
		.OnClicked(this, &SPWRMenuWidget::OnToggleFpsClicked);
	TWeakPtr<SButton> WFps = FpsBtn;
	FpsBtn->SetContent(
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Outlined())
		.BorderBackgroundColor_Lambda([WFps]() { return PWRUI::IsBtnHovered(WFps) ? PWRUI::SurfaceHover : PWRUI::Surface; })
		.Padding(FMargin(14.f, 12.f))
		.HAlign(HAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(bFpsShown ? TEXT("FPS COUNTER:  ON") : TEXT("FPS COUNTER:  OFF")))
			.Font(PWRUI::Font(9, true))
			.ColorAndOpacity(bFpsShown ? PWRUI::Emerald : PWRUI::TextPrimary)
		]
	);

	Box->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 6.f, 0.f))[ CamBtn.ToSharedRef() ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(6.f, 0.f, 0.f, 0.f))[ FpsBtn.ToSharedRef() ]
	];

	return SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 6.f, 0.f))[ Box ];
}

// =========================================================================
// Drawer 5: Controls & Keycap Guide
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildControlsDrawer()
{
	auto AddSection = [](TSharedRef<SVerticalBox> Root, const TCHAR* Heading)
	{
		Root->AddSlot().AutoHeight().Padding(FMargin(4.f, 10.f, 0.f, 6.f))
		[
			SNew(STextBlock).Text(FText::FromString(Heading)).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
		];
	};

	auto AddKeyRow = [](TSharedRef<SVerticalBox> Root, const TCHAR* Key, const TCHAR* Action)
	{
		Root->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
		[
			SNew(SBorder)
			.BorderImage(PWRUI::Rounded8Outlined())
			.BorderBackgroundColor(PWRUI::Surface)
			.Padding(FMargin(12.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
				[
					SNew(SBox).MinDesiredWidth(92.f)
					[
						SNew(SBorder)
						.BorderImage(PWRUI::Rounded4())
						.BorderBackgroundColor(FLinearColor(0.11f, 0.16f, 0.24f, 0.96f))
						.Padding(FMargin(8.f, 3.f))
						.HAlign(HAlign_Center)
						[
							SNew(STextBlock).Text(FText::FromString(Key)).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Cyan)
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(Action)).Font(PWRUI::Font(9, false)).ColorAndOpacity(PWRUI::TextPrimary)
				]
			]
		];
	};

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddSection(Box, TEXT("ON-FOOT & MOVEMENT"));
	AddKeyRow(Box, TEXT("W A S D"),   TEXT("Move / Climb Industrial Ladders Up & Down"));
	AddKeyRow(Box, TEXT("SHIFT / C"), TEXT("Sprint / Crouch"));
	AddKeyRow(Box, TEXT("SPACE"),     TEXT("Jump, Vault Ledge, or Dismount Ladder"));
	AddKeyRow(Box, TEXT("V"),         TEXT("Toggle 1st-Person Viewmodel / 3rd-Person Camera"));
	AddKeyRow(Box, TEXT("ESC / TAB"), TEXT("Pause Simulation & Open Station Menu"));

	AddSection(Box, TEXT("TOOLS, SURVEY METER & INTERACTION"));
	AddKeyRow(Box, TEXT("E"),         TEXT("Interact — Enter Vehicle, Climb Ladder, Speak to Staff"));
	AddKeyRow(Box, TEXT("1 - 6"),     TEXT("Equip 3D Tools (Badge, Wrench, Radio, Ludlum Geiger, MCR Key, Case)"));
	AddKeyRow(Box, TEXT("T"),         TEXT("Toggle Tactical LED Flashlight"));
	AddKeyRow(Box, TEXT("Q / F"),     TEXT("Antagonize NPC / Shove"));
	AddKeyRow(Box, TEXT("ENTER"),     TEXT("Station Radio Chat (Transmit to Multiplayer Crew)"));

	AddSection(Box, TEXT("VEHICLES & ELECTRIC UTILITY CARTS"));
	AddKeyRow(Box, TEXT("W / S"),     TEXT("Throttle / Brake & Reverse"));
	AddKeyRow(Box, TEXT("A / D"),     TEXT("Steer (Live Rotating 3D Steering Wheel)"));
	AddKeyRow(Box, TEXT("SPACE"),     TEXT("Handbrake / Drift"));
	AddKeyRow(Box, TEXT("V"),         TEXT("Cycle Chase -> Far -> 1st-Person Cabin Interior View"));
	AddKeyRow(Box, TEXT("L / H / R"), TEXT("Headlights / Horn / Right Overturned Vehicle"));
	AddKeyRow(Box, TEXT("E"),         TEXT("Step Out of Vehicle"));

	return SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 6.f, 0.f))[ Box ];
}

// =========================================================================
// Drawer 6: Zero-Backend Multiplayer (Host Listen Server, LAN & Direct IP)
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildMultiplayerDrawer()
{
	UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get());
	const bool bHosting = GI && GI->IsHostingListenServer();
	const bool bClient  = GI && GI->IsConnectedClient();
	const bool bOnline  = bHosting || bClient;
	const FString Callsign = (GI && !GI->PlayerCallsign.IsEmpty()) ? GI->PlayerCallsign : TEXT("Operator");
	const FString SessionTitle = (GI && !GI->HostSessionTitle.IsEmpty()) ? GI->HostSessionTitle : TEXT("San Onofre Shift");
	const FString JoinAddr = (GI && !GI->LastJoinAddress.IsEmpty()) ? GI->LastJoinAddress : TEXT("127.0.0.1:7777");
	const FString LanIP = GI ? GI->GetLocalLanIP() : TEXT("127.0.0.1");

	auto MakeSectionHeader = [](const TCHAR* Text) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Text))
			.Font(PWRUI::Font(9, true))
			.ColorAndOpacity(PWRUI::Gold);
	};

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	// 1) Operator Callsign Card
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
	[
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Outlined())
		.BorderBackgroundColor(PWRUI::Surface)
		.Padding(FMargin(16.f, 12.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				MakeSectionHeader(TEXT("OPERATOR CALLSIGN  (VISIBLE ABOVE YOUR CHARACTER & IN RADIO CHAT)"))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(CallsignBox, SEditableTextBox)
				.Text(FText::FromString(Callsign))
				.HintText(FText::FromString(TEXT("Enter your operator name...")))
				.Font(PWRUI::Font(11, true))
				.OnTextCommitted_Lambda([this](const FText& NewText, ETextCommit::Type)
				{
					const FString Clean = NewText.ToString().TrimStartAndEnd().Left(24);
					if (Clean.IsEmpty()) return;
					if (UPWRGameInstance* Inst = FindMenuGameInstance(OwnerHUD.Get()))
					{
						Inst->PlayerCallsign = Clean;
					}
					if (APWRCharacter* Ch = FindMenuPlayerChar(OwnerHUD.Get()))
					{
						Ch->SetPlayerCallsign(Clean);
					}
				})
			]
		]
	];

	// 2) Active Session / Host Listen Server Card
	if (bOnline)
	{
		TSharedPtr<SButton> LeaveBtn;
		SAssignNew(LeaveBtn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnClicked(this, &SPWRMenuWidget::OnLeaveMultiplayerClicked);
		TWeakPtr<SButton> WLeave = LeaveBtn;

		LeaveBtn->SetContent(
			SNew(SBorder)
			.BorderImage(PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WLeave]() {
				return PWRUI::IsBtnHovered(WLeave) ? FLinearColor(0.38f, 0.06f, 0.05f, 0.96f) : FLinearColor(0.20f, 0.04f, 0.04f, 0.88f);
			})
			.Padding(FMargin(16.f, 11.f))
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(bHosting ? TEXT("END HOST SHIFT & RETURN TO SOLO") : TEXT("DISCONNECT & RETURN TO SOLO")))
				.Font(PWRUI::Font(10, true))
				.ColorAndOpacity(FLinearColor(1.f, 0.80f, 0.76f, 1.f))
			]
		);

		TSharedRef<SVerticalBox> OnlineCard = SNew(SVerticalBox);
		OnlineCard->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)
				[
					SNew(SBorder).BorderImage(PWRUI::Dot()).BorderBackgroundColor(bHosting ? PWRUI::Emerald : PWRUI::Cyan)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(bHosting ? TEXT("HOSTING LIVE LISTEN SERVER  (UDP 7777)") : TEXT("CONNECTED TO MULTIPLAYER SHIFT")))
				.Font(PWRUI::Font(11, true))
				.ColorAndOpacity(bHosting ? PWRUI::Emerald : PWRUI::Cyan)
			]
		];

		if (bHosting)
		{
			TSharedPtr<SButton> CopyBtn;
			SAssignNew(CopyBtn, SButton)
				.ButtonStyle(&PWRUI::NoBorderBtn())
				.ContentPadding(FMargin(0.f))
				.OnClicked(this, &SPWRMenuWidget::OnCopyLanAddressClicked);
			TWeakPtr<SButton> WCopy = CopyBtn;

			const FString RoomCode = GI ? GI->GetActiveRoomCode() : TEXT("");
			const FString BestAddr = GI ? GI->GetBestJoinAddress() : FString::Printf(TEXT("%s:7777"), *LanIP);
			const FString OnlineStat = GI ? GI->GetOnlineStatusText() : TEXT("CONNECTING...");
			const bool bGlobalOk = GI && (GI->IsRelayConnected() || GI->IsUpnpPortForwarded());

			CopyBtn->SetContent(
				SNew(SBorder)
				.BorderImage(PWRUI::Rounded4())
				.BorderBackgroundColor_Lambda([WCopy]() {
					return PWRUI::IsBtnHovered(WCopy) ? PWRUI::PrimaryHover : PWRUI::PrimaryBg;
				})
				.Padding(FMargin(12.f, 6.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(bCopiedAddressFlash ? TEXT("COPIED!") : (!RoomCode.IsEmpty() ? TEXT("COPY CODE") : TEXT("COPY IP"))))
					.Font(PWRUI::Font(8, true))
					.ColorAndOpacity(PWRUI::TextPrimary)
				]
			);

			OnlineCard->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 10.f))
			[
				SNew(SBorder)
				.BorderImage(PWRUI::Rounded4())
				.BorderBackgroundColor(FLinearColor(0.01f, 0.03f, 0.05f, 0.92f))
				.Padding(FMargin(12.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(!RoomCode.IsEmpty()
								? FString::Printf(TEXT("ROOM CODE:   %s"), *RoomCode)
								: FString::Printf(TEXT("Join Address:   %s"), *BestAddr)))
							.Font(PWRUI::Font(!RoomCode.IsEmpty() ? 13 : 10, true))
							.ColorAndOpacity(!RoomCode.IsEmpty() ? PWRUI::Emerald : PWRUI::TextPrimary)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							CopyBtn.ToSharedRef()
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%s   |   Local LAN: %s:7777"), *OnlineStat, *LanIP)))
						.Font(PWRUI::Font(8, false))
						.ColorAndOpacity(bGlobalOk ? PWRUI::Emerald : FLinearColor(0.98f, 0.74f, 0.22f, 1.f))
					]
				]
			];
		}

		OnlineCard->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 6.f))
		[
			MakeSectionHeader(TEXT("ACTIVE CREW ROSTER"))
		];
		OnlineCard->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
		[
			SAssignNew(CrewRosterBox, SVerticalBox)
		];
		OnlineCard->AddSlot().AutoHeight()
		[
			LeaveBtn.ToSharedRef()
		];

		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			SNew(SBorder)
			.BorderImage(PWRUI::Rounded8Selected())
			.BorderBackgroundColor(PWRUI::SurfaceSelected)
			.Padding(FMargin(16.f, 14.f))
			[
				OnlineCard
			]
		];
	}
	else
	{
		TSharedPtr<SButton> HostBtn;
		SAssignNew(HostBtn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnClicked(this, &SPWRMenuWidget::OnHostShiftClicked);
		TWeakPtr<SButton> WHost = HostBtn;

		HostBtn->SetContent(
			SNew(SBorder)
			.BorderImage(PWRUI::Rounded8Selected())
			.BorderBackgroundColor_Lambda([WHost]() {
				return PWRUI::IsBtnHovered(WHost) ? PWRUI::PrimaryHover : PWRUI::PrimaryBg;
			})
			.Padding(FMargin(18.f, 13.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("HOST MULTIPLAYER SHIFT")))
						.Font(PWRUI::Font(12, true))
						.ColorAndOpacity(PWRUI::TextPrimary)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("Global Relay + Room Code + LAN  •  Zero Port Forwarding  •  Windows & Mac Cross-Play")))
						.Font(PWRUI::Font(8, false))
						.ColorAndOpacity(PWRUI::TextSecondary)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("HOST  >")))
					.Font(PWRUI::Font(10, true))
					.ColorAndOpacity(PWRUI::Cyan)
				]
			]
		);

		const bool bPub = !GI || GI->bHostPublicOnline;
		TSharedPtr<SButton> PubBtn;
		SAssignNew(PubBtn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnClicked(this, &SPWRMenuWidget::OnToggleHostPublicClicked);
		TWeakPtr<SButton> WPub = PubBtn;
		PubBtn->SetContent(
			SNew(SBorder)
			.BorderImage(PWRUI::Rounded4())
			.BorderBackgroundColor_Lambda([WPub, bPub]() {
				if (PWRUI::IsBtnHovered(WPub)) return PWRUI::PrimaryHover;
				return bPub ? FLinearColor(0.04f, 0.19f, 0.13f, 0.92f) : FLinearColor(0.06f, 0.08f, 0.11f, 0.92f);
			})
			.Padding(FMargin(12.f, 7.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(bPub
					? TEXT("VISIBILITY:  PUBLIC  (LISTED IN WORLDWIDE SERVER BROWSER — ANYONE CAN JOIN)")
					: TEXT("VISIBILITY:  FRIENDS ONLY  (JOIN WITH 6-CHARACTER ROOM CODE)")))
				.Font(PWRUI::Font(8, true))
				.ColorAndOpacity(bPub ? PWRUI::Emerald : PWRUI::TextSecondary)
			]
		);

		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			SNew(SBorder)
			.BorderImage(PWRUI::Rounded8Outlined())
			.BorderBackgroundColor(PWRUI::Surface)
			.Padding(FMargin(16.f, 14.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
				[
					MakeSectionHeader(TEXT("HOST AN ONLINE SHIFT (ZERO ROUTER SETUP)"))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
				[
					SAssignNew(SessionTitleBox, SEditableTextBox)
					.Text(FText::FromString(SessionTitle))
					.HintText(FText::FromString(TEXT("Shift / server name...")))
					.Font(PWRUI::Font(10, false))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
				[
					PubBtn.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					HostBtn.ToSharedRef()
				]
			]
		];
	}

	// 3) Global Public Server Browser (Play With Anyone Worldwide — Windows + Mac)
	TSharedPtr<SButton> RefreshBtn;
	SAssignNew(RefreshBtn, SButton)
		.ButtonStyle(&PWRUI::NoBorderBtn())
		.ContentPadding(FMargin(0.f))
		.OnClicked(this, &SPWRMenuWidget::OnRefreshOnlineRoomsClicked);
	TWeakPtr<SButton> WRef = RefreshBtn;
	RefreshBtn->SetContent(
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded4())
		.BorderBackgroundColor_Lambda([WRef]() {
			return PWRUI::IsBtnHovered(WRef) ? PWRUI::PrimaryHover : PWRUI::PrimaryBg;
		})
		.Padding(FMargin(10.f, 4.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("REFRESH")))
			.Font(PWRUI::Font(8, true))
			.ColorAndOpacity(PWRUI::TextPrimary)
		]
	);

	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
	[
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Selected())
		.BorderBackgroundColor(PWRUI::Surface)
		.Padding(FMargin(16.f, 14.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					MakeSectionHeader(TEXT("ONLINE SHIFTS  —  PLAY WITH ANYONE WORLDWIDE"))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					RefreshBtn.ToSharedRef()
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(OnlineSessionsBox, SVerticalBox)
			]
		]
	];

	// 4) Auto-Discovered LAN Shifts
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
	[
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Outlined())
		.BorderBackgroundColor(PWRUI::Surface)
		.Padding(FMargin(16.f, 14.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				MakeSectionHeader(TEXT("LOCAL NETWORK (LAN) SHIFTS  —  AUTO-DISCOVERED"))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(LanSessionsBox, SVerticalBox)
			]
		]
	];

	// 5) Join by Room Code or Direct IP
	TSharedPtr<SButton> ConnectBtn;
	SAssignNew(ConnectBtn, SButton)
		.ButtonStyle(&PWRUI::NoBorderBtn())
		.ContentPadding(FMargin(0.f))
		.OnClicked(this, &SPWRMenuWidget::OnDirectJoinClicked);
	TWeakPtr<SButton> WConn = ConnectBtn;

	ConnectBtn->SetContent(
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Selected())
		.BorderBackgroundColor_Lambda([WConn]() {
			return PWRUI::IsBtnHovered(WConn) ? PWRUI::PrimaryHover : PWRUI::PrimaryBg;
		})
		.Padding(FMargin(18.f, 9.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("JOIN")))
			.Font(PWRUI::Font(10, true))
			.ColorAndOpacity(PWRUI::TextPrimary)
		]
	);

	Box->AddSlot().AutoHeight()
	[
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Outlined())
		.BorderBackgroundColor(PWRUI::Surface)
		.Padding(FMargin(16.f, 14.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				MakeSectionHeader(TEXT("JOIN BY ROOM CODE OR DIRECT IP"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("Type a friend's 6-character Room Code (e.g. A7K2P9) or any LAN / IP:Port.")))
				.Font(PWRUI::Font(8, false))
				.ColorAndOpacity(PWRUI::TextMuted)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SAssignNew(DirectJoinBox, SEditableTextBox)
					.Text(FText::FromString(JoinAddr))
					.HintText(FText::FromString(TEXT("Room Code (e.g. A7K2P9) or IP:7777")))
					.Font(PWRUI::Font(10, true))
					.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type CommitType)
					{
						if (CommitType == ETextCommit::OnEnter) OnDirectJoinClicked();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					ConnectBtn.ToSharedRef()
				]
			]
		]
	];

	if (GI) GI->RefreshOnlineRooms();
	RefreshMultiplayerLists();
	return SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 6.f, 0.f))[ Box ];
}

void SPWRMenuWidget::RefreshMultiplayerLists()
{
	UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get());

	if (CrewRosterBox.IsValid())
	{
		CrewRosterBox->ClearChildren();
		if (APWRHUD* HUD = OwnerHUD.Get())
		{
			if (UWorld* W = HUD->GetWorld())
			{
				int32 Count = 0;
				for (TActorIterator<APWRCharacter> It(W); It; ++It)
				{
					const FPWRRoleDescriptor& RD = PWRGetRoleDescriptor(It->GetPlayerRole());
					const bool bMe = It->IsLocallyControlled();
					CrewRosterBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
						[
							SNew(SBorder)
							.BorderImage(PWRUI::Rounded4())
							.BorderBackgroundColor(FLinearColor(0.08f, 0.24f, 0.34f, 0.92f))
							.Padding(FMargin(6.f, 2.f))
							[
								SNew(STextBlock)
								.Text(FText::FromString(RD.ShortCode))
								.Font(PWRUI::Font(8, true))
								.ColorAndOpacity(PWRUI::Cyan)
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(bMe ? FString::Printf(TEXT("%s  (You)"), *It->GetPlayerCallsign()) : It->GetPlayerCallsign()))
							.Font(PWRUI::Font(9, bMe))
							.ColorAndOpacity(bMe ? PWRUI::TextPrimary : PWRUI::TextSecondary)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(RD.Title))
							.Font(PWRUI::Font(8, false))
							.ColorAndOpacity(PWRUI::TextMuted)
						]
					];
					++Count;
				}
				if (Count == 0)
				{
					CrewRosterBox->AddSlot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("Loading crew manifest...")))
						.Font(PWRUI::Font(9, false))
						.ColorAndOpacity(PWRUI::TextMuted)
					];
				}
			}
		}
	}

	if (OnlineSessionsBox.IsValid())
	{
		OnlineSessionsBox->ClearChildren();
		const TArray<FPWROnlineSessionInfo> Rooms = GI ? GI->GetOnlineSessions() : TArray<FPWROnlineSessionInfo>();
		if (Rooms.Num() == 0)
		{
			const FString Status = GI ? GI->GetOnlineBrowserStatus() : TEXT("Click REFRESH to scan public shifts worldwide");
			OnlineSessionsBox->AddSlot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Status))
				.Font(PWRUI::Font(9, false))
				.ColorAndOpacity(PWRUI::TextMuted)
			];
		}
		else
		{
			for (const FPWROnlineSessionInfo& R : Rooms)
			{
				const FString Code = R.RoomCode;
				TSharedPtr<SButton> JoinBtn;
				SAssignNew(JoinBtn, SButton)
					.ButtonStyle(&PWRUI::NoBorderBtn())
					.ContentPadding(FMargin(0.f))
					.OnClicked_Lambda([this, Code]() { return OnJoinLanSessionClicked(Code); });
				TWeakPtr<SButton> WJoin = JoinBtn;

				JoinBtn->SetContent(
					SNew(SBorder)
					.BorderImage(PWRUI::Rounded4())
					.BorderBackgroundColor_Lambda([WJoin]() {
						return PWRUI::IsBtnHovered(WJoin) ? PWRUI::PrimaryHover : FLinearColor(0.06f, 0.28f, 0.18f, 0.96f);
					})
					.Padding(FMargin(14.f, 7.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("JOIN")))
						.Font(PWRUI::Font(9, true))
						.ColorAndOpacity(PWRUI::TextPrimary)
					]
				);

				OnlineSessionsBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					SNew(SBorder)
					.BorderImage(PWRUI::Rounded4())
					.BorderBackgroundColor(FLinearColor(0.012f, 0.036f, 0.042f, 0.94f))
					.Padding(FMargin(12.f, 9.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(FString::Printf(TEXT("%s   [%s]"), *R.SessionName, *R.RoomCode)))
								.Font(PWRUI::Font(10, true))
								.ColorAndOpacity(PWRUI::Emerald)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
							[
								SNew(STextBlock)
								.Text(FText::FromString(FString::Printf(TEXT("Host: %s   •   %d / %d Crew   •   %s   •   %s"),
									*R.HostName, R.PlayerCount, R.MaxPlayers, *R.TimeWeather, *R.Platform)))
								.Font(PWRUI::Font(8, false))
								.ColorAndOpacity(PWRUI::TextSecondary)
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							JoinBtn.ToSharedRef()
						]
					]
				];
			}
		}
	}

	if (LanSessionsBox.IsValid())
	{
		LanSessionsBox->ClearChildren();
		const TArray<FPWRLanSessionInfo> Sessions = GI ? GI->GetDiscoveredLanSessions() : TArray<FPWRLanSessionInfo>();
		if (Sessions.Num() == 0)
		{
			LanSessionsBox->AddSlot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("Scanning Wi-Fi / LAN (UDP 7788) for active San Onofre shifts...")))
				.Font(PWRUI::Font(9, false))
				.ColorAndOpacity(PWRUI::TextMuted)
			];
		}
		else
		{
			for (const FPWRLanSessionInfo& S : Sessions)
			{
				const FString Addr = FString::Printf(TEXT("%s:%d"), *S.Address, S.Port);
				TSharedPtr<SButton> JoinBtn;
				SAssignNew(JoinBtn, SButton)
					.ButtonStyle(&PWRUI::NoBorderBtn())
					.ContentPadding(FMargin(0.f))
					.OnClicked_Lambda([this, Addr]() { return OnJoinLanSessionClicked(Addr); });
				TWeakPtr<SButton> WJoin = JoinBtn;

				JoinBtn->SetContent(
					SNew(SBorder)
					.BorderImage(PWRUI::Rounded4())
					.BorderBackgroundColor_Lambda([WJoin]() {
						return PWRUI::IsBtnHovered(WJoin) ? PWRUI::PrimaryHover : PWRUI::PrimaryBg;
					})
					.Padding(FMargin(14.f, 7.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("JOIN")))
						.Font(PWRUI::Font(9, true))
						.ColorAndOpacity(PWRUI::TextPrimary)
					]
				);

				LanSessionsBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					SNew(SBorder)
					.BorderImage(PWRUI::Rounded4())
					.BorderBackgroundColor(FLinearColor(0.012f, 0.028f, 0.046f, 0.92f))
					.Padding(FMargin(12.f, 9.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(S.SessionName))
								.Font(PWRUI::Font(10, true))
								.ColorAndOpacity(PWRUI::TextPrimary)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
							[
								SNew(STextBlock)
								.Text(FText::FromString(FString::Printf(TEXT("Host: %s   •   %d / %d Crew   •   %s"),
									*S.HostName, S.PlayerCount, S.MaxPlayers, *Addr)))
								.Font(PWRUI::Font(8, false))
								.ColorAndOpacity(PWRUI::TextSecondary)
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							JoinBtn.ToSharedRef()
						]
					]
				];
			}
		}
	}
}

// =========================================================================
// Bottom-Right Floating Frosted Camera Selector Pill (Main Menu Only)
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildCameraPill()
{
	auto MakeArrow = [this](const TCHAR* Sym, FOnClicked Cb) -> TSharedRef<SWidget>
	{
		TSharedPtr<SButton> B;
		SAssignNew(B, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnClicked(Cb);
		TWeakPtr<SButton> WB = B;
		B->SetContent(
			SNew(SBorder)
			.BorderImage(PWRUI::Rounded4())
			.BorderBackgroundColor_Lambda([WB]() {
				return PWRUI::IsBtnHovered(WB) ? FLinearColor(0.18f, 0.30f, 0.44f, 0.90f) : FLinearColor(0, 0, 0, 0);
			})
			.Padding(FMargin(8.f, 4.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Sym))
				.Font(PWRUI::Font(10, true))
				.ColorAndOpacity(PWRUI::TextPrimary)
			]
		);
		return B.ToSharedRef();
	};

	return SNew(SBackgroundBlur)
		.BlurStrength(14.f)
		[
			SNew(SBorder)
			.BorderImage(PWRUI::Pill())
			.BorderBackgroundColor(FLinearColor(0.005f, 0.008f, 0.014f, 0.82f))
			.Padding(FMargin(10.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeArrow(TEXT("<"), FOnClicked::CreateLambda([this]() {
						if (APWRHUD* HUD = OwnerHUD.Get()) HUD->PrevMenuCamera();
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f))
				[
					SNew(STextBlock)
					.Text(this, &SPWRMenuWidget::GetCameraCaptionText)
					.Font(PWRUI::Font(9, true))
					.ColorAndOpacity(PWRUI::TextSecondary)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeArrow(TEXT(">"), FOnClicked::CreateLambda([this]() {
						if (APWRHUD* HUD = OwnerHUD.Get()) HUD->NextMenuCamera();
						return FReply::Handled();
					}))
				]
			]
		];
}

// =========================================================================
// Actions
// =========================================================================

void SPWRMenuWidget::ToggleDrawer(int32 DrawerId)
{
	PlayClick(false);
	ActiveDrawer = (ActiveDrawer == DrawerId) ? 0 : DrawerId;
	RebuildAll();
}

void SPWRMenuWidget::SelectRole(EPWRPlayerRole Role)
{
	PlayClick(false);
	SelectedRole = Role;
	RebuildAll();
}

FReply SPWRMenuWidget::OnPrimaryActionClicked()
{
	PlayClick(true);
	if (bIsMainMenu)
	{
		return OnDeployRoleClicked();
	}
	return OnResumeClicked();
}

FReply SPWRMenuWidget::OnDeployRoleClicked()
{
	PlayClick(true);
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		if (HUD->PlayerOwner)
		{
			if (APWRVehicle* V = Cast<APWRVehicle>(HUD->PlayerOwner->GetPawn()))
			{
				V->Exit();
			}
		}
		if (APWRCharacter* C = FindMenuPlayerChar(HUD))
		{
			C->ApplyPlayerRole(SelectedRole, true);
		}
		HUD->CloseMenu();
		if (UPWRGameInstance* GI = FindMenuGameInstance(HUD))
		{
			if (!GI->IsTeleportLoadingActive())
			{
				GI->BeginAssetCompileGate(HUD->GetWorld(), TEXT("DEPLOYING TO SHIFT..."));
			}
		}
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnResumeClicked()
{
	PlayClick(false);
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		HUD->CloseMenu();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnReturnToMainMenuClicked()
{
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		HUD->ReturnToMainMenu();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnQuitClicked()
{
	PlayClick(false);
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		UKismetSystemLibrary::QuitGame(HUD->GetWorld(), HUD->PlayerOwner, EQuitPreference::Quit, false);
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnHostShiftClicked()
{
	PlayClick(true);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		if (CallsignBox.IsValid())
		{
			const FString Name = CallsignBox->GetText().ToString().TrimStartAndEnd();
			if (!Name.IsEmpty()) GI->PlayerCallsign = Name;
		}
		GI->PreferredRoleIdx = static_cast<int32>(SelectedRole);
		const FString Title = SessionTitleBox.IsValid()
			? SessionTitleBox->GetText().ToString().TrimStartAndEnd()
			: GI->HostSessionTitle;
		GI->HostShift(Title);
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleHostPublicClicked()
{
	PlayClick(false);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bHostPublicOnline = !GI->bHostPublicOnline;
		RebuildAll();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnRefreshOnlineRoomsClicked()
{
	PlayClick(false);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->RefreshOnlineRooms();
		RefreshMultiplayerLists();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnDirectJoinClicked()
{
	PlayClick(true);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		if (CallsignBox.IsValid())
		{
			const FString Name = CallsignBox->GetText().ToString().TrimStartAndEnd();
			if (!Name.IsEmpty()) GI->PlayerCallsign = Name;
		}
		GI->PreferredRoleIdx = static_cast<int32>(SelectedRole);
		const FString Addr = DirectJoinBox.IsValid()
			? DirectJoinBox->GetText().ToString().TrimStartAndEnd()
			: GI->LastJoinAddress;
		GI->JoinShift(Addr);
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnJoinLanSessionClicked(FString Address)
{
	PlayClick(true);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		if (CallsignBox.IsValid())
		{
			const FString Name = CallsignBox->GetText().ToString().TrimStartAndEnd();
			if (!Name.IsEmpty()) GI->PlayerCallsign = Name;
		}
		GI->PreferredRoleIdx = static_cast<int32>(SelectedRole);
		GI->JoinShift(Address);
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnLeaveMultiplayerClicked()
{
	PlayClick(false);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->LeaveMultiplayerToSolo();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnCopyLanAddressClicked()
{
	PlayClick(false);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		const FString Addr = GI->GetBestJoinAddress();
		FPlatformApplicationMisc::ClipboardCopy(*Addr);
		bCopiedAddressFlash = true;
		RebuildAll();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnTravelClicked(FString PlaceCode)
{
	PlayClick(true);
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		if (HUD->PlayerOwner)
		{
			if (APWRVehicle* V = Cast<APWRVehicle>(HUD->PlayerOwner->GetPawn()))
			{
				V->Exit();
			}
		}
		if (APWRCharacter* C = FindMenuPlayerChar(HUD))
		{
			C->PWRGo(PlaceCode);
		}
		HUD->CloseMenu();
	}
	return FReply::Handled();
}

void SPWRMenuWidget::OnTimeSliderChanged(float Norm01)
{
	const float Hours = FMath::Clamp(Norm01, 0.f, 0.999f) * 24.f;
	if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
	{
		C->PWRTime(Hours);
	}
	else if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		W->TimeOfDay = Hours;
	}
}

void SPWRMenuWidget::OnFovSliderChanged(float Norm01)
{
	CurrentFovDeg = 75.f + FMath::Clamp(Norm01, 0.f, 1.f) * 35.f;
	if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
	{
		C->SetCameraFOV(CurrentFovDeg);
	}
}

void SPWRMenuWidget::OnResScaleSliderChanged(float Norm01)
{
	CurrentResScalePct = 38.f + FMath::Clamp(Norm01, 0.f, 1.f) * 62.f;
	const int32 Pct = FMath::RoundToInt(CurrentResScalePct);
	ActiveUpscalerMode = (Pct >= 95) ? 0 : (Pct >= 63 ? 1 : (Pct >= 54 ? 2 : (Pct >= 44 ? 3 : 4)));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->ApplyResScalePct(float(Pct), true);
		return;
	}
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		if (HUD->PlayerOwner)
		{
			HUD->PlayerOwner->ConsoleCommand(TEXT("r.AntiAliasingMethod 4"));
			HUD->PlayerOwner->ConsoleCommand(TEXT("r.TemporalAA.Upsampling 1"));
			HUD->PlayerOwner->ConsoleCommand(FString::Printf(TEXT("r.ScreenPercentage %d"), Pct));
		}
	}
}

FReply SPWRMenuWidget::OnTimeClicked(float Hours)
{
	PlayClick(false);
	if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
	{
		C->PWRTime(Hours);
	}
	else if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		W->TimeOfDay = Hours;
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnTimeSpeedClicked(float Speed)
{
	PlayClick(false);
	ActiveTimeSpeed = Speed;
	if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
	{
		C->PWRTimeSpeed(Speed);
	}
	else if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		W->TimeSpeed = Speed;
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnWeatherClicked(FString Preset)
{
	PlayClick(false);
	ActiveWeatherPreset = Preset;
	if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
	{
		C->PWRWeatherNow(Preset);
	}
	else if (APWRWeather* W = FindMenuWeatherActor(OwnerHUD.Get()))
	{
		W->SetPreset(Preset);
		W->SnapWeather();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnUpscalerModeClicked(int32 ModeIdx)
{
	PlayClick(false);
	ActiveUpscalerMode = FMath::Clamp(ModeIdx, 0, 4);
	static const int32 ModePcts[5] = { 100, 67, 58, 50, 38 };
	CurrentResScalePct = float(ModePcts[ActiveUpscalerMode]);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->ApplyUpscalerMode(ActiveUpscalerMode, true);
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnAutoDetectGraphicsClicked()
{
	PlayClick(true);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->AutoDetectAndApplyGraphics(true);
		ActiveGraphicsPreset = GI->GetActiveGraphicsPreset();
		ActiveUpscalerMode   = GI->GetActiveUpscalerMode();
		CurrentResScalePct   = GI->GetActiveResScalePct();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnGraphicsPresetClicked(int32 PresetIdx)
{
	PlayClick(false);
	ActiveGraphicsPreset = FMath::Clamp(PresetIdx, 0, 3);
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->ApplyGraphicsPreset(ActiveGraphicsPreset, -1, true);
		ActiveUpscalerMode = GI->GetActiveUpscalerMode();
		CurrentResScalePct = GI->GetActiveResScalePct();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleCameraClicked()
{
	PlayClick(false);
	if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
	{
		C->SetFirstPerson(!C->IsFirstPerson());
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleFpsClicked()
{
	PlayClick(false);
	bFpsShown = !bFpsShown;
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		if (HUD->PlayerOwner) HUD->PlayerOwner->ConsoleCommand(TEXT("stat fps"));
	}
	RebuildAll();
	return FReply::Handled();
}
