#pragma once

#include "IronCommon.h"
#include "GameFramework/HUD.h"
#include "IronHud.generated.h"

class AIronTank;
class AIronGameState;
class AIronController;

/** Where the on-screen controls of phones and tablets sit, for drawing them and for reading fingers. */
struct FTouchPads
{
	FVector2D Stick, Fire, Zoom, Pause;
	float StickR, FireR, ZoomR, PauseR;
	FTouchPads(float W, float H)
	{
		const float S = H / 900.f;
		Stick = FVector2D(200 * S, H - 290 * S); StickR = 130 * S;
		Fire = FVector2D(W - 170 * S, H - 360 * S); FireR = 85 * S;
		Zoom = FVector2D(W - 170 * S, H - 560 * S); ZoomR = 60 * S;
		Pause = FVector2D(W - 70 * S, 60 * S); PauseR = 40 * S;
	}
};

UCLASS()
class AIronHud : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
	FString ButtonAt(float X, float Y) const;
	const TArray<TPair<FString, FBox2D>>& AllButtons() const { return Buttons; }

private:
	void Text(const FString& S, float X, float Y, float Scale, FLinearColor Color, bool bCenter = false);
	void Button(const FString& Id, const FString& Label, float Y);
	void Box(const FString& Id, const FString& Label, float X, float Y, float W, float H);
	void Keypad(const class UIronGameInstance* GI);
	void Circle(FVector2D At, float R, FLinearColor Color, const FString& Label);
	void TouchControls(AIronController* PC);
	void Server(AIronController* PC, AIronGameState* GS);
	void Menu(AIronController* PC);
	void PadScreen(AIronController* PC);
	void Game(AIronController* PC, AIronGameState* GS);
	void Scores(AIronGameState* GS, AIronTank* Me);
	void Radar(AIronGameState* GS, AIronTank* Me, float Yaw);

	float S = 1;
	TArray<TPair<FString, FBox2D>> Buttons;
};
