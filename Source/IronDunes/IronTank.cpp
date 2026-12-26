#include "IronTank.h"
#include "IronArena.h"
#include "IronFx.h"
#include "IronGame.h"
#include "IronShell.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

static const FVector BodyHalf(330, 180, 75);
static constexpr float BodyLift = 170.f;

AIronTank::AIronTank()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(30.f);
	AutoPossessAI = EAutoPossessAI::Disabled;

	Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	Body->SetBoxExtent(BodyHalf);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_Pawn);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	RootComponent = Body;
}

void AIronTank::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AIronTank, Team);
	DOREPLIFETIME(AIronTank, Kind);
	DOREPLIFETIME(AIronTank, Paint);
	DOREPLIFETIME(AIronTank, TankName);
	DOREPLIFETIME(AIronTank, bDead);
	DOREPLIFETIME(AIronTank, Health);
	DOREPLIFETIME(AIronTank, Kills);
	DOREPLIFETIME(AIronTank, Deaths);
	DOREPLIFETIME_CONDITION(AIronTank, Net, COND_SkipOwner);
}

AArena* AIronTank::Arena() const
{
	const AIronGameState* GS = GetWorld()->GetGameState<AIronGameState>();
	return GS ? GS->Arena : nullptr;
}

void AIronTank::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Look();
	Engine = FSfx::StartEngine(RootComponent, 0.35f);
	Orbit = FMath::RandBool() ? 1.f : -1.f;
}

FVector AIronTank::MuzzleLocation() const
{
	return Gun ? Gun->GetComponentTransform().TransformPosition(FVector(470, 0, 0)) : GetActorLocation();
}

FVector AIronTank::GunDirection() const
{
	return Gun ? Gun->GetForwardVector() : GetActorForwardVector();
}

float AIronTank::StandHeight(const FVector& Pos, float Yaw) const
{
	const AArena* A = Arena();
	if (!A) return Pos.Z;
	const FRotator Flat(0, Yaw, 0);
	const FVector F = Flat.Vector() * 300, R = FRotationMatrix(Flat).GetScaledAxis(EAxis::Y) * 170;
	return (A->HeightAt(Pos.X + F.X, Pos.Y + F.Y) + A->HeightAt(Pos.X - F.X, Pos.Y - F.Y)
		+ A->HeightAt(Pos.X + R.X, Pos.Y + R.Y) + A->HeightAt(Pos.X - R.X, Pos.Y - R.Y)) / 4 + BodyLift;
}

bool AIronTank::Blocked(const FVector& Pos, float Yaw) const
{
	const AArena* A = Arena();
	if (A && A->BoulderDepth(Pos, Yaw) > 0) return true;
	return Overlapping(Pos, Yaw);
}

bool AIronTank::Overlapping(const FVector& Pos, float Yaw) const
{
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
	Obj.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Q(NAME_None, false, this);
	return GetWorld()->OverlapAnyTestByObjectType(FVector(Pos.X, Pos.Y, StandHeight(Pos, Yaw) - 30), FRotator(0, Yaw, 0).Quaternion(), Obj, FCollisionShape::MakeBox(FVector(330, 180, 60)), Q);
}

