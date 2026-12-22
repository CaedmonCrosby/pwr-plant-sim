// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRMultiplayer.h"
#include "PWRWeather.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformProcess.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

DEFINE_LOG_CATEGORY_STATIC(LogPWRMP, Log, All);

// =========================================================================
// APWRGameState
// =========================================================================

APWRGameState::APWRGameState()
{
	bReplicates = true;
}

void APWRGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APWRGameState, SessionName);
	DOREPLIFETIME(APWRGameState, MaxPlayers);
}

void APWRGameState::MulticastChatMessage_Implementation(const FString& Sender, const FString& RoleCode, const FString& Message, bool bSystem)
{
	FPWRChatEntry E;
	E.Sender = Sender;
	E.RoleCode = RoleCode;
	E.Message = Message;
	E.ReceivedTime = FPlatformTime::Seconds();
	E.bSystem = bSystem;
	ChatHistory.Add(E);
	while (ChatHistory.Num() > 40)
	{
		ChatHistory.RemoveAt(0);
	}
	UE_LOG(LogPWRMP, Display, TEXT("[CHAT] %s%s: %s"),
		RoleCode.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("[%s] "), *RoleCode),
		*Sender, *Message);
}

void APWRGameState::AddLocalSystemNotice(const FString& Text)
{
	FPWRChatEntry E;
	E.Sender = TEXT("STATION");
	E.Message = Text;
	E.ReceivedTime = FPlatformTime::Seconds();
	E.bSystem = true;
	ChatHistory.Add(E);
	while (ChatHistory.Num() > 40)
	{
		ChatHistory.RemoveAt(0);
	}
}

// =========================================================================
// UPWRGameInstance (Zero-Backend Listen Server + UDP LAN Discovery)
// =========================================================================

void UPWRGameInstance::Init()
{
	Super::Init();
	// Default callsign from OS username (clean alphanumeric)
	FString User = FPlatformProcess::UserName(false);
	User.TrimStartAndEndInline();
	if (!User.IsEmpty() && User.Len() <= 20)
	{
		PlayerCallsign = User;
	}
	InitLanSockets();
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPWRGameInstance::TickLanBeacon), 0.35f);
}

void UPWRGameInstance::Shutdown()
{
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	CloseLanSockets();
	Super::Shutdown();
}

void UPWRGameInstance::InitLanSockets()
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return;

	// UDP listener on port 7788 with ReuseAddr so multiple local game instances on the same PC can discover each other!
	ListenSocket = SS->CreateSocket(NAME_DGram, TEXT("PWRLanListen"), false);
	if (ListenSocket)
	{
		ListenSocket->SetReuseAddr(true);
		ListenSocket->SetNonBlocking(true);
		ListenSocket->SetBroadcast(true);
		TSharedRef<FInternetAddr> BindAddr = SS->CreateInternetAddr();
		BindAddr->SetAnyAddress();
		BindAddr->SetPort(LanBeaconPort);
		if (!ListenSocket->Bind(*BindAddr))
		{
			UE_LOG(LogPWRMP, Warning, TEXT("LAN listen bind failed on UDP %d"), LanBeaconPort);
			SS->DestroySocket(ListenSocket);
			ListenSocket = nullptr;
		}
	}

	SendSocket = SS->CreateSocket(NAME_DGram, TEXT("PWRLanSend"), false);
	if (SendSocket)
	{
		SendSocket->SetReuseAddr(true);
		SendSocket->SetNonBlocking(true);
		SendSocket->SetBroadcast(true);
	}
}

void UPWRGameInstance::CloseLanSockets()
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (ListenSocket && SS) { ListenSocket->Close(); SS->DestroySocket(ListenSocket); }
	if (SendSocket && SS)   { SendSocket->Close();   SS->DestroySocket(SendSocket); }
	ListenSocket = nullptr;
	SendSocket = nullptr;
}

bool UPWRGameInstance::TickLanBeacon(float DeltaTime)
{
	PollIncomingBeacons();
	if (IsHostingListenServer())
	{
		BroadcastAccum += DeltaTime;
		if (BroadcastAccum >= 1.2f)
		{
			BroadcastAccum = 0.f;
			BroadcastHostBeacon();
		}
	}
	// Prune stale LAN hosts (> 5s silent)
	const double Now = FPlatformTime::Seconds();
	DiscoveredSessions.RemoveAll([Now](const FPWRLanSessionInfo& S) {
		return (Now - S.LastSeenTime) > 5.0;
	});
	return true;
}

