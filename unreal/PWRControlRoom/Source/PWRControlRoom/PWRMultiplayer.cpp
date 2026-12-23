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
	FetchRelayEndpointConfig();
	QueryPublicIP();
	RefreshOnlineRooms();
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPWRGameInstance::TickLanBeacon), 0.35f);
	RelayTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPWRGameInstance::TickRelayPump), 0.0f);
}

void UPWRGameInstance::Shutdown()
{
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
