#include "IronGame.h"
#include "IronArena.h"
#include "IronHud.h"
#include "IronTank.h"
#include "Camera/CameraTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/PlayerInput.h"
#include "Misc/ConfigCacheIni.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"

void UIronGameInstance::Init()
{
	Pad.Load();
	Super::Init();
	if (!GEngine) return;
	GEngine->OnNetworkFailure().AddWeakLambda(this, [this](UWorld*, UNetDriver*, ENetworkFailure::Type, const FString& Text)
	{
		Message = TEXT("Network problem: ") + Text;
	});
	GEngine->OnTravelFailure().AddWeakLambda(this, [this](UWorld*, ETravelFailure::Type, const FString& Text)
	{
		Message = TEXT("Could not connect: ") + Text;
	});
}

AIronGameState::AIronGameState()
{
	bReplicates = true;
}

void AIronGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AIronGameState, MapId);
	DOREPLIFETIME(AIronGameState, Seed);
	DOREPLIFETIME(AIronGameState, ModeId);
	DOREPLIFETIME(AIronGameState, bInMenu);
	DOREPLIFETIME(AIronGameState, RedScore);
	DOREPLIFETIME(AIronGameState, BlueScore);
	DOREPLIFETIME(AIronGameState, TimeLeft);
	DOREPLIFETIME(AIronGameState, Winner);
	DOREPLIFETIME(AIronGameState, Feed);
	DOREPLIFETIME(AIronGameState, Felled);
}

void AIronGameState::OnRep_Setup()
{
	if (Arena || MapId < 0) return;
	Arena = GetWorld()->SpawnActor<AArena>();
	Arena->Build(EMapKind(MapId), Seed);
	OnRep_Felled();
}

void AIronGameState::OnRep_Felled()
{
	if (!Arena) return;
	if (Felled.Num() == 0) { Arena->RaiseAllTrees(); return; }
	for (const FFelledTree& F : Felled) Arena->Fell(F.Tree, F.Yaw); // already fallen ones are skipped
}

AIronGameMode::AIronGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	GameStateClass = AIronGameState::StaticClass();
	PlayerControllerClass = AIronController::StaticClass();
	HUDClass = AIronHud::StaticClass();
	DefaultPawnClass = nullptr;
}

void AIronGameMode::InitGame(const FString& Name, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(Name, Options, ErrorMessage);
	// A test can start a match straight from the command line with -autoplay.
	const bool bAuto = FParse::Param(FCommandLine::Get(), TEXT("autoplay"));
	bMenu = !UGameplayStatics::HasOption(Options, TEXT("Play")) && !bAuto && GetNetMode() != NM_DedicatedServer;
	// -hostonly runs a server with nobody playing on it. 60 frames a second is plenty and leaves the CPU free.
	const UIronGameInstance* Instance = GetGameInstance<UIronGameInstance>();
	const bool bFromMenu = Instance && Instance->bRunServer;
	bServerOnly = !bMenu && (bFromMenu || FParse::Param(FCommandLine::Get(), TEXT("hostonly")));
	// A phone runs slower still, to spare its battery.
	if (GEngine) GEngine->SetMaxFPS(!bServerOnly ? 0 : bFromMenu ? 30 : 60);
	MapId = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Map"), 0), 0, 2);
	ModeId = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Mode"), 0), 0, 1);
	TankCount = 1 + FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Bots"), 7), 0, 15);
	FParse::Value(FCommandLine::Get(), TEXT("field="), MapId);
	FParse::Value(FCommandLine::Get(), TEXT("tankmode="), ModeId);
	if (bMenu) { TankCount = 6; ModeId = 0; }
}

void AIronGameMode::InitGameState()
{
	Super::InitGameState();
	AIronGameState* GS = GetGameState<AIronGameState>();
	GS->Seed = 7919 + MapId;
	GS->ModeId = ModeId;
	GS->bInMenu = bMenu;
	GS->MapId = MapId;
	GS->OnRep_Setup();
}

void AIronGameMode::StartPlay()
{
	Super::StartPlay();
	bStarted = true;
	FillBots();
}

uint8 AIronGameMode::PickTeam() const
{
	if (ModeId != 1) return 0;
	int32 Red = 0, Blue = 0;
	for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
	{
		if (It->Team == 1) Red++;
		if (It->Team == 2) Blue++;
	}
	return Red <= Blue ? 1 : 2;
}

AIronTank* AIronGameMode::NewTank(bool bBot, uint8 Team)
{
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AIronTank* T = GetWorld()->SpawnActor<AIronTank>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	T->bBot = bBot;
	T->Team = Team;
	T->Paint = NextPaint++;
	static const TCHAR* Names[] = { TEXT("Viper"), TEXT("Mauler"), TEXT("Sandstorm"), TEXT("Badger"), TEXT("Hammer"), TEXT("Jackal"), TEXT("Rhino"), TEXT("Cobra") };
	T->TankName = bBot ? FString::Printf(TEXT("%s (bot)"), Names[T->Paint % 8]) : FString::Printf(TEXT("Player %d"), T->Paint + 1);
	return T;
}

void AIronGameMode::Spawn(AIronTank* Tank)
{
	// Try points on a ring and take the one farthest from any enemy. Teams start on opposite sides.
	FVector Best(13500, 0, 0);
	float BestScore = -1;
	for (int32 i = 0; i < 24; i++)
	{
		float A = 2 * PI * i / 24 + 0.05f;
		if (Tank->Team) A = (Tank->Team == 1 ? PI : 0.f) + (i - 12) * 0.075f;
		const float Radius = 13500.f - (i % 2) * 500.f;
		const FVector P(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius, 170);
		const AArena* Ar = GetGameState<AIronGameState>()->Arena;
		if (Tank->Blocked(P + FVector(0, 0, Ar ? Ar->HeightAt(P.X, P.Y) : 0), (-P).Rotation().Yaw)) continue;
		float Near = 40000;
		for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
		{
			if (*It == Tank || It->bDead) continue;
			const bool bFriend = Tank->Team && It->Team == Tank->Team;
			const float D = FVector::Dist2D(It->GetActorLocation(), P);
			if (!bFriend || D < 900) Near = FMath::Min(Near, D);
		}
		const float Score = Near + FMath::FRandRange(0.f, 2500.f);
		if (Score > BestScore) { BestScore = Score; Best = P; }
	}
	Tank->ServerSpawnAt(Best, (-Best).Rotation().Yaw);
}