void UPWRGameInstance::BroadcastHostBeacon()
{
	if (!SendSocket) return;
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return;

	FString ClockWeather = TEXT("10:30 CLEAR");
	if (UWorld* W = GetWorld())
	{
		for (TActorIterator<APWRWeather> It(W); It; ++It)
		{
			const int32 Mins = FMath::FloorToInt(FMath::Fmod(It->TimeOfDay + 24.f, 24.f) * 60.f);
			const TCHAR* WS = (It->Rain > 0.65f) ? TEXT("STORM") : (It->Rain > 0.15f) ? TEXT("RAIN")
				: (It->Fog > 0.35f) ? TEXT("FOG") : (It->Overcast > 0.45f) ? TEXT("CLOUDY") : TEXT("CLEAR");
			ClockWeather = FString::Printf(TEXT("%02d:%02d %s"), (Mins / 60) % 24, Mins % 60, WS);
			break;
		}
	}

	auto Clean = [](FString S) { S.ReplaceInline(TEXT("|"), TEXT(" ")); S.ReplaceInline(TEXT("\n"), TEXT(" ")); return S.Left(32); };
	const FString Payload = FString::Printf(TEXT("PWRMP|%s|%s|%d|16|%d|%s"),
		*Clean(HostSessionTitle.IsEmpty() ? TEXT("San Onofre Shift") : HostSessionTitle),
		*Clean(PlayerCallsign.IsEmpty() ? TEXT("Operator") : PlayerCallsign),
		GetConnectedPlayerCount(),
		ActiveHostPort,
		*ClockWeather);

	FTCHARToUTF8 Utf8(*Payload);
	int32 Sent = 0;

	// Broadcast to LAN (255.255.255.255:7788) AND localhost (127.0.0.1:7788) for same-PC testing
	TSharedRef<FInternetAddr> Bcast = SS->CreateInternetAddr();
	Bcast->SetBroadcastAddress();
	Bcast->SetPort(LanBeaconPort);
	SendSocket->SendTo(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length(), Sent, *Bcast);

	bool bValid = false;
	TSharedRef<FInternetAddr> Loop = SS->CreateInternetAddr();
	Loop->SetIp(TEXT("127.0.0.1"), bValid);
	Loop->SetPort(LanBeaconPort);
	if (bValid)
	{
		SendSocket->SendTo(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length(), Sent, *Loop);
	}
}

void UPWRGameInstance::PollIncomingBeacons()
{
	if (!ListenSocket) return;
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return;

	uint32 Pending = 0;
	int32 Guard = 0;
	while (ListenSocket->HasPendingData(Pending) && Guard++ < 32)
	{
		uint8 Buf[512];
		int32 BytesRead = 0;
		TSharedRef<FInternetAddr> Sender = SS->CreateInternetAddr();
		if (!ListenSocket->RecvFrom(Buf, sizeof(Buf) - 1, BytesRead, *Sender) || BytesRead <= 0)
		{
			break;
		}
		Buf[BytesRead] = 0;
		const FString Line = UTF8_TO_TCHAR(reinterpret_cast<const char*>(Buf));
		TArray<FString> Parts;
		Line.ParseIntoArray(Parts, TEXT("|"), false);
		if (Parts.Num() < 7 || Parts[0] != TEXT("PWRMP")) continue;

		const FString SenderIP = Sender->ToString(false);
		const int32 Port = FCString::Atoi(*Parts[5]);
		if (Port <= 0 || Port > 65535) continue;

		// Skip listing our own host entry when we are actively hosting
		if (IsHostingListenServer() && (SenderIP == TEXT("127.0.0.1") || SenderIP == GetLocalLanIP()))
		{
			continue;
		}

		FPWRLanSessionInfo* Found = DiscoveredSessions.FindByPredicate([&](const FPWRLanSessionInfo& S) {
			return (S.Address == SenderIP && S.Port == Port)
				|| (S.SessionName == Parts[1] && S.HostName == Parts[2] && S.Port == Port);
		});
		if (!Found)
		{
			DiscoveredSessions.AddDefaulted();
			Found = &DiscoveredSessions.Last();
			Found->Address = SenderIP;
		}
		else if (Found->Address == TEXT("127.0.0.1") && SenderIP != TEXT("127.0.0.1"))
		{
			Found->Address = SenderIP; // Prefer real LAN IP over loopback when both arrive
		}
		Found->SessionName = Parts[1];
		Found->HostName = Parts[2];
		Found->PlayerCount = FMath::Max(1, FCString::Atoi(*Parts[3]));
		Found->MaxPlayers = FMath::Max(2, FCString::Atoi(*Parts[4]));
		Found->Port = Port;
		Found->TimeWeather = Parts[6];
		Found->LastSeenTime = FPlatformTime::Seconds();
	}
}

