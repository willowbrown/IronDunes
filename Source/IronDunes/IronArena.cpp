#include "IronArena.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/ExponentialHeightFogComponent.h"

UMaterialInstanceDynamic* MakeSurface(UObject* Outer, bool bLocal, const TCHAR* Tex, FLinearColor Tint, float Tile, float Metal, float RoughScale)
{
	UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, bLocal ? TEXT("/Game/Materials/M_Tank.M_Tank") : TEXT("/Game/Materials/M_World.M_World"));
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Parent, Outer);
	if (!M) return nullptr;
	const TCHAR* Kinds[] = { TEXT("D"), TEXT("N"), TEXT("R") };
	const TCHAR* Params[] = { TEXT("TexD"), TEXT("TexN"), TEXT("TexR") };
	for (int32 i = 0; i < 3; i++)
	{
		const FString Path = FString::Printf(TEXT("/Game/Textures/T_%s_%s.T_%s_%s"), Tex, Kinds[i], Tex, Kinds[i]);
		if (UTexture* T = LoadObject<UTexture>(nullptr, *Path)) M->SetTextureParameterValue(Params[i], T);
	}
	M->SetVectorParameterValue(TEXT("Tint"), Tint);
	M->SetScalarParameterValue(TEXT("Tile"), Tile);
	M->SetScalarParameterValue(TEXT("Metal"), Metal);
	M->SetScalarParameterValue(TEXT("RoughScale"), RoughScale);
	return M;
}

UMaterialInstanceDynamic* MakeGlow(UObject* Outer, FLinearColor Color)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Glow.M_Glow")), Outer);
	if (M) M->SetVectorParameterValue(TEXT("Color"), Color);
	return M;
}

UMaterialInstanceDynamic* MakeSmoke(UObject* Outer, FLinearColor Color, float Opacity)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Smoke.M_Smoke")), Outer);
	if (M)
	{
		M->SetVectorParameterValue(TEXT("Color"), Color);
		M->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	}
	return M;
}

AArena::AArena()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = true;
}

float AArena::Height(EMapKind Kind, float X, float Y)
{
	if (Kind == EMapKind::City) return 0.f;
	const float Edge = FMath::Clamp((FMath::Max(FMath::Abs(X), FMath::Abs(Y)) - ArenaHalf) / 4000.f, 0.f, 1.f);
	const float Big = FMath::PerlinNoise2D(FVector2D(X / 5200.f + 7.3f, Y / 5200.f + 1.9f));
	const float Small = FMath::PerlinNoise2D(FVector2D(X / 1900.f + 3.1f, Y / 1900.f + 9.7f));
	const float Amp = Kind == EMapKind::Desert ? 260.f : 150.f;
	// Hills or dunes rise beyond the battle area to close off the horizon.
	return Big * Amp + Small * Amp * 0.25f + Edge * (1400.f + 900.f * Big);
}

void AArena::Build(EMapKind InMap, int32 Seed)
{
	Map = InMap;
	FRandomStream R(Seed);
	BuildSky();
	BuildGround();
	if (Map == EMapKind::Desert) BuildDesert(R);
	else if (Map == EMapKind::Field) BuildField(R);
	else BuildCity(R);
	LowRocks.Commit(NewMesh(true), 0, Map == EMapKind::City
		? MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.75f, 0.7f, 0.64f), 220.f)
		: MakeSurface(this, false, TEXT("grassrock"), Map == EMapKind::Desert ? FLinearColor(1.55f, 1.1f, 0.72f) : FLinearColor(0.85f, 0.85f, 0.85f), 520.f), true);
}

UProceduralMeshComponent* AArena::NewMesh(bool bGround)
{
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this);
	M->bUseComplexAsSimpleCollision = true;
	M->SetupAttachment(RootComponent);
	M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	// Tanks test against WorldDynamic (obstacles) and never against the ground.
	M->SetCollisionObjectType(bGround ? ECC_WorldStatic : ECC_WorldDynamic);
	M->SetCollisionResponseToAllChannels(ECR_Block);
	M->RegisterComponent();
	return M;
}

