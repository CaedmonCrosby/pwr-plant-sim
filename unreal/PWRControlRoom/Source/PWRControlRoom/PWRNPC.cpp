// Copyright Caedmon Crosby. PWR plant simulator.
#include "PWRNPC.h"
#include "PWRCharacter.h"
#include "PWRVehicle.h"
#include "PWRTraffic.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Engine.h"

static int32 GSecurityAlert = 0;
static float GSecurityDecayTimer = 0.f;

// Only the HUMAN player's actions are crimes. AI/traffic cars and NPCs hitting each other must never
// raise the Plant Security alert or send guards after the player.
static bool IsPlayerCrimeSource(const AActor* Source)
{
	if (!Source) return false;
	if (Cast<APWRCharacter>(Source)) return true;
	if (const APWRVehicle* V = Cast<APWRVehicle>(Source)) return V->IsPlayerDriven();
	return false;
}

int32 APWRNPC::GetSecurityAlertLevel() { return GSecurityAlert; }

void APWRNPC::AddSecurityAlert(int32 Delta)
{
	GSecurityAlert = FMath::Clamp(GSecurityAlert + Delta, 0, 3);
	if (Delta > 0)
	{
		GSecurityDecayTimer = 24.f;
	}
}

void APWRNPC::TickGlobalAlert(float Dt, bool bSecuritySeesPlayer)
{
	if (GSecurityAlert <= 0) return;
	if (bSecuritySeesPlayer)
	{
		GSecurityDecayTimer = 20.f;
	}
	else
	{
		GSecurityDecayTimer -= Dt;
		if (GSecurityDecayTimer <= 0.f)
		{
			GSecurityAlert = FMath::Max(0, GSecurityAlert - 1);
			GSecurityDecayTimer = 16.f;
		}
	}
}

APWRNPC::APWRNPC()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	GetCapsuleComponent()->InitCapsuleSize(36.f, 92.f);
	UCharacterMovementComponent* Mv = GetCharacterMovement();
	Mv->bOrientRotationToMovement = true;
	Mv->RotationRate = FRotator(0, 380.f, 0);
	Mv->MaxWalkSpeed = PaceSpeed;
	Mv->BrakingDecelerationWalking = 2000.f;
	Mv->MaxAcceleration = 1600.f;
	Mv->bCanWalkOffLedges = false;
	bUseControllerRotationYaw = false;

	Tag = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Tag"));
	Tag->SetupAttachment(RootComponent);
	Tag->SetRelativeLocation(FVector(0, 0, 125.f));
	Tag->SetHorizontalAlignment(EHTA_Center);
	Tag->SetWorldSize(10.f);
	Tag->SetTextRenderColor(FColor(235, 240, 255));
	Tag->SetCastShadow(false);

	Hat = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hat"));
	Hat->SetupAttachment(GetMesh());
	Hat->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hat->SetCastShadow(true);

	Hair = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hair"));
	Hair->SetupAttachment(GetMesh());
	Hair->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hair->SetCastShadow(true);
}

void APWRNPC::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PWRApplyMannequin(this, bFemale);
	ApplyLook();
}

static UMaterialInterface* LoadMI(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Materials/%s.%s"), Name, Name));
}

static UStaticMesh* LoadMesh(const TCHAR* Name)
{
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PWRSite/Meshes/%s.%s"), Name, Name));
}

