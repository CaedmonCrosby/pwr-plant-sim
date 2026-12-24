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
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/SoundBase.h"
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
	// Portal 2 / Aperture-inspired industrial precision palette:
	// Crisp dark slate chambers, luminous Portal cyan (#28B6FF), warm tungsten amber, ultra-legible white typography
	static const FLinearColor RailBg          (0.008f,  0.011f,  0.017f,  0.90f);
	static const FLinearColor DrawerBg        (0.009f,  0.013f,  0.020f,  0.94f);
	static const FLinearColor PauseVeil       (0.004f,  0.007f,  0.012f,  0.58f);
	static const FLinearColor Hairline        (0.32f,   0.52f,   0.70f,   0.32f);
	static const FLinearColor Divider         (0.28f,   0.44f,   0.60f,   0.26f);

	static const FLinearColor Surface         (0.018f,  0.026f,  0.040f,  0.86f);
	static const FLinearColor SurfaceHover    (0.040f,  0.068f,  0.108f,  0.96f);
	static const FLinearColor SurfaceSelected (0.024f,  0.095f,  0.165f,  0.96f);

	static const FLinearColor PrimaryBg       (0.024f,  0.220f,  0.380f,  0.98f);
	static const FLinearColor PrimaryHover    (0.048f,  0.320f,  0.540f,  1.00f);

	static const FLinearColor Gold            (0.96f,   0.64f,   0.14f,   1.00f);
	static const FLinearColor Cyan            (0.18f,   0.76f,   1.00f,   1.00f);
	static const FLinearColor Emerald         (0.14f,   0.82f,   0.42f,   1.00f);
	static const FLinearColor DangerSoft      (0.92f,   0.26f,   0.22f,   0.98f);

	static const FLinearColor TextPrimary     (0.98f,   0.99f,   1.00f,   1.00f);
	static const FLinearColor TextSecondary   (0.78f,   0.84f,   0.91f,   1.00f);
	static const FLinearColor TextMuted       (0.54f,   0.62f,   0.72f,   1.00f);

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
	ActiveSettingsTab = 0;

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
		bUseRandomRole       = GI->bUseRandomRole;
		if (!bUseRandomRole)
		{
			const TArray<FPWRRoleDescriptor>& Roles = PWRGetAllPlayerRoles();
			if (GI->PreferredRoleIdx < Roles.Num())
			{
				SelectedRole = Roles[GI->PreferredRoleIdx].Role;
			}
		}
		ActiveGraphicsPreset = GI->GetActiveGraphicsPreset();
		ActiveUpscalerMode   = GI->GetActiveUpscalerMode();
		CurrentResScalePct   = GI->GetActiveResScalePct();
		CurrentFovDeg        = FMath::Clamp(GI->CameraFovDeg, 75.f, 110.f);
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
		bUseRandomRole       = GI->bUseRandomRole;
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
		HUD->PlayUISound(bConfirm ? EPWRUISound::Click : EPWRUISound::Back);
	}
}

void SPWRMenuWidget::PlayHover() const
{
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		HUD->PlayUISound(EPWRUISound::Hover);
	}
}

void SPWRMenuWidget::PlaySound(uint8 SoundType) const
{
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		HUD->PlayUISound(static_cast<EPWRUISound>(SoundType));
	}
}

EPWRPlayerRole SPWRMenuWidget::ResolveDeployRole() const
{
	if (bUseRandomRole)
	{
		const TArray<FPWRRoleDescriptor>& Roles = PWRGetAllPlayerRoles();
		if (Roles.Num() > 0)
		{
			return Roles[FMath::RandRange(0, Roles.Num() - 1)].Role;
		}
	}
	return SelectedRole;
}

