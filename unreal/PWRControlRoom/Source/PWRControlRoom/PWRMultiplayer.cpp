// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRMultiplayer.h"
#include "PWRWeather.h"
#include "PWRHUD.h"
#include "PWRCharacter.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Notifications/SProgressBar.h"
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
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "WebSocketsModule.h"
#include "IWebSocket.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Modules/ModuleManager.h"
#include "MoviePlayer.h"
#include "RHI.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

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
	// Default callsign from OS username (clean alphanumeric), then restore saved player profile from local PC!
	FString User = FPlatformProcess::UserName(false);
	User.TrimStartAndEndInline();
	if (!User.IsEmpty() && User.Len() <= 20)
	{
		PlayerCallsign = User;
	}
	LoadPlayerProfile();

	// Suppress noisy Unreal top-left screen messages ("Lighting needs to be rebuilt", "Preparing Shaders", etc.)
	GAreScreenMessagesEnabled = false;

	// Register Slate loading screen for startup & every map transition (never show a blank background!)
	PreLoadMapHandle  = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UPWRGameInstance::OnPreLoadMap);
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UPWRGameInstance::OnPostLoadMapWithWorld);
	if (FSlateApplication::IsInitialized())
	{
		AppFocusHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(
			this, &UPWRGameInstance::OnAppActivationChanged);
	}
	ShowLoadingScreenNow(TEXT("INITIALIZING SAN ONOFRE GENERATING STATION..."));

	// Automatic Graphics Settings Selection (runs once on first launch, or restores saved user preset)
	LoadOrAutoDetectGraphics();
	ApplyGameplayAndAudioSettings();

	InitLanSockets();
	FetchRelayEndpointConfig();
	QueryPublicIP();
	RefreshOnlineRooms();
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPWRGameInstance::TickLanBeacon), 0.35f);
	RelayTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPWRGameInstance::TickRelayPump), 0.0f);
}

void UPWRGameInstance::Shutdown()
{
	SavePlayerProfile();
	if (AppFocusHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(AppFocusHandle);
		AppFocusHandle.Reset();
	}
	if (PreLoadMapHandle.IsValid())
	{
		FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
		PreLoadMapHandle.Reset();
	}
	if (PostLoadMapHandle.IsValid())
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
		PostLoadMapHandle.Reset();
	}
	UnregisterOnlineRoom();
	StopAllRelaySockets();
	if (bUpnpMapped)
	{
		SendUpnpPortMapping(false);
	}
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	if (RelayTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(RelayTickerHandle);
		RelayTickerHandle.Reset();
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
	if (UpnpSocket && SS)   { UpnpSocket->Close();   SS->DestroySocket(UpnpSocket); }
	ListenSocket = nullptr;
	SendSocket = nullptr;
	UpnpSocket = nullptr;
}

bool UPWRGameInstance::TickLanBeacon(float DeltaTime)
{
	PollIncomingBeacons();
	if (bUpnpSearching)
	{
		PollUpnpDiscovery();
		UpnpSearchTimer += DeltaTime;
		if (UpnpSearchTimer > 5.0f)
		{
			bUpnpSearching = false;
			if (!bUpnpMapped && !bHostRelayConnected)
			{
				OnlineStatusText = CachedPublicIP.IsEmpty()
					? TEXT("LAN ONLY (Online relay connecting...)")
					: TEXT("PUBLIC IP FOUND — waiting for Online Relay or UDP 7777");
			}
			if (UpnpSocket)
			{
				if (ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
				{
					UpnpSocket->Close();
					SS->DestroySocket(UpnpSocket);
				}
				UpnpSocket = nullptr;
			}
		}
	}
	if (IsHostingListenServer())
	{
		BroadcastAccum += DeltaTime;
		if (BroadcastAccum >= 1.2f)
		{
			BroadcastAccum = 0.f;
			BroadcastHostBeacon();
		}

		// Maintain live global room listing + relay WebSocket while hosting
		OnlineHeartbeatAccum += DeltaTime;
		if (bPendingHostRelay || ActiveRoomCode.IsEmpty() || OnlineHeartbeatAccum >= 12.f)
		{
			bPendingHostRelay = false;
			OnlineHeartbeatAccum = 0.f;
			RegisterOrHeartbeatOnlineRoom();
		}
		if (!ActiveRoomCode.IsEmpty() && (!HostRelayWs.IsValid() || (!HostRelayWs->IsConnected() && !bHostRelayConnected)))
		{
			// Auto-reconnect host relay if disconnected
			if (OnlineHeartbeatAccum > 3.f)
			{
				ConnectHostRelaySocket();
			}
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
	StopAllRelaySockets();
	UnregisterOnlineRoom();
	if (!SessionTitle.IsEmpty()) HostSessionTitle = SessionTitle;
	ActiveHostPort = (Port > 0 && Port <= 65535) ? Port : DefaultGamePort;
	bSkipTitleMenuNextLoad = true;
	bPendingHostRelay = true;
	OnlineHeartbeatAccum = 0.f;
	OnlineStatusText = TEXT("CONNECTING TO GLOBAL ONLINE RELAY...");
	RefreshOnlineReachability();
	RegisterOrHeartbeatOnlineRoom();
	UE_LOG(LogPWRMP, Display, TEXT("Hosting Listen Server '%s' on UDP %d (LAN IP %s, Public IP %s)"),
		*HostSessionTitle, ActiveHostPort, *GetLocalLanIP(), *CachedPublicIP);
	FString SafeName = PlayerCallsign.TrimStartAndEnd().Left(24);
	SafeName.ReplaceInline(TEXT(" "), TEXT("_"));
	if (SafeName.IsEmpty()) SafeName = TEXT("Operator");
	const FString Opts = FString::Printf(TEXT("listen?Port=%d?Name=%s"), ActiveHostPort, *SafeName);
	ShowLoadingScreenNow(TEXT("HOSTING MULTIPLAYER SHIFT AT SAN ONOFRE..."));
	UGameplayStatics::OpenLevel(GetWorld(), FName(TEXT("/Game/PWRSite/PWRSite")), true, Opts);
}

void UPWRGameInstance::JoinShift(const FString& AddressOrRoomCode)
{
	FString Input = AddressOrRoomCode;
	Input.TrimStartAndEndInline();
	if (Input.IsEmpty()) Input = TEXT("127.0.0.1:7777");

	// Smart detection: 4-10 alphanumeric characters (with optional dashes) and no dots/colons -> Global Room Code!
	if (!Input.Contains(TEXT(".")) && !Input.Contains(TEXT(":")))
	{
		FString CleanCode = Input.ToUpper();
		CleanCode.ReplaceInline(TEXT("-"), TEXT(""));
		CleanCode.ReplaceInline(TEXT(" "), TEXT(""));
		if (CleanCode.Len() >= 4 && CleanCode.Len() <= 10)
		{
			JoinByRoomCode(CleanCode);
			return;
		}
	}

	StopAllRelaySockets();
	UnregisterOnlineRoom();
	FString Addr = Input;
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
		ShowLoadingScreenNow(FString::Printf(TEXT("CONNECTING TO SHIFT %s..."), *Addr));
		PC->ClientTravel(TravelUrl, ETravelType::TRAVEL_Absolute);
	}
}

void UPWRGameInstance::LeaveMultiplayerToSolo()
{
	UnregisterOnlineRoom();
	StopAllRelaySockets();
	if (bUpnpMapped)
	{
		SendUpnpPortMapping(false);
	}
	bSkipTitleMenuNextLoad = false;
	UE_LOG(LogPWRMP, Display, TEXT("Leaving multiplayer session -> returning to solo mode"));
	ShowLoadingScreenNow(TEXT("RETURNING TO SOLO SHIFT..."));
	UGameplayStatics::OpenLevel(GetWorld(), FName(TEXT("/Game/PWRSite/PWRSite")), true);
}

// =========================================================================
// Global Online Relay + Public Server Browser (WSS-to-UDP Tunnel)
// =========================================================================

FString UPWRGameInstance::GetCurrentClockWeather() const
{
	if (UWorld* W = GetWorld())
	{
		for (TActorIterator<APWRWeather> It(W); It; ++It)
		{
			const int32 Mins = FMath::FloorToInt(FMath::Fmod(It->TimeOfDay + 24.f, 24.f) * 60.f);
			const TCHAR* WS = (It->Rain > 0.65f) ? TEXT("Storm") : (It->Rain > 0.15f) ? TEXT("Rain")
				: (It->Fog > 0.35f) ? TEXT("Fog") : (It->Overcast > 0.45f) ? TEXT("Cloudy") : TEXT("Clear");
			return FString::Printf(TEXT("%02d:%02d %s"), (Mins / 60) % 24, Mins % 60, WS);
		}
	}
	return TEXT("10:30 Clear");
}

FString UPWRGameInstance::GetRelayWebSocketUrl(const FString& RoomCode, bool bHost, const FString& Token) const
{
	FString Base = RelayBaseUrl;
	Base.TrimStartAndEndInline();
	while (Base.EndsWith(TEXT("/"))) Base.LeftChopInline(1);
	if (Base.StartsWith(TEXT("https://")))
	{
		Base = TEXT("wss://") + Base.Mid(8);
	}
	else if (Base.StartsWith(TEXT("http://")))
	{
		Base = TEXT("ws://") + Base.Mid(7);
	}
	if (bHost)
	{
		return FString::Printf(TEXT("%s/relay/%s?role=host&token=%s"), *Base, *RoomCode, *Token);
	}
	return FString::Printf(TEXT("%s/relay/%s?role=client"), *Base, *RoomCode);
}

void UPWRGameInstance::FetchRelayEndpointConfig()
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(TEXT("https://raw.githubusercontent.com/CaedmonCrosby/pwr-plant-sim/main/relay/endpoint.txt"));
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(6.f);
	TWeakObjectPtr<UPWRGameInstance> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda([WeakThis](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
	{
		if (!WeakThis.IsValid() || !bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200) return;
		FString Url = Resp->GetContentAsString().TrimStartAndEnd();
		while (Url.EndsWith(TEXT("/"))) Url.LeftChopInline(1);
		if (Url.StartsWith(TEXT("https://")) || Url.StartsWith(TEXT("http://")))
		{
			WeakThis->RelayBaseUrl = Url;
			UE_LOG(LogPWRMP, Display, TEXT("Loaded online relay endpoint: %s"), *Url);
			WeakThis->RefreshOnlineRooms();
		}
	});
	Req->ProcessRequest();
}

void UPWRGameInstance::RefreshOnlineRooms()
{
	if (RelayBaseUrl.IsEmpty()) return;
	OnlineBrowserStatus = TEXT("Refreshing public shifts worldwide...");
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(RelayBaseUrl + TEXT("/api/rooms"));
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(7.f);
	TWeakObjectPtr<UPWRGameInstance> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda([WeakThis](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
	{
		if (!WeakThis.IsValid()) return;
		if (!bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200)
		{
			WeakThis->OnlineBrowserStatus = TEXT("Online server browser unreachable (LAN & direct IP still work)");
			return;
		}
		TSharedPtr<FJsonObject> Root;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Resp->GetContentAsString());
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			WeakThis->OnlineBrowserStatus = TEXT("Could not parse server browser response");
			return;
		}
		TArray<FPWROnlineSessionInfo> Parsed;
		const TArray<TSharedPtr<FJsonValue>>* RoomsArr = nullptr;
		if (Root->TryGetArrayField(TEXT("rooms"), RoomsArr) && RoomsArr)
		{
			for (const TSharedPtr<FJsonValue>& Val : *RoomsArr)
			{
				const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
				if (!Val.IsValid() || !Val->TryGetObject(ObjPtr) || !ObjPtr || !ObjPtr->IsValid()) continue;
				const TSharedPtr<FJsonObject>& O = *ObjPtr;
				FPWROnlineSessionInfo Info;
				O->TryGetStringField(TEXT("code"), Info.RoomCode);
				O->TryGetStringField(TEXT("name"), Info.SessionName);
				O->TryGetStringField(TEXT("host"), Info.HostName);
				O->TryGetNumberField(TEXT("players"), Info.PlayerCount);
				O->TryGetNumberField(TEXT("maxPlayers"), Info.MaxPlayers);
				O->TryGetStringField(TEXT("timeWeather"), Info.TimeWeather);
				O->TryGetStringField(TEXT("platform"), Info.Platform);
				if (!Info.RoomCode.IsEmpty())
				{
					// Skip our own hosted room in the join list
					if (WeakThis->IsHostingListenServer() && Info.RoomCode == WeakThis->ActiveRoomCode) continue;
					Parsed.Add(Info);
				}
			}
		}
		WeakThis->OnlineSessions = MoveTemp(Parsed);
		WeakThis->OnlineBrowserStatus = WeakThis->OnlineSessions.Num() > 0
			? FString::Printf(TEXT("%d public shift(s) live worldwide — click JOIN to connect!"), WeakThis->OnlineSessions.Num())
			: TEXT("No public shifts live right now — click HOST ONLINE to start one!");
	});
	Req->ProcessRequest();
}

void UPWRGameInstance::RegisterOrHeartbeatOnlineRoom()
{
	if (RelayBaseUrl.IsEmpty()) return;

	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	if (!ActiveRoomCode.IsEmpty()) Body->SetStringField(TEXT("code"), ActiveRoomCode);
	if (!ActiveRoomToken.IsEmpty()) Body->SetStringField(TEXT("token"), ActiveRoomToken);
	Body->SetStringField(TEXT("name"), HostSessionTitle.IsEmpty() ? TEXT("San Onofre Shift") : HostSessionTitle);
	Body->SetStringField(TEXT("host"), PlayerCallsign.IsEmpty() ? TEXT("Operator") : PlayerCallsign);
	Body->SetNumberField(TEXT("players"), GetConnectedPlayerCount());
	Body->SetNumberField(TEXT("maxPlayers"), 16);
	Body->SetStringField(TEXT("timeWeather"), GetCurrentClockWeather());
	Body->SetBoolField(TEXT("isPublic"), bHostPublicOnline);
#if PLATFORM_MAC
	Body->SetStringField(TEXT("platform"), TEXT("macOS"));
#else
	Body->SetStringField(TEXT("platform"), TEXT("Windows"));
#endif

	FString JsonStr;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JsonStr);
	FJsonSerializer::Serialize(Body, Writer);

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(RelayBaseUrl + TEXT("/api/rooms"));
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Req->SetContentAsString(JsonStr);
	Req->SetTimeout(7.f);
	TWeakObjectPtr<UPWRGameInstance> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda([WeakThis](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
	{
		if (!WeakThis.IsValid()) return;
		if (!bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200)
		{
			if (!WeakThis->bHostRelayConnected && !WeakThis->bUpnpMapped)
			{
				WeakThis->OnlineStatusText = TEXT("ONLINE RELAY OFFLINE (LAN / Direct IP still active)");
			}
			return;
		}
		TSharedPtr<FJsonObject> Root;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Resp->GetContentAsString());
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;
		FString NewCode, NewToken;
		if (Root->TryGetStringField(TEXT("code"), NewCode) && !NewCode.IsEmpty())
		{
			const bool bCodeChanged = (WeakThis->ActiveRoomCode != NewCode);
			WeakThis->ActiveRoomCode = NewCode;
			Root->TryGetStringField(TEXT("token"), NewToken);
			if (!NewToken.IsEmpty()) WeakThis->ActiveRoomToken = NewToken;
			if (bCodeChanged || !WeakThis->HostRelayWs.IsValid() || !WeakThis->HostRelayWs->IsConnected())
			{
				WeakThis->ConnectHostRelaySocket();
			}
		}
	});
	Req->ProcessRequest();
}

