// Copyright Caedmon Crosby. PWR plant simulator.
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameStateBase.h"
#include "Containers/Ticker.h"
#include "PWRMultiplayer.generated.h"

class FSocket;
class FInternetAddr;
class IWebSocket;

/** One public online shift returned by the global server browser (play with anyone, cross-platform Win64 + macOS). */
USTRUCT(BlueprintType)
struct FPWROnlineSessionInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString RoomCode;
	UPROPERTY(BlueprintReadOnly) FString SessionName;
	UPROPERTY(BlueprintReadOnly) FString HostName;
	UPROPERTY(BlueprintReadOnly) int32 PlayerCount = 1;
	UPROPERTY(BlueprintReadOnly) int32 MaxPlayers = 16;
	UPROPERTY(BlueprintReadOnly) FString TimeWeather;
	UPROPERTY(BlueprintReadOnly) FString Platform = TEXT("Win64");
};

/** One auto-discovered LAN multiplayer shift broadcast over UDP port 7788 (zero backend required). */
USTRUCT(BlueprintType)
struct FPWRLanSessionInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString SessionName;
	UPROPERTY(BlueprintReadOnly) FString HostName;
	UPROPERTY(BlueprintReadOnly) FString Address;
	UPROPERTY(BlueprintReadOnly) int32 Port = 7777;
	UPROPERTY(BlueprintReadOnly) int32 PlayerCount = 1;
	UPROPERTY(BlueprintReadOnly) int32 MaxPlayers = 16;
	UPROPERTY(BlueprintReadOnly) FString TimeWeather;
	double LastSeenTime = 0.0;
};

/** One station radio / text chat line shown on HUD. */
struct FPWRChatEntry
{
	FString Sender;
	FString RoleCode;
	FString Message;
	double ReceivedTime = 0.0;
	bool bSystem = false;
};

/**
 * Replicated GameState for multiplayer sessions:
 * - Syncs session title & max player slots
 * - Broadcasts station text chat messages & join/leave notices to all connected players
 */
UCLASS()
class PWRCONTROLROOM_API APWRGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	APWRGameState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|MP") FString SessionName = TEXT("San Onofre Shift");
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PWR|MP") int32 MaxPlayers = 16;

	UFUNCTION(NetMulticast, Reliable)
	void MulticastChatMessage(const FString& Sender, const FString& RoleCode, const FString& Message, bool bSystem);

	const TArray<FPWRChatEntry>& GetChatHistory() const { return ChatHistory; }
	void AddLocalSystemNotice(const FString& Text);

private:
	TArray<FPWRChatEntry> ChatHistory;
};

/**
 * Zero-Backend Listen-Server Multiplayer Manager (persists across map travels):
 * - Host Shift: opens /Game/PWRSite/PWRSite?listen on UDP 7777 + broadcasts LAN discovery beacon on UDP 7788
 * - LAN Discovery: passively listens on UDP 7788 so friends on the same Wi-Fi/LAN join in 1 click
 * - Direct Join: connects to any IP:Port (LAN, Tailscale/ZeroTier, or port-forwarded UDP 7777)
 * - Persists Player Callsign & Preferred Role across Solo <-> Host <-> Client map transitions
 */