void APWRNPC::ApplyLook()
{
	const uint32 Seed = GetTypeHash(PersonName) ^ (uint32)JobRole * 97u;
	if (SkinTone < 0) SkinTone = (int32)(Seed % 4);
	if (HairStyle < 0) HairStyle = (int32)((Seed / 7) % 4);
	const float Scale = 0.94f + float((Seed / 13) % 15) * 0.01f;
	SetActorScale3D(FVector(Scale));

	// Personality: Security, Firefighters, Maintenance & ~35% of workers stand their ground!
	bBrave = (JobRole == EPWRRole::SecurityOfficer || JobRole == EPWRRole::Firefighter
		|| JobRole == EPWRRole::Maintenance || (Seed % 3 == 0));

	static const TCHAR* Skins[] = {TEXT("MI_skin_light"), TEXT("MI_skin_med"), TEXT("MI_skin_tan"), TEXT("MI_skin_deep")};
	static const TCHAR* HairByTone[] = {TEXT("hair_short_blonde"), TEXT("hair_short_brown"), TEXT("hair_short_black"), TEXT("hair_short_black")};

	const TCHAR* Cloth = TEXT("MI_cloth_khaki");
	const TCHAR* HatMesh = TEXT("hardhat_white");
	bool bWearHat = true;
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator: Cloth = TEXT("MI_cloth_navy"); HatMesh = TEXT("hardhat_white"); break;
	case EPWRRole::ShiftSupervisor:     Cloth = TEXT("MI_cloth_white"); HatMesh = TEXT("hardhat_white"); break;
	case EPWRRole::FieldOperator:       Cloth = TEXT("MI_cloth_navy"); HatMesh = TEXT("hardhat_yellow"); break;
	case EPWRRole::SecurityOfficer:     Cloth = TEXT("MI_paint_black"); HatMesh = TEXT("hardhat_navy"); break;
	case EPWRRole::Maintenance:         Cloth = TEXT("MI_cloth_denim"); HatMesh = TEXT("hardhat_yellow"); break;
	case EPWRRole::Engineer:            Cloth = TEXT("MI_cloth_khaki"); HatMesh = TEXT("hardhat_white"); break;
	case EPWRRole::HealthPhysicist:     Cloth = TEXT("MI_cloth_white"); HatMesh = TEXT("hardhat_yellow"); break;
	case EPWRRole::Firefighter:         Cloth = TEXT("MI_cloth_orange"); HatMesh = TEXT("hardhat_orange"); break;
	case EPWRRole::Chemist:             Cloth = TEXT("MI_cloth_white"); bWearHat = false; break;
	case EPWRRole::Visitor:             Cloth = TEXT("MI_cloth_denim"); bWearHat = false; break;
	}

	USkeletalMeshComponent* M = GetMesh();
	UMaterialInterface* Skin = LoadMI(Skins[FMath::Clamp(SkinTone, 0, 3)]);
	UMaterialInterface* Uni = LoadMI(Cloth);
	if (M)
	{
		const int32 N = M->GetNumMaterials();
		for (int32 i = 0; i < N; ++i)
		{
			M->SetMaterial(i, (i == 0 && Skin) ? Skin : (Uni ? Uni : Skin));
		}
		if (N >= 2 && Skin && Uni)
		{
			M->SetMaterial(0, Skin);
			for (int32 i = 1; i < N; ++i) M->SetMaterial(i, Uni);
		}
	}

	if (bWearHat)
	{
		if (UStaticMesh* HM = LoadMesh(HatMesh))
		{
			Hat->SetStaticMesh(HM);
			Hat->SetRelativeLocation(FVector(-8.f, 0.f, 168.f));
			Hat->SetRelativeRotation(FRotator(0, 90.f, 0));
			Hat->SetRelativeScale3D(FVector(1.2f));
			Hat->SetVisibility(true);
		}
	}
	else
	{
		Hat->SetVisibility(false);
	}

	const TCHAR* HairName = (HairStyle == 1) ? TEXT("hair_buzz_black")
		: (HairStyle == 2) ? TEXT("hair_long_brown")
		: (HairStyle == 3) ? TEXT("hair_pony_black")
		: HairByTone[FMath::Clamp(SkinTone, 0, 3)];
	if (UStaticMesh* Hs = LoadMesh(HairName))
	{
		Hair->SetStaticMesh(Hs);
		Hair->SetRelativeLocation(FVector(-4.f, 0.f, 162.f));
		Hair->SetRelativeRotation(FRotator(0, 90.f, 0));
		Hair->SetRelativeScale3D(FVector(bWearHat ? 1.0f : 1.1f));
		Hair->SetVisibility(true);
	}
}

void APWRNPC::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->MaxWalkSpeed = PaceSpeed;
	LastPos = GetActorLocation();
	LineSalt = GetTypeHash(PersonName);
	if (Stops.Num() > 0)
	{
		StopIdx = 0;
		bDwelling = false;
	}
	UpdateTag();
}

FString APWRNPC::GetRoleTitle() const
{
	switch (JobRole)
	{
	case EPWRRole::ControlRoomOperator: return TEXT("Reactor Operator");
	case EPWRRole::ShiftSupervisor:     return TEXT("Shift Supervisor");
	case EPWRRole::FieldOperator:       return TEXT("Auxiliary Operator");
	case EPWRRole::SecurityOfficer:     return TEXT("Security Officer");
	case EPWRRole::Maintenance:         return TEXT("Maintenance Tech");
	case EPWRRole::Engineer:            return TEXT("System Engineer");
	case EPWRRole::HealthPhysicist:     return TEXT("Radiation Protection");
	case EPWRRole::Firefighter:         return TEXT("Fire Brigade");
	case EPWRRole::Chemist:             return TEXT("Chemistry Tech");
	case EPWRRole::Visitor:             return TEXT("Driver / Visitor");
	}
	return TEXT("Staff");
}

FString APWRNPC::GetActivity() const
{
	switch (State)
	{
	case EPWRNPCState::Talking:      return TEXT("Talking");
	case EPWRNPCState::Annoyed:      return TEXT("Agitated");
	case EPWRNPCState::Hostile:      return (JobRole == EPWRRole::SecurityOfficer) ? TEXT("PURSUING SUSPECT") : TEXT("FIGHTING");
	case EPWRNPCState::Fleeing:      return TEXT("PANICKING!");
	case EPWRNPCState::Dodging:      return TEXT("Dodging traffic!");
	case EPWRNPCState::Gawking:      return TEXT("Watching wreck");
	case EPWRNPCState::SeatedDriver: return TEXT("Driving");
	default: break;
	}
	if (Stops.IsValidIndex(StopIdx))
	{
		return bDwelling ? Stops[StopIdx].Activity : FString::Printf(TEXT("Heading to: %s"), *Stops[StopIdx].Activity);
	}
	return TEXT("On shift");
}