FString AIronGameMode::InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	// The join address carries the side the player picked in their menu.
	if (AIronController* C = Cast<AIronController>(NewPlayer)) C->bEnemySide = UGameplayStatics::HasOption(Options, TEXT("Enemy"));
	return Super::InitNewPlayer(NewPlayer, UniqueId, Options, Portal);
}

void AIronGameMode::RestartPlayer(AController* NewPlayer)
{
	if (bMenu || !NewPlayer || NewPlayer->GetPawn()) return;
	if (bServerOnly && NewPlayer->IsLocalController()) return; // the server itself has no tank
	// Friends play on the host's team unless they chose to play against the host.
	const AIronController* Joining = Cast<AIronController>(NewPlayer);
	const bool bEnemy = Joining && Joining->bEnemySide;
	const APlayerController* Host = GetWorld()->GetFirstPlayerController();
	const AIronTank* HostTank = Host && Host != NewPlayer ? Cast<AIronTank>(Host->GetPawn()) : nullptr;
	uint8 Team = 0;
	// With no host tank (a server on its own) the red team is the Abrams side.
	const uint8 HostTeam = HostTank ? HostTank->Team : bServerOnly && ModeId == 1 ? 1 : 0;
	if (HostTeam) Team = bEnemy ? 3 - HostTeam : HostTeam;
	else Team = PickTeam();
	int32 N = 0;
	for (TActorIterator<AIronTank> It(GetWorld()); It; ++It) N++;
	// A joining player takes the place of a bot on their side. With no bot left there, the other side keeps its numbers.
	if (N >= TankCount)
		for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
			if (It->bBot && It->Team == Team) { It->Destroy(); break; }
	AIronTank* T = NewTank(false, Team);
	T->bEnemySide = bEnemy;
	NewPlayer->Possess(T);
	Spawn(T);
}

void AIronGameMode::FillBots()
{
	if (!bStarted) return;
	int32 N = 0;
	for (TActorIterator<AIronTank> It(GetWorld()); It; ++It) if (IsValid(*It)) N++;
	const int32 Humans = GetNumPlayers();
	const int32 Want = bMenu ? TankCount : FMath::Max(TankCount, Humans);
	for (; N < Want; N++) Spawn(NewTank(true, PickTeam()));
}

void AIronGameMode::Logout(AController* Exiting)
{
	if (Exiting && Exiting->GetPawn()) Exiting->GetPawn()->Destroy();
	Super::Logout(Exiting);
}

void AIronGameMode::Killed(AIronTank* Victim, AIronTank* By)
{
	AIronGameState* GS = GetGameState<AIronGameState>();
	Respawns.Emplace(Victim, 5.f);
	if (By && By != Victim)
	{
		By->Kills++;
		if (By->Team == 1) GS->RedScore++;
		if (By->Team == 2) GS->BlueScore++;
	}
	GS->Feed.Add(By && By != Victim ? FString::Printf(TEXT("%s destroyed %s"), *By->TankName, *Victim->TankName)
		: FString::Printf(TEXT("%s blew up"), *Victim->TankName));
	if (GS->Feed.Num() > 5) GS->Feed.RemoveAt(0);
	if (bMenu) return;
	if (ModeId == 0 && By && By->Kills >= 10) GS->Winner = By->TankName + TEXT(" wins!");
	if (ModeId == 1 && GS->RedScore >= 20) GS->Winner = TEXT("Red team wins!");
	if (ModeId == 1 && GS->BlueScore >= 20) GS->Winner = TEXT("Blue team wins!");
}

void AIronGameMode::Restart()
{
	AIronGameState* GS = GetGameState<AIronGameState>();
	GS->Winner.Empty();
	GS->RedScore = GS->BlueScore = 0;
	GS->TimeLeft = 600;
	GS->Feed.Empty();
	GS->Felled.Empty();
	GS->OnRep_Felled();
	Respawns.Empty();
	for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
	{
		It->Kills = It->Deaths = 0;
		Spawn(*It);
	}
}

void AIronGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// The host's side drives Abrams and the other side Soviet tanks. The menu shows both.
	const APlayerController* Host = GetWorld()->GetFirstPlayerController();
	const AIronTank* HostTank = Host ? Cast<AIronTank>(Host->GetPawn()) : nullptr;
	// -mykind=2 puts the host in a Soviet tank, for close-up screenshots of it.
	int32 Forced = 0;
	FParse::Value(FCommandLine::Get(), TEXT("mykind="), Forced);
	const uint8 HostTeam = HostTank ? HostTank->Team : bServerOnly && ModeId == 1 ? 1 : 0;
	const bool bSidesKnown = HostTank || bServerOnly;
	for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
	{
		if (bMenu) It->SetKind(It->Paint % 2 ? 2 : 1);
		else if (Forced && *It == HostTank) It->SetKind(Forced);
		else if (bSidesKnown && It->Team) It->SetKind(It->Team == HostTeam ? 1 : 2);
		else if (bSidesKnown) It->SetKind(!It->bBot && !It->bEnemySide ? 1 : 2);
	}
	// A moving tank knocks over any tree it drives into.
	if (AIronGameState* State = GetGameState<AIronGameState>(); State && State->Arena)
	{
		bool bChanged = false;
		TArray<int32> Under;
		for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
		{
			if (It->bDead || FMath::Abs(It->Speed()) < 40) continue;
			Under.Reset();
			State->Arena->TreesUnder(It->GetActorLocation(), It->HullYaw(), Under);
			for (const int32 Index : Under)
			{
				// It falls away from the tank, mostly in the direction of travel.
				const FVector Out = (State->Arena->Trees[Index].Base - It->GetActorLocation()).GetSafeNormal2D();
				const FVector Dir = It->GetActorForwardVector() * FMath::Sign(It->Speed()) + Out * 0.6f;
				State->Felled.Add(FFelledTree{ Index, float(Dir.Rotation().Yaw) });
				bChanged = true;
			}
			// Mark them down at once so the next tank does not add them again.
			if (Under.Num()) State->OnRep_Felled();
		}
	}
	AIronGameState* GS = GetGameState<AIronGameState>();
	for (int32 i = Respawns.Num() - 1; i >= 0; i--)
	{
		Respawns[i].Value -= DeltaSeconds;
		if (Respawns[i].Value > 0) continue;
		if (AIronTank* T = Respawns[i].Key.Get()) Spawn(T);
		Respawns.RemoveAt(i);
	}
	Clock += DeltaSeconds;
	if (Clock < 1) return;
	Clock -= 1;
	FillBots();
	if (bMenu) return;
	static bool bShortened = false;
	int32 Short = 0;
	if (!bShortened && FParse::Value(FCommandLine::Get(), TEXT("matchtime="), Short)) { bShortened = true; GS->TimeLeft = Short; }
	if (!GS->Winner.IsEmpty())
	{
		if (++OverClock >= 10) { OverClock = 0; Restart(); }
	}
	else if (--GS->TimeLeft <= 0)
	{
		if (ModeId == 1)
			GS->Winner = GS->RedScore > GS->BlueScore ? TEXT("Red team wins!") : GS->BlueScore > GS->RedScore ? TEXT("Blue team wins!") : TEXT("Draw!");
		else
		{
			AIronTank* Top = nullptr;
			for (TActorIterator<AIronTank> It(GetWorld()); It; ++It) if (!Top || It->Kills > Top->Kills) Top = *It;
			GS->Winner = Top ? Top->TankName + TEXT(" wins!") : TEXT("Time!");
		}
	}
}