FReply SPWRMenuWidget::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	if (K == EKeys::Escape || K == EKeys::Tab || K == EKeys::P)
	{
		if (ActiveDrawer != 0)
		{
			PlaySound(static_cast<uint8>(EPWRUISound::PanelClose));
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
	if (bUseRandomRole)
	{
		return FText::FromString(TEXT("RANDOM ASSIGNMENT  (AUTO)"));
	}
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
	// Smooth 24-step continuous dark slate wash along the left ~560px — zero visible banding,
	// guarantees crisp Portal 2 legibility over bright coastal sky, ocean glare, or sunlit domes!
	constexpr int32 Steps = 24;
	TSharedRef<SHorizontalBox> Grad = SNew(SHorizontalBox);
	for (int32 i = 0; i < Steps; ++i)
	{
		const float t = float(i) / float(Steps - 1);
		// Cosine falloff: solid dark backing under the text rail (0..380px), seamless fade to 0
		const float Alpha = (t < 0.55f)
			? FMath::Lerp(0.76f, 0.58f, t / 0.55f)
			: 0.58f * FMath::Pow(FMath::Cos(((t - 0.55f) / 0.45f) * (PI * 0.5f)), 1.6f);
		Grad->AddSlot().AutoWidth()
		[
			SNew(SBox).WidthOverride(24.f)
			[
				SNew(SBorder)
				.BorderImage(PWRUI::WhiteBrush())
				.BorderBackgroundColor(FLinearColor(0.005f, 0.008f, 0.014f, Alpha))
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
	// Portal 2-inspired clean interactive menu item:
	// - High-contrast crisp typography at rest (zero dim/unreadable text)
	// - NEVER permanently highlights Start Shift — highlights ONLY on actual hover or active drawer!
	// - Tactile Portal 2 hover sound + luminous cyan accent bar + subtle slate bar highlight on hover
	auto MakePortalItem = [this](const TCHAR* Label, const TCHAR* HintTag, bool bActive, bool bDanger, FOnClicked OnClick) -> TSharedRef<SWidget>
	{
		TSharedPtr<SButton> Btn;
		SAssignNew(Btn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnHovered_Lambda([this]() { PlayHover(); })
			.OnClicked(OnClick);
		TWeakPtr<SButton> WBtn = Btn;

		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			// Portal 2 vertical cyan focus indicator (visible ONLY when hovered or drawer is active!)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(FMargin(0.f, 2.f, 14.f, 2.f))
			[
				SNew(SBox).WidthOverride(3.5f)
				[
					SNew(SBorder)
					.BorderImage(PWRUI::WhiteBrush())
					.BorderBackgroundColor_Lambda([WBtn, bActive, bDanger]() {
						const bool bHov = PWRUI::IsBtnHovered(WBtn);
						if (!bActive && !bHov) return FLinearColor(1.f, 1.f, 1.f, 0.f);
						if (bDanger && bHov) return FLinearColor(1.0f, 0.36f, 0.30f, 1.0f);
						return bActive ? PWRUI::Cyan : FLinearColor(0.24f, 0.80f, 1.0f, 1.0f);
					})
				]
			]
			// Crisp wide-tracked Aperture-style label
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(PWRUI::FontTracked(13, 145, true))
				.ShadowOffset(FVector2D(0.f, 1.5f))
				.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.88f))
				.ColorAndOpacity_Lambda([WBtn, bActive, bDanger]() {
					const bool bHov = PWRUI::IsBtnHovered(WBtn);
					if (bDanger && bHov) return FLinearColor(1.0f, 0.54f, 0.48f, 1.0f);
					if (bActive) return PWRUI::Cyan;
					if (bHov) return FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
					return FLinearColor(0.90f, 0.93f, 0.97f, 0.88f);
				})
			];

		if (HintTag && HintTag[0] != TEXT('\0'))
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 4.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(HintTag))
				.Font(PWRUI::FontTracked(8, 100, true))
				.ColorAndOpacity_Lambda([WBtn, bActive]() {
					const bool bHov = PWRUI::IsBtnHovered(WBtn);
					return (bActive || bHov) ? PWRUI::Cyan : FLinearColor(0.66f, 0.75f, 0.85f, 0.76f);
				})
			];
		}

		Btn->SetContent(
			SNew(SBorder)
			.BorderImage(PWRUI::Rounded4())
			.BorderBackgroundColor_Lambda([WBtn, bActive, bDanger]() {
				const bool bHov = PWRUI::IsBtnHovered(WBtn);
				if (bDanger && bHov) return FLinearColor(0.26f, 0.04f, 0.04f, 0.72f);
				if (bActive) return FLinearColor(0.025f, 0.12f, 0.20f, 0.82f);
				if (bHov) return FLinearColor(0.06f, 0.12f, 0.19f, 0.76f);
				return FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
			})
			.Padding(FMargin(8.f, 9.f, 14.f, 9.f))
			[
				Row
			]
		);
		return Btn.ToSharedRef();
	};

	TSharedRef<SVerticalBox> MenuItems = SNew(SVerticalBox);

	// 1) Primary Action: START SHIFT (Main Menu) or RESUME (Paused) — NOT permanently highlighted!
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 3.f))
	[
		MakePortalItem(
			bIsMainMenu ? TEXT("START SHIFT") : TEXT("RESUME SHIFT"),
			bIsMainMenu ? (bUseRandomRole ? TEXT("RANDOM") : PWRGetRoleDescriptor(SelectedRole).ShortCode) : TEXT("ESC"),
			false,
			false,
			FOnClicked::CreateSP(this, &SPWRMenuWidget::OnPrimaryActionClicked))
	];

	// Thin Aperture section rule
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(8.f, 6.f, 14.f, 8.f))
	[
		SNew(SBox).HeightOverride(1.f)
		[
			SNew(SBorder).BorderImage(PWRUI::WhiteBrush()).BorderBackgroundColor(FLinearColor(0.45f, 0.65f, 0.85f, 0.22f))
		]
	];

	// 2) Core Station Navigation
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
	[
		MakePortalItem(TEXT("ASSIGNMENT"), bUseRandomRole ? TEXT("AUTO") : PWRGetRoleDescriptor(SelectedRole).ShortCode,
			ActiveDrawer == 1, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(1); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
	[
		MakePortalItem(TEXT("MULTIPLAYER"), TEXT("CO-OP"),
			ActiveDrawer == 6, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(6); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
	[
		MakePortalItem(TEXT("FACILITY TRAVEL"), TEXT("MAP"),
			ActiveDrawer == 2, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(2); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
	[
		MakePortalItem(TEXT("TIME & WEATHER"), TEXT("ENV"),
			ActiveDrawer == 3, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(3); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
	[
		MakePortalItem(TEXT("SETTINGS"), TEXT("CFG"),
			ActiveDrawer == 4, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(4); return FReply::Handled(); }))
	];
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
	[
		MakePortalItem(TEXT("CONTROLS"), TEXT("KEYS"),
			ActiveDrawer == 5, false,
			FOnClicked::CreateLambda([this]() { ToggleDrawer(5); return FReply::Handled(); }))
	];

	// Bottom divider before Main Menu / Quit
	MenuItems->AddSlot().AutoHeight().Padding(FMargin(8.f, 8.f, 14.f, 8.f))
	[
		SNew(SBox).HeightOverride(1.f)
		[
			SNew(SBorder).BorderImage(PWRUI::WhiteBrush()).BorderBackgroundColor(FLinearColor(0.45f, 0.65f, 0.85f, 0.20f))
		]
	];

	if (!bIsMainMenu)
	{
		MenuItems->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
		[
			MakePortalItem(TEXT("MAIN MENU"), TEXT(""), false, false,
				FOnClicked::CreateSP(this, &SPWRMenuWidget::OnReturnToMainMenuClicked))
		];
	}

	MenuItems->AddSlot().AutoHeight()
	[
		MakePortalItem(TEXT("QUIT TO DESKTOP"), TEXT(""), false, true,
			FOnClicked::CreateSP(this, &SPWRMenuWidget::OnQuitClicked))
	];

	return SNew(SBox)
		.WidthOverride(420.f)
		.Padding(FMargin(62.f, 0.f, 20.f, 56.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(0.36f)
			[
				SNew(SSpacer)
			]
			// Portal 2 geometric Aperture-style station header
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(SBox).WidthOverride(6.f).HeightOverride(40.f)
					[
						SNew(SBorder)
						.BorderImage(PWRUI::WhiteBrush())
						.BorderBackgroundColor(PWRUI::Cyan)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(bIsMainMenu ? TEXT("PWR SIM") : TEXT("PAUSED")))
					.Font(PWRUI::FontTracked(44, 240, true))
					.ShadowOffset(FVector2D(0.f, 2.5f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.84f))
					.ColorAndOpacity(FLinearColor(0.99f, 0.995f, 1.0f, 1.0f))
				]
			]
			// Subtitle + active role pill
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(2.f, 8.f, 0.f, 28.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(bIsMainMenu
						? TEXT("SAN ONOFRE NUCLEAR GENERATING STATION")
						: ((FindMenuGameInstance(OwnerHUD.Get()) && FindMenuGameInstance(OwnerHUD.Get())->IsInMultiplayer())
							? TEXT("LIVE MULTIPLAYER SHIFT")
							: TEXT("SIMULATION SUSPENDED"))))
					.Font(PWRUI::FontTracked(9, 175, true))
					.ShadowOffset(FVector2D(0.f, 1.5f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
					.ColorAndOpacity(FLinearColor(0.84f, 0.90f, 0.96f, 0.94f))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(this, &SPWRMenuWidget::GetRoleSubText)
					.Font(PWRUI::FontTracked(8, 130, true))
					.ShadowOffset(FVector2D(0.f, 1.f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.82f))
					.ColorAndOpacity(PWRUI::Cyan)
				]
			]
			// Clean Portal 2 menu list
			+ SVerticalBox::Slot().AutoHeight()
			[
				MenuItems
			]
			+ SVerticalBox::Slot().FillHeight(0.64f)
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
			.OnHovered_Lambda([this]() { PlayHover(); })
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
		.Text(FText::FromString(TEXT("v0.0.7   ·   SAN ONOFRE   ·   UNREAL ENGINE 5.8")))
		.Font(PWRUI::FontTracked(8, 140, true))
		.ShadowOffset(FVector2D(0.f, 1.f))
		.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
		.ColorAndOpacity(FLinearColor(0.90f, 0.94f, 0.98f, 0.82f))
	];

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(this, &SPWRMenuWidget::GetLiveStatusText)
			.Font(PWRUI::FontTracked(8, 140, true))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
			.ColorAndOpacity(FLinearColor(0.92f, 0.95f, 0.98f, 0.86f))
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
		Title = TEXT("STATION SETTINGS");
		Sub   = TEXT("Video & Lumen GI, Audio Mix & Voice Profile, Gameplay & Controls — saved automatically");
		Body  = BuildSettingsDrawer();
		break;
	case 5:
		Title = TEXT("CONTROLS & FIELD GUIDE");
		Sub   = TEXT("On-foot plant operations, 3D survey tools, elevator, ladders & vehicles");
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
		.OnHovered_Lambda([this]() { PlayHover(); })
		.OnClicked_Lambda([this]() { PlaySound(static_cast<uint8>(EPWRUISound::PanelClose)); ActiveDrawer = 0; RebuildAll(); return FReply::Handled(); });
	TWeakPtr<SButton> WClose = CloseBtn;

	CloseBtn->SetContent(
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded4())
		.BorderBackgroundColor_Lambda([WClose]() {
			return PWRUI::IsBtnHovered(WClose) ? PWRUI::SurfaceHover : PWRUI::Surface;
		})
		.Padding(FMargin(14.f, 7.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("CLOSE  [ESC]")))
			.Font(PWRUI::FontTracked(9, 100, true))
			.ColorAndOpacity_Lambda([WClose]() { return PWRUI::IsBtnHovered(WClose) ? PWRUI::Cyan : PWRUI::TextSecondary; })
		]
	);

	return SNew(SBox)
		.WidthOverride(624.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(2.f)
				[
					SNew(SBorder).BorderImage(PWRUI::WhiteBrush()).BorderBackgroundColor(FLinearColor(0.18f, 0.76f, 1.0f, 0.55f))
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBackgroundBlur)
				.BlurStrength(18.f)
				[
					SNew(SBorder)
					.BorderImage(PWRUI::WhiteBrush())
					.BorderBackgroundColor(PWRUI::DrawerBg)
					.Padding(FMargin(28.f, 28.f, 28.f, 24.f))
					[
						SNew(SVerticalBox)
						// Portal 2 top accent strip
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBox).WidthOverride(42.f).HeightOverride(3.f)
								[
									SNew(SBorder).BorderImage(PWRUI::WhiteBrush()).BorderBackgroundColor(PWRUI::Cyan)
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SBox).HeightOverride(1.f)
								[
									SNew(SBorder).BorderImage(PWRUI::WhiteBrush()).BorderBackgroundColor(PWRUI::Divider)
								]
							]
						]
						// Drawer Header
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock)
									.Text(FText::FromString(Title))
									.Font(PWRUI::FontTracked(18, 120, true))
									.ColorAndOpacity(PWRUI::TextPrimary)
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
								[
									SNew(STextBlock)
									.Text(FText::FromString(Sub))
									.Font(PWRUI::Font(9, false))
									.ColorAndOpacity(PWRUI::TextSecondary)
									.AutoWrapText(true)
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(12.f, 0.f, 0.f, 0.f))
							[
								CloseBtn.ToSharedRef()
							]
						]
						// Divider
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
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

	// Random Assignment (Default) card at top
	{
		const bool bSelRand = bUseRandomRole;
		TSharedPtr<SButton> RandBtn;
		SAssignNew(RandBtn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnHovered_Lambda([this]() { PlayHover(); })
			.OnClicked(this, &SPWRMenuWidget::OnSelectRandomRoleClicked);
		TWeakPtr<SButton> WRand = RandBtn;

		RandBtn->SetContent(
			SNew(SBorder)
			.BorderImage(bSelRand ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WRand, bSelRand]() {
				if (bSelRand) return PWRUI::SurfaceSelected;
				return PWRUI::IsBtnHovered(WRand) ? PWRUI::SurfaceHover : PWRUI::Surface;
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
						.Text(FText::FromString(TEXT("RANDOM ASSIGNMENT")))
						.Font(PWRUI::FontTracked(12, 80, true))
						.ColorAndOpacity(bSelRand ? PWRUI::Cyan : PWRUI::TextPrimary)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBorder)
						.BorderImage(PWRUI::Rounded4())
						.BorderBackgroundColor(bSelRand ? FLinearColor(0.08f, 0.34f, 0.46f, 1.f) : FLinearColor(0.09f, 0.13f, 0.19f, 0.95f))
						.Padding(FMargin(8.f, 3.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("DEFAULT  •  AUTO")))
							.Font(PWRUI::Font(8, true))
							.ColorAndOpacity(bSelRand ? PWRUI::Cyan : PWRUI::Gold)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Automatically assigns a random San Onofre station role, clearance badge, PPE uniform, tools & starting post when your shift begins.")))
					.Font(PWRUI::Font(9, false))
					.ColorAndOpacity(PWRUI::TextSecondary)
					.AutoWrapText(true)
				]
			]
		);
		List->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 6.f, 12.f))[ RandBtn.ToSharedRef() ];
	}

	for (const FPWRRoleDescriptor& R : Roles)
	{
		const bool bSel = (!bUseRandomRole && SelectedRole == R.Role);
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
			.OnHovered_Lambda([this]() { PlayHover(); })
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
		.OnHovered_Lambda([this]() { PlayHover(); })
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
			.Text(FText::FromString(bUseRandomRole
				? TEXT("DEPLOY RANDOM ASSIGNMENT")
				: FString::Printf(TEXT("DEPLOY AS %s"), *FString(SelDesc.Title).ToUpper())))
			.Font(PWRUI::FontTracked(11, 100, true))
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
				.OnHovered_Lambda([this]() { PlayHover(); })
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
			.OnHovered_Lambda([this]() { PlayHover(); })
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
// Drawer 4: Portal 2-Style Tabbed Settings (VIDEO / AUDIO / GAMEPLAY)
// =========================================================================

TSharedRef<SWidget> SPWRMenuWidget::BuildSettingsDrawer()
{
	auto MakeTab = [this](const TCHAR* Label, int32 TabIdx) -> TSharedRef<SWidget>
	{
		const bool bAct = (ActiveSettingsTab == TabIdx);
		TSharedPtr<SButton> Btn;
		SAssignNew(Btn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnHovered_Lambda([this]() { PlayHover(); })
			.OnClicked_Lambda([this, TabIdx]() {
				if (ActiveSettingsTab != TabIdx)
				{
					PlaySound(static_cast<uint8>(EPWRUISound::Tab));
					ActiveSettingsTab = TabIdx;
					RebuildAll();
				}
				return FReply::Handled();
			});
		TWeakPtr<SButton> WBtn = Btn;

		Btn->SetContent(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(PWRUI::Rounded4())
				.BorderBackgroundColor_Lambda([WBtn, bAct]() {
					if (bAct) return PWRUI::SurfaceSelected;
					return PWRUI::IsBtnHovered(WBtn) ? PWRUI::SurfaceHover : PWRUI::Surface;
				})
				.Padding(FMargin(14.f, 10.f))
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.Font(PWRUI::FontTracked(10, 120, true))
					.ColorAndOpacity_Lambda([WBtn, bAct]() {
						if (bAct) return PWRUI::Cyan;
						return PWRUI::IsBtnHovered(WBtn) ? PWRUI::TextPrimary : PWRUI::TextSecondary;
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).HeightOverride(2.5f)
				[
					SNew(SBorder)
					.BorderImage(PWRUI::WhiteBrush())
					.BorderBackgroundColor(bAct ? PWRUI::Cyan : FLinearColor(0.f, 0.f, 0.f, 0.f))
				]
			]
		);
		return Btn.ToSharedRef();
	};

	TSharedRef<SWidget> TabBody = (ActiveSettingsTab == 1)
		? BuildAudioSettingsTab()
		: ((ActiveSettingsTab == 2) ? BuildGameplaySettingsTab() : BuildVideoSettingsTab());

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 6.f, 0.f))[ MakeTab(TEXT("VIDEO"), 0) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(3.f, 0.f, 3.f, 0.f))[ MakeTab(TEXT("AUDIO & VOICE"), 1) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(6.f, 0.f, 0.f, 0.f))[ MakeTab(TEXT("GAMEPLAY"), 2) ]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			TabBody
		];
}