void UPWRGameInstance::UnregisterOnlineRoom()
{
	if (ActiveRoomCode.IsEmpty() || RelayBaseUrl.IsEmpty())
	{
		ActiveRoomCode.Empty();
		ActiveRoomToken.Empty();
		return;
	}
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(FString::Printf(TEXT("%s/api/rooms/%s?token=%s"), *RelayBaseUrl, *ActiveRoomCode, *ActiveRoomToken));
	Req->SetVerb(TEXT("DELETE"));
	Req->SetTimeout(4.f);
	Req->ProcessRequest();
	ActiveRoomCode.Empty();
	ActiveRoomToken.Empty();
}

void UPWRGameInstance::ConnectHostRelaySocket()
{
	if (ActiveRoomCode.IsEmpty()) return;
	if (HostRelayWs.IsValid())
	{
		HostRelayWs->Close();
		HostRelayWs.Reset();
	}
	HostWsRxBuf.Reset();
	bHostRelayConnected = false;

	FWebSocketsModule& WsMod = FModuleManager::Get().LoadModuleChecked<FWebSocketsModule>(TEXT("WebSockets"));
	const FString WsUrl = GetRelayWebSocketUrl(ActiveRoomCode, true, ActiveRoomToken);
	HostRelayWs = WsMod.CreateWebSocket(WsUrl);
	if (!HostRelayWs.IsValid()) return;

	TWeakObjectPtr<UPWRGameInstance> WeakThis(this);
	HostRelayWs->OnConnected().AddLambda([WeakThis]()
	{
		if (!WeakThis.IsValid()) return;
		WeakThis->bHostRelayConnected = true;
		WeakThis->OnlineStatusText = FString::Printf(TEXT("GLOBAL ONLINE LIVE  •  ROOM CODE: %s  (%s)"),
			*WeakThis->ActiveRoomCode, WeakThis->bHostPublicOnline ? TEXT("PUBLIC") : TEXT("FRIENDS ONLY"));
		UE_LOG(LogPWRMP, Display, TEXT("Host Relay Connected! Global Room Code: %s"), *WeakThis->ActiveRoomCode);
	});

	HostRelayWs->OnConnectionError().AddLambda([WeakThis](const FString& Err)
	{
		if (!WeakThis.IsValid()) return;
		WeakThis->bHostRelayConnected = false;
		UE_LOG(LogPWRMP, Warning, TEXT("Host Relay WS Error: %s"), *Err);
	});

	HostRelayWs->OnClosed().AddLambda([WeakThis](int32, const FString&, bool)
	{
		if (!WeakThis.IsValid()) return;
		WeakThis->bHostRelayConnected = false;
	});

	HostRelayWs->OnRawMessage().AddLambda([WeakThis](const void* Data, SIZE_T Size, SIZE_T BytesRemaining)
	{
		if (!WeakThis.IsValid()) return;
		if (Size > 0)
		{
			const int32 OldLen = WeakThis->HostWsRxBuf.Num();
			WeakThis->HostWsRxBuf.AddUninitialized(static_cast<int32>(Size));
			FMemory::Memcpy(WeakThis->HostWsRxBuf.GetData() + OldLen, Data, Size);
		}
		if (BytesRemaining > 0) return;

		TArray<uint8> Msg = MoveTemp(WeakThis->HostWsRxBuf);
		WeakThis->HostWsRxBuf.Reset();
		if (Msg.Num() < 2) return;

		const uint16 ClientId = static_cast<uint16>(Msg[0]) | (static_cast<uint16>(Msg[1]) << 8);
		ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		if (!SS) return;

		// 2-byte zero-payload frame = client disconnected
		if (Msg.Num() == 2)
		{
			if (FSocket** Found = WeakThis->HostRelayClientSockets.Find(ClientId))
			{
				if (*Found) { (*Found)->Close(); SS->DestroySocket(*Found); }
				WeakThis->HostRelayClientSockets.Remove(ClientId);
			}
			return;
		}

		FSocket* ClientSock = nullptr;
		if (FSocket** Existing = WeakThis->HostRelayClientSockets.Find(ClientId))
		{
			ClientSock = *Existing;
		}
		else
		{
			ClientSock = SS->CreateSocket(NAME_DGram, *FString::Printf(TEXT("PWRRelayHostC%u"), ClientId), false);
			if (ClientSock)
			{
				ClientSock->SetNonBlocking(true);
				int32 NewSz = 0;
				ClientSock->SetSendBufferSize(256 * 1024, NewSz);
				ClientSock->SetReceiveBufferSize(256 * 1024, NewSz);
				bool bValid = false;
				TSharedRef<FInternetAddr> LocalBind = SS->CreateInternetAddr();
				LocalBind->SetIp(TEXT("127.0.0.1"), bValid);
				LocalBind->SetPort(0);
				if (bValid && ClientSock->Bind(*LocalBind))
				{
					WeakThis->HostRelayClientSockets.Add(ClientId, ClientSock);
				}
				else
				{
					ClientSock->Close();
					SS->DestroySocket(ClientSock);
					ClientSock = nullptr;
				}
			}
		}

		if (ClientSock)
		{
			bool bValid = false;
			TSharedRef<FInternetAddr> HostDest = SS->CreateInternetAddr();
			HostDest->SetIp(TEXT("127.0.0.1"), bValid);
			HostDest->SetPort(WeakThis->ActiveHostPort);
			int32 Sent = 0;
			if (bValid)
			{
				ClientSock->SendTo(Msg.GetData() + 2, Msg.Num() - 2, Sent, *HostDest);
			}
		}
	});

	HostRelayWs->Connect();
}