static const TCHAR* PadSection = TEXT("IronDunes.Controller");
static const TCHAR* PadActions[] = { TEXT("Fire"), TEXT("Gun sight"), TEXT("Pause"), TEXT("Scores") };

void FPadSetup::Reset()
{
	Keys[Fire] = EKeys::Gamepad_RightTrigger;
	Keys[Sight] = EKeys::Gamepad_LeftTrigger;
	Keys[Pause] = EKeys::Gamepad_Special_Right;
	Keys[Scores] = EKeys::Gamepad_Special_Left;
	bSouthpaw = bInvert = false;
	AimSpeed = 5;
	DeadZone = 20;
}

void FPadSetup::Load()
{
	if (!GConfig) return;
	for (int32 i = 0; i < Actions; i++)
	{
		FString Name;
		if (GConfig->GetString(PadSection, PadActions[i], Name, GGameUserSettingsIni))
		{
			const FKey Key{ FName(*Name) };
			if (Key.IsValid()) Keys[i] = Key;
		}
	}
	GConfig->GetBool(PadSection, TEXT("Southpaw"), bSouthpaw, GGameUserSettingsIni);
	GConfig->GetBool(PadSection, TEXT("Invert"), bInvert, GGameUserSettingsIni);
	GConfig->GetInt(PadSection, TEXT("AimSpeed"), AimSpeed, GGameUserSettingsIni);
	GConfig->GetInt(PadSection, TEXT("DeadZone"), DeadZone, GGameUserSettingsIni);
	AimSpeed = FMath::Clamp(AimSpeed, 1, 10);
	DeadZone = FMath::Clamp(DeadZone, 5, 40);
}