TSharedRef<SWidget> SPWRMenuWidget::BuildVideoSettingsTab()
{
	return BuildGraphicsDrawer();
}

TSharedRef<SWidget> SPWRMenuWidget::BuildAudioSettingsTab()
{
	UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get());
	const float MasterV  = GI ? GI->MasterVolume  : 1.0f;
	const float VoiceV   = GI ? GI->VoiceVolume   : 1.0f;
	const float SfxV     = GI ? GI->SfxVolume     : 1.0f;
	const float AmbV     = GI ? GI->AmbientVolume : 0.85f;
	const FString VoiceP = (GI && !GI->PlayerVoiceProfile.IsEmpty()) ? GI->PlayerVoiceProfile : TEXT("m0");

	auto MakeVolSlider = [this](const TCHAR* Label, float InitVal, TFunction<float()> Getter, TFunction<void(float)> Setter) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(STextBlock).Text(FText::FromString(Label)).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::TextSecondary)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(STextBlock)
					.Text_Lambda([Getter]() { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Getter() * 100.f))); })
					.Font(PWRUI::Font(10, true))
					.ColorAndOpacity(PWRUI::Cyan)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 12.f))
			[
				SNew(SSlider)
				.Value_Lambda([Getter]() { return FMath::Clamp(Getter(), 0.f, 1.f); })
				.OnValueChanged_Lambda([Setter](float V) { Setter(V); })
				.SliderBarColor(FLinearColor(0.18f, 0.28f, 0.40f, 1.f))
				.SliderHandleColor(PWRUI::Cyan)
			];
	};

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(FMargin(4.f, 0.f, 0.f, 8.f))
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("VOLUME MIXER  (SAVED AUTOMATICALLY)"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
	];

	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 16.f))
	[
		SNew(SBorder)
		.BorderImage(PWRUI::Rounded8Outlined())
		.BorderBackgroundColor(PWRUI::Surface)
		.Padding(FMargin(16.f, 14.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeVolSlider(TEXT("MASTER VOLUME"), MasterV,
					[this]() { UPWRGameInstance* I = FindMenuGameInstance(OwnerHUD.Get()); return I ? I->MasterVolume : 1.f; },
					[this](float V) { OnMasterVolChanged(V); })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeVolSlider(TEXT("SPEECH & DIALOGUE VOLUME"), VoiceV,
					[this]() { UPWRGameInstance* I = FindMenuGameInstance(OwnerHUD.Get()); return I ? I->VoiceVolume : 1.f; },
					[this](float V) { OnVoiceVolChanged(V); })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeVolSlider(TEXT("SOUND EFFECTS & UI VOLUME"), SfxV,
					[this]() { UPWRGameInstance* I = FindMenuGameInstance(OwnerHUD.Get()); return I ? I->SfxVolume : 1.f; },
					[this](float V) { OnSfxVolChanged(V); })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeVolSlider(TEXT("PLANT AMBIENCE & HIGHWAY VOLUME"), AmbV,
					[this]() { UPWRGameInstance* I = FindMenuGameInstance(OwnerHUD.Get()); return I ? I->AmbientVolume : 0.85f; },
					[this](float V) { OnAmbientVolChanged(V); })
			]
		]
	];

	Box->AddSlot().AutoHeight().Padding(FMargin(4.f, 0.f, 0.f, 8.f))
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("PLAYER VOICE PROFILE  (CLICK TO SELECT & PREVIEW)"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
	];

	struct FVoiceOpt { const TCHAR* Code; const TCHAR* Name; const TCHAR* Desc; };
	static const FVoiceOpt Voices[4] = {
		{TEXT("m0"), TEXT("VOICE M1  —  ANDREW"), TEXT("Natural warm American baritone — clear, conversational operator delivery")},
		{TEXT("m1"), TEXT("VOICE M2  —  BRIAN"),  TEXT("Calm authoritative deep tone — crisp radio & control room presence")},
		{TEXT("f0"), TEXT("VOICE F1  —  AVA"),    TEXT("Expressive natural American soprano — warm, agile field delivery")},
		{TEXT("f1"), TEXT("VOICE F2  —  EMMA"),   TEXT("Steady composed alto — clear technical & supervisory cadence")},
	};

	for (const FVoiceOpt& V : Voices)
	{
		const FString Code(V.Code);
		const bool bAct = VoiceP.Equals(Code, ESearchCase::IgnoreCase);
		TSharedPtr<SButton> VBtn;
		SAssignNew(VBtn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnHovered_Lambda([this]() { PlayHover(); })
			.OnClicked_Lambda([this, Code]() { return OnSelectPlayerVoiceClicked(Code); });
		TWeakPtr<SButton> WV = VBtn;

		VBtn->SetContent(
			SNew(SBorder)
			.BorderImage(bAct ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WV, bAct]() {
				if (bAct) return PWRUI::SurfaceSelected;
				return PWRUI::IsBtnHovered(WV) ? PWRUI::SurfaceHover : PWRUI::Surface;
			})
			.Padding(FMargin(15.f, 11.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(FText::FromString(V.Name)).Font(PWRUI::Font(10, true)).ColorAndOpacity(bAct ? PWRUI::Cyan : PWRUI::TextPrimary)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
					[
						SNew(STextBlock).Text(FText::FromString(V.Desc)).Font(PWRUI::Font(8, false)).ColorAndOpacity(PWRUI::TextSecondary).AutoWrapText(true)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(bAct ? TEXT("ACTIVE  ♪") : TEXT("PREVIEW  ♪")))
					.Font(PWRUI::Font(8, true))
					.ColorAndOpacity(bAct ? PWRUI::Cyan : PWRUI::TextMuted)
				]
			]
		);
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ VBtn.ToSharedRef() ];
	}

	return SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 6.f, 0.f))[ Box ];
}