void UPWRGameInstance::JoinByRoomCode(const FString& RawCode)
{
	FString Code = RawCode.TrimStartAndEnd().ToUpper();
	Code.ReplaceInline(TEXT("-"), TEXT(""));
	Code.ReplaceInline(TEXT(" "), TEXT(""));
	if (Code.Len() < 4) return;

	StopAllRelaySockets();
	UnregisterOnlineRoom();

	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return;

	ClientProxySocket = SS->CreateSocket(NAME_DGram, TEXT("PWRRelayClientProxy"), false);
	if (!ClientProxySocket) return;
	ClientProxySocket->SetNonBlocking(true);
	int32 NewSz = 0;
	ClientProxySocket->SetSendBufferSize(256 * 1024, NewSz);
	ClientProxySocket->SetReceiveBufferSize(256 * 1024, NewSz);

	bool bValid = false;
	TSharedRef<FInternetAddr> BindAddr = SS->CreateInternetAddr();
	BindAddr->SetIp(TEXT("127.0.0.1"), bValid);
	BindAddr->SetPort(0);
	if (!bValid || !ClientProxySocket->Bind(*BindAddr))
	{
		StopAllRelaySockets();
		return;
	}
	ClientProxyPort = ClientProxySocket->GetPortNo();
	LastJoinAddress = Code;
	ActiveRoomCode = Code;
	OnlineStatusText = FString::Printf(TEXT("CONNECTING TO ROOM %s..."), *Code);

	FWebSocketsModule& WsMod = FModuleManager::Get().LoadModuleChecked<FWebSocketsModule>(TEXT("WebSockets"));
	const FString WsUrl = GetRelayWebSocketUrl(Code, false);
	ClientRelayWs = WsMod.CreateWebSocket(WsUrl);
	if (!ClientRelayWs.IsValid())
	{
		StopAllRelaySockets();
		return;
	}

	TWeakObjectPtr<UPWRGameInstance> WeakThis(this);
	ClientRelayWs->OnConnected().AddLambda([WeakThis, Code]()
	{
		if (!WeakThis.IsValid()) return;
		WeakThis->bClientRelayConnected = true;
		WeakThis->bSkipTitleMenuNextLoad = true;
		WeakThis->OnlineStatusText = FString::Printf(TEXT("CONNECTED VIA GLOBAL RELAY (%s)"), *Code);
		FString SafeName = WeakThis->PlayerCallsign.TrimStartAndEnd().Left(24);
		SafeName.ReplaceInline(TEXT(" "), TEXT("_"));
		if (SafeName.IsEmpty()) SafeName = TEXT("Operator");
		const FString TravelUrl = FString::Printf(TEXT("127.0.0.1:%d?Name=%s"), WeakThis->ClientProxyPort, *SafeName);
		UE_LOG(LogPWRMP, Display, TEXT("Client Relay Connected to %s -> ClientTravel %s"), *Code, *TravelUrl);
		if (APlayerController* PC = WeakThis->GetFirstLocalPlayerController())
		{
			WeakThis->ShowLoadingScreenNow(FString::Printf(TEXT("JOINING ONLINE SHIFT %s..."), *Code));
			PC->ClientTravel(TravelUrl, ETravelType::TRAVEL_Absolute);
		}
	});

	ClientRelayWs->OnConnectionError().AddLambda([WeakThis, Code](const FString& Err)
	{
		if (!WeakThis.IsValid()) return;
		WeakThis->bClientRelayConnected = false;
		WeakThis->OnlineStatusText = FString::Printf(TEXT("COULD NOT JOIN ROOM %s (%s)"), *Code, *Err);
	});

	ClientRelayWs->OnClosed().AddLambda([WeakThis, Code](int32 StatusCode, const FString& Reason, bool)
	{
		if (!WeakThis.IsValid()) return;
		if (!WeakThis->bClientRelayConnected)
		{
			WeakThis->OnlineStatusText = FString::Printf(TEXT("ROOM %s NOT FOUND OR HOST OFFLINE"), *Code);
		}
		WeakThis->bClientRelayConnected = false;
	});

	ClientRelayWs->OnRawMessage().AddLambda([WeakThis](const void* Data, SIZE_T Size, SIZE_T BytesRemaining)
	{
		if (!WeakThis.IsValid()) return;
		if (Size > 0)
		{
			const int32 OldLen = WeakThis->ClientWsRxBuf.Num();
			WeakThis->ClientWsRxBuf.AddUninitialized(static_cast<int32>(Size));
			FMemory::Memcpy(WeakThis->ClientWsRxBuf.GetData() + OldLen, Data, Size);
		}
		if (BytesRemaining > 0) return;

		TArray<uint8> Msg = MoveTemp(WeakThis->ClientWsRxBuf);
		WeakThis->ClientWsRxBuf.Reset();
		if (Msg.Num() > 0 && WeakThis->ClientProxySocket && WeakThis->ClientUEPeerAddr.IsValid())
		{
			int32 Sent = 0;
			WeakThis->ClientProxySocket->SendTo(Msg.GetData(), Msg.Num(), Sent, *WeakThis->ClientUEPeerAddr);
		}
	});

	ClientRelayWs->Connect();
}

void UPWRGameInstance::StopAllRelaySockets()
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (HostRelayWs.IsValid())
	{
		HostRelayWs->Close();
		HostRelayWs.Reset();
	}
	bHostRelayConnected = false;
	HostWsRxBuf.Reset();
	for (auto& KV : HostRelayClientSockets)
	{
		if (KV.Value && SS) { KV.Value->Close(); SS->DestroySocket(KV.Value); }
	}
	HostRelayClientSockets.Empty();

	if (ClientRelayWs.IsValid())
	{
		ClientRelayWs->Close();
		ClientRelayWs.Reset();
	}
	bClientRelayConnected = false;
	ClientWsRxBuf.Reset();
	if (ClientProxySocket && SS)
	{
		ClientProxySocket->Close();
		SS->DestroySocket(ClientProxySocket);
	}
	ClientProxySocket = nullptr;
	ClientProxyPort = 0;
	ClientUEPeerAddr.Reset();
}