void FPadSetup::Save() const
{
	if (!GConfig) return;
	for (int32 i = 0; i < Actions; i++) GConfig->SetString(PadSection, PadActions[i], *Keys[i].GetFName().ToString(), GGameUserSettingsIni);
	GConfig->SetBool(PadSection, TEXT("Southpaw"), bSouthpaw, GGameUserSettingsIni);
	GConfig->SetBool(PadSection, TEXT("Invert"), bInvert, GGameUserSettingsIni);
	GConfig->SetInt(PadSection, TEXT("AimSpeed"), AimSpeed, GGameUserSettingsIni);
	GConfig->SetInt(PadSection, TEXT("DeadZone"), DeadZone, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

const TCHAR* FPadSetup::ActionName(int32 Action) { return PadActions[Action]; }

/** The buttons that can be given an action, with the names printed on an Xbox controller. */
static const TArray<TPair<FKey, const TCHAR*>>& PadButtons()
{
	static const TArray<TPair<FKey, const TCHAR*>> List = {
		{ EKeys::Gamepad_RightTrigger, TEXT("Right trigger") }, { EKeys::Gamepad_LeftTrigger, TEXT("Left trigger") },
		{ EKeys::Gamepad_RightShoulder, TEXT("Right bumper") }, { EKeys::Gamepad_LeftShoulder, TEXT("Left bumper") },
		{ EKeys::Gamepad_FaceButton_Bottom, TEXT("A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("B") },
		{ EKeys::Gamepad_FaceButton_Left, TEXT("X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Y") },
		{ EKeys::Gamepad_Special_Right, TEXT("Menu") }, { EKeys::Gamepad_Special_Left, TEXT("View") },
		{ EKeys::Gamepad_RightThumbstick, TEXT("Right stick click") }, { EKeys::Gamepad_LeftThumbstick, TEXT("Left stick click") } };
	return List;
}

FString FPadSetup::KeyName(const FKey& Key)
{
	for (const auto& B : PadButtons()) if (B.Key == Key) return B.Value;
	return Key.GetFName().ToString();
}

/** -pad=3:Gamepad_DPad_Down,5:Gamepad_LeftY:4:1 plays a controller by script (start, key, seconds, value). */
float AIronController::PadScript(const FKey& Key, float At) const
{
	static FString Script;
	static bool bRead = false;
	if (!bRead) { bRead = true; FParse::Value(FCommandLine::Get(), TEXT("pad="), Script, false); }
	if (Script.IsEmpty()) return 0;
	TArray<FString> Steps;
	Script.ParseIntoArray(Steps, TEXT(","));
	for (const FString& Step : Steps)
	{
		TArray<FString> P;
		Step.ParseIntoArray(P, TEXT(":"));
		if (P.Num() < 2 || P[1] != Key.GetFName().ToString()) continue;
		const float From = FCString::Atof(*P[0]), Long = P.Num() > 2 ? FCString::Atof(*P[2]) : 0.15f;
		if (At >= From && At < From + Long) return P.Num() > 3 ? FCString::Atof(*P[3]) : 1.f;
	}
	return 0;
}

bool AIronController::PadDown(const FKey& Key) const
{
	return IsInputKeyDown(Key) || PadScript(Key, GetWorld()->GetTimeSeconds()) != 0;
}

bool AIronController::PadPressed(const FKey& Key) const
{
	const float Now = GetWorld()->GetTimeSeconds();
	return WasInputKeyJustPressed(Key) || (PadScript(Key, Now) != 0 && PadScript(Key, Now - GetWorld()->GetDeltaSeconds()) == 0);
}

/** A stick axis with the dead zone taken out. Right and up are positive. */
float AIronController::PadAxis(const FKey& Key) const
{
	float V = PadScript(Key, GetWorld()->GetTimeSeconds());
	if (V == 0 && PlayerInput) V = PlayerInput->GetRawKeyValue(Key);
	const UIronGameInstance* GI = GetGameInstance<UIronGameInstance>();
	const float Dead = (GI ? GI->Pad.DeadZone : 20) / 100.f;
	return FMath::Sign(V) * FMath::Clamp((FMath::Abs(V) - Dead) / (1 - Dead), 0.f, 1.f);
}

void AIronController::TickPad(float Dt)
{
	UIronGameInstance* GI = GetGameInstance<UIronGameInstance>();
	if (!GI) return;
	const bool bMenus = InMenu() || bPaused || ServerScreen();

	// Waiting for the player to press the button for an action.
	if (PadBinding >= 0)
	{
		PadWait -= Dt;
		for (const auto& B : PadButtons())
		{
			if (!PadPressed(B.Key)) continue;
			// Two actions never share a button: the other one takes the old button.
			for (int32 i = 0; i < FPadSetup::Actions; i++)
				if (GI->Pad.Keys[i] == B.Key) GI->Pad.Keys[i] = GI->Pad.Keys[PadBinding];
			GI->Pad.Keys[PadBinding] = B.Key;
			GI->Pad.Save();
			PadBinding = -1;
			return;
		}
		if (PadWait <= 0 || WasInputKeyJustPressed(EKeys::Escape)) PadBinding = -1;
		return;
	}

	// Which is being used, the controller or the mouse?
	for (const auto& B : PadButtons()) if (PadPressed(B.Key)) bPad = true;
	for (const FKey& K : { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right })
		if (PadPressed(K)) bPad = true;
	const float LX = PadAxis(EKeys::Gamepad_LeftX), LY = PadAxis(EKeys::Gamepad_LeftY);
	if (LX != 0 || LY != 0 || PadAxis(EKeys::Gamepad_RightX) != 0 || PadAxis(EKeys::Gamepad_RightY) != 0) bPad = true;
	float MX = 0, MY = 0;
	if (GetMousePosition(MX, MY))
	{
		const FVector2D Mouse(MX, MY);
		if (FVector2D::Distance(Mouse, LastMouse) > 4) bPad = false;
		LastMouse = Mouse;
	}
	if (WasInputKeyJustPressed(EKeys::LeftMouseButton)) bPad = false;

	if (!bMenus)
	{
		if (PadPressed(GI->Pad.Keys[FPadSetup::Pause])) { bPaused = true; PadFocus = 0; }
		return;
	}
	if (PadPressed(EKeys::Gamepad_FaceButton_Right) || (!InMenu() && PadPressed(GI->Pad.Keys[FPadSetup::Pause])))
	{
		if (bPadSetup) Press(TEXT("pad:back"));
		else if (bKeypad) Press(TEXT("keydone"));
		else if (bPaused) Press(TEXT("resume"));
		return;
	}
	const AIronHud* Hud = Cast<AIronHud>(GetHUD());
	if (!Hud || Hud->AllButtons().IsEmpty()) return;
	const auto& Buttons = Hud->AllButtons();
	PadFocus = FMath::Clamp(PadFocus, 0, Buttons.Num() - 1);

	// Move the highlight to the nearest button in the direction pushed.
	FVector2D Dir(0, 0);
	if (PadPressed(EKeys::Gamepad_DPad_Up)) Dir = FVector2D(0, -1);
	else if (PadPressed(EKeys::Gamepad_DPad_Down)) Dir = FVector2D(0, 1);
	else if (PadPressed(EKeys::Gamepad_DPad_Left)) Dir = FVector2D(-1, 0);
	else if (PadPressed(EKeys::Gamepad_DPad_Right)) Dir = FVector2D(1, 0);
	PadRepeat -= Dt;
	if (FMath::Max(FMath::Abs(LX), FMath::Abs(LY)) < 0.5f) PadRepeat = 0;
	else if (PadRepeat <= 0)
	{
		Dir = FMath::Abs(LY) > FMath::Abs(LX) ? FVector2D(0, -FMath::Sign(LY)) : FVector2D(FMath::Sign(LX), 0);
		PadRepeat = 0.25f;
	}
	if (!Dir.IsZero())
	{
		const FVector2D From = Buttons[PadFocus].Value.GetCenter();
		float Best = 1e9f;
		for (int32 i = 0; i < Buttons.Num(); i++)
		{
			const FVector2D D = Buttons[i].Value.GetCenter() - From;
			const float Along = FVector2D::DotProduct(D, Dir), Aside = FMath::Abs(D.X * Dir.Y - D.Y * Dir.X);
			if (Along > 1 && Along + 3 * Aside < Best) { Best = Along + 3 * Aside; PadFocus = i; }
		}
	}
	if (PadPressed(EKeys::Gamepad_FaceButton_Bottom))
	{
		const FString Id = Buttons[PadFocus].Key;
		Press(Id);
	}
}

AIronController::AIronController()
{
	bShowMouseCursor = false;
	// Keep the view on the controller so that our chase camera (CalcCamera) is used.
	bAutoManageActiveCameraTarget = false;
}

void AIronController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;
	const TCHAR* Cmd = FCommandLine::Get();
	bAuto = FParse::Param(Cmd, TEXT("autoplay")) && !FParse::Param(Cmd, TEXT("touchtest")); // the scripted finger drives instead
	bTouch = PLATFORM_ANDROID || PLATFORM_IOS || FParse::Param(Cmd, TEXT("touch"));
	FParse::Value(Cmd, TEXT("shot="), ShotPath);
	ShotAt = 12;
	FParse::Value(Cmd, TEXT("shotat="), ShotAt);
}

bool AIronController::InMenu() const
{
	const AIronGameState* GS = GetWorld()->GetGameState<AIronGameState>();
	return GS && GS->bInMenu;
}

void AIronController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
}

void AIronController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	RunTests(DeltaTime);
	const bool bMenu = InMenu();
	if (PadBinding < 0 && WasInputKeyJustPressed(EKeys::Escape))
	{
		if (bPadSetup) Press(TEXT("pad:back"));
		else if (!bMenu) bPaused = !bPaused;
	}
	TickPad(DeltaTime);
	// A server has nothing to show: keep the phone awake, but stop drawing the battlefield.
	const bool bServing = ServerScreen();
	if (UGameViewportClient* View = GetWorld()->GetGameViewport(); View && View->bDisableWorldRendering != bServing)
	{
		View->bDisableWorldRendering = bServing;
		UKismetSystemLibrary::ControlScreensaver(!bServing);
		if (bServing)
		{
			TArray<TSharedPtr<FInternetAddr>> Found;
			ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetLocalAdapterAddresses(Found);
			TArray<FString> List;
			for (const TSharedPtr<FInternetAddr>& A : Found)
			{
				const FString Text = A->ToString(false);
				// IPv4 only: that is what the join screen's keypad can type.
				if (Text.Contains(TEXT(".")) && !Text.Contains(TEXT(":")) && !Text.StartsWith(TEXT("127."))) List.AddUnique(Text);
			}
			ServerAddresses = FString::Join(List, TEXT("   or   "));
		}
	}
	const bool bCursor = bMenu || bPaused || bTouch;
	if (bCursor != bShowMouseCursor)
	{
		bShowMouseCursor = bCursor;
		if (bCursor) SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
		else SetInputMode(FInputModeGameOnly());
	}
	if (bTouch) TickTouch();
	else if (bCursor && WasInputKeyJustPressed(EKeys::LeftMouseButton)) Click();
	if (bMenu) { TickTyping(); return; }
	if (AIronTank* T = Cast<AIronTank>(GetPawn()))
	{
		const UIronGameInstance* GI = GetGameInstance<UIronGameInstance>();
		if (!bSentName && GI)
		{
			FString Name;
			if (FParse::Value(FCommandLine::Get(), TEXT("name="), Name)) T->ServerName(Name);
			bSentName = true;
		}
		TickTank(T, DeltaTime);
	}
}

void AIronController::TickTank(AIronTank* T, float Dt)
{
	T->Throttle = T->Steer = 0;
	bZoom = false;
	if (!bPaused)
	{
		float MX = 0, MY = 0;
		if (!bTouch) GetInputMouseDelta(MX, MY);
		bZoom = bTouch ? bTouchZoom : IsInputKeyDown(EKeys::RightMouseButton);
		const float Sens = bZoom ? 0.5f : 1.8f;
		CamYaw = FRotator::NormalizeAxis(CamYaw + MX * Sens);
		CamPitch = FMath::Clamp(CamPitch + MY * Sens, -25.f, 25.f);
		T->Throttle = (IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up) ? 1.f : 0.f) - (IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down) ? 1.f : 0.f);
		T->Steer = (IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right) ? 1.f : 0.f) - (IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left) ? 1.f : 0.f);
		if (const UIronGameInstance* GI = GetGameInstance<UIronGameInstance>())
		{
			const FPadSetup& P = GI->Pad;
			if (PadDown(P.Keys[FPadSetup::Sight])) bZoom = true;
			// One stick drives, the other aims.
			const float DX = PadAxis(P.bSouthpaw ? EKeys::Gamepad_RightX : EKeys::Gamepad_LeftX);
			const float DY = PadAxis(P.bSouthpaw ? EKeys::Gamepad_RightY : EKeys::Gamepad_LeftY);
			const float AX = PadAxis(P.bSouthpaw ? EKeys::Gamepad_LeftX : EKeys::Gamepad_RightX);
			const float AY = PadAxis(P.bSouthpaw ? EKeys::Gamepad_LeftY : EKeys::Gamepad_RightY);
			// A little slack on each axis, so driving straight is easy.
			if (FMath::Abs(DY) > 0.15f) T->Throttle = FMath::Clamp(DY * 1.2f, -1.f, 1.f);
			if (FMath::Abs(DX) > 0.15f) T->Steer = FMath::Clamp(DX * 1.2f, -1.f, 1.f);
			const float Turn = P.AimSpeed * 28.f * (bZoom ? 0.3f : 1.f) * Dt;
			CamYaw = FRotator::NormalizeAxis(CamYaw + AX * FMath::Abs(AX) * Turn);
			CamPitch = FMath::Clamp(CamPitch + AY * FMath::Abs(AY) * Turn * 0.6f * (P.bInvert ? -1.f : 1.f), -25.f, 25.f);
		}
		if (bTouch && Stick.SizeSquared() > 0.04f)
		{
			// A little slack on each axis, so driving straight is easy.
			T->Throttle = FMath::Abs(Stick.Y) > 0.25f ? FMath::Clamp(-Stick.Y * 1.3f, -1.0, 1.0) : 0.f;
			T->Steer = FMath::Abs(Stick.X) > 0.25f ? FMath::Clamp(Stick.X * 1.3f, -1.0, 1.0) : 0.f;
		}
		float Unused;
		if (bAuto && !FParse::Value(FCommandLine::Get(), TEXT("closeup="), Unused)) { T->Throttle = 0.6f; T->Steer = 0.15f; }
	}
	static float PadLogged = 0;
	float PadUnused;
	if (FParse::Value(FCommandLine::Get(), TEXT("pad="), PadUnused) && FMath::Abs(GetWorld()->GetTimeSeconds() - PadLogged) > 0.5f)
	{
		PadLogged = GetWorld()->GetTimeSeconds();
		UE_LOG(LogTemp, Display, TEXT("PADTEST t %.1f throttle %.2f steer %.2f speed %.0f camyaw %.1f reload %.1f zoom %d hp %.0f"), PadLogged, T->Throttle, T->Steer, T->Speed(), CamYaw, T->ReloadLeft(), bZoom ? 1 : 0, T->Health);
	}
	const bool bTreeTest = FParse::Param(FCommandLine::Get(), TEXT("treetest"));
	if (bTreeTest || FParse::Param(FCommandLine::Get(), TEXT("rocktest")))
	{
		const AIronGameState* State = GetWorld()->GetGameState<AIronGameState>();
		static FVector Rock = FVector::ZeroVector;
		if (Rock.Z == 0 && State && State->Arena)
		{
			for (const FVector& B : State->Arena->Boulders)
			{
				if (!bTreeTest && B.Z > Rock.Z) Rock = B;
			}
			if (bTreeTest)
			{
				Rock = FVector::ZeroVector;
				for (const AArena::FTree& Tree : State->Arena->Trees)
					if (Rock.Z == 0 || Tree.Base.Size2D() < Rock.Size2D()) Rock = FVector(Tree.Base.X, Tree.Base.Y, 55);
			}
			const float From = FMath::RadiansToDegrees(FMath::Atan2(-Rock.Y, -Rock.X));
			const FVector Start = FVector(Rock.X, Rock.Y, 0) + FRotator(0, From, 0).Vector() * (Rock.Z + 900);
			T->ServerSpawnAt(Start, From + 180);
		}
		LookAlong(T->HullYaw()); // keep the gun pointing at what is being tested
		T->Throttle = 1;
		T->Steer = 0;
		static float Since = 0;
		if ((Since += Dt) > 1 && State && State->Arena)
		{
			Since = 0;
			UE_LOG(LogTemp, Display, TEXT("ROCKTEST radius %.0f gap %.0f depth %.1f speed %.0f trees down %d"), Rock.Z,
				FVector::Dist2D(T->GetActorLocation(), FVector(Rock.X, Rock.Y, 0)), State->Arena->BoulderDepth(T->GetActorLocation(), T->HullYaw()), T->Speed(), State->Felled.Num());
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("climbtest")))
	{
		const AIronGameState* State = GetWorld()->GetGameState<AIronGameState>();
		static AArena::FMound Mound{ 0, 0, 0, 0 };
		if (Mound.Top == 0 && State && State->Arena)
		{
			for (const AArena::FMound& M : State->Arena->Mounds)
				if (M.Top > Mound.Top && M.Radius < 260 && FVector2D(M.X, M.Y).Size() < 9000) Mound = M;
			// Line up so that only the right-hand track meets it.
			T->ServerSpawnAt(FVector(Mound.X - 900, Mound.Y - 190, 0), 0);
		}
		T->Throttle = T->GetActorLocation().X < Mound.X - 40 ? 0.6f : 0.f;
		T->Steer = 0;
		static float Since = 0;
		if ((Since += Dt) > 0.5f)
		{
			Since = 0;
			UE_LOG(LogTemp, Display, TEXT("CLIMBTEST rock top %.0f radius %.0f at x %.0f: tank x %.0f roll %.1f pitch %.1f speed %.0f"), Mound.Top, Mound.Radius, Mound.X,
				T->GetActorLocation().X, T->GetActorRotation().Roll, T->GetActorRotation().Pitch, T->Speed());
		}
	}
	// The gun aims at whatever is under the crosshair.
	FMinimalViewInfo View;
	CalcCamera(0, View);
	const FVector From = View.Location + View.Rotation.Vector() * (bZoom ? 100 : 900);
	const FVector To = From + View.Rotation.Vector() * 30000;
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	Obj.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Q(NAME_None, false, T);
	FHitResult Hit;
	T->AimPoint = GetWorld()->LineTraceSingleByObjectType(Hit, From, To, Obj, Q) ? Hit.ImpactPoint : To;
	// Close-up screenshots keep the gun pointing ahead.
	float Angle;
	if (FParse::Value(FCommandLine::Get(), TEXT("closeup="), Angle)) { T->AimPoint = T->GetActorLocation() + T->GetActorForwardVector() * 6000; return; }
	const bool bFire = bTouch ? bTouchFire : IsInputKeyDown(EKeys::LeftMouseButton);
	const UIronGameInstance* Setup = GetGameInstance<UIronGameInstance>();
	const bool bPadFire = Setup && PadDown(Setup->Pad.Keys[FPadSetup::Fire]);
	if (!bPaused && (bFire || bPadFire || IsInputKeyDown(EKeys::SpaceBar) || bAuto)) T->TryFire();
}

