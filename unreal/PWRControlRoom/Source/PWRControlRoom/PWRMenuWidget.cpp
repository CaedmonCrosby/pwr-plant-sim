// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRMenuWidget.h"
#include "PWRHUD.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRWeather.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"

namespace PWRStyle
{
	static const FLinearColor Backdrop     (0.015f, 0.022f, 0.036f, 0.84f);
	static const FLinearColor ShellBg      (0.032f, 0.044f, 0.068f, 0.96f);
	static const FLinearColor PanelBg      (0.052f, 0.068f, 0.098f, 0.96f);
	static const FLinearColor CardBg       (0.068f, 0.088f, 0.125f, 0.96f);
	static const FLinearColor CardSelected (0.075f, 0.190f, 0.280f, 0.98f);
	static const FLinearColor AccentCyan   (0.18f,  0.76f,  0.96f,  1.0f);
	static const FLinearColor AccentAmber  (0.96f,  0.72f,  0.18f,  1.0f);
	static const FLinearColor AccentGreen  (0.18f,  0.80f,  0.46f,  1.0f);
	static const FLinearColor AccentRed    (0.88f,  0.24f,  0.20f,  1.0f);
	static const FLinearColor TextPrimary  (0.95f,  0.97f,  1.00f,  1.0f);
	static const FLinearColor TextMuted    (0.62f,  0.70f,  0.80f,  1.0f);
	static const FLinearColor Divider      (0.14f,  0.20f,  0.28f,  0.85f);

	static const FSlateBrush* WhiteBrush() { return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")); }
	static FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}
}

static APWRCharacter* FindPlayerChar(APWRHUD* HUD)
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

static APWRWeather* FindMenuWeather(APWRHUD* HUD)
{
	if (!HUD || !HUD->GetWorld()) return nullptr;
	for (TActorIterator<APWRWeather> It(HUD->GetWorld()); It; ++It) return *It;
	return nullptr;
}

void SPWRMenuWidget::Construct(const FArguments& InArgs)
{
	OwnerHUD = InArgs._OwnerHUD;
	bIsMainMenu = InArgs._bIsMainMenu;
	if (APWRCharacter* C = FindPlayerChar(OwnerHUD.Get()))
	{
		SelectedRole = C->GetPlayerRole();
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(PWRStyle::WhiteBrush())
		.BorderBackgroundColor(PWRStyle::Backdrop)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Padding(FMargin(36.f, 28.f))
		[
			SNew(SBox)
			.WidthOverride(1120.f)
			.HeightOverride(720.f)
			[
				SNew(SBorder)
				.BorderImage(PWRStyle::WhiteBrush())
				.BorderBackgroundColor(PWRStyle::AccentCyan)
				.Padding(FMargin(2.f))
				[
					SNew(SBorder)
					.BorderImage(PWRStyle::WhiteBrush())
					.BorderBackgroundColor(PWRStyle::ShellBg)
					.Padding(FMargin(0.f))
					[
						SNew(SVerticalBox)
						// Header
						+ SVerticalBox::Slot().AutoHeight()
						[
							BuildHeader()
						]
						// Divider
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBox).HeightOverride(1.f)
							[
								SNew(SBorder).BorderImage(PWRStyle::WhiteBrush()).BorderBackgroundColor(PWRStyle::Divider)
							]
						]
						// Body (Sidebar + Content)
						+ SVerticalBox::Slot().FillHeight(1.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SAssignNew(SidebarHost, SBox).WidthOverride(235.f)
								[
									BuildSidebar()
								]
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBox).WidthOverride(1.f)
								[
									SNew(SBorder).BorderImage(PWRStyle::WhiteBrush()).BorderBackgroundColor(PWRStyle::Divider)
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(20.f, 16.f))
							[
								SAssignNew(ContentHost, SBox)
								[
									BuildActiveTabContent()
								]
							]
						]
						// Footer divider
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBox).HeightOverride(1.f)
							[
								SNew(SBorder).BorderImage(PWRStyle::WhiteBrush()).BorderBackgroundColor(PWRStyle::Divider)
							]
						]
						// Footer bar
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(FooterHost, SBox)
							[
								BuildFooter()
							]
						]
					]
				]
			]
		]
	];
}

