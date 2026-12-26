#pragma once

#include "IronCommon.h"
#include "GameFramework/Actor.h"
#include "IronShell.generated.h"

class AIronTank;

/** A tank shell. Every machine flies its own; only the server's one does damage. */
UCLASS()
class AShell : public AActor
{
	GENERATED_BODY()
public:
	AShell();
	virtual void Tick(float DeltaSeconds) override;
	FVector Velocity = FVector::ZeroVector;
	TWeakObjectPtr<AIronTank> Shooter;
	bool bLive = false;

private:
	void Burst(const FVector& At, AIronTank* Direct);
	float Age = 0;
};

void SpawnShell(UWorld* World, AIronTank* Shooter, const FVector& Origin, const FVector& Dir, bool bLive);