void AIronTank::Place(const FVector& Pos, float Yaw)
{
	const AArena* A = Arena();
	if (!A)
	{
		SetActorLocationAndRotation(Pos, FRotator(0, Yaw, 0));
		return;
	}
	const FRotator Flat(0, Yaw, 0);
	const FVector F = Flat.Vector(), Side = FRotationMatrix(Flat).GetScaledAxis(EAxis::Y);
	constexpr int32 N = 9;
	constexpr float Reach = 300.f, TrackOut = 154.f;
	// For each track find the slope of what is under it, then rest the track on the highest points.
	// The belly (middle row) only matters when a rock is taller than its clearance.
	float X[N], H[3][N], Slope[2] = { 0, 0 }, Rest[2], Belly = -BIG_NUMBER;
	float SumXX = 0;
	for (int32 i = 0; i < N; i++)
	{
		X[i] = -Reach + i * 2 * Reach / (N - 1);
		SumXX += X[i] * X[i];
		for (int32 s = 0; s < 3; s++)
		{
			const FVector P = Pos + F * X[i] + Side * ((s - 1) * TrackOut);
			H[s][i] = A->SupportAt(P.X, P.Y);
		}
	}
	for (int32 t = 0; t < 2; t++)
	{
		for (int32 i = 0; i < N; i++) Slope[t] += X[i] * H[t * 2][i] / SumXX;
		Rest[t] = -BIG_NUMBER;
		for (int32 i = 0; i < N; i++) Rest[t] = FMath::Max(Rest[t], H[t * 2][i] - Slope[t] * X[i]);
		// Uneven ground should not leave a track hovering over its average.
		float Mean = 0;
		for (int32 i = 0; i < N; i++) Mean += (H[t * 2][i] - Slope[t] * X[i]) / N;
		Rest[t] = FMath::Lerp(Mean, Rest[t], 0.8f);
	}
	float Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan((Slope[0] + Slope[1]) / 2)), -28.f, 28.f);
	float Roll = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Rest[0] - Rest[1], 2 * TrackOut)), -28.f, 28.f);
	for (int32 i = 0; i < N; i++) Belly = FMath::Max(Belly, H[1][i] - 40.f - (Slope[0] + Slope[1]) / 2 * X[i]);
	float Z = FMath::Max((Rest[0] + Rest[1]) / 2, Belly) + BodyLift;

	// Ease into the new attitude, except when the tank has just been moved to a new place.
	if (FVector::Dist2D(GetActorLocation(), Pos) < 300)
	{
		const float Dt = GetWorld()->GetDeltaSeconds();
		const FRotator Now = GetActorRotation();
		Z = FMath::FInterpTo(float(GetActorLocation().Z), Z, Dt, 10.f);
		Pitch = FMath::FInterpTo(float(Now.Pitch), Pitch, Dt, 8.f);
		Roll = FMath::FInterpTo(float(Now.Roll), Roll, Dt, 8.f);
	}
	SetActorLocationAndRotation(FVector(Pos.X, Pos.Y, Z), FRotator(Pitch, Yaw, Roll));
}

void AIronTank::Drive(float Dt)
{
	float Max = Throttle > 0 ? 1400.f : 700.f;
	if (const AArena* Ground = Arena(); Ground && GetActorLocation().Z - BodyLift - Ground->HeightAt(GetActorLocation().X, GetActorLocation().Y) > 45) Max = FMath::Min(Max, 600.f);
	const float Want = bDead ? 0 : Throttle * Max;
	CurrentSpeed = FMath::FInterpConstantTo(CurrentSpeed, Want, Dt, FMath::Abs(Want) > FMath::Abs(CurrentSpeed) ? 700.f : 1600.f);
	const float Yaw = HullYaw() + (bDead ? 0 : Steer * (Throttle < 0 ? -1 : 1) * 55.f * Dt);
	const FVector Old = GetActorLocation();
	const FVector Move = FRotator(0, Yaw, 0).Vector() * CurrentSpeed * Dt;
	auto Limit = [](FVector V) { V.X = FMath::Clamp(V.X, -ArenaHalf, ArenaHalf); V.Y = FMath::Clamp(V.Y, -ArenaHalf, ArenaHalf); return V; };
	// A move is refused if it goes into a wall or tank, or deeper into a boulder. A tank that is
	// somehow already overlapping may still back out, but never push further in.
	const AArena* A = Arena();
	const bool bInWall = Overlapping(Old, HullYaw());
	const float Depth = A ? A->BoulderDepth(Old, HullYaw()) : 0.f;
	const float Reach = FVector::Dist2D(Old, MuzzleLocation());
	const float Barrel = A ? A->BarrelDepth(Old, TurretYaw, Reach) : 0.f;
	auto Refused = [&](const FVector& P, float AtYaw)
	{
		if (A && A->BarrelDepth(P, TurretYaw, Reach) > Barrel + 0.001f) return true;
		if (A && A->BoulderDepth(P, AtYaw) > Depth + 0.001f) return true;
		return !bInWall && Overlapping(P, AtYaw);
	};
	FVector Next = Limit(Old + Move);
	float NextYaw = Yaw;
	if (Refused(Next, NextYaw))
	{
		// Slide along whichever axis is free.
		const FVector OnX = Limit(Old + FVector(Move.X, 0, 0)), OnY = Limit(Old + FVector(0, Move.Y, 0));
		if (FMath::Abs(Move.X) > 1 && !Refused(OnX, HullYaw())) { Next = OnX; NextYaw = HullYaw(); CurrentSpeed *= 0.97f; }
		else if (FMath::Abs(Move.Y) > 1 && !Refused(OnY, HullYaw())) { Next = OnY; NextYaw = HullYaw(); CurrentSpeed *= 0.97f; }
		else { Next = Old; NextYaw = Refused(Old, Yaw) ? HullYaw() : Yaw; CurrentSpeed = 0; }
	}
	Place(Next, NextYaw);

	// Turret and gun chase the aim point at a limited rate, with drop compensation.
	if (bDead || !Turret) return;
	const FVector From = Gun->GetComponentLocation();
	const FVector To = AimPoint - From;
	const float Turned = FMath::FixedTurn(TurretYaw, To.Rotation().Yaw, 55.f * Dt);
	const float Length = FVector::Dist2D(GetActorLocation(), MuzzleLocation());
	if (!A || A->BarrelDepth(GetActorLocation(), Turned, Length) <= A->BarrelDepth(GetActorLocation(), TurretYaw, Length) + 0.001f)
		TurretYaw = Turned;
	const float Flat = FMath::Max(1.f, To.Size2D());
	const float Drop = 0.5f * FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Gravity * Flat / (ShellSpeed * ShellSpeed), 0.f, 1.f)));
	const float WorldPitch = FMath::RadiansToDegrees(FMath::Atan2(To.Z, Flat)) + Drop;
	const FVector LocalDir = GetActorQuat().UnrotateVector(FRotator(WorldPitch, TurretYaw, 0).Vector());
	GunPitch = FMath::FInterpConstantTo(GunPitch, FMath::Clamp(float(LocalDir.Rotation().Pitch), -10.f, 22.f), Dt, 30.f);
}

