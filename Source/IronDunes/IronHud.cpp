#include "IronHud.h"
#include "IronArena.h"
#include "IronGame.h"
#include "IronTank.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerInput.h"
#include "EngineUtils.h"

static const FLinearColor Gold(1.f, 0.75f, 0.25f), Dim(0.75f, 0.75f, 0.72f), Panel(0.02f, 0.02f, 0.02f, 0.6f);

void AIronHud::Text(const FString& Str, float X, float Y, float Scale, FLinearColor Color, bool bCenter)
{
	UFont* F = GEngine->GetLargeFont();
	const float K = Scale * S;
	float W = 0, H = 0;
	GetTextSize(Str, W, H, F, K);
	if (bCenter) X -= W / 2;
	DrawText(Str, FLinearColor(0, 0, 0, 0.8f), X + 2, Y + 2, F, K);
	DrawText(Str, Color, X, Y, F, K);
}

FString AIronHud::ButtonAt(float X, float Y) const
{
	for (const auto& B : Buttons)
		if (B.Value.IsInside(FVector2D(X, Y))) return B.Key;
	return FString();
}

void AIronHud::Button(const FString& Id, const FString& Label, float Y)
{
	const float W = 460 * S;
	Box(Id, Label, Canvas->ClipX / 2 - W / 2, Y, W, 46 * S);
}

void AIronHud::Box(const FString& Id, const FString& Label, float X, float Y, float W, float H)
{
	float MX = -1, MY = -1;
	if (PlayerOwner) PlayerOwner->GetMousePosition(MX, MY);
	const AIronController* PC = Cast<AIronController>(PlayerOwner);
	const bool bOver = PC && PC->bPad ? Buttons.Num() == PC->PadFocus : MX >= X && MX <= X + W && MY >= Y && MY <= Y + H;
	DrawRect(bOver ? FLinearColor(0.35f, 0.24f, 0.06f, 0.9f) : Panel, X, Y, W, H);
	DrawRect(Gold, X, Y + H - 2, W, 2);
	Text(Label, X + W / 2, Y + 9 * S, 1.4f, bOver ? Gold : FLinearColor::White, true);
	Buttons.Emplace(Id, FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)));
}

void AIronHud::DrawHUD()
{
	Super::DrawHUD();
	Buttons.Reset();
	AIronController* PC = Cast<AIronController>(PlayerOwner);
	AIronGameState* GS = GetWorld()->GetGameState<AIronGameState>();
	if (!PC || !GS || !Canvas) return;
	S = Canvas->ClipY / 900.f;
	if (GS->bInMenu) Menu(PC);
	else if (PC->ServerScreen()) Server(PC, GS);
	else Game(PC, GS);
}

void AIronHud::Menu(AIronController* PC)
{
	const UIronGameInstance* GI = PC->GetGameInstance<UIronGameInstance>();
	if (!GI) return;
	const float CX = Canvas->ClipX / 2;
	Text(TEXT("IRON DUNES"), CX, 70 * S, 4.5f, Gold, true);
	Text(TEXT("Online tank battles"), CX, 170 * S, 1.4f, Dim, true);
	if (PC->bPadSetup) { PadScreen(PC); return; }
	if (PC->bKeypad) { Keypad(GI); return; }
	// Without a keyboard, the address is entered on an on-screen keypad.
	const bool bPick = PC->bTouch || PC->bPad;
	float Y = 240 * S;
	auto Next = [&](const FString& Id, const FString& Label) { Button(Id, Label, Y); Y += 56 * S; };
	Next(TEXT("map"), FString::Printf(TEXT("Battlefield:  %s"), MapName(GI->MenuMap)));
	Next(TEXT("mode"), FString::Printf(TEXT("Mode:  %s"), ModeName(GI->MenuMode)));
	Next(TEXT("bots"), FString::Printf(TEXT("Bot tanks:  %d"), GI->MenuBots));
	Y += 14 * S;
	Next(TEXT("play"), TEXT("Play against bots"));
	Next(TEXT("host"), TEXT("Host online game"));
	if (PC->bTouch) Next(TEXT("server"), TEXT("Run a server (nobody playing)"));
	Next(TEXT("side"), FString::Printf(TEXT("Join side:  %s"), GI->bJoinEnemy ? TEXT("Against the host (Soviet)") : TEXT("With the host (Abrams)")));
	if (bPick) Next(TEXT("keypad"), FString::Printf(TEXT("Host address:  %s"), *GI->Address));
	Next(TEXT("join"), bPick ? FString(TEXT("Join game")) : FString::Printf(TEXT("Join:  %s_"), *GI->Address));
	if (!PC->bTouch) Next(TEXT("padsetup"), TEXT("Controller setup"));
	Next(TEXT("quit"), TEXT("Quit"));
	Text(PC->bPad ? TEXT("Controller: D-pad or left stick to choose, A to select, B to go back.")
		: PC->bTouch ? TEXT("To join, tap Host address, enter the host's IP address, then tap Join game.")
		: TEXT("To join, type the host's IP address (or paste with Ctrl+V), then click Join. The host needs UDP port 7777 open."), CX, Y + 12 * S, 0.9f, Dim, true);
	if (!GI->Message.IsEmpty()) Text(GI->Message, CX, Y + 46 * S, 1.1f, Gold, true);
}