void AIronController::CalcCamera(float DeltaTime, FMinimalViewInfo& Out)
{
	Out.FOV = 85;
	const AIronTank* T = Cast<AIronTank>(GetPawn());
	if (!T)
	{
		// Menu or spectating: a slow orbit over the battlefield.
		const float A = GetWorld()->GetTimeSeconds() * 0.07f;
		const FVector At(FMath::Cos(A) * 7000, FMath::Sin(A) * 7000, 3200);
		Out.Location = At;
		Out.Rotation = (FVector(0, 0, 200) - At).Rotation();
		if (TActorIterator<AIronTank> It(GetWorld()); It)
		{
			// Follow one of the fighting tanks closely.
			const FVector P = It->GetActorLocation();
			Out.Location = P + FVector(FMath::Cos(A * 3) * 1100, FMath::Sin(A * 3) * 1100, 350);
			Out.Rotation = (P + FVector(0, 0, 60) - Out.Location).Rotation();
			Out.FOV = 70;
		}
		return;
	}
	float Around = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("closeup="), Around))
	{
		Out.Location = T->GetActorLocation() + FRotator(0, T->HullYaw() + Around, 0).Vector() * 800 + FVector(0, 0, 190);
		Out.Rotation = (T->GetActorLocation() + FVector(0, 0, 20) - Out.Location).Rotation();
		Out.FOV = 60;
		return;
	}
	const FRotator Look(CamPitch, CamYaw, 0);
	Out.Rotation = Look;
	if (bZoom)
	{
		Out.Location = T->GetActorLocation() + FVector(0, 0, 130) + FRotator(0, CamYaw, 0).Vector() * 60;
		Out.FOV = 28;
		return;
	}
	const FVector Pivot = T->GetActorLocation() + FVector(0, 0, 230);
	FVector At = Pivot - Look.Vector() * 1150 + FVector(0, 0, 80);
	// Keep the camera out of walls and above the ground.
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Q(NAME_None, false, T);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Pivot, At, Obj, Q)) At = Hit.ImpactPoint + (Pivot - At).GetSafeNormal() * 40;
	const AIronGameState* GS = GetWorld()->GetGameState<AIronGameState>();
	if (GS && GS->Arena) At.Z = FMath::Max(At.Z, GS->Arena->HeightAt(At.X, At.Y) + 80);
	Out.Location = At;
}

