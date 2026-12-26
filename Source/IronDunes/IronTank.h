#pragma once

#include "IronCommon.h"
#include "GameFramework/Pawn.h"
#include "IronTank.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class UAudioComponent;
class UTextRenderComponent;
class AArena;

USTRUCT()
struct FTankState
{
	GENERATED_BODY()
	UPROPERTY() FVector Pos = FVector::ZeroVector;
	UPROPERTY() float Yaw = 0;
	UPROPERTY() float TurretYaw = 0; // world space
	UPROPERTY() float GunPitch = 0;
	UPROPERTY() float Speed = 0;
};

UCLASS()
class AIronTank : public APawn
{
	GENERATED_BODY()
public:
	AIronTank();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Input, set by the owning controller or by the bot brain.
	float Throttle = 0, Steer = 0;
	FVector AimPoint = FVector::ForwardVector * 1000;
	void TryFire();

	UPROPERTY(ReplicatedUsing = OnRep_Look) uint8 Team = 0; // 0 none, 1 red, 2 blue
	UPROPERTY(ReplicatedUsing = OnRep_Look) uint8 Paint = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Look) uint8 Kind = 0; // 1 Abrams (players' side), 2 Soviet (enemy)
	void SetKind(uint8 NewKind) { if (Kind != NewKind) { Kind = NewKind; OnRep_Look(); } }
	UPROPERTY(Replicated) FString TankName;
	UPROPERTY(ReplicatedUsing = OnRep_Look) bool bDead = false;
	UPROPERTY(Replicated) float Health = 100;
	UPROPERTY(Replicated) int32 Kills = 0;
	UPROPERTY(Replicated) int32 Deaths = 0;
	bool bBot = false;
	bool bEnemySide = false;
	float HitMarker = 0, HurtFlash = 0;

	float ReloadLeft() const { return Reload; }
	float ReloadTime() const { return Kind == 2 ? 3.5f : 2.5f; } // the T-72 loads slower
	FVector MuzzleLocation() const;
	FVector GunDirection() const;
	float Speed() const { return CurrentSpeed; }
	float HullYaw() const { return GetActorRotation().Yaw; }
	float TurretWorldYaw() const { return TurretYaw; }

	void ServerDamage(float Amount, AIronTank* By);
	void ServerSpawnAt(const FVector& Pos, float Yaw);
	bool Blocked(const FVector& Pos, float Yaw) const;
	bool Overlapping(const FVector& Pos, float Yaw) const;
	float StandHeight(const FVector& Pos, float Yaw) const;

	UFUNCTION(Server, Unreliable) void ServerSetState(FTankState State, uint8 Serial);
	UFUNCTION(Server, Reliable) void ServerFire(FVector Origin, FVector Dir);
	UFUNCTION(Server, Reliable) void ServerName(const FString& Name);
	UFUNCTION(Client, Reliable) void ClientSpawnAt(FVector Pos, float Yaw, uint8 Serial);
	UFUNCTION(Client, Reliable) void ClientHit(bool bKill);
	UFUNCTION(Client, Reliable) void ClientHurt();
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(FVector Origin, FVector Dir);
	UFUNCTION(NetMulticast, Reliable) void MulticastDestroyed(FVector At);

private:
	UFUNCTION() void OnRep_Look();
	void BuildModel();
	void PoseTracks();
	void AnimateTracks(float Moved, float TurnedRadians);
	void Drive(float Dt);
	void Think(float Dt);
	void Pose(float Dt);
	void Place(const FVector& Pos, float Yaw);
	AArena* Arena() const;

	UPROPERTY() UBoxComponent* Body = nullptr;
	UPROPERTY() USceneComponent* Hull = nullptr;
	UPROPERTY() USceneComponent* Turret = nullptr;
	UPROPERTY() USceneComponent* Gun = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* TrackSteel = nullptr;
	UPROPERTY() UInstancedStaticMeshComponent* TrackPads = nullptr;
	UPROPERTY() UProceduralMeshComponent* HullMarks = nullptr;
	UPROPERTY() UProceduralMeshComponent* TurretMarks = nullptr;
	UPROPERTY() TArray<UTextRenderComponent*> Numbers;
	UPROPERTY() UMaterialInstanceDynamic* TurretMat = nullptr;
	UPROPERTY() UMaterialInstanceDynamic* MarkMat = nullptr;
	UPROPERTY() UMaterialInstanceDynamic* PaintMat = nullptr;
	UPROPERTY() UAudioComponent* Engine = nullptr;
	UPROPERTY(Replicated) FTankState Net;

	float CurrentSpeed = 0, TurretYaw = 0, GunPitch = 0, Reload = 0, Recoil = 0, TrackPhase[2] = { 0, 0 }, DustClock = 0, SendClock = 0;
	float LastYaw = 0;
	uint8 BuiltKind = 0;
	FVector LastPos = FVector::ZeroVector;
	uint8 SpawnSerial = 0;
	bool bPlaced = false;

	// Bot brain
	float ThinkClock = 0, UnstickTime = 0, StuckTime = 0, AimError = 0, Orbit = 1;
	TWeakObjectPtr<AIronTank> Target;
};