static const TArray<FString>& LinesFor(EPWRRole R)
{
	static TArray<FString> RO = {
		TEXT("Boards are quiet. Unit 2 is holding 100% power."),
		TEXT("Don't lean on that panel — it's live."),
		TEXT("Shift's been smooth so far. Knock on wood."),
		TEXT("Need something from the SRO, or just touring?"),
		TEXT("Keep your hands off the rod switches. Seriously."),
	};
	static TArray<FString> SRO = {
		TEXT("Make it quick — shift turnover is in twenty."),
		TEXT("If you're not on the access list, stay with your escort."),
		TEXT("Everything's in the green. Don't make me regret saying that."),
		TEXT("Keep your head on a swivel out here."),
	};
	static TArray<FString> Aux = {
		TEXT("Just logging pump readings — watch the hose."),
		TEXT("Careful, oil slick over by the strainer."),
		TEXT("Aux building's a maze the first dozen times."),
		TEXT("Heard that main feed pump bearing's running warm again."),
		TEXT("Radio's quiet today. Always makes me nervous."),
		TEXT("You see how crazy people drive on the access road?"),
	};
	static TArray<FString> Sec = {
		TEXT("Badge. Keep it visible at all times."),
		TEXT("Stay on the marked paths and out of restricted zones."),
		TEXT("No trouble on my shift. Understand?"),
		TEXT("Gate traffic's been wild today. Keep your speed down."),
	};
	static TArray<FString> Maint = {
		TEXT("Work order's open. Tagout's hung — don't touch it."),
		TEXT("Seen a 3/4 wrench? Mine grew legs again."),
		TEXT("Break's in ten. Cafeteria coffee tastes like motor oil though."),
		TEXT("Careful — 480-volt bus behind that cabinet."),
	};
	static TArray<FString> Eng = {
		TEXT("You see the feed-pump vibration trend? Weird since Tuesday."),
		TEXT("Just walking down a calc package. Exciting stuff."),
		TEXT("Nice weather out by the Pacific today, huh?"),
	};
	static TArray<FString> HP = {
		TEXT("Frisk out when you leave the RCA. No exceptions."),
		TEXT("Stay behind the yellow rope. Dose rate's elevated."),
		TEXT("Got your dosimeter clipped on? Good."),
	};
	static TArray<FString> Fire = {
		TEXT("Fire watch. Hope nobody totals a car out on the road."),
		TEXT("Hydrant's tagged — use the next one down."),
		TEXT("You smell smoke, pull the box and get clear."),
	};
	static TArray<FString> Chem = {
		TEXT("Pulling a secondary sample. Don't bump the cart."),
		TEXT("Lab's right around the corner if you need results."),
	};
	static TArray<FString> Vis = {
		TEXT("Man… pictures really don't do these domes justice."),
		TEXT("Just passing through — traffic out here is nuts."),
		TEXT("Hey there! Crazy big facility you guys got."),
	};
	switch (R)
	{
	case EPWRRole::ControlRoomOperator: return RO;
	case EPWRRole::ShiftSupervisor:     return SRO;
	case EPWRRole::FieldOperator:       return Aux;
	case EPWRRole::SecurityOfficer:     return Sec;
	case EPWRRole::Maintenance:         return Maint;
	case EPWRRole::Engineer:            return Eng;
	case EPWRRole::HealthPhysicist:     return HP;
	case EPWRRole::Firefighter:         return Fire;
	case EPWRRole::Chemist:             return Chem;
	default:                            return Vis;
	}
}

FString APWRNPC::GetSpeech() const
{
	const TArray<FString>& L = LinesFor(JobRole);
	const FString& Line = L[(LineSalt++) % L.Num()];
	return FString::Printf(TEXT("%s: \"%s\""), *PersonName, *Line);
}

void APWRNPC::SayLine(const FString& Text, const FColor& Col, float Dur)
{
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, Dur, Col, FString::Printf(TEXT("%s: \"%s\""), *PersonName, *Text));
	}
}

FString APWRNPC::TalkToPlayer(AActor* Player)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return FString();
	if (State == EPWRNPCState::Hostile)
	{
		return FString::Printf(TEXT("%s: \"Too late to talk now, pal!\""), *PersonName);
	}
	if (State == EPWRNPCState::Fleeing)
	{
		return FString::Printf(TEXT("%s: \"GET AWAY FROM ME!!\""), *PersonName);
	}
	State = EPWRNPCState::Talking;
	StateTimer = 5.5f;
	FocusTarget = Player;
	GetCharacterMovement()->StopMovementImmediately();
	++GreetCount;
	UpdateTag();

	if (GSecurityAlert > 0 && JobRole == EPWRRole::SecurityOfficer)
	{
		State = EPWRNPCState::Hostile;
		StateTimer = 25.f;
		UpdateTag();
		return FString::Printf(TEXT("%s: \"HOLD IT! You match the dispatch description — HANDS UP!\""), *PersonName);
	}
	if (Annoyance > 0)
	{
		Annoyance = FMath::Max(0, Annoyance - 1);
		return FString::Printf(TEXT("%s: \"Alright, alright… just watch the attitude next time.\""), *PersonName);
	}
	if (GreetCount >= 3)
	{
		static const TCHAR* FollowUps[] = {
			TEXT("You still hanging around? I got work to do."),
			TEXT("Look, nice chatting, but my supervisor's watching."),
			TEXT("Don't you have somewhere to be?"),
		};
		return FString::Printf(TEXT("%s: \"%s\""), *PersonName, FollowUps[(GreetCount) % 3]);
	}
	return GetSpeech();
}