void SPWRMenuWidget::RefreshMode(bool bMainMenu)
{
	bIsMainMenu = bMainMenu;
	if (APWRCharacter* C = FindPlayerChar(OwnerHUD.Get()))
	{
		SelectedRole = C->GetPlayerRole();
	}
	if (SidebarHost.IsValid()) SidebarHost->SetContent(BuildSidebar());
	if (ContentHost.IsValid()) ContentHost->SetContent(BuildActiveTabContent());
	if (FooterHost.IsValid())  FooterHost->SetContent(BuildFooter());
}

FReply SPWRMenuWidget::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	if ((K == EKeys::Escape || K == EKeys::Tab || K == EKeys::P) && !bIsMainMenu)
	{
		return OnResumeClicked();
	}
	return FReply::Unhandled();
}

FText SPWRMenuWidget::GetClockText() const
{
	if (APWRWeather* W = FindMenuWeather(OwnerHUD.Get()))
	{
		const int32 TotalMin = FMath::FloorToInt(FMath::Fmod(W->TimeOfDay, 24.f) * 60.f);
		const TCHAR* WStr = (W->Rain > 0.65f) ? TEXT("STORM") : (W->Rain > 0.15f) ? TEXT("RAIN")
			: (W->Fog > 0.35f) ? TEXT("FOG") : (W->Overcast > 0.45f) ? TEXT("CLOUDY") : TEXT("CLEAR");
		return FText::FromString(FString::Printf(TEXT("%02d:%02d  |  %s"), (TotalMin / 60) % 24, TotalMin % 60, WStr));
	}
	return FText::FromString(TEXT("STATION ONLINE"));
}

FText SPWRMenuWidget::GetRoleBadgeText() const
{
	const FPWRRoleDescriptor& D = PWRGetRoleDescriptor(SelectedRole);
	return FText::FromString(FString::Printf(TEXT("ASSIGNMENT: %s  (%s)"), D.Title, D.Clearance));
}

TSharedRef<SWidget> SPWRMenuWidget::BuildHeader()
{
	return SNew(SBorder)
		.BorderImage(PWRStyle::WhiteBrush())
		.BorderBackgroundColor(FLinearColor(0.024f, 0.036f, 0.058f, 1.f))
		.Padding(FMargin(24.f, 16.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("PWR NUCLEAR GENERATING STATION  —  UNITS 2 & 3")))
					.Font(PWRStyle::Font(19, true))
					.ColorAndOpacity(PWRStyle::TextPrimary)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(this, &SPWRMenuWidget::GetRoleBadgeText)
					.Font(PWRStyle::Font(10, true))
					.ColorAndOpacity(PWRStyle::AccentCyan)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBorder)
					.BorderImage(PWRStyle::WhiteBrush())
					.BorderBackgroundColor_Lambda([this]() { return bIsMainMenu ? FLinearColor(0.08f, 0.28f, 0.16f, 1.f) : FLinearColor(0.32f, 0.22f, 0.05f, 1.f); })
					.Padding(FMargin(10.f, 4.f))
					[
						SNew(STextBlock)
						.Text_Lambda([this]() { return FText::FromString(bIsMainMenu ? TEXT("SHIFT BRIEFING  /  MAIN MENU") : TEXT("SIMULATION PAUSED")); })
						.Font(PWRStyle::Font(10, true))
						.ColorAndOpacity_Lambda([this]() { return bIsMainMenu ? PWRStyle::AccentGreen : PWRStyle::AccentAmber; })
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(FMargin(0.f, 6.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(this, &SPWRMenuWidget::GetClockText)
					.Font(PWRStyle::Font(10, false))
					.ColorAndOpacity(PWRStyle::TextMuted)
				]
			]
		];
}

