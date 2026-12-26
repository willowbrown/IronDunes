#include "IronShell.h"
#include "IronArena.h"
#include "IronFx.h"
#include "IronGame.h"
#include "IronTank.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AShell::AShell()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void SpawnShell(UWorld* World, AIronTank* Shooter, const FVector& Origin, const FVector& Dir, bool bLive)
{
	AShell* S = World->SpawnActor<AShell>(Origin - Dir * 470.f, Dir.Rotation());
	if (!S) return;
	S->Velocity = Dir * ShellSpeed;
	S->Shooter = Shooter;
	S->bLive = bLive;
	if (World->GetNetMode() == NM_DedicatedServer) return;
	// Glowing tracer.
	UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(S);
	M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	M->SetMaterial(0, MakeGlow(S, FLinearColor(30, 14, 3)));
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetCastShadow(false);
	M->SetupAttachment(S->GetRootComponent());
	M->RegisterComponent();
	M->SetRelativeScale3D(FVector(1.6f, 0.14f, 0.14f));
}

void AShell::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AIronGameState* GS = GetWorld()->GetGameState<AIronGameState>();
	Age += DeltaSeconds;
	if (!GS || !GS->Arena || Age > 5) { Destroy(); return; }

	const FVector From = GetActorLocation();
	Velocity.Z -= Gravity * DeltaSeconds;
	const FVector To = From + Velocity * DeltaSeconds;

	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	Obj.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Q;
	if (Shooter.IsValid()) Q.AddIgnoredActor(Shooter.Get());
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, From, To, Obj, Q))
	{
		Burst(Hit.ImpactPoint, Cast<AIronTank>(Hit.GetActor()));
		return;
	}
	if (To.Z <= GS->Arena->HeightAt(To.X, To.Y))
	{
		Burst(FVector(To.X, To.Y, GS->Arena->HeightAt(To.X, To.Y) + 20), nullptr);
		return;
	}
	SetActorLocationAndRotation(To, Velocity.Rotation());
}

void AShell::Burst(const FVector& At, AIronTank* Direct)
{
	AFx::Explosion(GetWorld(), At, Direct ? 0.8f : 1.f);
	FSfx::Play(GetWorld(), ESound::Explosion, At, 0.7f);
	if (bLive)
	{
		AIronTank* By = Shooter.Get();
		if (Direct)
		{
			// Side and rear armour is thinner.
			const float Facing = FVector::DotProduct(Velocity.GetSafeNormal2D(), Direct->GetActorForwardVector().GetSafeNormal2D());
			Direct->ServerDamage(Facing > 0.5f ? 50.f : Facing > -0.5f ? 40.f : 30.f, By);
		}
		for (TActorIterator<AIronTank> It(GetWorld()); It; ++It)
		{
			if (*It == Direct) continue;
			const float D = FVector::Dist(It->GetActorLocation(), At) - 200.f;
			if (D < 450.f) It->ServerDamage(22.f * (1.f - FMath::Max(0.f, D) / 450.f), By);
		}
	}
	Destroy();
}