FString APWRNPC::AntagonizeByPlayer(AActor* Player)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return FString();
	FocusTarget = Player;
	++Annoyance;
	GetCharacterMovement()->StopMovementImmediately();

	if (Annoyance == 1)
	{
		State = EPWRNPCState::Annoyed;
		StateTimer = 6.5f;
		UpdateTag();
		static const TCHAR* Warn[] = {
			TEXT("Excuse me?! What's your problem, pal?"),
			TEXT("Hey — back off before I call Security."),
			TEXT("Whoa, easy! Don't talk to me like that."),
			TEXT("You looking for trouble on a nuclear site? Keep walking."),
		};
		return FString::Printf(TEXT("%s: \"%s\""), *PersonName, Warn[FMath::RandHelper(4)]);
	}

	// Escalation! Brave/Security fight back; timid civilians panic and run!
	if (bBrave || JobRole == EPWRRole::SecurityOfficer)
	{
		State = EPWRNPCState::Hostile;
		StateTimer = 22.f;
		UpdateTag();
		if (JobRole == EPWRRole::SecurityOfficer)
		{
			AddSecurityAlert(1);
			return FString::Printf(TEXT("%s: \"Dispatch, belligerent individual at my 20 — engaging!\""), *PersonName);
		}
		static const TCHAR* FightLines[] = {
			TEXT("Alright, that's IT! Come here!"),
			TEXT("You asked for it, buddy!"),
			TEXT("I'm gonna knock your teeth out!"),
		};
		return FString::Printf(TEXT("%s: \"%s\""), *PersonName, FightLines[FMath::RandHelper(3)]);
	}
	else
	{
		State = EPWRNPCState::Fleeing;
		StateTimer = 14.f;
		DangerOrigin = Player ? Player->GetActorLocation() : GetActorLocation();
		UpdateTag();
		static const TCHAR* Scared[] = {
			TEXT("Whoa—crazy guy! Leave me alone!!"),
			TEXT("SECURITY!! This guy's losing his mind!"),
			TEXT("Nope, I'm out of here!"),
		};
		return FString::Printf(TEXT("%s: \"%s\""), *PersonName, Scared[FMath::RandHelper(3)]);
	}
}

void APWRNPC::ReceiveMeleeHit(AActor* Attacker, const FVector& Impulse, float Damage)
{
	if (State == EPWRNPCState::SeatedDriver) return;
	Health = FMath::Max(0.f, Health - Damage);
	const bool bPlayerAttacker = IsPlayerCrimeSource(Attacker);
	if (bPlayerAttacker) PendingGrudge = Attacker; // only the player earns a grudge; an AI car bump is an accident

	if (Health <= 35.f || Impulse.Size() > 380.f)
	{
		PWRRagdoll(Impulse, (Health <= 0.f) ? 8.f : 4.2f);
		SayLine(Health <= 0.f ? TEXT("Ugh…!") : TEXT("AAAH!!"), FColor(255, 110, 90), 3.f);
	}
	else
	{
		// Stagger back + escalate immediately!
		LaunchCharacter(Impulse * 0.65f + FVector(0, 0, 110.f), true, false);
		if (!bPlayerAttacker)
		{
			// Hit by an ordinary AI/traffic car: a startled stagger, no fight and no grudge against the player.
		}
		else if (bBrave || JobRole == EPWRRole::SecurityOfficer)
		{
			State = EPWRNPCState::Hostile;
			StateTimer = 24.f;
			FocusTarget = Attacker;
			SayLine(TEXT("YOU JUST HIT ME?! YOU'RE DEAD!"), FColor(255, 95, 70), 3.5f);
		}
		else
		{
			State = EPWRNPCState::Fleeing;
			StateTimer = 16.f;
			DangerOrigin = Attacker ? Attacker->GetActorLocation() : GetActorLocation();
			SayLine(TEXT("OW!! SOMEBODY HELP!!"), FColor(255, 180, 90), 3.5f);
		}
		UpdateTag();
	}

	BroadcastWorldEvent(GetWorld(), GetActorLocation(), 2400.f, 2, Attacker);
}

void APWRNPC::SetSeatedInVehicle(APWRVehicle* Car)
{
	if (!Car) return;
	SeatedVehicle = Car;
	State = EPWRNPCState::SeatedDriver;
	bRagdoll = false;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetAllBodiesSimulatePhysics(false);
	}
	if (Tag) Tag->SetVisibility(false);
	// Attach cleanly inside the left-hand driver seat behind the steering wheel!
	AttachToComponent(Car->Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeLocation(Car->GetDriverSeatLocalPos());
	SetActorRelativeRotation(FRotator(0.f, 0.f, 0.f));
	APWRVehicle::SetCharacterSeatedVisuals(this, true); // squash to seated height: no heads through the roof
}