TSharedRef<SWidget> SPWRMenuWidget::BuildSidebar()
{
	struct FTabDef { int32 Id; const TCHAR* Label; const TCHAR* Sub; };
	static const FTabDef Tabs[5] = {
		{0, TEXT("PLANT ROLES"),     TEXT("7 Careers & Loadouts")},
		{1, TEXT("QUICK TRAVEL"),    TEXT("12 Station Locations")},
		{2, TEXT("ENVIRONMENT"),     TEXT("Clock, Speed & Weather")},
		{3, TEXT("GRAPHICS & GPU"),  TEXT("Realism & Performance")},
		{4, TEXT("CONTROLS"),        TEXT("On-Foot, Ladder & Car")},
	};

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const FTabDef& T : Tabs)
	{
		const bool bAct = (ActiveTab == T.Id);
		const int32 TabId = T.Id;
		Box->AddSlot().AutoHeight().Padding(FMargin(10.f, 8.f, 10.f, 0.f))
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([this, TabId]() { SelectTab(TabId); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(PWRStyle::WhiteBrush())
				.BorderBackgroundColor(bAct ? PWRStyle::CardSelected : PWRStyle::PanelBg)
				.Padding(FMargin(0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).WidthOverride(4.f)
						[
							SNew(SBorder)
							.BorderImage(PWRStyle::WhiteBrush())
							.BorderBackgroundColor(bAct ? PWRStyle::AccentCyan : FLinearColor(0, 0, 0, 0))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(12.f, 11.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(T.Label))
							.Font(PWRStyle::Font(11, true))
							.ColorAndOpacity(bAct ? PWRStyle::TextPrimary : FLinearColor(0.80f, 0.85f, 0.92f, 1.f))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(T.Sub))
							.Font(PWRStyle::Font(9, false))
							.ColorAndOpacity(PWRStyle::TextMuted)
						]
					]
				]
			]
		];
	}

	return SNew(SBorder)
		.BorderImage(PWRStyle::WhiteBrush())
		.BorderBackgroundColor(FLinearColor(0.025f, 0.035f, 0.055f, 1.f))
		.Padding(FMargin(0.f, 8.f))
		[
			Box
		];
}

TSharedRef<SWidget> SPWRMenuWidget::BuildRolesTab()
{
	const TArray<FPWRRoleDescriptor>& Roles = PWRGetAllPlayerRoles();
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);

	List->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
	[
		SNew(STextBlock)
		.Text(FText::FromString(TEXT("SELECT YOUR STATION ROLE  —  SETS UNIFORM, HARD HAT / CAP, 3D EQUIPMENT & STARTING POST")))
		.Font(PWRStyle::Font(11, true))
		.ColorAndOpacity(PWRStyle::AccentCyan)
	];

	for (const FPWRRoleDescriptor& R : Roles)
	{
		const bool bSel = (SelectedRole == R.Role);
		const EPWRPlayerRole RoleEnum = R.Role;
		List->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([this, RoleEnum]() { SelectRole(RoleEnum); return FReply::Handled(); })
			[
				SNew(SBorder)
				.BorderImage(PWRStyle::WhiteBrush())
				.BorderBackgroundColor(bSel ? PWRStyle::AccentCyan : PWRStyle::Divider)
				.Padding(FMargin(bSel ? 2.f : 1.f))
				[
					SNew(SBorder)
					.BorderImage(PWRStyle::WhiteBrush())
					.BorderBackgroundColor(bSel ? PWRStyle::CardSelected : PWRStyle::CardBg)
					.Padding(FMargin(14.f, 10.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f)
							[
								SNew(STextBlock)
								.Text(FText::FromString(R.Title))
								.Font(PWRStyle::Font(12, true))
								.ColorAndOpacity(PWRStyle::TextPrimary)
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBorder)
								.BorderImage(PWRStyle::WhiteBrush())
								.BorderBackgroundColor(bSel ? FLinearColor(0.08f, 0.34f, 0.45f, 1.f) : FLinearColor(0.09f, 0.12f, 0.17f, 1.f))
								.Padding(FMargin(8.f, 2.f))
								[
									SNew(STextBlock)
									.Text(FText::FromString(R.Clearance))
									.Font(PWRStyle::Font(9, true))
									.ColorAndOpacity(bSel ? PWRStyle::AccentCyan : PWRStyle::AccentAmber)
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 2.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(R.Description))
							.Font(PWRStyle::Font(9, false))
							.ColorAndOpacity(PWRStyle::TextMuted)
							.AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("Spawn: %s"), R.SpawnLabel)))
							.Font(PWRStyle::Font(9, true))
							.ColorAndOpacity(FLinearColor(0.55f, 0.85f, 0.72f, 1.f))
						]
					]
				]
			]
		];
	}

	return SNew(SScrollBox) + SScrollBox::Slot()[ List ];
}