FString UPWRGameInstance::GetLocalLanIP() const
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return TEXT("127.0.0.1");
	TArray<TSharedPtr<FInternetAddr>> Addrs;
	if (SS->GetLocalAdapterAddresses(Addrs))
	{
		for (const TSharedPtr<FInternetAddr>& A : Addrs)
		{
			if (!A.IsValid()) continue;
			const FString S = A->ToString(false);
			if (!S.IsEmpty() && !S.StartsWith(TEXT("127.")) && !S.StartsWith(TEXT("169.254.")))
			{
				return S;
			}
		}
	}
	bool bCanBind = false;
	TSharedRef<FInternetAddr> Local = SS->GetLocalHostAddr(*GLog, bCanBind);
	return Local->ToString(false);
}

bool UPWRGameInstance::IsHostingListenServer() const
{
	UWorld* W = GetWorld();
	return W && (W->GetNetMode() == NM_ListenServer || W->GetNetMode() == NM_DedicatedServer);
}

bool UPWRGameInstance::IsConnectedClient() const
{
	UWorld* W = GetWorld();
	return W && (W->GetNetMode() == NM_Client);
}

bool UPWRGameInstance::IsInMultiplayer() const
{
	UWorld* W = GetWorld();
	return W && (W->GetNetMode() != NM_Standalone);
}

int32 UPWRGameInstance::GetConnectedPlayerCount() const
{
	UWorld* W = GetWorld();
	if (W && W->GetGameState())
	{
		return FMath::Max(1, W->GetGameState()->PlayerArray.Num());
	}
	return 1;
}

void UPWRGameInstance::HostShift(const FString& SessionTitle, int32 Port)
{
	if (!SessionTitle.IsEmpty()) HostSessionTitle = SessionTitle;
	ActiveHostPort = (Port > 0 && Port <= 65535) ? Port : DefaultGamePort;
	bSkipTitleMenuNextLoad = true;
	UE_LOG(LogPWRMP, Display, TEXT("Hosting Listen Server '%s' on UDP %d (LAN IP %s)"), *HostSessionTitle, ActiveHostPort, *GetLocalLanIP());
	FString SafeName = PlayerCallsign.TrimStartAndEnd().Left(24);
	SafeName.ReplaceInline(TEXT(" "), TEXT("_"));
	if (SafeName.IsEmpty()) SafeName = TEXT("Operator");
	const FString Opts = FString::Printf(TEXT("listen?Port=%d?Name=%s"), ActiveHostPort, *SafeName);
	UGameplayStatics::OpenLevel(GetWorld(), FName(TEXT("/Game/PWRSite/PWRSite")), true, Opts);
}

void UPWRGameInstance::JoinShift(const FString& AddressOrIpPort)
{
	FString Addr = AddressOrIpPort;
	Addr.TrimStartAndEndInline();
	if (Addr.IsEmpty()) Addr = TEXT("127.0.0.1:7777");
	if (!Addr.Contains(TEXT(":")))
	{
		Addr += FString::Printf(TEXT(":%d"), DefaultGamePort);
	}
	LastJoinAddress = Addr;
	bSkipTitleMenuNextLoad = true;
	FString SafeName = PlayerCallsign.TrimStartAndEnd().Left(24);
	SafeName.ReplaceInline(TEXT(" "), TEXT("_"));
	if (SafeName.IsEmpty()) SafeName = TEXT("Operator");
	const FString TravelUrl = FString::Printf(TEXT("%s?Name=%s"), *Addr, *SafeName);
	UE_LOG(LogPWRMP, Display, TEXT("Joining Listen Server at %s as '%s'"), *Addr, *SafeName);
	if (APlayerController* PC = GetFirstLocalPlayerController())
	{
		PC->ClientTravel(TravelUrl, ETravelType::TRAVEL_Absolute);
	}
}

void UPWRGameInstance::LeaveMultiplayerToSolo()
{
	bSkipTitleMenuNextLoad = false;
	UE_LOG(LogPWRMP, Display, TEXT("Leaving multiplayer session -> returning to solo mode"));
	UGameplayStatics::OpenLevel(GetWorld(), FName(TEXT("/Game/PWRSite/PWRSite")), true);
}
