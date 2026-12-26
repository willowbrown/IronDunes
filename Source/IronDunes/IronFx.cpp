#include "IronFx.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "Sound/SoundAttenuation.h"

static constexpr int32 Rate = 22050;

static TArray<int16> Synth(ESound S)
{
	const float Len = S == ESound::Cannon ? 1.4f : S == ESound::Explosion ? 2.0f : S == ESound::Clank ? 0.45f : 0.18f;
	TArray<int16> Out;
	Out.SetNumUninitialized(int32(Len * Rate));
	FRandomStream R(int32(S) + 11);
	float Low = 0;
	for (int32 i = 0; i < Out.Num(); i++)
	{
		const float T = i / float(Rate), Noise = R.FRandRange(-1.f, 1.f);
		float V = 0;
		switch (S)
		{
		case ESound::Cannon:
			Low += (Noise - Low) * FMath::Max(0.03f, 0.6f * FMath::Exp(-T * 9));
			V = Low * 2.2f * FMath::Exp(-T * 3.5f) + FMath::Sin(2 * PI * (60 - 20 * T) * T) * FMath::Exp(-T * 5);
			break;
		case ESound::Explosion:
			Low += (Noise - Low) * (0.04f + 0.3f * FMath::Exp(-T * 6));
			V = Low * 2.8f * FMath::Exp(-T * 2.2f) + 0.6f * FMath::Sin(2 * PI * 38 * T) * FMath::Exp(-T * 3);
			break;
		case ESound::Clank:
			V = (FMath::Sin(2 * PI * 523 * T) + 0.7f * FMath::Sin(2 * PI * 1371 * T) + 0.5f * Noise * FMath::Exp(-T * 40)) * 0.45f * FMath::Exp(-T * 10);
			break;
		default:
			V = 0.4f * FMath::Sin(2 * PI * (T < 0.08f ? 660 : 990) * T) * FMath::Exp(-T * 6);
			break;
		}
		Out[i] = int16(FMath::Clamp(V, -1.f, 1.f) * 30000);
	}
	return Out;
}

static USoundAttenuation* Attenuation()
{
	static TWeakObjectPtr<USoundAttenuation> A;
	if (!A.IsValid())
	{
		A = NewObject<USoundAttenuation>();
		A->AddToRoot();
		A->Attenuation.AttenuationShapeExtents = FVector(900);
		A->Attenuation.FalloffDistance = 12000;
		A->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	}
	return A.Get();
}

static USoundWaveProcedural* Wave(const TArray<int16>& Pcm)
{
	USoundWaveProcedural* W = NewObject<USoundWaveProcedural>();
	W->SetSampleRate(Rate);
	W->NumChannels = 1;
	W->Duration = Pcm.Num() / float(Rate);
	W->bLooping = false;
	W->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	return W;
}

void FSfx::Play(UWorld* World, ESound Sound, const FVector& At, float Volume)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;
	static TArray<int16> Cache[int32(ESound::Count)];
	TArray<int16>& Pcm = Cache[int32(Sound)];
	if (Pcm.Num() == 0) Pcm = Synth(Sound);
	UGameplayStatics::PlaySoundAtLocation(World, Wave(Pcm), At, Volume, FMath::FRandRange(0.93f, 1.07f), 0.f, Attenuation());
}

UAudioComponent* FSfx::StartEngine(USceneComponent* Parent, float Volume)
{
	if (!Parent->GetWorld() || Parent->GetWorld()->GetNetMode() == NM_DedicatedServer) return nullptr;
	static TArray<int16> Loop;
	if (Loop.Num() == 0)
	{
		// One second of whole cycles so it repeats without a click.
		FRandomStream R(5);
		float Low = 0;
		Loop.SetNumUninitialized(Rate);
		for (int32 i = 0; i < Rate; i++)
		{
			const float T = i / float(Rate);
			Low += (R.FRandRange(-1.f, 1.f) - Low) * 0.08f;
			const float Saw = FMath::Frac(T * 38) * 2 - 1;
			const float V = 0.35f * Saw + 0.25f * FMath::Sin(2 * PI * 57 * T) + Low * (0.8f + 0.5f * FMath::Sin(2 * PI * 19 * T));
			Loop[i] = int16(FMath::Clamp(V * 0.6f, -1.f, 1.f) * 30000);
		}
	}
	USoundWaveProcedural* W = Wave(Loop);
	W->Duration = INDEFINITELY_LOOPING_DURATION;
	W->OnSoundWaveProceduralUnderflow.BindLambda([](USoundWaveProcedural* S, int32)
	{
		S->QueueAudio(reinterpret_cast<const uint8*>(Loop.GetData()), Loop.Num() * sizeof(int16));
	});
	return UGameplayStatics::SpawnSoundAttached(W, Parent, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
		true, Volume, 1.f, 0.f, Attenuation());
}

AFx::AFx()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AFx* AFx::Make(UWorld* W, const FVector& At)
{
	if (!W || W->GetNetMode() == NM_DedicatedServer) return nullptr;
	return W->SpawnActor<AFx>(At, FRotator::ZeroRotator);
}