TSharedRef<SWidget> SPWRMenuWidget::BuildTravelTab()
{
	struct FDest { const TCHAR* Code; const TCHAR* Name; const TCHAR* Desc; };
	static const FDest Dests[12] = {
		{TEXT("control"),    TEXT("Main Control Room (L2 MCR)"),    TEXT("Unit 2 & 3 reactor consoles")},
		{TEXT("ctrlobby"),   TEXT("Control Building Lobby"),        TEXT("West main entrance & MCR stairs")},
		{TEXT("cont1"),      TEXT("Unit 2 Containment Interior"),   TEXT("RPV, CRDMs, SGs, RCPs & Polar Crane")},
		{TEXT("cont2"),      TEXT("Unit 3 Containment Interior"),   TEXT("Twin CE PWR reactor vessel bay")},
		{TEXT("turb1"),      TEXT("Unit 2 Turbine Hall"),           TEXT("HP/LP turbine-generator & roof trusses")},
		{TEXT("fuel1"),      TEXT("Unit 2 Fuel Handling Bldg"),     TEXT("Spent Fuel Pool, racks & bridge crane")},
		{TEXT("aux1"),       TEXT("Unit 2 Auxiliary Building"),     TEXT("Switchback stairwell, pumps & valves")},
		{TEXT("rca2"),       TEXT("Unit 2 RCA Vestibule"),          TEXT("Enclosed HP desk & PCM monitors")},
		{TEXT("carts"),      TEXT("Protected Area Utility Carts"),  TEXT("Drivable electric plant carts")},
		{TEXT("saf"),        TEXT("SAF Security Screening Plaza"),  TEXT("Metal portals & security officers")},
		{TEXT("switchyard"), TEXT("230 kV Switchyard"),             TEXT("HV breakers, towers & GSU feeds")},
		{TEXT("gate"),       TEXT("Main Access Gate & Highway"),    TEXT("Plant entrance, parked & AI cars")},
	};

	TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(6.f));
	for (int32 i = 0; i < 12; ++i)
	{
		const FString Code(Dests[i].Code);
		Grid->AddSlot(i % 2, i / 2)
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([this, Code]() { return OnTravelClicked(Code); })
			[
				SNew(SBorder)
				.BorderImage(PWRStyle::WhiteBrush())
				.BorderBackgroundColor(PWRStyle::CardBg)
				.Padding(FMargin(14.f, 11.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(Dests[i].Name))
						.Font(PWRStyle::Font(11, true))
						.ColorAndOpacity(PWRStyle::TextPrimary)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Dests[i].Desc))
						.Font(PWRStyle::Font(9, false))
						.ColorAndOpacity(PWRStyle::TextMuted)
					]
				]
			]
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("FACILITY QUICK TRAVEL  —  INSTANT SHIFT TRANSPORT TO ANY PLANT BUILDING")))
			.Font(PWRStyle::Font(11, true))
			.ColorAndOpacity(PWRStyle::AccentCyan)
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[ Grid ]
		];
}