bool UPWRGameInstance::TickRelayPump(float DeltaTime)
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return true;

	// Host side: pump replies from local UE Listen Server -> Cloudflare Relay WebSocket
	if (HostRelayWs.IsValid() && HostRelayWs->IsConnected() && HostRelayClientSockets.Num() > 0)
	{
		uint8 Buf[2050];
		TSharedRef<FInternetAddr> FromAddr = SS->CreateInternetAddr();
		for (auto& KV : HostRelayClientSockets)
		{
			FSocket* Sock = KV.Value;
			if (!Sock) continue;
			uint32 Pending = 0;
			int32 Guard = 0;
			while (Sock->HasPendingData(Pending) && Guard++ < 64)
			{
				int32 BytesRead = 0;
				if (!Sock->RecvFrom(Buf + 2, 2048, BytesRead, *FromAddr) || BytesRead <= 0) break;
				Buf[0] = static_cast<uint8>(KV.Key & 0xFF);
				Buf[1] = static_cast<uint8>((KV.Key >> 8) & 0xFF);
				HostRelayWs->Send(Buf, BytesRead + 2, true);
			}
		}
	}

	// Client side: pump outgoing packets from local UE Client -> Cloudflare Relay WebSocket
	if (ClientProxySocket && ClientRelayWs.IsValid() && ClientRelayWs->IsConnected())
	{
		uint8 Buf[2048];
		uint32 Pending = 0;
		int32 Guard = 0;
		while (ClientProxySocket->HasPendingData(Pending) && Guard++ < 64)
		{
			TSharedRef<FInternetAddr> FromAddr = SS->CreateInternetAddr();
			int32 BytesRead = 0;
			if (!ClientProxySocket->RecvFrom(Buf, sizeof(Buf), BytesRead, *FromAddr) || BytesRead <= 0) break;
			ClientUEPeerAddr = FromAddr;
			ClientRelayWs->Send(Buf, BytesRead, true);
		}
	}

	// Keep WebSockets alive across idle periods
	RelayKeepaliveAccum += DeltaTime;
	if (RelayKeepaliveAccum >= 20.f)
	{
		RelayKeepaliveAccum = 0.f;
		if (HostRelayWs.IsValid() && HostRelayWs->IsConnected()) HostRelayWs->Send(TEXT("ping"));
		if (ClientRelayWs.IsValid() && ClientRelayWs->IsConnected()) ClientRelayWs->Send(TEXT("ping"));
	}

	return true;
}

// =========================================================================
// Automatic Online Reachability: Public IP + UPnP IGD Port Forwarding
// =========================================================================

FString UPWRGameInstance::GetBestJoinAddress() const
{
	if (!ActiveRoomCode.IsEmpty())
	{
		return ActiveRoomCode;
	}
	const FString IP = !CachedPublicIP.IsEmpty() ? CachedPublicIP : GetLocalLanIP();
	return FString::Printf(TEXT("%s:%d"), *IP, ActiveHostPort);
}

void UPWRGameInstance::RefreshOnlineReachability()
{
	if (!bHostRelayConnected)
	{
		OnlineStatusText = TEXT("CONNECTING TO ONLINE RELAY...");
	}
	QueryPublicIP();
	StartUpnpDiscovery();
}

void UPWRGameInstance::QueryPublicIP()
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(TEXT("https://api.ipify.org"));
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(6.f);
	TWeakObjectPtr<UPWRGameInstance> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda([WeakThis](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
	{
		if (!WeakThis.IsValid()) return;
		if (bOk && Resp.IsValid() && Resp->GetResponseCode() == 200)
		{
			FString IP = Resp->GetContentAsString().TrimStartAndEnd();
			if (IP.Len() >= 7 && IP.Len() <= 45)
			{
				WeakThis->CachedPublicIP = IP;
				UE_LOG(LogPWRMP, Display, TEXT("Discovered Public IP: %s"), *IP);
				if (WeakThis->bUpnpMapped)
				{
					WeakThis->OnlineStatusText = FString::Printf(TEXT("ONLINE READY (UPnP UDP %d)"), WeakThis->UpnpMappedPort);
				}
			}
		}
	});
	Req->ProcessRequest();
}

void UPWRGameInstance::StartUpnpDiscovery()
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return;

	if (UpnpSocket)
	{
		UpnpSocket->Close();
		SS->DestroySocket(UpnpSocket);
		UpnpSocket = nullptr;
	}

	UpnpSocket = SS->CreateSocket(NAME_DGram, TEXT("PWRUpnpSSDP"), false);
	if (!UpnpSocket) return;
	UpnpSocket->SetReuseAddr(true);
	UpnpSocket->SetNonBlocking(true);

	TSharedRef<FInternetAddr> AnyAddr = SS->CreateInternetAddr();
	AnyAddr->SetAnyAddress();
	AnyAddr->SetPort(0);
	UpnpSocket->Bind(*AnyAddr);

	bool bValid = false;
	TSharedRef<FInternetAddr> Mcast = SS->CreateInternetAddr();
	Mcast->SetIp(TEXT("239.255.255.250"), bValid);
	Mcast->SetPort(1900);
	if (!bValid) return;

	static const char* Targets[] = {
		"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
		"urn:schemas-upnp-org:service:WANIPConnection:1",
		"urn:schemas-upnp-org:service:WANPPPConnection:1"
	};
	for (const char* ST : Targets)
	{
		const FString Msg = FString::Printf(
			TEXT("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: %s\r\n\r\n"),
			ANSI_TO_TCHAR(ST));
		FTCHARToUTF8 Utf8(*Msg);
		int32 Sent = 0;
		UpnpSocket->SendTo(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length(), Sent, *Mcast);
	}

	bUpnpSearching = true;
	UpnpSearchTimer = 0.f;
	UpnpControlUrl.Empty();
	UpnpServiceType.Empty();
}

void UPWRGameInstance::PollUpnpDiscovery()
{
	if (!UpnpSocket) return;
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return;

	uint32 Pending = 0;
	int32 Guard = 0;
	while (UpnpSocket->HasPendingData(Pending) && Guard++ < 16)
	{
		uint8 Buf[2048];
		int32 BytesRead = 0;
		TSharedRef<FInternetAddr> Sender = SS->CreateInternetAddr();
		if (!UpnpSocket->RecvFrom(Buf, sizeof(Buf) - 1, BytesRead, *Sender) || BytesRead <= 0) break;
		Buf[BytesRead] = 0;
		const FString Resp = UTF8_TO_TCHAR(reinterpret_cast<const char*>(Buf));

		TArray<FString> Lines;
		Resp.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines)
		{
			if (L.StartsWith(TEXT("LOCATION:"), ESearchCase::IgnoreCase))
			{
				const FString Loc = L.Mid(9).TrimStartAndEnd();
				if (Loc.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase))
				{
					bUpnpSearching = false;
					UE_LOG(LogPWRMP, Display, TEXT("UPnP IGD found at %s"), *Loc);
					FetchUpnpDeviceXml(Loc);
					return;
				}
			}
		}
	}
}

void UPWRGameInstance::FetchUpnpDeviceXml(const FString& LocationUrl)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(LocationUrl);
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(5.f);
	TWeakObjectPtr<UPWRGameInstance> WeakThis(this);
	Req->OnProcessRequestComplete().BindLambda([WeakThis, LocationUrl](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
	{
		if (!WeakThis.IsValid() || !bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200) return;
		const FString Xml = Resp->GetContentAsString();

		const TCHAR* ServiceTypes[] = {
			TEXT("urn:schemas-upnp-org:service:WANIPConnection:1"),
			TEXT("urn:schemas-upnp-org:service:WANIPConnection:2"),
			TEXT("urn:schemas-upnp-org:service:WANPPPConnection:1")
		};
		for (const TCHAR* ST : ServiceTypes)
		{
			const int32 Pos = Xml.Find(ST, ESearchCase::IgnoreCase);
			if (Pos == INDEX_NONE) continue;
			const int32 CStart = Xml.Find(TEXT("<controlURL>"), ESearchCase::IgnoreCase, ESearchDir::FromStart, Pos);
			const int32 CEnd   = (CStart != INDEX_NONE) ? Xml.Find(TEXT("</controlURL>"), ESearchCase::IgnoreCase, ESearchDir::FromStart, CStart) : INDEX_NONE;
			if (CStart != INDEX_NONE && CEnd != INDEX_NONE && CEnd > CStart + 12)
			{
				FString Ctrl = Xml.Mid(CStart + 12, CEnd - (CStart + 12)).TrimStartAndEnd();
				if (!Ctrl.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase))
				{
					// Extract scheme://host:port from LocationUrl
					const int32 SlashAfterHost = LocationUrl.Find(TEXT("/"), ESearchCase::CaseSensitive, ESearchDir::FromStart, 7);
					const FString Base = (SlashAfterHost != INDEX_NONE) ? LocationUrl.Left(SlashAfterHost) : LocationUrl;
					if (!Ctrl.StartsWith(TEXT("/"))) Ctrl = TEXT("/") + Ctrl;
					Ctrl = Base + Ctrl;
				}
				WeakThis->UpnpServiceType = ST;
				WeakThis->UpnpControlUrl = Ctrl;
				UE_LOG(LogPWRMP, Display, TEXT("UPnP controlURL=%s service=%s"), *Ctrl, ST);
				WeakThis->SendUpnpPortMapping(true);
				return;
			}
		}
	});
	Req->ProcessRequest();
}