void AFx::Add(const FVector& At, float Start, float End, float Life, const FVector& Vel, UMaterialInstanceDynamic* Mat, float Opacity, float Fall, bool bCube)
{
	UStaticMesh* Shape = LoadObject<UStaticMesh>(nullptr, bCube ? TEXT("/Engine/BasicShapes/Cube.Cube") : TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	FPiece P;
	P.Mesh = NewObject<UStaticMeshComponent>(this);
	P.Mesh->SetStaticMesh(Shape);
	P.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	P.Mesh->SetCastShadow(false);
	P.Mesh->SetMaterial(0, Mat);
	P.Mesh->SetupAttachment(RootComponent);
	P.Mesh->RegisterComponent();
	P.Mesh->SetWorldLocation(At);
	P.Mesh->SetWorldScale3D(FVector(Start / 100));
	P.Mat = Mat; P.Velocity = Vel; P.Life = Life; P.Start = Start; P.End = End; P.Fall = Fall; P.Opacity = Opacity;
	Pieces.Add(P);
}

void AFx::MuzzleFlash(UWorld* W, const FVector& At, const FVector& Dir)
{
	AFx* F = Make(W, At);
	if (!F) return;
	for (int32 i = 0; i < 4; i++)
		F->Add(At + Dir * i * 55, 90 - i * 14, 160 - i * 25, 0.09f, Dir * 400, MakeGlow(F, FLinearColor(25, 11, 3)), 0);
	for (int32 i = 0; i < 7; i++)
		F->Add(At + Dir * 40, 60, 320, FMath::FRandRange(0.8f, 1.6f), Dir * FMath::FRandRange(100.f, 700.f) + FMath::VRand() * 120, MakeSmoke(F, FLinearColor(0.3f, 0.28f, 0.26f), 0.6f), 0.6f);
	F->Light = NewObject<UPointLightComponent>(F);
	F->Light->SetupAttachment(F->RootComponent);
	F->Light->RegisterComponent();
	F->Light->SetLightColor(FLinearColor(1.f, 0.6f, 0.25f));
	F->Light->SetAttenuationRadius(1800);
	F->LightStart = 30000;
}

void AFx::Explosion(UWorld* W, const FVector& At, float Scale)
{
	AFx* F = Make(W, At);
	if (!F) return;
	for (int32 i = 0; i < 6; i++)
		F->Add(At + FMath::VRand() * 70 * Scale, 80 * Scale, FMath::FRandRange(280.f, 440.f) * Scale, FMath::FRandRange(0.18f, 0.4f), FMath::VRand() * 200, MakeGlow(F, FLinearColor(18, FMath::FRandRange(4.f, 9.f), 1)), 0);
	for (int32 i = 0; i < 12; i++)
	{
		FVector V = FMath::VRand() * 220 * Scale;
		V.Z = FMath::Abs(V.Z) + 90;
		F->Add(At + FMath::VRand() * 80 * Scale, 120 * Scale, FMath::FRandRange(350.f, 600.f) * Scale, FMath::FRandRange(1.5f, 3.f), V, MakeSmoke(F, FLinearColor(0.09f, 0.08f, 0.07f), 0.75f), 0.75f);
	}
	for (int32 i = 0; i < 16; i++)
	{
		FVector V = FMath::VRand() * 900;
		V.Z = FMath::Abs(V.Z) + 300;
		F->Add(At, FMath::FRandRange(8.f, 26.f) * Scale, 6, FMath::FRandRange(0.6f, 1.3f), V, MakeGlow(F, FLinearColor(3, 1, 0.2f)), 0, 980, true);
	}
	F->Light = NewObject<UPointLightComponent>(F);
	F->Light->SetupAttachment(F->RootComponent);
	F->Light->RegisterComponent();
	F->Light->SetLightColor(FLinearColor(1.f, 0.55f, 0.2f));
	F->Light->SetAttenuationRadius(2500 * Scale);
	F->LightStart = 60000 * Scale;
}

void AFx::Puff(UWorld* W, const FVector& At, FLinearColor Color, float Size, float Life)
{
	if (AFx* F = Make(W, At))
		F->Add(At, Size * 0.4f, Size, Life, FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 90), MakeSmoke(F, Color, 0.45f), 0.45f);
}

void AFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Light) Light->SetIntensity(LightStart * FMath::Max(0.f, 1 - Age / 0.3f));
	bool bAlive = false;
	for (FPiece& P : Pieces)
	{
		if (!P.Mesh) continue;
		P.Age += DeltaSeconds;
		const float K = P.Age / P.Life;
		if (K >= 1) { P.Mesh->DestroyComponent(); P.Mesh = nullptr; continue; }
		bAlive = true;
		P.Velocity.Z -= P.Fall * DeltaSeconds;
		P.Velocity *= 1 - 0.8f * DeltaSeconds;
		P.Mesh->AddWorldOffset(P.Velocity * DeltaSeconds);
		P.Mesh->SetWorldScale3D(FVector(FMath::Lerp(P.Start, P.End, FMath::Sqrt(K)) / 100));
		if (P.Opacity > 0 && P.Mat) P.Mat->SetScalarParameterValue(TEXT("Opacity"), P.Opacity * (1 - K));
	}
	if (!bAlive) Destroy();
}