TSharedRef<SWidget> SPWRMenuWidget::BuildEnvironmentTab()
{
	auto MakeBtn = [](const TCHAR* Label, FOnClicked Cb, FLinearColor Bg = PWRStyle::CardBg) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked(Cb)
			[
				SNew(SBorder)
				.BorderImage(PWRStyle::WhiteBrush())
				.BorderBackgroundColor(Bg)
				.Padding(FMargin(14.f, 12.f))
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.Font(PWRStyle::Font(11, true))
					.ColorAndOpacity(PWRStyle::TextPrimary)
				]
			];
	};

	TSharedRef<SUniformGridPanel> TimeGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(6.f));
	struct FTimeOpt { const TCHAR* Label; float H; };
	static const FTimeOpt Times[6] = {
		{TEXT("05:45  Dawn"),        5.75f},
		{TEXT("09:30  Morning"),     9.50f},
		{TEXT("13:00  Midday"),     13.00f},
		{TEXT("17:45  Golden Hour"),17.75f},
		{TEXT("18:35  Twilight"),   18.58f},
		{TEXT("22:30  Night Ops"),  22.50f},
	};
	for (int32 i = 0; i < 6; ++i)
	{
		const float H = Times[i].H;
		TimeGrid->AddSlot(i % 3, i / 3)[ MakeBtn(Times[i].Label, FOnClicked::CreateLambda([this, H]() { return OnTimeClicked(H); })) ];
	}

	TSharedRef<SUniformGridPanel> WeatherGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(6.f));
	static const TCHAR* WNames[5] = {TEXT("clear"), TEXT("cloudy"), TEXT("rain"), TEXT("storm"), TEXT("fog")};
	static const TCHAR* WLabels[5] = {TEXT("Clear Sky"), TEXT("Coastal Clouds"), TEXT("Rain"), TEXT("Storm"), TEXT("Marine Fog")};
	for (int32 i = 0; i < 5; ++i)
	{
		const FString P(WNames[i]);
		WeatherGrid->AddSlot(i % 3, i / 3)[ MakeBtn(WLabels[i], FOnClicked::CreateLambda([this, P]() { return OnWeatherClicked(P); })) ];
	}

	TSharedRef<SUniformGridPanel> SpeedGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(6.f));
	struct FSpd { const TCHAR* L; float V; };
	static const FSpd Spds[4] = {{TEXT("Freeze Clock"), 0.f}, {TEXT("Real-Time (1x)"), 0.0167f}, {TEXT("Sim Normal"), 0.5f}, {TEXT("Fast Cycle"), 6.f}};
	for (int32 i = 0; i < 4; ++i)
	{
		const float V = Spds[i].V;
		SpeedGrid->AddSlot(i, 0)[ MakeBtn(Spds[i].L, FOnClicked::CreateLambda([this, V]() { return OnTimeSpeedClicked(V); })) ];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("TIME OF DAY"))).Font(PWRStyle::Font(11, true)).ColorAndOpacity(PWRStyle::AccentCyan)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 18.f))[ TimeGrid ]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("COASTAL WEATHER PRESET"))).Font(PWRStyle::Font(11, true)).ColorAndOpacity(PWRStyle::AccentCyan)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 18.f))[ WeatherGrid ]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("CLOCK FLOW SPEED"))).Font(PWRStyle::Font(11, true)).ColorAndOpacity(PWRStyle::AccentCyan)
		]
		+ SVerticalBox::Slot().AutoHeight()[ SpeedGrid ];
}

TSharedRef<SWidget> SPWRMenuWidget::BuildGraphicsTab()
{
	struct FPreset { int32 Id; const TCHAR* Name; const TCHAR* Desc; };
	static const FPreset Presets[4] = {
		{0, TEXT("PERFORMANCE (LOW GPU)"),    TEXT("Reduces shadow/GI cost and render scale (75%) for maximum FPS on laptops.")},
		{1, TEXT("BALANCED (RECOMMENDED)"),   TEXT("Sharp Lumen GI at 90% TSR scale, culled VSM shadows, crisp lighting with ~45% lower GPU load.")},
		{2, TEXT("HIGH REALISM"),             TEXT("Full native 100% TSR, Lumen GI + Reflections, high-detail VSM shadows & volumetric clouds.")},
		{3, TEXT("ULTRA CINEMATIC"),          TEXT("Maximum Lumen GI precision, shadow resolution & post-process realism for high-end GPUs.")},
	};

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
	[
		SNew(STextBlock)
		.Text(FText::FromString(TEXT("GRAPHICS & GPU OPTIMIZATION  —  LIVE SCALABILITY WITHOUT RESTART")))
		.Font(PWRStyle::Font(11, true))
		.ColorAndOpacity(PWRStyle::AccentCyan)
	];

	for (const FPreset& P : Presets)
	{
		const bool bAct = (ActiveGraphicsPreset == P.Id);
		const int32 Id = P.Id;
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([this, Id]() { return OnGraphicsPresetClicked(Id); })
			[
				SNew(SBorder)
				.BorderImage(PWRStyle::WhiteBrush())
				.BorderBackgroundColor(bAct ? PWRStyle::AccentCyan : PWRStyle::Divider)
				.Padding(FMargin(bAct ? 2.f : 1.f))
				[
					SNew(SBorder)
					.BorderImage(PWRStyle::WhiteBrush())
					.BorderBackgroundColor(bAct ? PWRStyle::CardSelected : PWRStyle::CardBg)
					.Padding(FMargin(14.f, 11.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(P.Name)).Font(PWRStyle::Font(11, true)).ColorAndOpacity(PWRStyle::TextPrimary)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
						[
							SNew(STextBlock).Text(FText::FromString(P.Desc)).Font(PWRStyle::Font(9, false)).ColorAndOpacity(PWRStyle::TextMuted)
						]
					]
				]
			]
		];
	}

	Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked(this, &SPWRMenuWidget::OnToggleCameraClicked)
			[
				SNew(SBorder).BorderImage(PWRStyle::WhiteBrush()).BorderBackgroundColor(PWRStyle::CardBg).Padding(FMargin(14.f, 12.f)).HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("TOGGLE 1ST / 3RD PERSON CAMERA [V]"))).Font(PWRStyle::Font(10, true)).ColorAndOpacity(PWRStyle::TextPrimary)
				]
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked(this, &SPWRMenuWidget::OnToggleFpsClicked)
			[
				SNew(SBorder).BorderImage(PWRStyle::WhiteBrush()).BorderBackgroundColor(PWRStyle::CardBg).Padding(FMargin(14.f, 12.f)).HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("TOGGLE LIVE FPS OVERLAY"))).Font(PWRStyle::Font(10, true)).ColorAndOpacity(PWRStyle::TextPrimary)
				]
			]
		]
	];

	return Box;
}