void AIronHud::PadScreen(AIronController* PC)
{
	const UIronGameInstance* GI = PC->GetGameInstance<UIronGameInstance>();
	if (!GI) return;
	const FPadSetup& P = GI->Pad;
	const float CX = Canvas->ClipX / 2;
	DrawRect(FLinearColor(0.02f, 0.02f, 0.02f, 0.85f), CX - 330 * S, 205 * S, 660 * S, 670 * S);
	Text(TEXT("CONTROLLER SETUP"), CX, 220 * S, 2.f, Gold, true);
	float Y = 275 * S;
	auto Next = [&](const FString& Id, const FString& Label) { Button(Id, Label, Y); Y += 52 * S; };
	for (int32 i = 0; i < FPadSetup::Actions; i++)
		Next(FString::Printf(TEXT("bind:%d"), i), PC->PadBinding == i
			? FString::Printf(TEXT("%s:  press a button..."), FPadSetup::ActionName(i))
			: FString::Printf(TEXT("%s:  %s"), FPadSetup::ActionName(i), *FPadSetup::KeyName(P.Keys[i])));
	Next(TEXT("pad:layout"), P.bSouthpaw ? FString(TEXT("Right stick drives, left aims")) : FString(TEXT("Left stick drives, right aims")));
	Next(TEXT("pad:speed"), FString::Printf(TEXT("Aim speed:  %d"), P.AimSpeed));
	Next(TEXT("pad:invert"), FString::Printf(TEXT("Invert up/down aim:  %s"), P.bInvert ? TEXT("On") : TEXT("Off")));
	Next(TEXT("pad:dead"), FString::Printf(TEXT("Stick dead zone:  %d%%"), P.DeadZone));
	Next(TEXT("pad:reset"), TEXT("Reset to defaults"));
	Next(TEXT("pad:back"), TEXT("Back"));
	// Live readout, to check that the controller is working.
	FString Held;
	static const FKey Sticks[] = { EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY, EKeys::Gamepad_RightX, EKeys::Gamepad_RightY };
	float V[4];
	for (int32 i = 0; i < 4; i++) V[i] = PC->PlayerInput ? PC->PlayerInput->GetRawKeyValue(Sticks[i]) : 0.f;
	Text(FString::Printf(TEXT("Left stick %+.1f %+.1f     Right stick %+.1f %+.1f"), V[0], V[1], V[2], V[3]), CX, Y + 6 * S, 0.9f, Dim, true);
}

void AIronHud::Server(AIronController* PC, AIronGameState* GS)
{
	const float CX = Canvas->ClipX / 2;
	DrawRect(FLinearColor(0.02f, 0.02f, 0.02f, 1), 0, 0, Canvas->ClipX, Canvas->ClipY);
	Text(TEXT("SERVER RUNNING"), CX, 110 * S, 3.f, Gold, true);
	Text(PC->ServerAddresses.IsEmpty() ? FString(TEXT("No network found. Turn on Wi-Fi, then start the server again."))
		: TEXT("Join address:  ") + PC->ServerAddresses, CX, 230 * S, 1.6f, FLinearColor::White, true);
	// The server's own seat is not a player.
	Text(FString::Printf(TEXT("Players connected:  %d"), FMath::Max(GS->PlayerArray.Num() - 1, 0)), CX, 310 * S, 1.6f, FLinearColor::White, true);
	Text(FString::Printf(TEXT("%s,  %s,  %d:%02d left"), MapName(GS->MapId), ModeName(GS->ModeId), GS->TimeLeft / 60, GS->TimeLeft % 60), CX, 380 * S, 1.2f, Dim, true);
	for (int32 i = 0; i < GS->Feed.Num(); i++) Text(GS->Feed[i], CX, (440 + 28 * i) * S, 0.9f, Dim, true);
	Button(TEXT("leave"), TEXT("Stop server"), 640 * S);
	Text(TEXT("Keep this app on screen and the phone charging. Players on the same Wi-Fi join with the address above."), CX, 730 * S, 0.9f, Dim, true);
}