void APWRNPC::BeginHijackPullOut()
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	APWRVehicle::SetCharacterSeatedVisuals(this, false);
	SeatedVehicle.Reset();
	if (Tag) Tag->SetVisibility(true);
	State = EPWRNPCState::Annoyed;
	static const TCHAR* Yells[] = {
		TEXT("HEY!! WHAT THE HELL?! GET OFF ME!!"),
		TEXT("WHOA—MY CAR!! LET GO!!"),
		TEXT("STOP!! HELP—CARJACKER!!"),
		TEXT("ARE YOU INSANE?! GET OUT OF MY CAR!!"),
	};
	SayLine(Yells[FMath::RandHelper(4)], FColor(255, 95, 70), 4.5f);
}

void APWRNPC::FinishHijackThrow(const FVector& Impulse, AActor* Hijacker)
{
	PendingGrudge = Hijacker;
	PWRRagdoll(Impulse, 3.6f);
	BroadcastWorldEvent(GetWorld(), GetActorLocation(), 3200.f, 2, Hijacker);
}

void APWRNPC::OnWorldEvent(const FVector& Origin, int32 EventType, AActor* SourceActor)
{
	if (bRagdoll || State == EPWRNPCState::SeatedDriver) return;
	const float Dist = FVector::Dist(GetActorLocation(), Origin);

	if (EventType == 1) // Fire / Explosion
	{
		State = EPWRNPCState::Fleeing;
		StateTimer = 16.f;
		DangerOrigin = Origin;
		if (BarkCooldown <= 0.f && Dist < 2400.f)
		{
			BarkCooldown = 6.f;
			static const TCHAR* Boom[] = {
				TEXT("HOLY SHIT!! RUN!!"),
				TEXT("IT'S GONNA BLOW!! GET BACK!!"),
				TEXT("FIRE!! EVACUATE THE ROAD!!"),
			};
			SayLine(Boom[FMath::RandHelper(3)], FColor(255, 130, 50), 3.8f);
		}
		UpdateTag();
		return;
	}

	if (EventType == 0) // Car Crash
	{
		if (Dist < 750.f)
		{
			State = EPWRNPCState::Fleeing;
			StateTimer = 8.f;
			DangerOrigin = Origin;
			if (BarkCooldown <= 0.f)
			{
				BarkCooldown = 5.f;
				SayLine(TEXT("WHOA!! WATCH OUT!!"), FColor(255, 200, 90), 3.f);
			}
		}
		else if (State == EPWRNPCState::Routine || State == EPWRNPCState::Talking)
		{
			State = EPWRNPCState::Gawking;
			StateTimer = 9.f;
			DangerOrigin = Origin;
			if (BarkCooldown <= 0.f && Dist < 1800.f)
			{
				BarkCooldown = 7.f;
				static const TCHAR* Gawk[] = {
					TEXT("Holy crap! Did you see that crash?!"),
					TEXT("Somebody call medical — that looked brutal!"),
					TEXT("Whoa… that car is completely mangled!"),
				};
				SayLine(Gawk[FMath::RandHelper(3)], FColor(240, 230, 180), 3.6f);
			}
		}
		UpdateTag();
		return;
	}

	if (EventType == 2) // Crime: hijack, assault, hit-and-run (player-caused only; AI collisions are just accidents)
	{
		const bool bPlayerCrime = IsPlayerCrimeSource(SourceActor);
		if (!bPlayerCrime)
		{
			if (Dist < 1200.f && (State == EPWRNPCState::Routine || State == EPWRNPCState::Talking))
			{
				State = EPWRNPCState::Gawking;
				StateTimer = 6.f;
				DangerOrigin = Origin;
			}
			UpdateTag();
			return;
		}
		if (JobRole == EPWRRole::SecurityOfficer)
		{
			State = EPWRNPCState::Hostile;
			StateTimer = 28.f;
			FocusTarget = SourceActor;
			if (BarkCooldown <= 0.f)
			{
				BarkCooldown = 6.f;
				SayLine(TEXT("SECURITY! STOP RIGHT THERE!!"), FColor(255, 80, 60), 4.f);
			}
		}
		else if (Dist < 1800.f && State != EPWRNPCState::Hostile)
		{
			State = EPWRNPCState::Fleeing;
			StateTimer = 14.f;
			DangerOrigin = Origin;
			if (BarkCooldown <= 0.f && Dist < 1200.f)
			{
				BarkCooldown = 6.f;
				static const TCHAR* Witness[] = {
					TEXT("OH MY GOD!! CALL SECURITY!!"),
					TEXT("HE'S CRAZY!! RUN!!"),
					TEXT("WHAT IS WRONG WITH THIS GUY?!"),
				};
				SayLine(Witness[FMath::RandHelper(3)], FColor(255, 190, 100), 3.5f);
			}
		}
		UpdateTag();
		return;
	}

	if (EventType == 3 && Dist < 1200.f) // Loud car horn
	{
		State = EPWRNPCState::Dodging;
		StateTimer = 1.6f;
		DodgeDir = (GetActorLocation() - Origin).GetSafeNormal2D();
		if (BarkCooldown <= 0.f && Dist < 700.f)
		{
			BarkCooldown = 4.5f;
			static const TCHAR* Horn[] = {
				TEXT("Hey! Easy on the horn, pal!"),
				TEXT("Watch where you're driving!!"),
				TEXT("I'm walking here!!"),
			};
			SayLine(Horn[FMath::RandHelper(3)], FColor(255, 225, 130), 3.f);
		}
		UpdateTag();
	}
}