void UPWRGameInstance::SendUpnpPortMapping(bool bAdd)
{
	if (UpnpControlUrl.IsEmpty() || UpnpServiceType.IsEmpty()) return;
	const int32 Port = bAdd ? ActiveHostPort : (UpnpMappedPort > 0 ? UpnpMappedPort : ActiveHostPort);
	const FString Action = bAdd ? TEXT("AddPortMapping") : TEXT("DeletePortMapping");

	FString Body;
	if (bAdd)
	{
		Body = FString::Printf(
			TEXT("<?xml version=\"1.0\"?>")
			TEXT("<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">")
			TEXT("<s:Body><u:AddPortMapping xmlns:u=\"%s\">")
			TEXT("<NewRemoteHost></NewRemoteHost>")
			TEXT("<NewExternalPort>%d</NewExternalPort>")
			TEXT("<NewProtocol>UDP</NewProtocol>")
			TEXT("<NewInternalPort>%d</NewInternalPort>")
			TEXT("<NewInternalClient>%s</NewInternalClient>")
			TEXT("<NewEnabled>1</NewEnabled>")
			TEXT("<NewPortMappingDescription>PWR Plant Sim Multiplayer</NewPortMappingDescription>")
			TEXT("<NewLeaseDuration>0</NewLeaseDuration>")
			TEXT("</u:AddPortMapping></s:Body></s:Envelope>"),
			*UpnpServiceType, Port, Port, *GetLocalLanIP());
	}
	else
	{
		Body = FString::Printf(
			TEXT("<?xml version=\"1.0\"?>")
			TEXT("<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">")
			TEXT("<s:Body><u:DeletePortMapping xmlns:u=\"%s\">")
			TEXT("<NewRemoteHost></NewRemoteHost>")
			TEXT("<NewExternalPort>%d</NewExternalPort>")
			TEXT("<NewProtocol>UDP</NewProtocol>")
			TEXT("</u:DeletePortMapping></s:Body></s:Envelope>"),
			*UpnpServiceType, Port);
		bUpnpMapped = false;
	}

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(UpnpControlUrl);
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("text/xml; charset=\"utf-8\""));
	Req->SetHeader(TEXT("SOAPAction"), FString::Printf(TEXT("\"%s#%s\""), *UpnpServiceType, *Action));
	Req->SetContentAsString(Body);
	Req->SetTimeout(5.f);

	if (bAdd)
	{
		TWeakObjectPtr<UPWRGameInstance> WeakThis(this);
		Req->OnProcessRequestComplete().BindLambda([WeakThis, Port](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
		{
			if (!WeakThis.IsValid()) return;
			if (bOk && Resp.IsValid() && Resp->GetResponseCode() >= 200 && Resp->GetResponseCode() < 300)
			{
				WeakThis->bUpnpMapped = true;
				WeakThis->UpnpMappedPort = Port;
				WeakThis->OnlineStatusText = FString::Printf(TEXT("ONLINE READY (UPnP UDP %d)"), Port);
				UE_LOG(LogPWRMP, Display, TEXT("UPnP Port Mapping succeeded: UDP %d -> %s:%d"), Port, *WeakThis->GetLocalLanIP(), Port);
			}
			else
			{
				WeakThis->bUpnpMapped = false;
				WeakThis->OnlineStatusText = TEXT("LAN ONLY (Router blocked UPnP — forward UDP 7777 or use Tailscale)");
				UE_LOG(LogPWRMP, Warning, TEXT("UPnP Port Mapping failed (code %d)"), Resp.IsValid() ? Resp->GetResponseCode() : -1);
			}
		});
	}
	Req->ProcessRequest();
}

// =========================================================================
// Portal 2 / Architectural Industrial Loading Screen (MoviePlayer + Live Pre-Streaming Gate)
// =========================================================================

namespace
{
	static TSharedRef<SWidget> BuildPWRLoadingScreenWidgetCore(
		TAttribute<float> ProgressAttr,
		TAttribute<FText> PhaseAttr,
		TAttribute<FLinearColor> VeilColorAttr)
	{
		const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 42);
		TitleFont.LetterSpacing = 260;
		FSlateFontInfo SubFont = FCoreStyle::GetDefaultFontStyle("Regular", 10);
		SubFont.LetterSpacing = 220;
		FSlateFontInfo MetaFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
		MetaFont.LetterSpacing = 170;
		FSlateFontInfo StatusFont = FCoreStyle::GetDefaultFontStyle("Bold", 10);
		StatusFont.LetterSpacing = 150;
		FSlateFontInfo TipFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);
		TipFont.LetterSpacing = 50;
		FSlateFontInfo FootFont = FCoreStyle::GetDefaultFontStyle("Regular", 8);
		FootFont.LetterSpacing = 140;

		static const TCHAR* OperationalTips[] = {
			TEXT("SHIFT BRIEFING  ·  Hold [S] to brake to a complete stop; release and press [S] again to shift into Reverse."),
			TEXT("SHIFT BRIEFING  ·  Electric Utility Carts (EUCs) recharge automatically when parked inside charging stalls."),
			TEXT("SHIFT BRIEFING  ·  Use the Control Building Elevator to travel directly between the Lobby and the Main Control Room."),
			TEXT("SHIFT BRIEFING  ·  Keep your Plant ID Badge visible at SAF security portals and respect Vital Area boundaries."),
			TEXT("SHIFT BRIEFING  ·  Press [V] inside any vehicle to switch between 1st-Person Cabin with live GPS & mirrors and Chase view."),
		};
		const int32 TipIdx = FMath::Abs(int32(FPlatformTime::Cycles())) % UE_ARRAY_COUNT(OperationalTips);

		return SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor_Lambda([VeilColorAttr]() {
				return FSlateColor(VeilColorAttr.Get(FLinearColor(0.011f, 0.014f, 0.019f, 1.f)));
			})
			.Padding(0.f)
			[
				SNew(SOverlay)
				// Architectural deep matte graphite/slate canvas (Portal 2 clean chamber aesthetic)
				+ SOverlay::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Fill)
				[
					SNew(SBorder)
					.BorderImage(White)
					.BorderBackgroundColor(FLinearColor(0.011f, 0.014f, 0.019f, 1.0f))
				]
				// Precision top Aperture cyan / amber dual technical accent strip
				+ SOverlay::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Top)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.72f)
					[
						SNew(SBox).HeightOverride(3.f)
						[
							SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.15f, 0.66f, 0.92f, 0.95f))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(0.28f)
					[
						SNew(SBox).HeightOverride(3.f)
						[
							SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.95f, 0.55f, 0.10f, 0.95f))
						]
					]
				]
				// Subtle mid-viewport architectural telemetry band with hairline rules
				+ SOverlay::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(1.f)
						[
							SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.55f, 0.65f, 0.78f, 0.14f))
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(270.f)
						[
							SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.018f, 0.024f, 0.033f, 0.92f))
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(1.f)
						[
							SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.55f, 0.65f, 0.78f, 0.14f))
						]
					]
				]
				// Top-left facility classification badge
				+ SOverlay::Slot()
				.HAlign(HAlign_Left)
				.VAlign(VAlign_Top)
				.Padding(FMargin(88.f, 44.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
					[
						SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)
						[
							SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.15f, 0.66f, 0.92f, 1.0f))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("NRC DOCKET 50-361 / 50-362   ·   SONGS COASTAL SITE")))
						.Font(MetaFont)
						.ColorAndOpacity(FLinearColor(0.56f, 0.64f, 0.74f, 0.85f))
					]
				]
				// Center-left hero title + clean architectural divider + unit specs
				+ SOverlay::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Center)
				.Padding(FMargin(88.f, 0.f, 88.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("PWR SIM")))
							.Font(TitleFont)
							.ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(2.f, 12.f, 0.f, 0.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
							[
								SNew(SBox).WidthOverride(34.f).HeightOverride(2.f)
								[
									SNew(SBorder)
									.BorderImage(White)
									.BorderBackgroundColor(FLinearColor(0.95f, 0.55f, 0.10f, 0.95f))
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.Text(FText::FromString(TEXT("SAN ONOFRE NUCLEAR GENERATING STATION")))
								.Font(SubFont)
								.ColorAndOpacity(FLinearColor(0.76f, 0.83f, 0.91f, 0.92f))
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(2.f, 22.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(OperationalTips[TipIdx]))
							.Font(TipFont)
							.ColorAndOpacity(FLinearColor(0.58f, 0.67f, 0.78f, 0.88f))
						]
					]
					// Right-side clean technical unit status block (Portal 2 test-chamber signage vibe)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(32.f, 0.f, 0.f, 0.f))
					[
						SNew(SBorder)
						.BorderImage(White)
						.BorderBackgroundColor(FLinearColor(0.025f, 0.034f, 0.048f, 0.92f))
						.Padding(FMargin(22.f, 18.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
							[
								SNew(STextBlock)
								.Text(FText::FromString(TEXT("FACILITY TELEMETRY")))
								.Font(MetaFont)
								.ColorAndOpacity(FLinearColor(0.15f, 0.66f, 0.92f, 0.95f))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f))
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("REACTORS      2x CE SYSTEM 80 PWR"))).Font(FootFont).ColorAndOpacity(FLinearColor(0.84f, 0.89f, 0.95f, 0.88f))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f))
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("NET OUTPUT    2,254 MWe  ·  230 kV"))).Font(FootFont).ColorAndOpacity(FLinearColor(0.84f, 0.89f, 0.95f, 0.88f))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f))
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("CONTAINMENT   PRESTRESSED CONCRETE"))).Font(FootFont).ColorAndOpacity(FLinearColor(0.84f, 0.89f, 0.95f, 0.88f))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f))
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("COOLING       PACIFIC ONCE-THROUGH"))).Font(FootFont).ColorAndOpacity(FLinearColor(0.84f, 0.89f, 0.95f, 0.88f))
							]
						]
					]
				]
				// Bottom full-width clean progress bar + live loading phase
				+ SOverlay::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Bottom)
				.Padding(FMargin(88.f, 0.f, 88.f, 46.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
						[
							SNew(SCircularThrobber)
							.Radius(9.f)
							.NumPieces(8)
							.Period(0.85f)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(PhaseAttr)
							.Font(StatusFont)
							.ColorAndOpacity(FLinearColor(0.88f, 0.93f, 0.98f, 0.94f))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("UNITS 2 & 3   ·   UNREAL ENGINE 5.8")))
							.Font(FootFont)
							.ColorAndOpacity(FLinearColor(0.55f, 0.63f, 0.73f, 0.78f))
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(4.f)
						[
							SNew(SProgressBar)
							.Percent_Lambda([ProgressAttr]() -> TOptional<float> {
								const float P = ProgressAttr.Get(0.f);
								return (P < 0.f) ? TOptional<float>() : TOptional<float>(FMath::Clamp(P, 0.f, 1.f));
							})
							.FillColorAndOpacity(FLinearColor(0.15f, 0.66f, 0.92f, 1.0f))
						]
					]
				]
			];
	}

	static TSharedRef<SWidget> BuildPWRLoadingScreenWidget(const FString& StatusLine)
	{
		const FText Txt = FText::FromString(StatusLine.IsEmpty() ? TEXT("LOADING SAN ONOFRE GENERATING STATION...") : StatusLine);
		return BuildPWRLoadingScreenWidgetCore(
			TAttribute<float>(-1.f), // indeterminate sweep during MoviePlayer deserialization
			TAttribute<FText>(Txt),
			TAttribute<FLinearColor>(FLinearColor::White));
	}
}