void AIronHud::Keypad(const UIronGameInstance* GI)
{
	const float CX = Canvas->ClipX / 2;
	Text(TEXT("Host address"), CX, 240 * S, 1.6f, Gold, true);
	Text(GI->Address + TEXT("_"), CX, 300 * S, 2.f, FLinearColor::White, true);
	static const TCHAR* Keys[] = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6"), TEXT("7"), TEXT("8"), TEXT("9"), TEXT("."), TEXT("0"), TEXT("del") };
	for (int32 i = 0; i < 12; i++)
		Box(FString(TEXT("key:")) + Keys[i], Keys[i], CX + (i % 3 * 130 - 190) * S, (370 + i / 3 * 80) * S, 120 * S, 64 * S);
	Box(TEXT("keydone"), TEXT("Done"), CX - 190 * S, 700 * S, 380 * S, 64 * S);
}

void AIronHud::Circle(FVector2D At, float R, FLinearColor Color, const FString& Label)
{
	for (int32 i = 0; i < 32; i++)
	{
		const float A = i * PI / 16, B = (i + 1) * PI / 16;
		DrawLine(At.X + FMath::Cos(A) * R, At.Y + FMath::Sin(A) * R, At.X + FMath::Cos(B) * R, At.Y + FMath::Sin(B) * R, Color, 3 * S);
	}
	if (!Label.IsEmpty()) Text(Label, At.X, At.Y - 14 * S, 1.f, Color, true);
}

void AIronHud::TouchControls(AIronController* PC)
{
	const FTouchPads Pads(Canvas->ClipX, Canvas->ClipY);
	const FLinearColor Faint(1, 1, 1, 0.55f);
	Circle(Pads.Stick, Pads.StickR, Faint, FString());
	Circle(Pads.Stick + PC->Stick * Pads.StickR, 45 * S, Gold, FString());
	Circle(Pads.Fire, Pads.FireR, FLinearColor(1, 0.35f, 0.25f, 0.85f), TEXT("FIRE"));
	Circle(Pads.Zoom, Pads.ZoomR, PC->bZoom ? Gold : Faint, TEXT("SIGHT"));
	Circle(Pads.Pause, Pads.PauseR, Faint, TEXT("II"));
}