void AIronController::TickTyping()
{
	UIronGameInstance* GI = GetGameInstance<UIronGameInstance>();
	if (!GI) return;
	static const FKey Digits[] = { EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
	static const FKey Pad[] = { EKeys::NumPadZero, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree, EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadSix, EKeys::NumPadSeven, EKeys::NumPadEight, EKeys::NumPadNine };
	for (int32 i = 0; i < 10; i++)
		if ((WasInputKeyJustPressed(Digits[i]) || WasInputKeyJustPressed(Pad[i])) && GI->Address.Len() < 40) GI->Address.AppendInt(i);
	if (WasInputKeyJustPressed(EKeys::Period) || WasInputKeyJustPressed(EKeys::Decimal)) GI->Address += TEXT(".");
	if (WasInputKeyJustPressed(EKeys::BackSpace) && GI->Address.Len()) GI->Address.LeftChopInline(1);
	if (WasInputKeyJustPressed(EKeys::V) && (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl)))
	{
		FString Clip;
		FPlatformApplicationMisc::ClipboardPaste(Clip);
		GI->Address = Clip.TrimStartAndEnd().Left(60);
	}
}

bool AIronController::ServerScreen() const
{
	const UIronGameInstance* GI = GetGameInstance<UIronGameInstance>();
	return GI && GI->bRunServer && !InMenu() && HasAuthority();
}