TSharedRef<SWidget> SPWRMenuWidget::BuildControlsTab()
{
	auto AddRow = [](TSharedRef<SVerticalBox> Col, const TCHAR* Key, const TCHAR* Act)
	{
		Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
		[
			SNew(SBorder)
			.BorderImage(PWRStyle::WhiteBrush())
			.BorderBackgroundColor(PWRStyle::CardBg)
			.Padding(FMargin(10.f, 7.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(108.f)
					[
						SNew(STextBlock).Text(FText::FromString(Key)).Font(PWRStyle::Font(10, true)).ColorAndOpacity(PWRStyle::AccentAmber)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(STextBlock).Text(FText::FromString(Act)).Font(PWRStyle::Font(10, false)).ColorAndOpacity(PWRStyle::TextPrimary)
				]
			]
		];
	};

	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("ON-FOOT & PLANT OPERATIONS"))).Font(PWRStyle::Font(11, true)).ColorAndOpacity(PWRStyle::AccentCyan)
	];
	AddRow(Left, TEXT("W A S D"),     TEXT("Move / Climb Ladder Up-Down"));
	AddRow(Left, TEXT("Shift / C"),   TEXT("Sprint / Crouch"));
	AddRow(Left, TEXT("Space"),       TEXT("Jump, Vault Ledge, or Dismount Ladder"));
	AddRow(Left, TEXT("E"),           TEXT("Interact, Climb Ladder, Drive Car/Cart, Talk"));
	AddRow(Left, TEXT("T"),           TEXT("Toggle Tactical LED Flashlight"));
	AddRow(Left, TEXT("1 - 6"),       TEXT("Equip / Draw 3D Tools (Badge, Wrench, Radio, Geiger, MCR Key, Case)"));
	AddRow(Left, TEXT("V"),           TEXT("Switch 1st-Person / 3rd-Person View"));
	AddRow(Left, TEXT("Q / F"),       TEXT("Antagonize NPC / Melee Shove"));
	AddRow(Left, TEXT("Esc / Tab"),   TEXT("Pause Simulation & Open Menu"));

	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	Right->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("VEHICLES & ELECTRIC UTILITY CARTS"))).Font(PWRStyle::Font(11, true)).ColorAndOpacity(PWRStyle::AccentCyan)
	];
	AddRow(Right, TEXT("W / S"),      TEXT("Throttle / Brake & Reverse"));
	AddRow(Right, TEXT("A / D"),      TEXT("Steer (Live Rotating 3D Steering Wheel)"));
	AddRow(Right, TEXT("Space"),      TEXT("Handbrake / Drift"));
	AddRow(Right, TEXT("V"),          TEXT("Cycle Chase Cam -> Far Cam -> 1st-Person Interior Cabin View"));
	AddRow(Right, TEXT("Mouse"),      TEXT("Free-Look Around Cabin / Exterior"));
	AddRow(Right, TEXT("L"),          TEXT("Toggle Headlights & Taillights"));
	AddRow(Right, TEXT("H"),          TEXT("Horn"));
	AddRow(Right, TEXT("R"),          TEXT("Right Overturned Vehicle"));
	AddRow(Right, TEXT("E"),          TEXT("Step Out of Vehicle"));

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 10.f, 0.f))[ Left ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(10.f, 0.f, 0.f, 0.f))[ Right ];
}