void AIronHud::Game(AIronController* PC, AIronGameState* GS)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY, CX = W / 2, CY = H / 2;
	AIronTank* Me = Cast<AIronTank>(PC->GetPawn());
	if (GS->ModeId == 1)
	{
		Text(FString::Printf(TEXT("RED %d"), GS->RedScore), CX - 130 * S, 16 * S, 1.6f, FLinearColor(1, 0.3f, 0.2f), true);
		Text(FString::Printf(TEXT("BLUE %d"), GS->BlueScore), CX + 130 * S, 16 * S, 1.6f, FLinearColor(0.35f, 0.65f, 1), true);
	}
	Text(FString::Printf(TEXT("%d:%02d"), GS->TimeLeft / 60, GS->TimeLeft % 60), CX, 16 * S, 1.6f, FLinearColor::White, true);
	for (int32 i = 0; i < GS->Feed.Num(); i++) Text(GS->Feed[i], 20 * S, (20 + 26 * i) * S, 0.9f, Dim);

	if (Me)
	{
		if (Me->HurtFlash > 0) DrawRect(FLinearColor(0.6f, 0, 0, Me->HurtFlash * 0.5f), 0, 0, W, H);
		// Crosshair: centre is where you want to hit, the circle is where the gun points now.
		const float C = 14 * S;
		DrawLine(CX - C, CY, CX - 4, CY, Gold, 2); DrawLine(CX + 4, CY, CX + C, CY, Gold, 2);
		DrawLine(CX, CY - C, CX, CY - 4, Gold, 2); DrawLine(CX, CY + 4, CX, CY + C, Gold, 2);
		const float Range = FMath::Clamp(float(FVector::Dist(Me->MuzzleLocation(), Me->AimPoint)), 500.f, 20000.f);
		const float T = Range / ShellSpeed;
		const FVector Land = Me->MuzzleLocation() + Me->GunDirection() * ShellSpeed * T - FVector(0, 0, 0.5f * Gravity * T * T);
		const FVector P = Project(Land, false);
		if (P.Z > 0)
			for (int32 i = 0; i < 16; i++)
			{
				const float A = i * PI / 8, B = (i + 1) * PI / 8, R = 18 * S;
				DrawLine(P.X + FMath::Cos(A) * R, P.Y + FMath::Sin(A) * R, P.X + FMath::Cos(B) * R, P.Y + FMath::Sin(B) * R, FLinearColor(0.4f, 1, 0.4f), 1.5f);
			}
		if (Me->HitMarker > 0)
		{
			const FLinearColor Col = Me->HitMarker > 0.4f ? FLinearColor(1, 0.2f, 0.1f) : FLinearColor::White;
			for (int32 sx = -1; sx <= 1; sx += 2)
				for (int32 sy = -1; sy <= 1; sy += 2) DrawLine(CX + sx * 10 * S, CY + sy * 10 * S, CX + sx * 24 * S, CY + sy * 24 * S, Col, 3);
		}
		DrawRect(Panel, 20 * S, H - 120 * S, 360 * S, 100 * S);
		Text(FString::Printf(TEXT("ARMOUR %.0f"), Me->Health), 34 * S, H - 112 * S, 1.1f, FLinearColor::White);
		DrawRect(FLinearColor(0.15f, 0.15f, 0.15f), 34 * S, H - 84 * S, 320 * S, 12 * S);
		DrawRect(Me->Health > 35 ? FLinearColor(0.3f, 0.8f, 0.3f) : FLinearColor(0.9f, 0.25f, 0.15f), 34 * S, H - 84 * S, 320 * S * Me->Health / 100, 12 * S);
		const float Ready = 1 - Me->ReloadLeft() / Me->ReloadTime();
		Text(Ready >= 1 ? TEXT("CANNON READY") : TEXT("LOADING..."), 34 * S, H - 66 * S, 0.9f, Ready >= 1 ? Gold : Dim);
		DrawRect(Gold, 34 * S, H - 38 * S, 320 * S * Ready, 8 * S);
		Text(FString::Printf(TEXT("%.0f km/h    kills %d"), FMath::Abs(Me->Speed()) * 0.036f, Me->Kills), 400 * S, H - 50 * S, 1.f, Dim);
		Radar(GS, Me, PC->CamYaw);
		if (Me->bDead) Text(TEXT("Your tank was destroyed. Respawning..."), CX, CY - 120 * S, 1.8f, FLinearColor(1, 0.4f, 0.3f), true);

		// Names over tanks.
		for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
		{
			if (*It == Me || It->bDead) continue;
			const bool bFriend = Me->Team && It->Team == Me->Team;
			if (!bFriend && !PC->LineOfSightTo(*It)) continue;
			const FVector L = Project(It->GetActorLocation() + FVector(0, 0, 220), false);
			if (L.Z <= 0) continue;
			Text(It->TankName, L.X, L.Y - 22 * S, 0.8f, bFriend ? FLinearColor(0.4f, 1, 0.4f) : FLinearColor(1, 0.55f, 0.45f), true);
			DrawRect(FLinearColor(0, 0, 0, 0.7f), L.X - 40 * S, L.Y, 80 * S, 5 * S);
			DrawRect(bFriend ? FLinearColor(0.3f, 0.8f, 0.3f) : FLinearColor(0.9f, 0.25f, 0.15f), L.X - 40 * S, L.Y, 80 * S * It->Health / 100, 5 * S);
		}
	}
	else Text(TEXT("Joining the battle..."), CX, CY, 1.6f, Gold, true);

	if (PC->bTouch && Me && !PC->bPaused) TouchControls(PC);
	const FLinearColor Red(1, 0.3f, 0.2f), Blue(0.35f, 0.65f, 1);
	if (!GS->Winner.IsEmpty())
	{
		// Whether that is good news for this player.
		if (Me)
		{
			const bool bDraw = GS->Winner == TEXT("Draw!");
			const bool bWon = GS->ModeId == 1 ? GS->Winner.StartsWith(Me->Team == 1 ? TEXT("Red") : TEXT("Blue")) : GS->Winner == Me->TankName + TEXT(" wins!");
			Text(bDraw ? TEXT("DRAW") : bWon ? TEXT("YOU WIN") : TEXT("YOU LOSE"), CX, 56 * S, 4.f, bDraw ? Gold : bWon ? FLinearColor(0.4f, 1, 0.4f) : Red, true);
		}
		Text(GS->Winner, CX, 168 * S, 2.f, Gold, true);
	}
	else if (GS->ModeId == 1 && Me && Me->Team)
		Text(Me->Team == 1 ? TEXT("YOUR TEAM: RED") : TEXT("YOUR TEAM: BLUE"), CX, 54 * S, 1.1f, Me->Team == 1 ? Red : Blue, true);
	const UIronGameInstance* GI = PC->GetGameInstance<UIronGameInstance>();
	if (PC->IsInputKeyDown(EKeys::Tab) || (GI && PC->PadDown(GI->Pad.Keys[FPadSetup::Scores])) || !GS->Winner.IsEmpty()) Scores(GS, Me);
	if (PC->bPaused && PC->bPadSetup)
	{
		DrawRect(Panel, 0, 0, W, H);
		PadScreen(PC);
	}
	else if (PC->bPaused)
	{
		DrawRect(Panel, 0, 0, W, H);
		Text(TEXT("PAUSED (the battle goes on)"), CX, H * 0.22f, 2.f, Gold, true);
		Button(TEXT("resume"), TEXT("Resume"), H * 0.34f);
		float Y = H * 0.34f + 60 * S;
		if (!PC->bTouch) { Button(TEXT("padsetup"), TEXT("Controller setup"), Y); Y += 60 * S; }
		Button(TEXT("leave"), TEXT("Leave to main menu"), Y);
		Button(TEXT("quit"), TEXT("Quit game"), Y + 60 * S);
		Text(PC->bTouch ? TEXT("Left stick drives. Drag anywhere else to aim. FIRE shoots, SIGHT looks through the gun.")
			: PC->bPad ? TEXT("Controller: one stick drives, the other aims. Buttons are listed under Controller setup.")
			: TEXT("W/S drive   A/D turn   Mouse aim   Left click or Space fire   Right click gun sight   Tab scores"), CX, H * 0.34f + 260 * S, 1.f, Dim, true);
	}
}