bool AIronController::Finger(int32 Index, FVector2D& At) const
{
	float X = 0, Y = 0;
	bool bDown = false;
#if PLATFORM_ANDROID || PLATFORM_IOS
	GetInputTouchState(static_cast<ETouchIndex::Type>(Index), X, Y, bDown);
#else
	bDown = Index == 0 && IsInputKeyDown(EKeys::LeftMouseButton) && GetMousePosition(X, Y);
	// -touchtest plays a finger by script: drive, then drag to aim, then fire.
	int32 W = 0, Ht = 0;
	GetViewportSize(W, Ht);
	if (Index == 0 && Ht > 0 && InMenu() && FParse::Param(FCommandLine::Get(), TEXT("touchtest")))
	{
		// In the menu: tap the host address row, then the keypad's delete key.
		const float T = GetWorld()->GetTimeSeconds(), S = Ht / 900.f;
		bDown = (T > 3 && T < 3.3f) || (T > 4 && T < 4.3f);
		X = W / 2 + (T < 3.5f ? 0 : 130 * S);
		Y = (T < 3.5f ? 669 : 642) * S;
		// -tapy=N taps once at that height instead (900 = full screen).
		float TapY;
		if (FParse::Value(FCommandLine::Get(), TEXT("tapy="), TapY)) { bDown = T > 3 && T < 3.3f; X = W / 2; Y = TapY * S; }
	}
	else if (Index == 0 && Ht > 0 && !InMenu() && FParse::Param(FCommandLine::Get(), TEXT("touchtest")))
	{
		const FTouchPads Pads(W, Ht);
		const float T = GetWorld()->GetTimeSeconds();
		FVector2D P = FVector2D::ZeroVector;
		if (T > 3 && T < 7) P = Pads.Stick - FVector2D(0, Pads.StickR);
		else if (T > 8 && T < 10) P = FVector2D(W * 0.4f + (T - 8) * W * 0.1f, Ht * 0.45f);
		else if (T > 11 && T < 12) P = Pads.Fire;
		bDown = !P.IsZero();
		X = P.X; Y = P.Y;
		static float Logged = 0;
		if (const AIronTank* Tank = Cast<AIronTank>(GetPawn()); Tank && T - Logged > 0.5f)
		{
			Logged = T;
			UE_LOG(LogTemp, Display, TEXT("TOUCHTEST t %.1f speed %.0f camyaw %.1f reload %.1f"), T, Tank->Speed(), CamYaw, Tank->ReloadLeft());
		}
	}
#endif
	At = FVector2D(X, Y);
	return bDown;
}

void AIronController::TickTouch()
{
	const AIronHud* H = Cast<AIronHud>(GetHUD());
	int32 W = 0, Ht = 0;
	GetViewportSize(W, Ht);
	if (!H || Ht <= 0) return;
	const FTouchPads Pads(W, Ht);
	const bool bButtons = InMenu() || bPaused || ServerScreen();
	Stick = FVector2D::ZeroVector;
	bTouchFire = false;
	for (int32 i = 0; i < 5; i++)
	{
		FFingerState& F = Fingers[i];
		FVector2D At;
		if (!Finger(i, At)) { F.bDown = false; continue; }
		if (!F.bDown)
		{
			F.bDown = true;
			F.Last = At;
			F.Role = 0; // 0 aims, 1 drives, 2 fires, 3 has done its work
			if (bButtons) { F.Role = 3; Press(H->ButtonAt(At.X, At.Y)); }
			else if (FVector2D::Distance(At, Pads.Stick) < Pads.StickR * 1.5f) F.Role = 1;
			else if (FVector2D::Distance(At, Pads.Fire) < Pads.FireR * 1.2f) F.Role = 2;
			else if (FVector2D::Distance(At, Pads.Zoom) < Pads.ZoomR * 1.2f) { F.Role = 3; bTouchZoom = !bTouchZoom; }
			else if (FVector2D::Distance(At, Pads.Pause) < Pads.PauseR * 1.5f) { F.Role = 3; bPaused = true; }
		}
		if (bButtons) continue;
		if (F.Role == 1) Stick = ((At - Pads.Stick) / Pads.StickR).GetClampedToMaxSize(1);
		else if (F.Role == 2) bTouchFire = true;
		else if (F.Role == 0)
		{
			const FVector2D Drag = (At - F.Last) * (900.f / Ht) * (bTouchZoom ? 0.05f : 0.15f);
			CamYaw = FRotator::NormalizeAxis(CamYaw + Drag.X);
			CamPitch = FMath::Clamp(float(CamPitch - Drag.Y), -25.f, 25.f);
		}
		F.Last = At;
	}
}