void AIronTank::Pose(float Dt)
{
	if (!Turret) return;
	const float Local = GetActorQuat().UnrotateVector(FRotator(0, TurretYaw, 0).Vector()).Rotation().Yaw;
	Turret->SetRelativeRotation(FRotator(0, Local, 0));
	Recoil = FMath::FInterpTo(Recoil, 0.f, Dt, 6.f);
	Gun->SetRelativeLocation(FVector(160 - Recoil, 0, 42));
	Gun->SetRelativeRotation(FRotator(GunPitch, 0, 0));

	const float Moved = FVector::DotProduct(GetActorLocation() - LastPos, GetActorForwardVector());
	const float Turned = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(LastYaw, HullYaw()));
	LastPos = GetActorLocation();
	LastYaw = HullYaw();
	if (FMath::Abs(Moved) > 500) return;
	AnimateTracks(Moved, Turned);
}

void AIronTank::Think(float Dt)
{
	ThinkClock -= Dt;
	if (ThinkClock <= 0)
	{
		ThinkClock = FMath::FRandRange(0.6f, 1.2f);
		AimError = FMath::FRandRange(-1.f, 1.f);
		float Best = BIG_NUMBER;
		Target = nullptr;
		for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
		{
			if (*It == this || It->bDead || (Team && It->Team == Team)) continue;
			const float D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
			if (D < Best) { Best = D; Target = *It; }
		}
	}
	Throttle = Steer = 0;
	AIronTank* T = Target.Get();
	if (!T || T->bDead) return;

	const FVector To = T->GetActorLocation() - GetActorLocation();
	const float Dist = To.Size2D();
	const FVector Lead = T->GetActorForwardVector() * T->Speed() * (Dist / ShellSpeed);
	AimPoint = T->GetActorLocation() + Lead + FVector(-To.Y, To.X, 0).GetSafeNormal() * AimError * 250.f - FVector(0, 0, 40);

	FHitResult Hit;
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Q(NAME_None, false, this);
	const bool bSee = !GetWorld()->LineTraceSingleByObjectType(Hit, MuzzleLocation(), T->GetActorLocation(), Obj, Q);
	if (bSee && Dist < 9000 && FVector::DotProduct(GunDirection(), (AimPoint - MuzzleLocation()).GetSafeNormal()) > 0.997f) TryFire();

	float Want = To.Rotation().Yaw;
	if (bSee && Dist < 4500) Want += 85.f * Orbit;
	float Turn = FMath::FindDeltaAngleDegrees(HullYaw(), Want);
	// Feel ahead and steer around walls.
	const FVector Ahead = GetActorLocation() + GetActorForwardVector() * 600;
	if (Blocked(Ahead, HullYaw())) Turn = 90.f * Orbit;
	Steer = FMath::Clamp(Turn / 30.f, -1.f, 1.f);
	Throttle = FMath::Abs(Turn) > 100 ? 0.25f : (bSee && Dist < 2500 ? 0.4f : 0.8f);

	StuckTime = FMath::Abs(CurrentSpeed) < 80 ? StuckTime + Dt : 0;
	if (StuckTime > 1.5f) { UnstickTime = 1.5f; StuckTime = 0; Orbit = -Orbit; }
	if (UnstickTime > 0) { UnstickTime -= Dt; Throttle = -1; Steer = Orbit; }
}