TSharedRef<SWidget> UPWRGameInstance::BuildLiveLoadingOverlay(
	TAttribute<float> ProgressAttr,
	TAttribute<FText> PhaseAttr,
	TAttribute<FLinearColor> VeilColorAttr)
{
	return BuildPWRLoadingScreenWidgetCore(ProgressAttr, PhaseAttr, VeilColorAttr);
}

void UPWRGameInstance::ShowLoadingScreenNow(const FString& StatusLabel)
{
	PendingLoadingStatus = StatusLabel;
	if (!IsRunningDedicatedServer() && IsMoviePlayerEnabled())
	{
		FLoadingScreenAttributes Attrs;
		Attrs.bAutoCompleteWhenLoadingCompletes = true;
		Attrs.bMoviesAreSkippable = false;
		Attrs.MinimumLoadingScreenDisplayTime = 0.85f;
		Attrs.WidgetLoadingScreen = BuildPWRLoadingScreenWidget(PendingLoadingStatus);
		GetMoviePlayer()->SetupLoadingScreen(Attrs);
	}
}

void UPWRGameInstance::OnPreLoadMap(const FString& MapName)
{
	FString Status = PendingLoadingStatus;
	if (Status.IsEmpty())
	{
		if (MapName.Contains(TEXT("listen"), ESearchCase::IgnoreCase))
		{
			Status = TEXT("STARTING MULTIPLAYER SHIFT SERVER...");
		}
		else
		{
			Status = TEXT("LOADING SAN ONOFRE GENERATING STATION...");
		}
	}
	ShowLoadingScreenNow(Status);
}

void UPWRGameInstance::OnPostLoadMapWithWorld(UWorld* LoadedWorld)
{
	PendingLoadingStatus = TEXT("LOADING SAN ONOFRE GENERATING STATION...");
	// Suppress noisy Unreal top-left debug messages ("Lighting needs to be rebuilt", "Preparing Shaders", etc.)
	GAreScreenMessagesEnabled = false;
	// Re-apply active graphics + audio/gameplay settings cleanly once the world is ready
	ApplyGraphicsPreset(ActiveGraphicsPreset, ActiveUpscalerMode, false);
	ApplyGameplayAndAudioSettings();
}

void UPWRGameInstance::OnAppActivationChanged(bool bIsActive)
{
	if (bIsActive || !bAutoPauseOnFocusLoss) return;
	// Auto-pause when the game window loses focus in single-player!
	if (IsInMultiplayer()) return;
	UWorld* W = GetWorld();
	if (!W) return;
	APlayerController* PC = W->GetFirstPlayerController();
	if (!PC) return;
	if (APWRHUD* HUD = Cast<APWRHUD>(PC->GetHUD()))
	{
		if (!HUD->IsMenuOpen())
		{
			HUD->OpenMenu(false); // Pauses world and opens Pause Menu cleanly!
		}
	}
}

// =========================================================================
// Persistent Local Player Profile & Game Settings (saved on player's PC!)
// =========================================================================

static constexpr const TCHAR* GPWRProfileSection = TEXT("/Script/PWRControlRoom.PWRPlayerProfile");

void UPWRGameInstance::LoadPlayerProfile()
{
	if (!GConfig) return;
	FString SavedCallsign;
	if (GConfig->GetString(GPWRProfileSection, TEXT("PlayerCallsign"), SavedCallsign, GGameUserSettingsIni) && !SavedCallsign.IsEmpty())
	{
		PlayerCallsign = SavedCallsign.Left(20);
	}
	FString SavedTitle;
	if (GConfig->GetString(GPWRProfileSection, TEXT("HostSessionTitle"), SavedTitle, GGameUserSettingsIni) && !SavedTitle.IsEmpty())
	{
		HostSessionTitle = SavedTitle.Left(36);
	}
	GConfig->GetString(GPWRProfileSection, TEXT("LastJoinAddress"), LastJoinAddress, GGameUserSettingsIni);
	GConfig->GetBool(GPWRProfileSection, TEXT("bHostPublicOnline"), bHostPublicOnline, GGameUserSettingsIni);

	bool bSavedRand = true;
	if (GConfig->GetBool(GPWRProfileSection, TEXT("bUseRandomRole"), bSavedRand, GGameUserSettingsIni))
	{
		bUseRandomRole = bSavedRand;
	}
	int32 SavedRole = 4;
	if (GConfig->GetInt(GPWRProfileSection, TEXT("PreferredRoleIdx"), SavedRole, GGameUserSettingsIni))
	{
		PreferredRoleIdx = uint8(FMath::Clamp(SavedRole, 0, 6));
	}

	FString SavedVoice;
	if (GConfig->GetString(GPWRProfileSection, TEXT("PlayerVoiceProfile"), SavedVoice, GGameUserSettingsIni) && !SavedVoice.IsEmpty())
	{
		PlayerVoiceProfile = SavedVoice;
	}

	GConfig->GetFloat(GPWRProfileSection, TEXT("MasterVolume"), MasterVolume, GGameUserSettingsIni);
	GConfig->GetFloat(GPWRProfileSection, TEXT("VoiceVolume"), VoiceVolume, GGameUserSettingsIni);
	GConfig->GetFloat(GPWRProfileSection, TEXT("SfxVolume"), SfxVolume, GGameUserSettingsIni);
	GConfig->GetFloat(GPWRProfileSection, TEXT("AmbientVolume"), AmbientVolume, GGameUserSettingsIni);
	GConfig->GetFloat(GPWRProfileSection, TEXT("MouseSensitivity"), MouseSensitivity, GGameUserSettingsIni);
	GConfig->GetFloat(GPWRProfileSection, TEXT("CameraFovDeg"), CameraFovDeg, GGameUserSettingsIni);
	GConfig->GetInt(GPWRProfileSection, TEXT("FrameRateCap"), FrameRateCap, GGameUserSettingsIni);
	GConfig->GetBool(GPWRProfileSection, TEXT("bInvertY"), bInvertY, GGameUserSettingsIni);
	GConfig->GetBool(GPWRProfileSection, TEXT("bVSyncEnabled"), bVSyncEnabled, GGameUserSettingsIni);
	GConfig->GetBool(GPWRProfileSection, TEXT("bMotionBlurEnabled"), bMotionBlurEnabled, GGameUserSettingsIni);
	GConfig->GetBool(GPWRProfileSection, TEXT("bSubtitlesEnabled"), bSubtitlesEnabled, GGameUserSettingsIni);
	GConfig->GetBool(GPWRProfileSection, TEXT("bAutoPauseOnFocusLoss"), bAutoPauseOnFocusLoss, GGameUserSettingsIni);
	GConfig->GetBool(GPWRProfileSection, TEXT("bDefaultFirstPerson"), bDefaultFirstPerson, GGameUserSettingsIni);

	MasterVolume     = FMath::Clamp(MasterVolume, 0.f, 1.f);
	VoiceVolume      = FMath::Clamp(VoiceVolume, 0.f, 1.f);
	SfxVolume        = FMath::Clamp(SfxVolume, 0.f, 1.f);
	AmbientVolume    = FMath::Clamp(AmbientVolume, 0.f, 1.f);
	MouseSensitivity = FMath::Clamp(MouseSensitivity, 0.2f, 3.0f);
	CameraFovDeg     = FMath::Clamp(CameraFovDeg, 70.f, 110.f);
}

