#pragma once

#include "IronCommon.h"
#include "GameFramework/Actor.h"
#include "IronFx.generated.h"

class UPointLightComponent;
class UAudioComponent;
class USoundWaveProcedural;

enum class ESound : uint8 { Cannon, Explosion, Clank, Ready, Count };

/** All sound is synthesised at run time. */
struct FSfx
{
	static void Play(UWorld* World, ESound Sound, const FVector& At, float Volume = 1.f);
	/** A looping diesel rumble attached to a tank; change its pitch with speed. */
	static UAudioComponent* StartEngine(USceneComponent* Parent, float Volume);
};

/** Short lived particles made of spheres: flashes, fireballs, smoke, dust and debris. */
UCLASS()
class AFx : public AActor
{
	GENERATED_BODY()
public:
	AFx();
	virtual void Tick(float DeltaSeconds) override;

	static void MuzzleFlash(UWorld* W, const FVector& At, const FVector& Dir);
	static void Explosion(UWorld* W, const FVector& At, float Scale);
	static void Puff(UWorld* W, const FVector& At, FLinearColor Color, float Size, float Life);

private:
	struct FPiece
	{
		UStaticMeshComponent* Mesh = nullptr;
		UMaterialInstanceDynamic* Mat = nullptr;
		FVector Velocity = FVector::ZeroVector;
		float Life = 1, Age = 0, Start = 1, End = 1, Fall = 0, Opacity = 0;
	};
	void Add(const FVector& At, float Start, float End, float Life, const FVector& Vel, UMaterialInstanceDynamic* Mat, float Opacity, float Fall = 0, bool bCube = false);
	static AFx* Make(UWorld* W, const FVector& At);

	TArray<FPiece> Pieces;
	UPROPERTY() UPointLightComponent* Light = nullptr;
	float LightStart = 0, Age = 0;
};