void AIronTank::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	Reload = FMath::Max(0.f, Reload - Dt);
	HitMarker = FMath::Max(0.f, HitMarker - Dt);
	HurtFlash = FMath::Max(0.f, HurtFlash - Dt);
	if (!Arena()) return;

	const bool bMine = IsLocallyControlled() && !bBot;
	if (HasAuthority() && bBot)
	{
		if (!bDead) Think(Dt);
		Drive(Dt);
	}
	else if (bMine)
	{
		const bool bWasReloading = Reload > 0;
		Drive(Dt);
		if (bWasReloading && Reload <= 0) FSfx::Play(GetWorld(), ESound::Ready, GetActorLocation(), 0.5f);
	}
	else
	{
		// Someone else's tank: ease toward the last state the server sent.
		if (!bPlaced || FVector::Dist2D(GetActorLocation(), Net.Pos) > 1500)
		{
			if (!Net.Pos.IsZero()) { Place(Net.Pos, Net.Yaw); TurretYaw = Net.TurretYaw; bPlaced = true; }
		}
		else
		{
			const FVector P = FMath::VInterpTo(GetActorLocation(), Net.Pos + FRotator(0, Net.Yaw, 0).Vector() * Net.Speed * 0.05f, Dt, 12.f);
			Place(P, FMath::RInterpTo(FRotator(0, HullYaw(), 0), FRotator(0, Net.Yaw, 0), Dt, 12.f).Yaw);
		}
		TurretYaw = FMath::FixedTurn(TurretYaw, Net.TurretYaw, 90.f * Dt);
		GunPitch = FMath::FInterpTo(GunPitch, Net.GunPitch, Dt, 10.f);
		CurrentSpeed = Net.Speed;
	}

	const FTankState Now{ GetActorLocation(), HullYaw(), TurretYaw, GunPitch, CurrentSpeed };
	if (HasAuthority() && (bBot || bMine)) Net = Now;
	else if (bMine)
	{
		SendClock -= Dt;
		if (SendClock <= 0) { SendClock = 1.f / 30; ServerSetState(Now, SpawnSerial); }
	}
	Pose(Dt);

	if (Engine)
	{
		Engine->SetPitchMultiplier(0.8f + FMath::Abs(CurrentSpeed) / 1400.f * 0.8f);
		Engine->SetVolumeMultiplier(bDead ? 0.f : bMine ? 0.3f : 0.55f);
	}
	DustClock -= Dt;
	if (DustClock <= 0)
	{
		DustClock = 0.09f;
		const AArena* A = Arena();
		if (bDead) AFx::Puff(GetWorld(), GetActorLocation() + FVector(FMath::FRandRange(-100.f, 100.f), 0, 60), FLinearColor(0.05f, 0.05f, 0.05f), 280, 2.f);
		else if (FMath::Abs(CurrentSpeed) > 350 && A->Map != EMapKind::City)
		{
			const FLinearColor C = A->Map == EMapKind::Desert ? FLinearColor(0.55f, 0.42f, 0.26f) : FLinearColor(0.25f, 0.2f, 0.12f);
			const FVector Back = GetActorLocation() - GetActorForwardVector() * 380 * FMath::Sign(CurrentSpeed) - FVector(0, 0, 130);
			AFx::Puff(GetWorld(), Back + GetActorRightVector() * FMath::FRandRange(-170.f, 170.f), C, 260, 1.3f);
		}
	}
}