void APWRNPC::BroadcastWorldEvent(UWorld* World, const FVector& Origin, float Radius, int32 EventType, AActor* SourceActor)
{
	if (!World) return;
	if (EventType == 2 && IsPlayerCrimeSource(SourceActor))
	{
		AddSecurityAlert(1);
	}
	for (TActorIterator<APWRNPC> It(World); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), Origin) <= Radius)
		{
			It->OnWorldEvent(Origin, EventType, SourceActor);
		}
	}
}

void APWRNPC::UpdateTag()
{
	if (!Tag) return;
	FColor Col(235, 240, 255);
	if (State == EPWRNPCState::Hostile) Col = FColor(255, 85, 75);
	else if (State == EPWRNPCState::Fleeing) Col = FColor(255, 200, 80);
	else if (State == EPWRNPCState::Annoyed) Col = FColor(255, 160, 75);
	Tag->SetTextRenderColor(Col);
	Tag->SetText(FText::FromString(FString::Printf(TEXT("%s\n%s\n%s"), *PersonName, *GetRoleTitle(), *GetActivity())));
}

void APWRNPC::PWRRagdoll(FVector Impulse, float DurationSec)
{
	if (bRagdoll)
	{
		if (USkeletalMeshComponent* M = GetMesh())
		{
			M->AddImpulse(Impulse * 0.6f, NAME_None, true);
		}
		RagdollLeft = FMath::Max(RagdollLeft, DurationSec * 0.6f);
		return;
	}
	bRagdoll = true;
	RagdollLeft = DurationSec;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (USkeletalMeshComponent* M = GetMesh())
	{
		M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		M->SetAllBodiesSimulatePhysics(true);
		M->SetAllBodiesPhysicsBlendWeight(1.f);
		M->AddImpulse(Impulse, NAME_None, true);
	}
}

static void RecoverNPCRagdoll(ACharacter* C)
{
	if (!C) return;
	USkeletalMeshComponent* M = C->GetMesh();
	FVector Loc = C->GetActorLocation();
	if (M)
	{
		Loc = M->GetComponentLocation() + FVector(0, 0, 96.f);
		M->SetAllBodiesSimulatePhysics(false);
		M->SetAllBodiesPhysicsBlendWeight(0.f);
		M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		M->AttachToComponent(C->GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		M->SetRelativeLocation(FVector(0, 0, -96.f));
		M->SetRelativeRotation(FRotator(0, -90.f, 0));
	}
	// Trace down to clean ground so recovered NPC never spawns floating or sunk
	FHitResult GH;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRNPCRecover), false, C);
	if (C->GetWorld()->LineTraceSingleByChannel(GH, Loc + FVector(0, 0, 80.f), Loc - FVector(0, 0, 300.f), ECC_WorldStatic, Q))
	{
		Loc.Z = GH.ImpactPoint.Z + 94.f;
	}
	C->SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
	C->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}

void APWRNPC::FaceActor(AActor* Target, float Dt, float Rate)
{
	if (!Target) return;
	FVector To = Target->GetActorLocation() - GetActorLocation();
	To.Z = 0.f;
	if (To.SizeSquared() > 4.f)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, Rate));
	}
}

bool APWRNPC::CheckOncomingTraffic(FVector& OutDodgeDir) const
{
	UWorld* W = GetWorld();
	if (!W) return false;
	const FVector MyLoc = GetActorLocation();
	for (TActorIterator<APWRVehicle> It(W); It; ++It)
	{
		const float Spd = It->SpeedCms();
		if (Spd < 350.f) continue;
		const FVector ToMe = MyLoc - It->GetActorLocation();
		const float Dist = ToMe.Size2D();
		if (Dist > 1500.f || Dist < 80.f) continue;
		const FVector VDir = It->GetVelocityVec().GetSafeNormal2D();
		const float Along = FVector::DotProduct(ToMe, VDir);
		if (Along < 0.f || Along > 1400.f) continue;
		const FVector Lat = ToMe - VDir * Along;
		if (Lat.Size2D() < 230.f)
		{
			// Dive perpendicular away from the vehicle's centerline!
			FVector Side = FVector(-VDir.Y, VDir.X, 0.f);
			if (FVector::DotProduct(Side, Lat) < 0.f) Side = -Side;
			OutDodgeDir = Side.GetSafeNormal();
			return true;
		}
	}
	return false;
}

