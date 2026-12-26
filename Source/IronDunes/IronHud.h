#pragma once

#include "IronCommon.h"
#include "GameFramework/HUD.h"
#include "IronHud.generated.h"

class AIronTank;
class AIronGameState;
class AIronController;

UCLASS()
class AIronHud : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
	FString ButtonAt(float X, float Y) const;

private:
	void Text(const FString& S, float X, float Y, float Scale, FLinearColor Color, bool bCenter = false);
	void Button(const FString& Id, const FString& Label, float Y);
	void Menu(AIronController* PC);
	void Game(AIronController* PC, AIronGameState* GS);
	void Scores(AIronGameState* GS, AIronTank* Me);
	void Radar(AIronGameState* GS, AIronTank* Me, float Yaw);

	float S = 1;
	TArray<TPair<FString, FBox2D>> Buttons;
};