void AIronController::Click()
{
	const AIronHud* H = Cast<AIronHud>(GetHUD());
	UIronGameInstance* GI = GetGameInstance<UIronGameInstance>();
	float X, Y;
	if (!H || !GI || !GetMousePosition(X, Y)) return;
	Press(H->ButtonAt(X, Y));
}

void AIronController::Press(const FString& Id)
{
	UIronGameInstance* GI = GetGameInstance<UIronGameInstance>();
	if (!GI) return;
	const FString Options = FString::Printf(TEXT("Play?Map=%d?Mode=%d?Bots=%d"), GI->MenuMap, GI->MenuMode, GI->MenuBots);
	if (Id == TEXT("map")) GI->MenuMap = (GI->MenuMap + 1) % 3;
	else if (Id == TEXT("mode")) GI->MenuMode = (GI->MenuMode + 1) % 2;
	else if (Id == TEXT("bots")) GI->MenuBots = (GI->MenuBots + 2) % 17 == 0 ? 0 : (GI->MenuBots + 2) % 16;
	else if (Id == TEXT("play")) { GI->Message.Empty(); UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Arena"), true, Options); }
	else if (Id == TEXT("host") || Id == TEXT("server"))
	{
		GI->Message.Empty();
		GI->bRunServer = Id == TEXT("server");
		UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Arena"), true, TEXT("listen?") + Options);
	}
	else if (Id == TEXT("join") && !GI->Address.IsEmpty()) { GI->Message = TEXT("Connecting to ") + GI->Address + TEXT("..."); ClientTravel(GI->Address + (GI->bJoinEnemy ? TEXT("?Enemy") : TEXT("")), TRAVEL_Absolute); }
	else if (Id == TEXT("side")) GI->bJoinEnemy = !GI->bJoinEnemy;
	else if (Id == TEXT("keypad")) bKeypad = true;
	else if (Id == TEXT("keydone")) bKeypad = false;
	else if (Id == TEXT("key:del")) GI->Address.LeftChopInline(1);
	else if (Id.StartsWith(TEXT("key:")) && GI->Address.Len() < 40) GI->Address += Id.RightChop(4);
	else if (Id == TEXT("quit")) UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
	else if (Id == TEXT("resume")) bPaused = false;
	else if (Id == TEXT("padsetup")) { bPadSetup = true; PadFocus = 0; }
	else if (Id == TEXT("pad:back")) { bPadSetup = false; PadFocus = 0; }
	else if (Id == TEXT("pad:layout")) { GI->Pad.bSouthpaw = !GI->Pad.bSouthpaw; GI->Pad.Save(); }
	else if (Id == TEXT("pad:invert")) { GI->Pad.bInvert = !GI->Pad.bInvert; GI->Pad.Save(); }
	else if (Id == TEXT("pad:speed")) { GI->Pad.AimSpeed = GI->Pad.AimSpeed % 10 + 1; GI->Pad.Save(); }
	else if (Id == TEXT("pad:dead")) { GI->Pad.DeadZone = GI->Pad.DeadZone >= 40 ? 5 : GI->Pad.DeadZone + 5; GI->Pad.Save(); }
	else if (Id == TEXT("pad:reset")) { GI->Pad.Reset(); GI->Pad.Save(); }
	else if (Id.StartsWith(TEXT("bind:"))) { PadBinding = FCString::Atoi(*Id.RightChop(5)); PadWait = 8; }
	else if (Id == TEXT("leave")) { bPaused = false; bPadSetup = false; GI->bRunServer = false; UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Arena"), true); }
}

void AIronController::RunTests(float Dt)
{
	// -autohost and -autojoin=<address> press the menu's Host or Join button once. Release builds
	// ignore a map or address given on the command line, so online tests need these.
	static bool bWentOnline = false;
	if (!bWentOnline && GetWorld()->GetTimeSeconds() > 1)
	{
		bWentOnline = true;
		UIronGameInstance* GI = GetGameInstance<UIronGameInstance>();
		if (GI && FParse::Param(FCommandLine::Get(), TEXT("hostonly")))
		{
			FParse::Value(FCommandLine::Get(), TEXT("bots="), GI->MenuBots);
			Press(TEXT("host"));
		}
		else if (FParse::Param(FCommandLine::Get(), TEXT("autohost"))) Press(TEXT("host"));
		else if (GI && FParse::Value(FCommandLine::Get(), TEXT("autojoin="), GI->Address))
		{
			GI->bJoinEnemy = FParse::Param(FCommandLine::Get(), TEXT("enemy"));
			Press(TEXT("join"));
		}
	}
	// -shot=file.png takes a screenshot after -shotat seconds and quits.
	if (ShotPath.IsEmpty()) return;
	TestClock += Dt;
	// Average frame rate over the seconds before the screenshot.
	static int32 Frames = 0;
	static double From = 0;
	if (TestClock > ShotAt - 3 && !bShot) { if (!Frames++) From = FPlatformTime::Seconds(); }
	if (!bShot && TestClock > ShotAt)
	{
		bShot = true;
		if (const AIronGameState* State = GetWorld()->GetGameState<AIronGameState>(); State && State->Arena)
		{
			int32 Down = 0;
			for (const AArena::FTree& Tree : State->Arena->Trees) Down += Tree.bDown;
			UE_LOG(LogTemp, Display, TEXT("IRONTEST trees down %d of %d"), Down, State->Arena->Trees.Num());
		}
		if (Frames > 1) UE_LOG(LogTemp, Display, TEXT("IRONTEST fps %.0f"), (Frames - 1) / (FPlatformTime::Seconds() - From));
		FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
		for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
			UE_LOG(LogTemp, Display, TEXT("IRONTEST tank '%s' team %d pos %s hp %.0f kills %d deaths %d"), *It->TankName, It->Team, *It->GetActorLocation().ToString(), It->Health, It->Kills, It->Deaths);
	}
	if (TestClock > ShotAt + 2) FPlatformMisc::RequestExit(false);
}