TSharedRef<SWidget> SPWRMenuWidget::BuildGameplaySettingsTab()
{
	UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get());
	const bool bInvY      = GI ? GI->bInvertY : false;
	const bool bSubs      = GI ? GI->bSubtitlesEnabled : true;
	const bool bAutoPause = GI ? GI->bAutoPauseOnFocusLoss : true;
	const bool bDefFP     = GI ? GI->bDefaultFirstPerson : false;
	const bool bFirst     = FindMenuPlayerChar(OwnerHUD.Get()) ? FindMenuPlayerChar(OwnerHUD.Get())->IsFirstPerson() : bDefFP;

	auto MakeToggleCard = [this](const TCHAR* Title, const TCHAR* Desc, bool bOn, FOnClicked Cb) -> TSharedRef<SWidget>
	{
		TSharedPtr<SButton> Btn;
		SAssignNew(Btn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnHovered_Lambda([this]() { PlayHover(); })
			.OnClicked(Cb);
		TWeakPtr<SButton> WBtn = Btn;

		Btn->SetContent(
			SNew(SBorder)
			.BorderImage(bOn ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WBtn, bOn]() {
				if (PWRUI::IsBtnHovered(WBtn)) return PWRUI::SurfaceHover;
				return bOn ? PWRUI::SurfaceSelected : PWRUI::Surface;
			})
			.Padding(FMargin(15.f, 11.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(FText::FromString(Title)).Font(PWRUI::Font(10, true)).ColorAndOpacity(PWRUI::TextPrimary)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
					[
						SNew(STextBlock).Text(FText::FromString(Desc)).Font(PWRUI::Font(8, false)).ColorAndOpacity(PWRUI::TextSecondary).AutoWrapText(true)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBorder)
					.BorderImage(PWRUI::Rounded4())
					.BorderBackgroundColor(bOn ? FLinearColor(0.05f, 0.28f, 0.16f, 0.96f) : FLinearColor(0.10f, 0.13f, 0.18f, 0.96f))
					.Padding(FMargin(12.f, 5.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(bOn ? TEXT("ON") : TEXT("OFF")))
						.Font(PWRUI::Font(9, true))
						.ColorAndOpacity(bOn ? PWRUI::Emerald : PWRUI::TextMuted)
					]
				]
			]
		);
		return Btn.ToSharedRef();
	};

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	Box->AddSlot().AutoHeight().Padding(FMargin(4.f, 0.f, 0.f, 8.f))
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("CAMERA & INPUT"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
	];

	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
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
				+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(STextBlock).Text(FText::FromString(TEXT("MOUSE LOOK SENSITIVITY"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::TextSecondary) ]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(STextBlock)
					.Text_Lambda([this]() {
						UPWRGameInstance* I = FindMenuGameInstance(OwnerHUD.Get());
						return FText::FromString(FString::Printf(TEXT("%.2fx"), I ? I->MouseSensitivity : 1.0f));
					})
					.Font(PWRUI::Font(10, true)).ColorAndOpacity(PWRUI::Cyan)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
			[
				SNew(SSlider)
				.Value_Lambda([this]() {
					UPWRGameInstance* I = FindMenuGameInstance(OwnerHUD.Get());
					const float S = I ? I->MouseSensitivity : 1.0f;
					return FMath::Clamp((S - 0.25f) / 2.25f, 0.f, 1.f);
				})
				.OnValueChanged(this, &SPWRMenuWidget::OnMouseSensChanged)
				.SliderBarColor(FLinearColor(0.18f, 0.28f, 0.40f, 1.f))
				.SliderHandleColor(PWRUI::Cyan)
			]
		]
	];

	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		MakeToggleCard(TEXT("INVERT MOUSE Y-AXIS"), TEXT("Reverse vertical look pitch for on-foot and vehicle camera"),
			bInvY, FOnClicked::CreateSP(this, &SPWRMenuWidget::OnToggleInvertYClicked))
	];
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		MakeToggleCard(TEXT("DIALOGUE SUBTITLES"), TEXT("Display live captions for NPC, security officer, and player voice lines"),
			bSubs, FOnClicked::CreateSP(this, &SPWRMenuWidget::OnToggleSubtitlesClicked))
	];
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		MakeToggleCard(TEXT("AUTO-PAUSE ON WINDOW FOCUS LOSS"), TEXT("Automatically pause single-player simulation when you alt-tab or click outside the window"),
			bAutoPause, FOnClicked::CreateSP(this, &SPWRMenuWidget::OnToggleAutoPauseClicked))
	];
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		MakeToggleCard(TEXT("DEFAULT TO 1ST-PERSON CAMERA"), TEXT("Start shifts in 1st-person view and keep 1st-person cabin view when entering vehicles"),
			bDefFP, FOnClicked::CreateSP(this, &SPWRMenuWidget::OnToggleDefaultFirstPersonClicked))
	];
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		MakeToggleCard(TEXT("CURRENT VIEWMODE: 1ST PERSON"), TEXT("Immediately toggle active camera between 1st-person and 3rd-person ([V] key)"),
			bFirst, FOnClicked::CreateSP(this, &SPWRMenuWidget::OnToggleCameraClicked))
	];

	return SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 6.f, 0.f))[ Box ];
}