UCLASS()
class PWRCONTROLROOM_API UPWRGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	UPROPERTY(BlueprintReadWrite, Category = "PWR|MP") FString PlayerCallsign = TEXT("Operator");
	UPROPERTY(BlueprintReadWrite, Category = "PWR|MP") FString HostSessionTitle = TEXT("San Onofre Shift");
	UPROPERTY(BlueprintReadWrite, Category = "PWR|MP") FString LastJoinAddress = TEXT("");
	UPROPERTY(BlueprintReadWrite, Category = "PWR|MP") uint8 PreferredRoleIdx = 4; // FieldOperator
	UPROPERTY(BlueprintReadWrite, Category = "PWR|MP") bool bUseRandomRole = true; // Random by default if no role chosen!
	UPROPERTY(BlueprintReadWrite, Category = "PWR|MP") bool bSkipTitleMenuNextLoad = false;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|MP") bool bHostPublicOnline = true;

	// Persistent Player Preferences & Game Settings (saved to player's PC automatically!)
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") FString PlayerVoiceProfile = TEXT("m0");
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") float MasterVolume = 1.0f;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") float VoiceVolume = 1.0f;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") float SfxVolume = 1.0f;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") float AmbientVolume = 0.85f;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") float MouseSensitivity = 1.0f;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") float CameraFovDeg = 90.f;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") int32 FrameRateCap = 0; // 0 = Unlimited, 30, 60, 120
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") bool bInvertY = false;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") bool bVSyncEnabled = true;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") bool bMotionBlurEnabled = false;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") bool bSubtitlesEnabled = true;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") bool bAutoPauseOnFocusLoss = true;
	UPROPERTY(BlueprintReadWrite, Category = "PWR|Settings") bool bDefaultFirstPerson = false;

	UFUNCTION(BlueprintCallable, Category = "PWR|Settings") void SavePlayerProfile() const;
	UFUNCTION(BlueprintCallable, Category = "PWR|Settings") void LoadPlayerProfile();
	UFUNCTION(BlueprintCallable, Category = "PWR|Settings") void ApplyGameplayAndAudioSettings();
	UFUNCTION(BlueprintPure, Category = "PWR|Settings") float GetEffectiveVoiceVolume() const { return FMath::Clamp(MasterVolume * VoiceVolume, 0.f, 1.5f); }
	UFUNCTION(BlueprintPure, Category = "PWR|Settings") float GetEffectiveSfxVolume() const { return FMath::Clamp(MasterVolume * SfxVolume, 0.f, 1.5f); }
	UFUNCTION(BlueprintPure, Category = "PWR|Settings") float GetEffectiveAmbientVolume() const { return FMath::Clamp(MasterVolume * AmbientVolume, 0.f, 1.5f); }

	UFUNCTION(BlueprintCallable, Category = "PWR|MP") void HostShift(const FString& SessionTitle = TEXT(""), int32 Port = 7777);
	UFUNCTION(BlueprintCallable, Category = "PWR|MP") void JoinShift(const FString& AddressOrRoomCode);
	UFUNCTION(BlueprintCallable, Category = "PWR|MP") void JoinByRoomCode(const FString& RawCode);
	UFUNCTION(BlueprintCallable, Category = "PWR|MP") void LeaveMultiplayerToSolo();

	UFUNCTION(BlueprintPure, Category = "PWR|MP") FString GetLocalLanIP() const;
	UFUNCTION(BlueprintPure, Category = "PWR|MP") FString GetPublicIP() const { return CachedPublicIP; }
	UFUNCTION(BlueprintPure, Category = "PWR|MP") FString GetActiveRoomCode() const { return ActiveRoomCode; }
	UFUNCTION(BlueprintPure, Category = "PWR|MP") bool IsRelayConnected() const { return bHostRelayConnected || bClientRelayConnected; }
	UFUNCTION(BlueprintPure, Category = "PWR|MP") bool IsUpnpPortForwarded() const { return bUpnpMapped; }
	UFUNCTION(BlueprintPure, Category = "PWR|MP") FString GetOnlineStatusText() const { return OnlineStatusText; }
	UFUNCTION(BlueprintPure, Category = "PWR|MP") FString GetOnlineBrowserStatus() const { return OnlineBrowserStatus; }
	UFUNCTION(BlueprintPure, Category = "PWR|MP") FString GetBestJoinAddress() const;
	UFUNCTION(BlueprintCallable, Category = "PWR|MP") void RefreshOnlineReachability();
	UFUNCTION(BlueprintCallable, Category = "PWR|MP") void RefreshOnlineRooms();
	UFUNCTION(BlueprintPure, Category = "PWR|MP") bool IsHostingListenServer() const;
	UFUNCTION(BlueprintPure, Category = "PWR|MP") bool IsConnectedClient() const;
	UFUNCTION(BlueprintPure, Category = "PWR|MP") bool IsInMultiplayer() const;
	UFUNCTION(BlueprintPure, Category = "PWR|MP") int32 GetConnectedPlayerCount() const;
	const TArray<FPWRLanSessionInfo>& GetDiscoveredLanSessions() const { return DiscoveredSessions; }
	const TArray<FPWROnlineSessionInfo>& GetOnlineSessions() const { return OnlineSessions; }

	// Automatic Graphics Settings Selection (detects GPU/VRAM/CPU on first launch + persists user choice)
	UFUNCTION(BlueprintCallable, Category = "PWR|Graphics") void AutoDetectAndApplyGraphics(bool bForce = false);
	UFUNCTION(BlueprintCallable, Category = "PWR|Graphics") void ApplyGraphicsPreset(int32 PresetIdx, int32 UpscalerModeIdx = -1, bool bSaveUserChoice = true);
	UFUNCTION(BlueprintCallable, Category = "PWR|Graphics") void ApplyUpscalerMode(int32 ModeIdx, bool bSaveUserChoice = true);
	UFUNCTION(BlueprintCallable, Category = "PWR|Graphics") void ApplyResScalePct(float ResPct, bool bSaveUserChoice = true);
	UFUNCTION(BlueprintPure, Category = "PWR|Graphics") int32 GetActiveGraphicsPreset() const { return ActiveGraphicsPreset; }
	UFUNCTION(BlueprintPure, Category = "PWR|Graphics") int32 GetActiveUpscalerMode() const { return ActiveUpscalerMode; }
	UFUNCTION(BlueprintPure, Category = "PWR|Graphics") float GetActiveResScalePct() const { return ActiveResScalePct; }
	UFUNCTION(BlueprintPure, Category = "PWR|Graphics") FString GetDetectedGpuName() const { return DetectedGpuName; }
	UFUNCTION(BlueprintPure, Category = "PWR|Graphics") FString GetAutoGraphicsSummary() const { return AutoGraphicsSummary; }
	UFUNCTION(BlueprintPure, Category = "PWR|Graphics") bool WasGraphicsAutoDetected() const { return bGraphicsAutoDetected; }

	// Loading Screen (MoviePlayer Slate overlay + post-load streaming gate so zero checkerboard/squares show on main menu)
	void ShowLoadingScreenNow(const FString& StatusLabel = TEXT("LOADING SAN ONOFRE GENERATING STATION..."));
	static TSharedRef<class SWidget> BuildLiveLoadingOverlay(
		TAttribute<float> ProgressAttr,
		TAttribute<FText> PhaseAttr,
		TAttribute<FLinearColor> VeilColorAttr);

	static constexpr int32 DefaultGamePort = 7777;
	static constexpr int32 LanBeaconPort   = 7788;