void AIronHud::Scores(AIronGameState* GS, AIronTank* Me)
{
	TArray<AIronTank*> All;
	for (TActorIterator<AIronTank> It(GetWorld()); It; ++It) All.Add(*It);
	All.Sort([](const AIronTank& A, const AIronTank& B) { return A.Kills > B.Kills; });
	const float W = 560 * S, X = Canvas->ClipX / 2 - W / 2, Y = 230 * S;
	DrawRect(Panel, X, Y, W, (All.Num() * 28 + 50) * S);
	Text(TEXT("Tank"), X + 20 * S, Y + 10 * S, 1.f, Gold);
	Text(TEXT("Kills    Deaths"), X + 370 * S, Y + 10 * S, 1.f, Gold);
	for (int32 i = 0; i < All.Num(); i++)
	{
		const AIronTank* T = All[i];
		const FLinearColor C = T == Me ? Gold : T->Team == 1 ? FLinearColor(1, 0.5f, 0.4f) : T->Team == 2 ? FLinearColor(0.5f, 0.75f, 1) : FLinearColor::White;
		const float RY = Y + (44 + 28 * i) * S;
		Text(T->TankName, X + 20 * S, RY, 0.95f, C);
		Text(FString::FromInt(T->Kills), X + 390 * S, RY, 0.95f, C);
		Text(FString::FromInt(T->Deaths), X + 480 * S, RY, 0.95f, C);
	}
}

void AIronHud::Radar(AIronGameState* GS, AIronTank* Me, float Yaw)
{
	const float R = 110 * S, CX = Canvas->ClipX - R - 20 * S, CY = Canvas->ClipY - R - 20 * S, Range = 7000;
	DrawRect(Panel, CX - R, CY - R, 2 * R, 2 * R);
	const FVector Me3 = Me->GetActorLocation();
	// Heading up: rotate the world by the camera yaw.
	auto Plot = [&](float X, float Y, float Size, FLinearColor C)
	{
		const FVector L = FRotator(0, -Yaw, 0).RotateVector(FVector(X - Me3.X, Y - Me3.Y, 0));
		const float PX = L.Y / Range * R, PY = -L.X / Range * R;
		if (FMath::Abs(PX) < R - Size && FMath::Abs(PY) < R - Size) DrawRect(C, CX + PX - Size / 2, CY + PY - Size / 2, Size, Size);
	};
	if (GS->Arena)
		for (const FBox2D& B : GS->Arena->Footprints)
			Plot(B.GetCenter().X, B.GetCenter().Y, FMath::Max(3.f, float(B.GetSize().X) / Range * R * 0.8f), FLinearColor(0.4f, 0.4f, 0.38f, 0.8f));
	for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
	{
		if (It->bDead || *It == Me) continue;
		const FVector P = It->GetActorLocation();
		Plot(P.X, P.Y, 8 * S, Me->Team && It->Team == Me->Team ? FLinearColor(0.15f, 0.45f, 1) : FLinearColor(1, 0.25f, 0.2f));
	}
	Plot(Me3.X, Me3.Y, 9 * S, FLinearColor::White);
}