FVector APWRNPC::AvoidSteer(const FVector& DesiredDir) const
{
	UWorld* W = GetWorld();
	if (!W || DesiredDir.IsNearlyZero()) return DesiredDir;
	const FVector Start = GetActorLocation() + FVector(0, 0, 15.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(PWRNPCAvoid), false, this);
	FHitResult Hit;
	const float Probe = 135.f;
	if (!W->SweepSingleByChannel(Hit, Start, Start + DesiredDir * Probe, FQuat::Identity,
		ECC_WorldStatic, FCollisionShape::MakeSphere(30.f), Q))
	{
		return DesiredDir;
	}
	const float Angles[] = {35.f, -35.f, 70.f, -70.f, 110.f, -110.f};
	for (float Deg : Angles)
	{
		const FVector Cand = DesiredDir.RotateAngleAxis(Deg, FVector::UpVector);
		if (!W->SweepSingleByChannel(Hit, Start, Start + Cand * Probe, FQuat::Identity,
			ECC_WorldStatic, FCollisionShape::MakeSphere(30.f), Q))
		{
			return Cand;
		}
	}
	return DesiredDir.RotateAngleAxis(150.f, FVector::UpVector);
}

void APWRNPC::Tick(float Dt)
{
	Super::Tick(Dt);

	if (State == EPWRNPCState::SeatedDriver)
	{
		return; // Driven by vehicle attachment
	}

	BarkCooldown = FMath::Max(0.f, BarkCooldown - Dt);
	AttackCooldown = FMath::Max(0.f, AttackCooldown - Dt);

	// Billboard overhead tag toward player camera (only show when close so world looks clean)
	if (APlayerCameraManager* CM = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const float CamDist = FVector::Dist(CM->GetCameraLocation(), GetActorLocation());
		Tag->SetVisibility(CamDist < 1600.f);
		if (CamDist < 1600.f)
		{
			FVector ToCam = CM->GetCameraLocation() - Tag->GetComponentLocation();
			ToCam.Z = 0.f;
			if (!ToCam.IsNearlyZero()) Tag->SetWorldRotation(ToCam.Rotation());
		}
	}

	if (bRagdoll)
	{
		RagdollLeft -= Dt;
		if (RagdollLeft <= 0.f)
		{
			bRagdoll = false;
			Health = FMath::Max(Health, 60.f);
			RecoverNPCRagdoll(this);
			if (AActor* Grudge = PendingGrudge.Get())
			{
				PendingGrudge.Reset();
				FocusTarget = Grudge;
				if (bBrave || JobRole == EPWRRole::SecurityOfficer)
				{
					State = EPWRNPCState::Hostile;
					StateTimer = 26.f;
					SayLine(TEXT("YOU'RE NOT GETTING AWAY WITH THAT!!"), FColor(255, 85, 65), 4.f);
				}
				else
				{
					State = EPWRNPCState::Fleeing;
					StateTimer = 14.f;
					DangerOrigin = Grudge->GetActorLocation();
					SayLine(TEXT("OH GOD — STAY AWAY FROM ME!!"), FColor(255, 190, 90), 3.8f);
				}
				UpdateTag();
			}
		}
		return;
	}

	// Global security alert tick (run once via first security officer or player check)
	if (JobRole == EPWRRole::SecurityOfficer && GSecurityAlert > 0)
	{
		APawn* PP = UGameplayStatics::GetPlayerPawn(this, 0);
		const bool bClose = PP && FVector::Dist(PP->GetActorLocation(), GetActorLocation()) < 3800.f;
		if (bClose && State != EPWRNPCState::Hostile)
		{
			State = EPWRNPCState::Hostile;
			StateTimer = 25.f;
			FocusTarget = PP;
			UpdateTag();
		}
		TickGlobalAlert(Dt * 0.15f, bClose);
	}

	// Active oncoming vehicle dodge scan (5 Hz)
	TrafficScanAccum += Dt;
	if (TrafficScanAccum >= 0.18f && State != EPWRNPCState::Dodging)
	{
		TrafficScanAccum = 0.f;
		FVector DDir;
		if (CheckOncomingTraffic(DDir))
		{
			State = EPWRNPCState::Dodging;
			StateTimer = 1.2f;
			DodgeDir = DDir;
			if (BarkCooldown <= 0.f)
			{
				BarkCooldown = 3.5f;
				SayLine(TEXT("WHOA!! WATCH IT!!"), FColor(255, 220, 90), 2.5f);
			}
			UpdateTag();
		}
	}

	UCharacterMovementComponent* Mv = GetCharacterMovement();

	// ---- DODGING ONCOMING CARS
	if (State == EPWRNPCState::Dodging)
	{
		Mv->MaxWalkSpeed = 520.f;
		AddMovementInput(AvoidSteer(DodgeDir), 1.f);
		StateTimer -= Dt;
		if (StateTimer <= 0.f)
		{
			State = EPWRNPCState::Routine;
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
		}
		return;
	}

	// ---- FLEEING / PANICKING
	if (State == EPWRNPCState::Fleeing)
	{
		Mv->MaxWalkSpeed = 475.f;
		const FVector Away = (GetActorLocation() - DangerOrigin).GetSafeNormal2D();
		AddMovementInput(AvoidSteer(Away.IsNearlyZero() ? GetActorForwardVector() : Away), 1.f);
		StateTimer -= Dt;
		if (StateTimer <= 0.f || FVector::Dist2D(GetActorLocation(), DangerOrigin) > 3600.f)
		{
			State = EPWRNPCState::Routine;
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
		}
		return;
	}

	// ---- HOSTILE / CHASING / FIGHTING / PULLING PLAYER OUT OF STOPPED CAR!
	if (State == EPWRNPCState::Hostile)
	{
		APawn* CurrentPlayer = UGameplayStatics::GetPlayerPawn(this, 0);
		AActor* Target = CurrentPlayer ? Cast<AActor>(CurrentPlayer) : FocusTarget.Get();
		StateTimer -= Dt;
		if (!Target || StateTimer <= 0.f || FVector::Dist2D(GetActorLocation(), Target->GetActorLocation()) > 5200.f)
		{
			State = EPWRNPCState::Routine;
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
			return;
		}
		Mv->MaxWalkSpeed = (JobRole == EPWRRole::SecurityOfficer) ? 460.f : 420.f;
		const FVector To = Target->GetActorLocation() - GetActorLocation();
		const float Dist = To.Size2D();
		FaceActor(Target, Dt, 12.f);

		if (APWRVehicle* PlayerCar = Cast<APWRVehicle>(Target))
		{
			// Run toward driver-side door of the player's car!
			const FVector DoorPos = PlayerCar->GetActorLocation() - PlayerCar->GetActorRightVector() * 145.f;
			const FVector ToDoor = DoorPos - GetActorLocation();
			if (ToDoor.Size2D() > 120.f)
			{
				AddMovementInput(AvoidSteer(ToDoor.GetSafeNormal2D()), 1.f);
			}
			else if (PlayerCar->SpeedCms() < 320.f && AttackCooldown <= 0.f)
			{
				AttackCooldown = 2.8f;
				SayLine(TEXT("GET OUT OF THAT CAR RIGHT NOW!!"), FColor(255, 80, 60), 3.5f);
				PlayerCar->YankDriverOutByNPC(this);
			}
		}
		else
		{
			if (Dist > 125.f)
			{
				AddMovementInput(AvoidSteer(To.GetSafeNormal2D()), 1.f);
			}
			else if (AttackCooldown <= 0.f)
			{
				// Throw melee punch at player!
				AttackCooldown = 1.25f;
				LaunchCharacter(To.GetSafeNormal2D() * 180.f, false, false);
				if (APWRCharacter* PC = Cast<APWRCharacter>(Target))
				{
					PC->ReceiveNPCMeleeHit(this, To.GetSafeNormal2D() * 290.f + FVector(0, 0, 120.f));
				}
			}
		}
		return;
	}

	// ---- GAWKING AT CRASH / FIRE
	if (State == EPWRNPCState::Gawking)
	{
		FVector To = DangerOrigin - GetActorLocation();
		To.Z = 0.f;
		if (To.SizeSquared() > 10.f)
		{
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, 6.f));
		}
		StateTimer -= Dt;
		if (StateTimer <= 0.f)
		{
			State = EPWRNPCState::Routine;
			UpdateTag();
		}
		return;
	}

	// ---- TALKING / ANNOYED
	if (State == EPWRNPCState::Talking || State == EPWRNPCState::Annoyed)
	{
		FaceActor(FocusTarget.Get(), Dt, 8.f);
		StateTimer -= Dt;
		if (StateTimer <= 0.f || !FocusTarget.IsValid() || FVector::Dist2D(FocusTarget->GetActorLocation(), GetActorLocation()) > 650.f)
		{
			State = EPWRNPCState::Routine;
			FocusTarget.Reset();
			Mv->MaxWalkSpeed = PaceSpeed;
			UpdateTag();
		}
		return;
	}

	// ---- ROUTINE PATROL / WORK
	Mv->MaxWalkSpeed = PaceSpeed;
	if (Stops.Num() == 0) return;

	const FPWRStop& S = Stops[StopIdx];
	if (bDwelling)
	{
		DwellLeft -= Dt;
		if (S.FaceYaw > -500.f)
		{
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, S.FaceYaw, 0.f), Dt, 4.f));
		}
		if (DwellLeft <= 0.f)
		{
			bDwelling = false;
			if (bPingPong)
			{
				StopIdx += Dir;
				if (StopIdx >= Stops.Num()) { StopIdx = FMath::Max(0, Stops.Num() - 2); Dir = -1; }
				else if (StopIdx < 0) { StopIdx = FMath::Min(1, Stops.Num() - 1); Dir = 1; }
			}
			else
			{
				StopIdx = (StopIdx + 1) % Stops.Num();
			}
			StuckT = 0.f;
			UpdateTag();
		}
		return;
	}

	const FVector Cur = GetActorLocation();
	FVector To = S.Location - Cur;
	To.Z = 0.f;
	const float Dist = To.Size();
	if (Dist < 95.f)
	{
		bDwelling = true;
		DwellLeft = S.Dwell;
		Mv->StopMovementImmediately();
		UpdateTag();
		return;
	}
	AddMovementInput(AvoidSteer(To / Dist), 1.f);

	if (FVector::Dist2D(Cur, LastPos) < 12.f * Dt)
	{
		StuckT += Dt;
		if (StuckT > 4.5f)
		{
			StopIdx = (StopIdx + 1) % Stops.Num();
			StuckT = 0.f;
			UpdateTag();
		}
	}
	else
	{
		StuckT = 0.f;
		LastPos = Cur;
	}
}
