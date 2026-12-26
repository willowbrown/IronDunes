#pragma once

#include "IronCommon.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "IronGame.generated.h"

class AArena;
class AIronTank;

USTRUCT()
struct FFelledTree
{
	GENERATED_BODY()
	UPROPERTY() int32 Tree = 0;
	UPROPERTY() float Yaw = 0;
};

/** Keeps the menu choices and any network error across map loads. */
UCLASS()
class UIronGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
	virtual void Init() override;
	int32 MenuMap = 0, MenuMode = 0, MenuBots = 7;
	bool bJoinEnemy = false; // the side to take when joining someone else's game
	bool bRunServer = false; // the phone menu's "server with nobody playing" was chosen
	FString Address = TEXT("127.0.0.1");
	FString Message;
};

UCLASS()
class AIronGameState : public AGameStateBase
{
	GENERATED_BODY()
public:
	AIronGameState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_Setup) int32 MapId = -1;
	UPROPERTY(Replicated) int32 Seed = 1;
	UPROPERTY(Replicated) int32 ModeId = 0;
	UPROPERTY(Replicated) bool bInMenu = false;
	UPROPERTY(Replicated) int32 RedScore = 0;
	UPROPERTY(Replicated) int32 BlueScore = 0;
	UPROPERTY(Replicated) int32 TimeLeft = 600;
	UPROPERTY(Replicated) FString Winner;
	UPROPERTY(Replicated) TArray<FString> Feed;

	UPROPERTY(ReplicatedUsing = OnRep_Felled) TArray<FFelledTree> Felled;
	UFUNCTION() void OnRep_Felled();
	UPROPERTY() AArena* Arena = nullptr;
	UFUNCTION() void OnRep_Setup();
};

UCLASS()
class AIronGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AIronGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void StartPlay() override;
	virtual FString InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void Tick(float DeltaSeconds) override;
	void Killed(AIronTank* Victim, AIronTank* By);

private:
	AIronTank* NewTank(bool bBot, uint8 Team);
	void Spawn(AIronTank* Tank);
	void FillBots();
	uint8 PickTeam() const;
	void Restart();

	int32 MapId = 0, ModeId = 0, TankCount = 8, NextPaint = 0;
	bool bMenu = false, bStarted = false, bServerOnly = false;
	float Clock = 0, OverClock = 0;
	TArray<TPair<TWeakObjectPtr<AIronTank>, float>> Respawns;
};

UCLASS()
class AIronController : public APlayerController
{
	GENERATED_BODY()
public:
	AIronController();
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void OnPossess(APawn* InPawn) override;

	void LookAlong(float Yaw) { CamYaw = Yaw; CamPitch = -8; }
	bool InMenu() const;
	bool bEnemySide = false; // server: joined to play against the host

	float CamYaw = 0, CamPitch = -8;
	bool bZoom = false, bPaused = false;
	// Phones and tablets (or -touch on a PC, where the mouse stands in for a finger).
	bool bTouch = false, bKeypad = false;
	/** True on the screen of a device that is only running a server. */
	bool ServerScreen() const;
	FString ServerAddresses; // this device's addresses, for the server screen
	FVector2D Stick = FVector2D::ZeroVector; // x turns right, y is down the screen

private:
	void TickTank(AIronTank* Tank, float Dt);
	void TickTyping();
	void TickTouch();
	bool Finger(int32 Index, FVector2D& At) const;
	void Click();
	void Press(const FString& Id);
	void RunTests(float Dt);
	float TestClock = 0, ShotAt = 0;
	FString ShotPath;
	bool bSentName = false, bShot = false, bAuto = false;
	struct FFingerState { bool bDown = false; uint8 Role = 0; FVector2D Last = FVector2D::ZeroVector; };
	FFingerState Fingers[5];
	bool bTouchFire = false, bTouchZoom = false;
};