TSharedRef<SWidget> SPWRMenuWidget::BuildActiveTabContent()
{
	switch (ActiveTab)
	{
	case 1: return BuildTravelTab();
	case 2: return BuildEnvironmentTab();
	case 3: return BuildGraphicsTab();
	case 4: return BuildControlsTab();
	default: return BuildRolesTab();
	}
}

TSharedRef<SWidget> SPWRMenuWidget::BuildFooter()
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);

	Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		SNew(SButton)
		.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
		.ContentPadding(FMargin(0.f))
		.OnClicked(this, &SPWRMenuWidget::OnQuitClicked)
		[
			SNew(SBorder)
			.BorderImage(PWRStyle::WhiteBrush())
			.BorderBackgroundColor(FLinearColor(0.32f, 0.08f, 0.08f, 1.f))
			.Padding(FMargin(18.f, 10.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("QUIT TO DESKTOP")))
				.Font(PWRStyle::Font(10, true))
				.ColorAndOpacity(FLinearColor(1.f, 0.78f, 0.76f, 1.f))
			]
		]
	];

	Row->AddSlot().FillWidth(1.f)[ SNew(SSpacer) ];

	if (!bIsMainMenu)
	{
		Row->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 12.f, 0.f))
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked(this, &SPWRMenuWidget::OnResumeClicked)
			[
				SNew(SBorder)
				.BorderImage(PWRStyle::WhiteBrush())
				.BorderBackgroundColor(PWRStyle::CardBg)
				.Padding(FMargin(22.f, 10.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("RESUME SIMULATION  [ESC]")))
					.Font(PWRStyle::Font(11, true))
					.ColorAndOpacity(PWRStyle::TextPrimary)
				]
			]
		];
	}

	Row->AddSlot().AutoWidth()
	[
		SNew(SButton)
		.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
		.ContentPadding(FMargin(0.f))
		.OnClicked(this, &SPWRMenuWidget::OnDeployClicked)
		[
			SNew(SBorder)
			.BorderImage(PWRStyle::WhiteBrush())
			.BorderBackgroundColor(FLinearColor(0.10f, 0.48f, 0.68f, 1.f))
			.Padding(FMargin(28.f, 10.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(bIsMainMenu ? TEXT("START SHIFT  /  DEPLOY") : TEXT("APPLY ROLE & DEPLOY")))
				.Font(PWRStyle::Font(11, true))
				.ColorAndOpacity(PWRStyle::TextPrimary)
			]
		]
	];

	return SNew(SBorder)
		.BorderImage(PWRStyle::WhiteBrush())
		.BorderBackgroundColor(FLinearColor(0.024f, 0.036f, 0.058f, 1.f))
		.Padding(FMargin(20.f, 12.f))
		[
			Row
		];
}

void SPWRMenuWidget::RebuildContentArea()
{
	if (SidebarHost.IsValid()) SidebarHost->SetContent(BuildSidebar());
	if (ContentHost.IsValid()) ContentHost->SetContent(BuildActiveTabContent());
}

void SPWRMenuWidget::SelectTab(int32 NewTab)
{
	ActiveTab = NewTab;
	RebuildContentArea();
}

void SPWRMenuWidget::SelectRole(EPWRPlayerRole Role)
{
	SelectedRole = Role;
	RebuildContentArea();
}