void AIronTank::TryFire()
{
	if (bDead || Reload > 0 || !Gun) return;
	Reload = ReloadTime();
	const FVector O = MuzzleLocation();
	// The Abrams shoots true at any speed. The T-72 style tank strays when it fires on the move.
	const float Spread = Kind == 2 ? 2.5f * FMath::Clamp(FMath::Abs(CurrentSpeed) / 1400.f, 0.f, 1.f) : 0.f;
	const FVector D = Spread > 0 ? FMath::VRandCone(GunDirection(), FMath::DegreesToRadians(Spread)) : GunDirection();
	UE_LOG(LogTemp, Display, TEXT("SHOT kind %d speed %.0f off %.2f"), Kind, CurrentSpeed,
		FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1.0, FVector::DotProduct(D, GunDirection())))));
	if (HasAuthority())
	{
		SpawnShell(GetWorld(), this, O, D, true);
		MulticastShot(O, D);
	}
	else
	{
		ServerFire(O, D);
	}
}

void AIronTank::ServerFire_Implementation(FVector Origin, FVector Dir)
{
	// Reject shots that are too soon or nowhere near the tank.
	if (bDead || Reload > 0.4f || FVector::Dist(Origin, GetActorLocation()) > 1200) return;
	Reload = ReloadTime();
	const FVector D = Dir.GetSafeNormal();
	SpawnShell(GetWorld(), this, Origin, D, true);
	MulticastShot(Origin, D);
}

void AIronTank::MulticastShot_Implementation(FVector Origin, FVector Dir)
{
	Recoil = 55;
	AFx::MuzzleFlash(GetWorld(), Origin, Dir);
	FSfx::Play(GetWorld(), ESound::Cannon, Origin);
	if (!HasAuthority()) SpawnShell(GetWorld(), this, Origin, Dir, false);
}

void AIronTank::ServerSetState_Implementation(FTankState S, uint8 Serial)
{
	if (bDead || Serial != SpawnSerial) return;
	Net = S;
}

void AIronTank::ServerName_Implementation(const FString& Name)
{
	TankName = Name.Left(16);
}

void AIronTank::ServerDamage(float Amount, AIronTank* By)
{
	if (!HasAuthority() || bDead) return;
	AIronGameState* GS = GetWorld()->GetGameState<AIronGameState>();
	if (!GS || !GS->Winner.IsEmpty()) return;
	if (By && By != this && Team && By->Team == Team) return;
	// The T-72's gun hits softer than the Abrams'.
	if (By && By->Kind == 2) Amount *= 0.7f;
	// The players' side (the Abrams) has double armour.
	if (Kind == 1) Amount *= 0.5f;
	Health -= Amount;
	ClientHurt();
	const bool bKill = Health <= 0;
	if (By && By != this) By->ClientHit(bKill);
	if (!bKill) return;
	Health = 0;
	bDead = true;
	Deaths++;
	OnRep_Look();
	MulticastDestroyed(GetActorLocation());
	if (AIronGameMode* GM = GetWorld()->GetAuthGameMode<AIronGameMode>()) GM->Killed(this, By);
}

void AIronTank::MulticastDestroyed_Implementation(FVector At)
{
	AFx::Explosion(GetWorld(), At, 1.8f);
	FSfx::Play(GetWorld(), ESound::Explosion, At);
}

void AIronTank::ClientHit_Implementation(bool bKill)
{
	HitMarker = bKill ? 1.0f : 0.35f;
	FSfx::Play(GetWorld(), ESound::Clank, GetActorLocation(), 0.8f);
}

void AIronTank::ClientHurt_Implementation()
{
	if (!bBot) HurtFlash = 0.5f;
}

void AIronTank::ServerSpawnAt(const FVector& Pos, float Yaw)
{
	Health = 100;
	bDead = false;
	Reload = 0;
	SpawnSerial++;
	CurrentSpeed = 0;
	TurretYaw = Yaw;
	GunPitch = 0;
	Place(Pos, Yaw);
	AimPoint = GetActorLocation() + FRotator(0, Yaw, 0).Vector() * 3000;
	Net = FTankState{ GetActorLocation(), Yaw, Yaw, 0, 0 };
	OnRep_Look();
	if (!bBot) ClientSpawnAt(Pos, Yaw, SpawnSerial);
}

void AIronTank::ClientSpawnAt_Implementation(FVector Pos, float Yaw, uint8 Serial)
{
	SpawnSerial = Serial;
	CurrentSpeed = 0;
	TurretYaw = Yaw;
	Place(Pos, Yaw);
	AimPoint = GetActorLocation() + FRotator(0, Yaw, 0).Vector() * 3000;
	if (AIronController* C = Cast<AIronController>(GetController())) C->LookAlong(Yaw);
}