// =========================================================================
// Video Settings Tab Body (Display, Graphics, Upscaling, FOV, FPS Cap, VSync)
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
		.OnHovered_Lambda([this]() { PlayHover(); })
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
			.OnHovered_Lambda([this]() { PlayHover(); })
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
			.OnHovered_Lambda([this]() { PlayHover(); })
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

	// Frame Rate Cap Selector (Unlimited / 30 / 60 / 120)
	const int32 CurCap = GI ? GI->FrameRateCap : 0;
	const bool bVSync  = GI ? GI->bVSyncEnabled : true;
	const bool bMBlur  = GI ? GI->bMotionBlurEnabled : false;

	Box->AddSlot().AutoHeight().Padding(FMargin(4.f, 2.f, 0.f, 6.f))
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("FRAME RATE LIMIT"))).Font(PWRUI::Font(9, true)).ColorAndOpacity(PWRUI::Gold)
	];
	{
		struct FCapOpt { int32 Val; const TCHAR* Name; };
		static const FCapOpt Caps[4] = { {0, TEXT("UNLIMITED")}, {30, TEXT("30 FPS")}, {60, TEXT("60 FPS")}, {120, TEXT("120 FPS")} };
		TSharedRef<SHorizontalBox> CapRow = SNew(SHorizontalBox);
		for (int32 i = 0; i < 4; ++i)
		{
			const int32 Val = Caps[i].Val;
			const bool bAct = (CurCap == Val);
			TSharedPtr<SButton> CBtn;
			SAssignNew(CBtn, SButton)
				.ButtonStyle(&PWRUI::NoBorderBtn())
				.ContentPadding(FMargin(0.f))
				.OnHovered_Lambda([this]() { PlayHover(); })
				.OnClicked_Lambda([this, Val]() { return OnSelectFpsCapClicked(Val); });
			TWeakPtr<SButton> WC = CBtn;
			CBtn->SetContent(
				SNew(SBorder)
				.BorderImage(bAct ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
				.BorderBackgroundColor_Lambda([WC, bAct]() {
					if (bAct) return PWRUI::SurfaceSelected;
					return PWRUI::IsBtnHovered(WC) ? PWRUI::SurfaceHover : PWRUI::Surface;
				})
				.Padding(FMargin(8.f, 9.f))
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(Caps[i].Name)).Font(PWRUI::Font(8, true)).ColorAndOpacity(bAct ? PWRUI::Cyan : PWRUI::TextPrimary)
				]
			);
			CapRow->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, (i < 3) ? 6.f : 0.f, 0.f))[ CBtn.ToSharedRef() ];
		}
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ CapRow ];
	}

	// VSync, Motion Blur & FPS Toggles
	auto MakeVideoToggle = [this](const TCHAR* Label, bool bOn, FOnClicked Cb) -> TSharedRef<SWidget>
	{
		TSharedPtr<SButton> TBtn;
		SAssignNew(TBtn, SButton)
			.ButtonStyle(&PWRUI::NoBorderBtn())
			.ContentPadding(FMargin(0.f))
			.OnHovered_Lambda([this]() { PlayHover(); })
			.OnClicked(Cb);
		TWeakPtr<SButton> WT = TBtn;
		TBtn->SetContent(
			SNew(SBorder)
			.BorderImage(bOn ? PWRUI::Rounded8Selected() : PWRUI::Rounded8Outlined())
			.BorderBackgroundColor_Lambda([WT, bOn]() {
				if (PWRUI::IsBtnHovered(WT)) return PWRUI::SurfaceHover;
				return bOn ? PWRUI::SurfaceSelected : PWRUI::Surface;
			})
			.Padding(FMargin(10.f, 11.f))
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(PWRUI::Font(8, true))
				.ColorAndOpacity(bOn ? PWRUI::Emerald : PWRUI::TextPrimary)
			]
		);
		return TBtn.ToSharedRef();
	};

	Box->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakeVideoToggle(bVSync ? TEXT("VSYNC:  ON") : TEXT("VSYNC:  OFF"), bVSync,
				FOnClicked::CreateSP(this, &SPWRMenuWidget::OnToggleVSyncClicked))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(3.f, 0.f, 3.f, 0.f))
		[
			MakeVideoToggle(bMBlur ? TEXT("MOTION BLUR:  ON") : TEXT("MOTION BLUR:  OFF"), bMBlur,
				FOnClicked::CreateSP(this, &SPWRMenuWidget::OnToggleMotionBlurClicked))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(6.f, 0.f, 0.f, 0.f))
		[
			MakeVideoToggle(bFpsShown ? TEXT("FPS COUNTER:  ON") : TEXT("FPS COUNTER:  OFF"), bFpsShown,
				FOnClicked::CreateSP(this, &SPWRMenuWidget::OnToggleFpsClicked))
		]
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
	AddKeyRow(Box, TEXT("E"),         TEXT("Interact — Enter Vehicle, Call/Ride Elevator, Climb Ladder, Speak to Staff"));
	AddKeyRow(Box, TEXT("1 - 6"),     TEXT("Equip 3D Tools (Badge, Wrench, Radio, Ludlum Geiger, MCR Key, Case)"));
	AddKeyRow(Box, TEXT("T"),         TEXT("Toggle Tactical LED Flashlight"));
	AddKeyRow(Box, TEXT("Q / F"),     TEXT("Antagonize NPC / Shove  (Warning: Security & Police Will Respond)"));
	AddKeyRow(Box, TEXT("ENTER"),     TEXT("Station Radio Chat (Transmit to Multiplayer Crew)"));

	AddSection(Box, TEXT("VEHICLES & ELECTRIC UTILITY CARTS"));
	AddKeyRow(Box, TEXT("W / S"),     TEXT("Throttle / Brake to Stop (Release & Press S Again to Reverse)"));
	AddKeyRow(Box, TEXT("A / D"),     TEXT("Steer (Live Steering Wheel, Mirrors & GPS Navigation Screen)"));
	AddKeyRow(Box, TEXT("SPACE"),     TEXT("Handbrake / Drift"));
	AddKeyRow(Box, TEXT("V"),         TEXT("Cycle 1st-Person Cabin Interior <-> Chase Camera"));
	AddKeyRow(Box, TEXT("L / H / R"), TEXT("Headlights / Horn / Right Overturned Vehicle"));
	AddKeyRow(Box, TEXT("E"),         TEXT("Step Out of Vehicle  (Park EUC in Charging Stall to Recharge)"));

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
						Inst->SavePlayerProfile();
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
	const bool bClosing = (ActiveDrawer == DrawerId);
	PlaySound(static_cast<uint8>(bClosing ? EPWRUISound::PanelClose : EPWRUISound::PanelOpen));
	ActiveDrawer = bClosing ? 0 : DrawerId;
	RebuildAll();
}