FReply SPWRMenuWidget::OnDeployClicked()
{
	APWRHUD* HUD = OwnerHUD.Get();
	if (HUD)
	{
		if (HUD->PlayerOwner)
		{
			if (APWRVehicle* V = Cast<APWRVehicle>(HUD->PlayerOwner->GetPawn()))
			{
				V->Exit();
			}
		}
		if (APWRCharacter* C = FindPlayerChar(HUD))
		{
			C->ApplyPlayerRole(SelectedRole, true);
		}
		HUD->CloseMenu();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnResumeClicked()
{
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		HUD->CloseMenu();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnQuitClicked()
{
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		UKismetSystemLibrary::QuitGame(HUD->GetWorld(), HUD->PlayerOwner, EQuitPreference::Quit, false);
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnTravelClicked(FString PlaceCode)
{
	APWRHUD* HUD = OwnerHUD.Get();
	if (HUD)
	{
		if (HUD->PlayerOwner)
		{
			if (APWRVehicle* V = Cast<APWRVehicle>(HUD->PlayerOwner->GetPawn()))
			{
				V->Exit();
			}
		}
		if (APWRCharacter* C = FindPlayerChar(HUD))
		{
			C->PWRGo(PlaceCode);
		}
		HUD->CloseMenu();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnTimeClicked(float Hours)
{
	if (APWRWeather* W = FindMenuWeather(OwnerHUD.Get()))
	{
		W->TimeOfDay = Hours;
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnTimeSpeedClicked(float Speed)
{
	if (APWRWeather* W = FindMenuWeather(OwnerHUD.Get()))
	{
		W->TimeSpeed = Speed;
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnWeatherClicked(FString Preset)
{
	if (APWRWeather* W = FindMenuWeather(OwnerHUD.Get()))
	{
		W->SetPreset(Preset);
		W->SnapWeather();
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnGraphicsPresetClicked(int32 PresetIdx)
{
	ActiveGraphicsPreset = PresetIdx;
	APWRHUD* HUD = OwnerHUD.Get();
	if (HUD && HUD->PlayerOwner)
	{
		APlayerController* PC = HUD->PlayerOwner;
		if (PresetIdx == 0)
		{
			PC->ConsoleCommand(TEXT("sg.ShadowQuality 1"));
			PC->ConsoleCommand(TEXT("sg.GlobalIlluminationQuality 1"));
			PC->ConsoleCommand(TEXT("sg.ReflectionQuality 1"));
			PC->ConsoleCommand(TEXT("sg.EffectsQuality 1"));
			PC->ConsoleCommand(TEXT("r.ScreenPercentage 75"));
		}
		else if (PresetIdx == 1)
		{
			PC->ConsoleCommand(TEXT("sg.ShadowQuality 2"));
			PC->ConsoleCommand(TEXT("sg.GlobalIlluminationQuality 2"));
			PC->ConsoleCommand(TEXT("sg.ReflectionQuality 2"));
			PC->ConsoleCommand(TEXT("sg.EffectsQuality 2"));
			PC->ConsoleCommand(TEXT("r.ScreenPercentage 90"));
		}
		else if (PresetIdx == 2)
		{
			PC->ConsoleCommand(TEXT("sg.ShadowQuality 3"));
			PC->ConsoleCommand(TEXT("sg.GlobalIlluminationQuality 3"));
			PC->ConsoleCommand(TEXT("sg.ReflectionQuality 3"));
			PC->ConsoleCommand(TEXT("sg.EffectsQuality 3"));
			PC->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
		}
		else
		{
			PC->ConsoleCommand(TEXT("sg.ShadowQuality 4"));
			PC->ConsoleCommand(TEXT("sg.GlobalIlluminationQuality 4"));
			PC->ConsoleCommand(TEXT("sg.ReflectionQuality 4"));
			PC->ConsoleCommand(TEXT("sg.EffectsQuality 4"));
			PC->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
		}
	}
	RebuildContentArea();
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleCameraClicked()
{
	if (APWRCharacter* C = FindPlayerChar(OwnerHUD.Get()))
	{
		C->SetFirstPerson(!C->IsFirstPerson());
	}
	return FReply::Handled();
}

FReply SPWRMenuWidget::OnToggleFpsClicked()
{
	if (APWRHUD* HUD = OwnerHUD.Get())
	{
		if (HUD->PlayerOwner) HUD->PlayerOwner->ConsoleCommand(TEXT("stat fps"));
	}
	return FReply::Handled();
}