private:
	void OnPreLoadMap(const FString& MapName);
	void OnPostLoadMapWithWorld(UWorld* LoadedWorld);
	void OnAppActivationChanged(bool bIsActive);
	void LoadOrAutoDetectGraphics();
	void SaveGraphicsConfig() const;

	void InitLanSockets();
	void CloseLanSockets();
	bool TickLanBeacon(float DeltaTime);
	void BroadcastHostBeacon();
	void PollIncomingBeacons();

	// Automatic Online Reachability: Public IP discovery + UPnP IGD UDP port mapping
	void QueryPublicIP();
	void StartUpnpDiscovery();
	void PollUpnpDiscovery();
	void FetchUpnpDeviceXml(const FString& LocationUrl);
	void SendUpnpPortMapping(bool bAdd);

	// Global Online Relay + Public Server Browser (WSS-to-UDP tunnel, zero port forwarding)
	void FetchRelayEndpointConfig();
	void RegisterOrHeartbeatOnlineRoom();
	void UnregisterOnlineRoom();
	void ConnectHostRelaySocket();
	void StopAllRelaySockets();
	bool TickRelayPump(float DeltaTime);
	FString GetCurrentClockWeather() const;
	FString GetRelayWebSocketUrl(const FString& RoomCode, bool bHost, const FString& Token = TEXT("")) const;

	FSocket* ListenSocket = nullptr;
	FSocket* SendSocket   = nullptr;
	FSocket* UpnpSocket   = nullptr;
	FTSTicker::FDelegateHandle TickerHandle;
	FTSTicker::FDelegateHandle RelayTickerHandle;
	float BroadcastAccum = 0.f;
	float UpnpSearchTimer = 0.f;
	float OnlineHeartbeatAccum = 0.f;
	float RelayKeepaliveAccum = 0.f;
	int32 ActiveHostPort = DefaultGamePort;
	TArray<FPWRLanSessionInfo> DiscoveredSessions;
	TArray<FPWROnlineSessionInfo> OnlineSessions;

	FString RelayBaseUrl = TEXT("https://pwr-sim-relay.caedcros.workers.dev");
	FString ActiveRoomCode;
	FString ActiveRoomToken;
	FString OnlineBrowserStatus = TEXT("Click Refresh to browse public shifts worldwide");
	bool bPendingHostRelay = false;
	bool bHostRelayConnected = false;
	bool bClientRelayConnected = false;

	TSharedPtr<IWebSocket> HostRelayWs;
	TArray<uint8> HostWsRxBuf;
	TMap<uint16, FSocket*> HostRelayClientSockets;

	TSharedPtr<IWebSocket> ClientRelayWs;
	TArray<uint8> ClientWsRxBuf;
	FSocket* ClientProxySocket = nullptr;
	int32 ClientProxyPort = 0;
	TSharedPtr<FInternetAddr> ClientUEPeerAddr;

	FString CachedPublicIP;
	FString OnlineStatusText = TEXT("CHECKING ONLINE...");
	FString UpnpControlUrl;
	FString UpnpServiceType;
	bool bUpnpSearching = false;
	bool bUpnpMapped = false;
	int32 UpnpMappedPort = 0;

	// Automatic Graphics state
	int32 ActiveGraphicsPreset = 1;
	int32 ActiveUpscalerMode = 1;
	float ActiveResScalePct = 67.f;
	bool bGraphicsAutoDetected = false;
	FString DetectedGpuName;
	FString AutoGraphicsSummary;
	FString PendingLoadingStatus = TEXT("LOADING SAN ONOFRE GENERATING STATION...");
	FDelegateHandle PreLoadMapHandle;
	FDelegateHandle PostLoadMapHandle;
	FDelegateHandle AppFocusHandle;
};