void SPWRMenuWidget::SelectRole(EPWRPlayerRole Role)
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	bUseRandomRole = false;
	SelectedRole = Role;
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bUseRandomRole = false;
		GI->PreferredRoleIdx = static_cast<uint8>(Role);
		GI->SavePlayerProfile();
	}
	RebuildAll();
}

FReply SPWRMenuWidget::OnSelectRandomRoleClicked()
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	bUseRandomRole = true;
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bUseRandomRole = true;
		GI->SavePlayerProfile();
	}
	RebuildAll();
	return FReply::Handled();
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
	const EPWRPlayerRole DeployRole = ResolveDeployRole();
	SelectedRole = DeployRole;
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
			C->ApplyPlayerRole(DeployRole, true);
			if (UPWRGameInstance* GI = FindMenuGameInstance(HUD))
			{
				C->SetFirstPerson(GI->bDefaultFirstPerson);
			}
		}
		HUD->CloseMenu();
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
		GI->bUseRandomRole = bUseRandomRole;
		GI->PreferredRoleIdx = static_cast<uint8>(ResolveDeployRole());
		const FString Title = SessionTitleBox.IsValid()
			? SessionTitleBox->GetText().ToString().TrimStartAndEnd()
			: GI->HostSessionTitle;
		if (!Title.IsEmpty()) GI->HostSessionTitle = Title;
		GI->SavePlayerProfile();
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
		GI->SavePlayerProfile();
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
		GI->bUseRandomRole = bUseRandomRole;
		GI->PreferredRoleIdx = static_cast<uint8>(ResolveDeployRole());
		const FString Addr = DirectJoinBox.IsValid()
			? DirectJoinBox->GetText().ToString().TrimStartAndEnd()
			: GI->LastJoinAddress;
		if (!Addr.IsEmpty()) GI->LastJoinAddress = Addr;
		GI->SavePlayerProfile();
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
		GI->bUseRandomRole = bUseRandomRole;
		GI->PreferredRoleIdx = static_cast<uint8>(ResolveDeployRole());
		GI->SavePlayerProfile();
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
				// Halt car & exit immediately so fast-travel NEVER leaves character attached to a moving vehicle or drops through the floor!
				V->SetVelocityVec(FVector::ZeroVector);
				V->ExitImmediate();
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
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->CameraFovDeg = CurrentFovDeg;
		GI->SavePlayerProfile();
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