void UPWRGameInstance::SavePlayerProfile() const
{
	if (!GConfig) return;
	GConfig->SetString(GPWRProfileSection, TEXT("PlayerCallsign"), *PlayerCallsign, GGameUserSettingsIni);
	GConfig->SetString(GPWRProfileSection, TEXT("HostSessionTitle"), *HostSessionTitle, GGameUserSettingsIni);
	GConfig->SetString(GPWRProfileSection, TEXT("LastJoinAddress"), *LastJoinAddress, GGameUserSettingsIni);
	GConfig->SetBool(GPWRProfileSection, TEXT("bHostPublicOnline"), bHostPublicOnline, GGameUserSettingsIni);
	GConfig->SetBool(GPWRProfileSection, TEXT("bUseRandomRole"), bUseRandomRole, GGameUserSettingsIni);
	GConfig->SetInt(GPWRProfileSection, TEXT("PreferredRoleIdx"), int32(PreferredRoleIdx), GGameUserSettingsIni);
	GConfig->SetString(GPWRProfileSection, TEXT("PlayerVoiceProfile"), *PlayerVoiceProfile, GGameUserSettingsIni);
	GConfig->SetFloat(GPWRProfileSection, TEXT("MasterVolume"), MasterVolume, GGameUserSettingsIni);
	GConfig->SetFloat(GPWRProfileSection, TEXT("VoiceVolume"), VoiceVolume, GGameUserSettingsIni);
	GConfig->SetFloat(GPWRProfileSection, TEXT("SfxVolume"), SfxVolume, GGameUserSettingsIni);
	GConfig->SetFloat(GPWRProfileSection, TEXT("AmbientVolume"), AmbientVolume, GGameUserSettingsIni);
	GConfig->SetFloat(GPWRProfileSection, TEXT("MouseSensitivity"), MouseSensitivity, GGameUserSettingsIni);
	GConfig->SetFloat(GPWRProfileSection, TEXT("CameraFovDeg"), CameraFovDeg, GGameUserSettingsIni);
	GConfig->SetInt(GPWRProfileSection, TEXT("FrameRateCap"), FrameRateCap, GGameUserSettingsIni);
	GConfig->SetBool(GPWRProfileSection, TEXT("bInvertY"), bInvertY, GGameUserSettingsIni);
	GConfig->SetBool(GPWRProfileSection, TEXT("bVSyncEnabled"), bVSyncEnabled, GGameUserSettingsIni);
	GConfig->SetBool(GPWRProfileSection, TEXT("bMotionBlurEnabled"), bMotionBlurEnabled, GGameUserSettingsIni);
	GConfig->SetBool(GPWRProfileSection, TEXT("bSubtitlesEnabled"), bSubtitlesEnabled, GGameUserSettingsIni);
	GConfig->SetBool(GPWRProfileSection, TEXT("bAutoPauseOnFocusLoss"), bAutoPauseOnFocusLoss, GGameUserSettingsIni);
	GConfig->SetBool(GPWRProfileSection, TEXT("bDefaultFirstPerson"), bDefaultFirstPerson, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UPWRGameInstance::ApplyGameplayAndAudioSettings()
{
	if (IConsoleVariable* CV = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync")))
	{
		CV->Set(bVSyncEnabled ? 1 : 0, ECVF_SetByGameSetting);
	}
	if (IConsoleVariable* CV = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
	{
		CV->Set(bMotionBlurEnabled ? 3 : 0, ECVF_SetByGameSetting);
	}
	if (IConsoleVariable* CV = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
	{
		CV->Set(float(FMath::Max(0, FrameRateCap)), ECVF_SetByGameSetting);
	}
	if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
	{
		GUS->SetVSyncEnabled(bVSyncEnabled);
		GUS->SetFrameRateLimit(float(FMath::Max(0, FrameRateCap)));
		GUS->ApplyNonResolutionSettings();
	}
	if (UWorld* W = GetWorld())
	{
		if (APlayerController* PC = W->GetFirstPlayerController())
		{
			if (APWRCharacter* C = Cast<APWRCharacter>(PC->GetPawn()))
			{
				C->SetCameraFOV(CameraFovDeg);
			}
		}
	}
}

// =========================================================================
// Automatic Graphics Settings Selection (GPU + VRAM + Benchmark)
// =========================================================================

static constexpr const TCHAR* GPWRGfxSection = TEXT("/Script/PWRControlRoom.PWRGraphicsSettings");

void UPWRGameInstance::LoadOrAutoDetectGraphics()
{
	DetectedGpuName = GRHIAdapterName.IsEmpty() ? TEXT("Graphics Adapter") : GRHIAdapterName;

	bool bUserConfigured = false;
	if (GConfig && GConfig->GetBool(GPWRGfxSection, TEXT("bUserConfigured"), bUserConfigured, GGameUserSettingsIni) && bUserConfigured)
	{
		int32 SavedPreset = 1;
		int32 SavedUpscaler = 1;
		float SavedRes = 67.f;
		bool SavedAuto = true;
		GConfig->GetInt(GPWRGfxSection, TEXT("Preset"), SavedPreset, GGameUserSettingsIni);
		GConfig->GetInt(GPWRGfxSection, TEXT("UpscalerMode"), SavedUpscaler, GGameUserSettingsIni);
		GConfig->GetFloat(GPWRGfxSection, TEXT("ResScalePct"), SavedRes, GGameUserSettingsIni);
		GConfig->GetBool(GPWRGfxSection, TEXT("bAutoDetected"), SavedAuto, GGameUserSettingsIni);

		ActiveGraphicsPreset = FMath::Clamp(SavedPreset, 0, 3);
		ActiveUpscalerMode   = FMath::Clamp(SavedUpscaler, 0, 4);
		ActiveResScalePct    = FMath::Clamp(SavedRes, 38.f, 100.f);
		bGraphicsAutoDetected = SavedAuto;

		static const TCHAR* PresetLabels[4] = { TEXT("LOW"), TEXT("BALANCED"), TEXT("HIGH"), TEXT("ULTRA") };
		AutoGraphicsSummary = FString::Printf(TEXT("%s  •  %s (%s)"),
			*DetectedGpuName,
			PresetLabels[ActiveGraphicsPreset],
			bGraphicsAutoDetected ? TEXT("Auto") : TEXT("Custom"));

		ApplyGraphicsPreset(ActiveGraphicsPreset, ActiveUpscalerMode, false);
		return;
	}

	AutoDetectAndApplyGraphics(true);
}

void UPWRGameInstance::AutoDetectAndApplyGraphics(bool bForce)
{
	DetectedGpuName = GRHIAdapterName.IsEmpty() ? TEXT("Graphics Adapter") : GRHIAdapterName;

	// 1) Inspect dedicated GPU VRAM (MB)
	FTextureMemoryStats MemStats;
	RHIGetTextureMemoryStats(MemStats);
	const double VramGB = (MemStats.DedicatedVideoMemory > 0)
		? (double(MemStats.DedicatedVideoMemory) / (1024.0 * 1024.0 * 1024.0))
		: 0.0;
	const int32 CpuThreads = FPlatformMisc::NumberOfCoresIncludingHyperthreads();

	// 2) Run Unreal's built-in quick hardware benchmark if GameUserSettings is available
	float GpuScore = -1.f;
	if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
	{
		GUS->RunHardwareBenchmark(8, 1.0f, 1.0f);
		GpuScore = GUS->GetLastGPUBenchmarkResult();
	}

	// 3) Classify GPU into 0=Low, 1=Balanced, 2=High, 3=Ultra
	const FString GpuUpper = DetectedGpuName.ToUpper();
	const bool bIsIntegrated =
		GpuUpper.Contains(TEXT("INTEL(R) UHD")) ||
		GpuUpper.Contains(TEXT("INTEL(R) HD")) ||
		GpuUpper.Contains(TEXT("IRIS")) ||
		GpuUpper.Contains(TEXT("VEGA 8")) ||
		GpuUpper.Contains(TEXT("VEGA 7")) ||
		GpuUpper.Contains(TEXT("RADEON(TM) GRAPHICS")) ||
		(VramGB > 0.0 && VramGB < 3.5);

	const bool bIsFlagship =
		GpuUpper.Contains(TEXT("4090")) || GpuUpper.Contains(TEXT("4080")) ||
		GpuUpper.Contains(TEXT("5090")) || GpuUpper.Contains(TEXT("5080")) ||
		GpuUpper.Contains(TEXT("3090")) || GpuUpper.Contains(TEXT("7900")) ||
		GpuUpper.Contains(TEXT("M3 MAX")) || GpuUpper.Contains(TEXT("M4 MAX"));

	const bool bIsUpperMid =
		GpuUpper.Contains(TEXT("4070")) || GpuUpper.Contains(TEXT("5070")) ||
		GpuUpper.Contains(TEXT("3080")) || GpuUpper.Contains(TEXT("3070")) ||
		GpuUpper.Contains(TEXT("6800")) || GpuUpper.Contains(TEXT("6900")) ||
		GpuUpper.Contains(TEXT("7800")) || GpuUpper.Contains(TEXT("7700")) ||
		GpuUpper.Contains(TEXT("M2 PRO")) || GpuUpper.Contains(TEXT("M3 PRO")) || GpuUpper.Contains(TEXT("M4 PRO"));

	int32 ChosenPreset = 1; // Safe default: Balanced
	int32 ChosenUpscaler = 1; // Quality (67%)

	if (bIsIntegrated)
	{
		ChosenPreset = 0;
		ChosenUpscaler = 3; // Perf (50%)
	}
	else if (bIsFlagship || VramGB >= 14.5 || GpuScore >= 210.f)
	{
		ChosenPreset = 3;
		ChosenUpscaler = 0; // Native (100%)
	}
	else if (bIsUpperMid || VramGB >= 9.5 || GpuScore >= 120.f)
	{
		ChosenPreset = 2;
		ChosenUpscaler = 1; // Quality (67%)
	}
	else if (VramGB >= 5.5 || GpuScore >= 60.f || CpuThreads >= 8)
	{
		ChosenPreset = 1;
		ChosenUpscaler = 1; // Quality (67%)
	}
	else
	{
		ChosenPreset = 0;
		ChosenUpscaler = 3; // Perf (50%)
	}

	bGraphicsAutoDetected = true;
	static const TCHAR* PresetLabels[4] = { TEXT("LOW"), TEXT("BALANCED"), TEXT("HIGH"), TEXT("ULTRA") };
	AutoGraphicsSummary = FString::Printf(TEXT("%s (%.0f GB VRAM)  •  Auto: %s"),
		*DetectedGpuName, VramGB, PresetLabels[ChosenPreset]);

	UE_LOG(LogPWRMP, Display, TEXT("[AutoGraphics] GPU='%s' VRAM=%.1fGB Threads=%d Bench=%.1f -> Preset=%s"),
		*DetectedGpuName, VramGB, CpuThreads, GpuScore, PresetLabels[ChosenPreset]);

	ApplyGraphicsPreset(ChosenPreset, ChosenUpscaler, true);
}

static void SetPWRFloatCVar(const TCHAR* Name, float Val)
{
	if (IConsoleVariable* CV = IConsoleManager::Get().FindConsoleVariable(Name))
	{
		CV->Set(Val, ECVF_SetByGameSetting);
	}
}

static void SetPWRIntCVar(const TCHAR* Name, int32 Val)
{
	if (IConsoleVariable* CV = IConsoleManager::Get().FindConsoleVariable(Name))
	{
		CV->Set(Val, ECVF_SetByGameSetting);
	}
}

void UPWRGameInstance::ApplyGraphicsPreset(int32 PresetIdx, int32 UpscalerModeIdx, bool bSaveUserChoice)
{
	ActiveGraphicsPreset = FMath::Clamp(PresetIdx, 0, 3);
	static const int32 DefaultUpscalerForPreset[4] = { 3, 1, 1, 0 };
	static const int32 ModePcts[5] = { 100, 67, 58, 50, 38 };

	if (UpscalerModeIdx < 0)
	{
		ActiveUpscalerMode = DefaultUpscalerForPreset[ActiveGraphicsPreset];
	}
	else
	{
		ActiveUpscalerMode = FMath::Clamp(UpscalerModeIdx, 0, 4);
	}

	// Preset 2 (High) defaults to 75% if using Quality default
	ActiveResScalePct = (ActiveGraphicsPreset == 2 && UpscalerModeIdx < 0)
		? 75.f
		: float(ModePcts[ActiveUpscalerMode]);

	SetPWRIntCVar(TEXT("r.AntiAliasingMethod"), 4);
	SetPWRIntCVar(TEXT("r.TemporalAA.Upsampling"), 1);

	if (ActiveGraphicsPreset == 0)
	{
		SetPWRIntCVar(TEXT("sg.ShadowQuality"), 1);
		SetPWRIntCVar(TEXT("sg.GlobalIlluminationQuality"), 1);
		SetPWRIntCVar(TEXT("sg.ReflectionQuality"), 1);
		SetPWRIntCVar(TEXT("sg.EffectsQuality"), 1);
		SetPWRIntCVar(TEXT("sg.FoliageQuality"), 1);
		SetPWRFloatCVar(TEXT("r.LightMaxDrawDistanceScale"), 0.70f);
	}
	else if (ActiveGraphicsPreset == 1)
	{
		SetPWRIntCVar(TEXT("sg.ShadowQuality"), 2);
		SetPWRIntCVar(TEXT("sg.GlobalIlluminationQuality"), 2);
		SetPWRIntCVar(TEXT("sg.ReflectionQuality"), 2);
		SetPWRIntCVar(TEXT("sg.EffectsQuality"), 2);
		SetPWRIntCVar(TEXT("sg.FoliageQuality"), 2);
		SetPWRFloatCVar(TEXT("r.LightMaxDrawDistanceScale"), 0.85f);
	}
	else if (ActiveGraphicsPreset == 2)
	{
		SetPWRIntCVar(TEXT("sg.ShadowQuality"), 3);
		SetPWRIntCVar(TEXT("sg.GlobalIlluminationQuality"), 3);
		SetPWRIntCVar(TEXT("sg.ReflectionQuality"), 3);
		SetPWRIntCVar(TEXT("sg.EffectsQuality"), 3);
		SetPWRIntCVar(TEXT("sg.FoliageQuality"), 3);
		SetPWRFloatCVar(TEXT("r.LightMaxDrawDistanceScale"), 1.00f);
	}
	else
	{
		SetPWRIntCVar(TEXT("sg.ShadowQuality"), 4);
		SetPWRIntCVar(TEXT("sg.GlobalIlluminationQuality"), 4);
		SetPWRIntCVar(TEXT("sg.ReflectionQuality"), 4);
		SetPWRIntCVar(TEXT("sg.EffectsQuality"), 4);
		SetPWRIntCVar(TEXT("sg.FoliageQuality"), 4);
		SetPWRFloatCVar(TEXT("r.LightMaxDrawDistanceScale"), 1.25f);
	}

	SetPWRFloatCVar(TEXT("r.ScreenPercentage"), ActiveResScalePct);

	// Engage NVIDIA DLSS or AMD FSR3 automatically when those vendor plugins exist
	if (IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable")))
	{
		static const int32 DlssQ[5] = { 0, 4, 3, 2, 1 };
		SetPWRIntCVar(TEXT("r.NGX.DLSS.Enable"), ActiveUpscalerMode == 0 ? 0 : 1);
		SetPWRIntCVar(TEXT("r.NGX.DLSS.Quality"), DlssQ[ActiveUpscalerMode]);
	}
	if (IConsoleManager::Get().FindConsoleVariable(TEXT("r.FidelityFX.FSR3.Enabled")))
	{
		SetPWRIntCVar(TEXT("r.FidelityFX.FSR3.Enabled"), ActiveUpscalerMode == 0 ? 0 : 1);
		SetPWRIntCVar(TEXT("r.FidelityFX.FSR3.QualityMode"), ActiveUpscalerMode);
	}

	if (bSaveUserChoice)
	{
		SaveGraphicsConfig();
	}
}

void UPWRGameInstance::ApplyUpscalerMode(int32 ModeIdx, bool bSaveUserChoice)
{
	bGraphicsAutoDetected = false;
	ActiveUpscalerMode = FMath::Clamp(ModeIdx, 0, 4);
	static const int32 ModePcts[5] = { 100, 67, 58, 50, 38 };
	ActiveResScalePct = float(ModePcts[ActiveUpscalerMode]);
	SetPWRIntCVar(TEXT("r.AntiAliasingMethod"), 4);
	SetPWRIntCVar(TEXT("r.TemporalAA.Upsampling"), 1);
	SetPWRFloatCVar(TEXT("r.ScreenPercentage"), ActiveResScalePct);
	if (IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable")))
	{
		static const int32 DlssQ[5] = { 0, 4, 3, 2, 1 };
		SetPWRIntCVar(TEXT("r.NGX.DLSS.Enable"), ActiveUpscalerMode == 0 ? 0 : 1);
		SetPWRIntCVar(TEXT("r.NGX.DLSS.Quality"), DlssQ[ActiveUpscalerMode]);
	}
	if (IConsoleManager::Get().FindConsoleVariable(TEXT("r.FidelityFX.FSR3.Enabled")))
	{
		SetPWRIntCVar(TEXT("r.FidelityFX.FSR3.Enabled"), ActiveUpscalerMode == 0 ? 0 : 1);
		SetPWRIntCVar(TEXT("r.FidelityFX.FSR3.QualityMode"), ActiveUpscalerMode);
	}
	if (bSaveUserChoice)
	{
		SaveGraphicsConfig();
	}
}

void UPWRGameInstance::ApplyResScalePct(float ResPct, bool bSaveUserChoice)
{
	bGraphicsAutoDetected = false;
	ActiveResScalePct = FMath::Clamp(ResPct, 38.f, 100.f);
	const int32 Pct = FMath::RoundToInt(ActiveResScalePct);
	ActiveUpscalerMode = (Pct >= 95) ? 0 : (Pct >= 63 ? 1 : (Pct >= 54 ? 2 : (Pct >= 44 ? 3 : 4)));
	SetPWRIntCVar(TEXT("r.AntiAliasingMethod"), 4);
	SetPWRIntCVar(TEXT("r.TemporalAA.Upsampling"), 1);
	SetPWRFloatCVar(TEXT("r.ScreenPercentage"), float(Pct));
	if (bSaveUserChoice)
	{
		SaveGraphicsConfig();
	}
}

void UPWRGameInstance::SaveGraphicsConfig() const
{
	if (!GConfig) return;
	GConfig->SetBool(GPWRGfxSection, TEXT("bUserConfigured"), true, GGameUserSettingsIni);
	GConfig->SetBool(GPWRGfxSection, TEXT("bAutoDetected"), bGraphicsAutoDetected, GGameUserSettingsIni);
	GConfig->SetInt(GPWRGfxSection, TEXT("Preset"), ActiveGraphicsPreset, GGameUserSettingsIni);
	GConfig->SetInt(GPWRGfxSection, TEXT("UpscalerMode"), ActiveUpscalerMode, GGameUserSettingsIni);
	GConfig->SetFloat(GPWRGfxSection, TEXT("ResScalePct"), ActiveResScalePct, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