void AArena::BuildSky()
{
	UWorld* W = GetWorld();
	const float Pitch = Map == EMapKind::Desert ? -48.f : Map == EMapKind::Field ? -38.f : -42.f;
	ADirectionalLight* Sun = W->SpawnActor<ADirectionalLight>(FVector(0, 0, 3000), FRotator(Pitch, 35, 0));
	UDirectionalLightComponent* SunC = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
	SunC->SetMobility(EComponentMobility::Movable);
	SunC->SetIntensity(Map == EMapKind::Desert ? 5.5f : 6.f);
	SunC->SetLightColor(Map == EMapKind::Desert ? FLinearColor(1.f, 0.93f, 0.82f) : FLinearColor(1.f, 0.96f, 0.9f));
	SunC->SetAtmosphereSunLight(true);
	SunC->DynamicShadowDistanceMovableLight = 14000.f;
	SunC->MarkRenderStateDirty();

	USkyAtmosphereComponent* Atmo = NewObject<USkyAtmosphereComponent>(this);
	Atmo->SetupAttachment(RootComponent);
	Atmo->RegisterComponent();
	if (W->GetFeatureLevel() <= ERHIFeatureLevel::ES3_1)
	{
		// Phones draw the atmosphere only on a dome around the battlefield.
		UStaticMeshComponent* Dome = NewObject<UStaticMeshComponent>(this);
		Dome->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		Dome->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Sky.M_Sky")));
		Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dome->SetCastShadow(false);
		Dome->SetWorldScale3D(FVector(4000));
		Dome->SetupAttachment(RootComponent);
		Dome->RegisterComponent();
	}
	UVolumetricCloudComponent* Cloud = NewObject<UVolumetricCloudComponent>(this);
	Cloud->SetupAttachment(RootComponent);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
		Cloud->SetMaterial(M);
	Cloud->RegisterComponent();

	ASkyLight* Sky = W->SpawnActor<ASkyLight>(FVector(0, 0, 3000), FRotator::ZeroRotator);
	USkyLightComponent* SkyC = Sky->GetLightComponent();
	SkyC->SetMobility(EComponentMobility::Movable);
	SkyC->bRealTimeCapture = true;
	SkyC->SetIntensity(1.1f);
	SkyC->MarkRenderStateDirty();

	AExponentialHeightFog* Fog = W->SpawnActor<AExponentialHeightFog>(FVector(0, 0, 0), FRotator::ZeroRotator);
	Fog->GetComponent()->SetFogDensity(Map == EMapKind::Desert ? 0.012f : 0.008f);
	Fog->GetComponent()->SetFogHeightFalloff(0.15f);
	Fog->GetComponent()->SetStartDistance(3000.f);
}

void AArena::BuildGround()
{
	const int32 N = 176;
	const float Half = ArenaHalf + 7000.f, Step = 2 * Half / N;
	TArray<FVector> V, Nm;
	TArray<int32> T;
	for (int32 j = 0; j <= N; j++)
		for (int32 i = 0; i <= N; i++)
		{
			const float X = -Half + i * Step, Y = -Half + j * Step;
			V.Add(FVector(X, Y, HeightAt(X, Y)));
			Nm.Add(FVector(HeightAt(X - 50, Y) - HeightAt(X + 50, Y), HeightAt(X, Y - 50) - HeightAt(X, Y + 50), 100.f).GetSafeNormal());
		}
	for (int32 j = 0; j < N; j++)
		for (int32 i = 0; i < N; i++)
		{
			const int32 A = j * (N + 1) + i, B = A + 1, C = A + N + 1, D = C + 1;
			T.Append({ A, C, B, B, C, D });
		}
	UMaterialInterface* Mat =
		Map == EMapKind::Desert ? MakeSurface(this, false, TEXT("sand"), FLinearColor(1.1f, 0.98f, 0.82f), 600.f) :
		Map == EMapKind::Field ? MakeSurface(this, false, TEXT("grassrock"), FLinearColor(0.8f, 1.05f, 0.6f), 900.f) :
		MakeSurface(this, false, TEXT("asphalt"), FLinearColor::White, 700.f);
	UProceduralMeshComponent* M = NewMesh(true);
	M->CreateMeshSection_LinearColor(0, V, T, Nm, {}, {}, {}, true);
	M->SetMaterial(0, Mat);
}