void SPWRMenuWidget::OnMasterVolChanged(float V)
{
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->MasterVolume = FMath::Clamp(V, 0.f, 1.f);
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
}

void SPWRMenuWidget::OnVoiceVolChanged(float V)
{
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->VoiceVolume = FMath::Clamp(V, 0.f, 1.f);
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
}

void SPWRMenuWidget::OnSfxVolChanged(float V)
{
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->SfxVolume = FMath::Clamp(V, 0.f, 1.f);
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
}

void SPWRMenuWidget::OnAmbientVolChanged(float V)
{
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->AmbientVolume = FMath::Clamp(V, 0.f, 1.f);
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
}

void SPWRMenuWidget::OnMouseSensChanged(float V)
{
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->MouseSensitivity = FMath::Clamp(0.25f + V * 2.25f, 0.25f, 2.5f);
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
}

FReply SPWRMenuWidget::OnSelectPlayerVoiceClicked(FString ProfileCode)
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->PlayerVoiceProfile = ProfileCode;
		GI->SavePlayerProfile();
		if (APWRHUD* HUD = OwnerHUD.Get())
		{
			if (UWorld* W = HUD->GetWorld())
			{
				const int32 Idx = FMath::RandRange(0, 3);
				const FString ExactPath = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/%s_p_greet_%d.%s_p_greet_%d"),
					*ProfileCode, Idx, *ProfileCode, Idx);
				USoundBase* Snd = LoadObject<USoundBase>(nullptr, *ExactPath);
				if (!Snd)
				{
					const FString FallbackPath = FString::Printf(TEXT("/Game/PWRSite/Audio/Voices/%s_p_greet_0.%s_p_greet_0"),
						*ProfileCode, *ProfileCode);
					Snd = LoadObject<USoundBase>(nullptr, *FallbackPath);
				}
				if (Snd)
				{
					UGameplayStatics::PlaySound2D(W, Snd, FMath::Max(0.2f, GI->GetEffectiveVoiceVolume()), 1.0f);
				}
			}
		}
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnSelectFpsCapClicked(int32 Cap)
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->FrameRateCap = Cap;
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleVSyncClicked()
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bVSyncEnabled = !GI->bVSyncEnabled;
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleMotionBlurClicked()
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bMotionBlurEnabled = !GI->bMotionBlurEnabled;
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleInvertYClicked()
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bInvertY = !GI->bInvertY;
		GI->ApplyGameplayAndAudioSettings();
		GI->SavePlayerProfile();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleSubtitlesClicked()
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bSubtitlesEnabled = !GI->bSubtitlesEnabled;
		GI->SavePlayerProfile();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleAutoPauseClicked()
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bAutoPauseOnFocusLoss = !GI->bAutoPauseOnFocusLoss;
		GI->SavePlayerProfile();
	}
	RebuildAll();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleDefaultFirstPersonClicked()
{
	PlaySound(static_cast<uint8>(EPWRUISound::Click));
	if (UPWRGameInstance* GI = FindMenuGameInstance(OwnerHUD.Get()))
	{
		GI->bDefaultFirstPerson = !GI->bDefaultFirstPerson;
		GI->SavePlayerProfile();
		if (APWRCharacter* C = FindMenuPlayerChar(OwnerHUD.Get()))
		{
			C->SetFirstPerson(GI->bDefaultFirstPerson);
		}
	}
	RebuildAll();
	return FReply::Handled();
}
