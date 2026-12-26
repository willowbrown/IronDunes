// Everything standing on the battlefield: rocks, plants, buildings and street furniture.
#include "IronArena.h"
#include "IronFx.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"

/** Rocks no taller than this can be driven over. */
static constexpr float ClimbHeight = 260.f;

bool AArena::FarFromSpawns(float X, float Y, float Size) const
{
	// Spawns sit on a ring of radius 13500; keep it and the very centre clear.
	const float D = FVector2D(X, Y).Size();
	return D + Size < 12600.f && D - Size > 900.f;
}

float AArena::BoulderDepth(const FVector& Pos, float Yaw) const
{
	const float HalfX = 345.f, HalfY = 190.f;
	const FRotator Back(0, -Yaw, 0);
	float Depth = 0;
	for (const FVector& B : Boulders)
	{
		if (FMath::Square(B.X - Pos.X) + FMath::Square(B.Y - Pos.Y) > FMath::Square(B.Z + 400.f)) continue;
		const FVector L = Back.RotateVector(FVector(B.X - Pos.X, B.Y - Pos.Y, 0));
		const float AX = FMath::Abs(L.X), AY = FMath::Abs(L.Y);
		const float Distance = (AX < HalfX && AY < HalfY) ? -FMath::Min(HalfX - AX, HalfY - AY)
			: FMath::Sqrt(FMath::Square(FMath::Max(0.f, AX - HalfX)) + FMath::Square(FMath::Max(0.f, AY - HalfY)));
		Depth += FMath::Max(0.f, float(B.Z) - Distance);
	}
	return Depth;
}

float AArena::BarrelDepth(const FVector& Pos, float Yaw, float Reach) const
{
	const FVector2D Dir(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
	float Depth = 0;
	for (const FVector& B : Boulders)
	{
		// The nearest point of the barrel to the middle of the rock.
		const FVector2D To(B.X - Pos.X, B.Y - Pos.Y);
		const float Along = FMath::Clamp(float(FVector2D::DotProduct(To, Dir)), 0.f, Reach);
		Depth += FMath::Max(0.f, float(B.Z) - float((To - Dir * Along).Size()));
	}
	return Depth;
}

/** A weathered boulder: a subdivided icosahedron, roughened with noise and broken by a few flat faces. */
void AArena::Rock(FMeshBuilder& B, FRandomStream& R, float X, float Y, float Size, bool bFootprint)
{
	const float T = 1.618034f;
	TArray<FVector> V = { {-1, T, 0}, {1, T, 0}, {-1, -T, 0}, {1, -T, 0}, {0, -1, T}, {0, 1, T}, {0, -1, -T}, {0, 1, -T}, {T, 0, -1}, {T, 0, 1}, {-T, 0, -1}, {-T, 0, 1} };
	for (FVector& P : V) P.Normalize();
	TArray<int32> F = { 0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8, 3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1 };
	const int32 Levels = Size > 250 ? 3 : 2;
	for (int32 L = 0; L < Levels; L++)
	{
		TMap<uint64, int32> Mid;
		TArray<int32> Out;
		auto Half = [&](int32 A, int32 C)
		{
			const uint64 Key = (uint64(FMath::Min(A, C)) << 32) | FMath::Max(A, C);
			if (const int32* Found = Mid.Find(Key)) return *Found;
			const FVector P = (V[A] + V[C]).GetSafeNormal();
			return Mid.Add(Key, V.Add(P));
		};
		for (int32 i = 0; i < F.Num(); i += 3)
		{
			const int32 A = F[i], C = F[i + 1], D = F[i + 2], AC = Half(A, C), CD = Half(C, D), DA = Half(D, A);
			Out.Append({ A, AC, DA, C, CD, AC, D, DA, CD, AC, CD, DA });
		}
		F = MoveTemp(Out);
	}
	const FVector Seed(R.FRandRange(0.f, 50.f), R.FRandRange(0.f, 50.f), R.FRandRange(0.f, 50.f));
	const FVector Stretch(R.FRandRange(0.85f, 1.25f), R.FRandRange(0.85f, 1.25f), R.FRandRange(0.55f, 0.95f));
	FVector Cuts[5];
	float CutAt[5];
	for (int32 i = 0; i < 5; i++)
	{
		Cuts[i] = FVector(R.FRandRange(-1.f, 1.f), R.FRandRange(-1.f, 1.f), R.FRandRange(-0.2f, 1.f)).GetSafeNormal();
		CutAt[i] = R.FRandRange(0.68f, 0.95f);
	}
	const FVector Base(X, Y, HeightAt(X, Y) + Size * 0.25f);
	for (FVector& P : V)
	{
		const FVector N = P;
		float Rad = 1.f + 0.38f * FMath::PerlinNoise3D(N * 1.4f + Seed) + 0.17f * FMath::PerlinNoise3D(N * 3.3f + Seed) + 0.08f * FMath::PerlinNoise3D(N * 8.f + Seed);
		P = N * Rad;
		for (int32 i = 0; i < 5; i++)
		{
			const float Over = FVector::DotProduct(P, Cuts[i]) - CutAt[i];
			if (Over > 0) P -= Cuts[i] * Over * 0.9f;
		}
		P = Base + P * Stretch * Size;
	}
	TArray<FVector> Nm;
	Nm.SetNumZeroed(V.Num());
	for (int32 i = 0; i < F.Num(); i += 3)
	{
		FVector N = FVector::CrossProduct(V[F[i + 1]] - V[F[i]], V[F[i + 2]] - V[F[i]]);
		if (FVector::DotProduct(N, V[F[i]] + V[F[i + 1]] + V[F[i + 2]] - Base * 3) < 0) N = -N;
		for (int32 k = 0; k < 3; k++) Nm[F[i + k]] += N;
	}
	for (FVector& N : Nm) N.Normalize();
	float EX = 0, EY = 0, High = 0;
	for (const FVector& P : V)
	{
		EX = FMath::Max(EX, float(FMath::Abs(P.X - X)));
		EY = FMath::Max(EY, float(FMath::Abs(P.Y - Y)));
		High = FMath::Max(High, float(P.Z - HeightAt(X, Y)));
	}
	const float Radius = 0.45f * (EX + EY);
	const bool bLow = bFootprint && High <= ClimbHeight;
	FMeshBuilder& Into = bLow ? LowRocks : B;
	for (int32 i = 0; i < F.Num(); i += 3)
	{
		const int32 A = F[i], C = F[i + 1], D = F[i + 2];
		Into.Tri(V[A], V[C], V[D], Nm[A], Nm[C], Nm[D], Nm[A] + Nm[C] + Nm[D]);
	}
	if (bFootprint)
	{
		if (bLow) Mounds.Add({ X, Y, Radius, High });
		else Boulders.Add(FVector(X, Y, Radius));
		Footprints.Add(FBox2D(FVector2D(X - Size, Y - Size), FVector2D(X + Size, Y + Size)));
	}
}

void AArena::Rubble(FMeshBuilder& B, FRandomStream& R, float X, float Y, float Spread, int32 Count)
{
	for (int32 i = 0; i < Count; i++)
		Rock(B, R, X + R.FRandRange(-Spread, Spread), Y + R.FRandRange(-Spread, Spread), R.FRandRange(18.f, 55.f), false);
}

/** Photographed plants: three upright pictures crossed like a star. Spots give position, yaw and height (scale Z, in cm). */
UInstancedStaticMeshComponent* AArena::Plants(const TCHAR* Picture, float Aspect, const TArray<FTransform>& Spots, FLinearColor Tint, bool bShadow)
{
	UMaterialInterface* Leaf = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Leaf.M_Leaf"));
	UTexture* Tex = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Plants/%s.%s"), Picture, Picture));
	if (!Leaf || !Tex || Spots.Num() == 0) return nullptr;
	UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(Leaf, this);
	Mat->SetTextureParameterValue(TEXT("Tex"), Tex);
	Mat->SetVectorParameterValue(TEXT("Tint"), Tint);
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
	C->SetMaterial(0, Mat);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(bShadow);
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	for (const FTransform& S : Spots)
	{
		const float H = S.GetScale3D().Z, W = H * Aspect;
		for (int32 k = 0; k < 3; k++)
		{
			const FRotator Rot(0.f, S.Rotator().Yaw + k * 60.f, 90.f);
			C->AddInstance(FTransform(Rot, S.GetLocation() + FVector(0, 0, H * 0.5f - H * 0.04f), FVector(W / 100.f, H / 100.f, 1.f)), true);
		}
	}
	return C;
}

void AArena::Scatter(FRandomStream& R, int32 Count, const TCHAR* Kind, int32 Variants, float MinH, float MaxH, float Half, FLinearColor Tint, bool bShadow, bool bTrees)
{
	static const float Spruce[] = { 0.489f, 0.539f, 0.469f, 0.303f, 0.389f };
	static const float Bush[] = { 1.986f, 2.223f, 1.903f, 1.939f };
	TArray<FTransform> Spots[5];
	for (int32 i = 0; i < Count; i++)
	{
		const float X = R.FRandRange(-Half, Half), Y = R.FRandRange(-Half, Half), H = R.FRandRange(MinH, MaxH), Yaw = R.FRandRange(0.f, 180.f);
		const int32 Pick = R.RandRange(0, Variants - 1);
		const float D = FVector2D(X, Y).Size();
		if (bTrees && (D < 1500 || FMath::Abs(D - 13500) < 1900)) continue;
		bool bInside = false;
		for (const FBox2D& Box : Footprints) bInside |= Box.ExpandBy(150.f).IsInside(FVector2D(X, Y));
		if (bInside) continue;
		Spots[Pick].Add(FTransform(FRotator(0, Yaw, 0), FVector(X, Y, HeightAt(X, Y)), FVector(1, 1, H)));
	}
	const bool bSpruce = FCString::Strcmp(Kind, TEXT("spruce")) == 0;
	for (int32 v = 0; v < Variants; v++)
		{
		UInstancedStaticMeshComponent* Mesh = Plants(*FString::Printf(TEXT("T_%s%d"), Kind, v), bSpruce ? Spruce[v] : Bush[v], Spots[v], Tint, bShadow);
		if (!bTrees || !Mesh) continue;
		const int32 Slot = TreeMeshes.Add(Mesh);
		for (int32 i = 0; i < Spots[v].Num(); i++)
		{
			FTree Tree;
			Tree.Base = Spots[v][i].GetLocation();
			Tree.Kind = Slot;
			Tree.First = i * 3;
			for (int32 k = 0; k < 3; k++) Mesh->GetInstanceTransform(Tree.First + k, Tree.Standing.AddDefaulted_GetRef(), true);
			Trees.Add(Tree);
			Footprints.Add(FBox2D(FVector2D(Tree.Base.X - 60, Tree.Base.Y - 60), FVector2D(Tree.Base.X + 60, Tree.Base.Y + 60)));
		}
	}
}

/** A framed window on face 0 (+X), 1 (-X), 2 (+Y) or 3 (-Y). Centre lies on the wall surface. */
void AArena::Window(FKit& Kit, const FVector& Centre, int32 Face, float HalfW, float HalfH, bool bDetail)
{
	const float Yaw = Face < 2 ? 90.f : 0.f;
	const FVector Out = Face == 0 ? FVector(1, 0, 0) : Face == 1 ? FVector(-1, 0, 0) : Face == 2 ? FVector(0, 1, 0) : FVector(0, -1, 0);
	const FVector Right = Face < 2 ? FVector(0, 1, 0) : FVector(1, 0, 0);
	auto Part = [&](FMeshBuilder& B, float U, float Up, float Depth, float HU, float HUp, float HDepth)
	{
		B.Box(Centre + Right * U + FVector(0, 0, Up) + Out * Depth, FVector(HU, HDepth, HUp), Yaw);
	};
	Part(Kit.Glass, 0, 0, 1, HalfW, HalfH, 2);
	Part(Kit.Trim, 0, -HalfH - 12, 9, HalfW + 16, 7, 14); // sill
	if (!bDetail) return;
	Part(Kit.Trim, 0, HalfH + 14, 6, HalfW + 16, 9, 9);   // lintel
	Part(Kit.Frame, -HalfW - 4, 0, 5, 5, HalfH + 5, 6);
	Part(Kit.Frame, HalfW + 4, 0, 5, 5, HalfH + 5, 6);
	Part(Kit.Frame, 0, HalfH + 1, 5, HalfW, 4, 6);
	Part(Kit.Frame, 0, -HalfH, 5, HalfW, 5, 6);
	Part(Kit.Frame, 0, 0, 3.5f, 3, HalfH, 2);
	Part(Kit.Frame, 0, HalfH * 0.35f, 3.5f, HalfW, 3, 2);
}

void AArena::House(FKit& Kit, FMeshBuilder& Walls, FRandomStream& R, float X, float Y, float HX, float HY, float H, bool bPitched, bool bDetail)
{
	const float Z = HeightAt(X, Y) - 80.f, Top = Z + H, Ground = Z + 80.f;
	Walls.Box(FVector(X, Y, Z + H / 2), FVector(HX, HY, H / 2));
	Kit.Trim.Box(FVector(X, Y, Ground + 25), FVector(HX + 12, HY + 12, 35)); // plinth
	if (bPitched)
	{
		const float Rise = HY * 0.75f;
		const FVector Gable[8] = { {X - HX, Y - HY, Top}, {X + HX, Y - HY, Top}, {X + HX, Y + HY, Top}, {X - HX, Y + HY, Top},
			{X - HX, Y - 1, Top + Rise}, {X + HX, Y - 1, Top + Rise}, {X + HX, Y + 1, Top + Rise}, {X - HX, Y + 1, Top + Rise} };
		Walls.Solid(Gable);
		// Two roof slopes with an overhang, each laid with rows of overlapping tiles.
		for (int32 s = -1; s <= 1; s += 2)
		{
			const FVector Eave(X, Y + s * (HY + 70), Top - 70 * 0.75f), Ridge(X, Y, Top + Rise);
			const FVector Lift(0, s * 0.6f * 14, 0.8f * 14);
			const float W = HX + 60;
			const int32 Rows = 9;
			for (int32 i = 0; i < Rows; i++)
			{
				const FVector A = FMath::Lerp(Eave, Ridge, float(i) / Rows), B = FMath::Lerp(Eave, Ridge, float(i + 1) / Rows);
				const FVector P[8] = { A + FVector(-W, 0, 0), A + FVector(W, 0, 0), B + FVector(W, 0, 0), B + FVector(-W, 0, 0),
					A + Lift + FVector(-W, 0, 0), A + Lift + FVector(W, 0, 0), B + Lift * 0.4f + FVector(W, 0, 0), B + Lift * 0.4f + FVector(-W, 0, 0) };
				Kit.Roof.Solid(P);
			}
		}
		Kit.Trim.Box(FVector(X, Y, Top + Rise + 14), FVector(HX + 62, 14, 10));
		Walls.Box(FVector(X + HX * 0.5f, Y + HY * 0.3f, Top + Rise * 0.75f), FVector(45, 45, Rise * 0.5f));
		Kit.Trim.Box(FVector(X + HX * 0.5f, Y + HY * 0.3f, Top + Rise * 1.25f + 8), FVector(55, 55, 10));
	}
	else
	{
		Kit.Trim.Box(FVector(X, Y, Top + 6), FVector(HX + 26, HY + 26, 14)); // cornice
		for (int32 s = -1; s <= 1; s += 2)
		{
			Walls.Box(FVector(X, Y + s * (HY - 18), Top + 55), FVector(HX, 18, 40));
			Walls.Box(FVector(X + s * (HX - 18), Y, Top + 55), FVector(18, HY - 36, 40));
			Kit.Trim.Box(FVector(X, Y + s * (HY - 18), Top + 100), FVector(HX + 6, 24, 6));
			Kit.Trim.Box(FVector(X + s * (HX - 18), Y, Top + 100), FVector(24, HY - 30, 6));
		}
		if (bDetail)
		{
			// Roof clutter: stair house, air conditioners and a water tank.
			Walls.Box(FVector(X - HX * 0.4f, Y - HY * 0.4f, Top + 140), FVector(170, 150, 130));
			for (int32 i = 0; i < 4; i++)
			{
				const FVector C(X + R.FRandRange(-0.1f, 0.6f) * HX, Y + R.FRandRange(-0.6f, 0.6f) * HY, Top + 55);
				Kit.Metal.Box(C, FVector(70, 55, 36));
				Kit.Frame.Cylinder(C + FVector(0, 0, 36), C + FVector(0, 0, 42), 40, 40, 12);
			}
			const FVector Tank(X - HX * 0.45f, Y + HY * 0.45f, Top + 40);
			for (int32 a = -1; a <= 1; a += 2)
				for (int32 b = -1; b <= 1; b += 2) Kit.Frame.Box(Tank + FVector(a * 70, b * 70, 60), FVector(7, 7, 60));
			Kit.Wood.Cylinder(Tank + FVector(0, 0, 115), Tank + FVector(0, 0, 330), 115, 115, 18);
			Kit.Metal.Cylinder(Tank + FVector(0, 0, 330), Tank + FVector(0, 0, 400), 122, 6, 18);
		}
	}
	// Windows, a door on two sides, ledges between floors and drain pipes.
	const float Floor = bPitched ? 300.f : 360.f;
	for (int32 Face = 0; Face < 4; Face++)
	{
		const bool bX = Face < 2;
		const float Sign = (Face == 0 || Face == 2) ? 1.f : -1.f, Span = bX ? HY : HX;
		const FVector Mid(X + (bX ? Sign * HX : 0), Y + (bX ? 0 : Sign * HY), 0);
		const FVector Right = bX ? FVector(0, 1, 0) : FVector(1, 0, 0);
		const FVector Out = bX ? FVector(Sign, 0, 0) : FVector(0, Sign, 0);
		const int32 Columns = FMath::Max(1, int32((2 * Span - 200) / 360));
		int32 Row = 0;
		for (float WZ = Ground + 190; WZ + 130 < Top; WZ += Floor, Row++)
		{
			for (int32 i = 0; i < Columns; i++)
			{
				const float U = (i - (Columns - 1) * 0.5f) * 360.f;
				const FVector C = Mid + Right * U + FVector(0, 0, WZ);
				const bool bDoor = Row == 0 && Face >= 2 && i == Columns / 2;
				if (bDoor)
				{
					const FVector D(C.X, C.Y, Ground + 130);
					Kit.Wood.Box(D + Out * 6, FVector(70, 7, 130), bX ? 90.f : 0.f);
					Kit.Trim.Box(D + FVector(0, 0, 145) + Out * 25, FVector(115, 40, 12), bX ? 90.f : 0.f);
					Kit.Metal.Box(D + Right * 45 + Out * 16, FVector(4, 4, 14), bX ? 90.f : 0.f);
					continue;
				}
				const bool bShop = Row == 0 && !bPitched;
				Window(Kit, bShop ? C + FVector(0, 0, -10) : C, Face, bShop ? 140.f : 68.f, bShop ? 115.f : 95.f, bDetail);
				if (bShop && bDetail && (i % 2) == 0)
				{
					const FVector A = C + FVector(0, 0, 150);
					const FVector P[8] = { A - Right * 160, A + Right * 160, A + Right * 160 + Out * 110 + FVector(0, 0, -55), A - Right * 160 + Out * 110 + FVector(0, 0, -55),
						A - Right * 160 + FVector(0, 0, 8), A + Right * 160 + FVector(0, 0, 8), A + Right * 160 + Out * 110 + FVector(0, 0, -47), A - Right * 160 + Out * 110 + FVector(0, 0, -47) };
					Kit.Metal.Solid(P);
				}
				// Balconies on some upper floors of city buildings.
				if (bDetail && !bPitched && Row > 0 && Face < 2 && (i + Row) % 3 == 0)
				{
					const FVector B = C + FVector(0, 0, -125) + Out * 50;
					Kit.Trim.Box(B, FVector(125, 50, 8), bX ? 90.f : 0.f);
					Kit.Frame.Box(B + Out * 46 + FVector(0, 0, 90), FVector(125, 3, 4), bX ? 90.f : 0.f);
					for (int32 k = -4; k <= 4; k++) Kit.Frame.Box(B + Out * 46 + Right * (k * 30.f) + FVector(0, 0, 49), FVector(2.5f, 2.5f, 41));
				}
			}
			if (!bPitched && Row > 0) Kit.Trim.Box(Mid + Out * 5 + FVector(0, 0, WZ - 175), FVector(Span, 9, 10), bX ? 90.f : 0.f);
		}
		if (bDetail && Face >= 2) Kit.Frame.Cylinder(Mid + Right * (Span - 40) + Out * 12 + FVector(0, 0, Ground), Mid + Right * (Span - 40) + Out * 12 + FVector(0, 0, Top), 9, 9, 8);
	}
	Footprints.Add(FBox2D(FVector2D(X - HX, Y - HY), FVector2D(X + HX, Y + HY)));
}

void AArena::BuildDesert(FRandomStream& R)
{
	FMeshBuilder Rocks, Walls, Metal, Dark, Pebbles;
	for (int32 i = 0; i < 70; i++)
	{
		const float X = R.FRandRange(-12500.f, 12500.f), Y = R.FRandRange(-12500.f, 12500.f), S = R.FRandRange(130.f, 470.f);
		if (!FarFromSpawns(X, Y, S)) continue;
		Rock(Rocks, R, X, Y, S);
		Rubble(Pebbles, R, X, Y, S * 1.7f, 9);
	}
	// Ruined compounds: walls laid brick course by course, with a ragged broken top.
	for (int32 k = 0; k < 9; k++)
	{
		const float CX = R.FRandRange(-9000.f, 9000.f), CY = R.FRandRange(-9000.f, 9000.f);
		if (!FarFromSpawns(CX, CY, 1100)) continue;
		for (int32 s = 0; s < 4; s++)
		{
			if (R.FRand() < 0.3f) continue;
			const bool bX = s < 2;
			const float Off = (s % 2) ? 800.f : -800.f, Peak = R.FRandRange(250.f, 430.f), Phase = R.FRandRange(0.f, 9.f);
			for (int32 Course = 0; Course < 14; Course++)
				for (float T = -800 + (Course % 2) * 45; T < 780; T += 90)
				{
					const float Ragged = Peak * (0.65f + 0.7f * FMath::PerlinNoise1D(T / 330.f + Phase));
					if (Course * 32 > Ragged) continue;
					const float X = CX + (bX ? T : Off), Y = CY + (bX ? Off : T);
					const float Z = HeightAt(X, Y) - 30 + Course * 32;
					Walls.Box(FVector(X, Y, Z), bX ? FVector(43, 34 + R.FRandRange(-2.f, 2.f), 15) : FVector(34 + R.FRandRange(-2.f, 2.f), 43, 15));
				}
			Rubble(Pebbles, R, CX + (bX ? 0 : Off), CY + (bX ? Off : 0), 500.f, 12);
		}
		Footprints.Add(FBox2D(FVector2D(CX - 800, CY - 800), FVector2D(CX + 800, CY + 800)));
	}
	// Burnt-out shipping containers with corrugated sides.
	for (int32 i = 0; i < 14; i++)
	{
		const float X = R.FRandRange(-11000.f, 11000.f), Y = R.FRandRange(-11000.f, 11000.f), Yaw = R.FRandRange(0.f, 180.f);
		if (!FarFromSpawns(X, Y, 350)) continue;
		const FVector C(X, Y, HeightAt(X, Y) + 110);
		const FRotator Turn(0, Yaw, 0);
		Metal.Box(C, FVector(295, 116, 122), Yaw);
		for (int32 n = -8; n <= 8; n++)
			for (int32 s = -1; s <= 1; s += 2) Metal.Box(C + Turn.RotateVector(FVector(n * 34, s * 119, 0)), FVector(8, 5, 114), Yaw);
		for (int32 a = -1; a <= 1; a += 2)
			for (int32 b = -1; b <= 1; b += 2) Dark.Box(C + Turn.RotateVector(FVector(a * 297, b * 118, 0)), FVector(10, 10, 130), Yaw);
		for (int32 b = -1; b <= 1; b += 2) Dark.Box(C + Turn.RotateVector(FVector(299, b * 40, 0)), FVector(5, 4, 112), Yaw);
		Footprints.Add(FBox2D(FVector2D(X - 250, Y - 250), FVector2D(X + 250, Y + 250)));
	}
	Rocks.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("grassrock"), FLinearColor(1.55f, 1.1f, 0.72f), 520.f), true);
	Walls.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("brick"), FLinearColor(1.5f, 1.3f, 0.95f), 220.f), true);
	Metal.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("rust"), FLinearColor::White, 300.f, 0.6f), true);
	Dark.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("rust"), FLinearColor(0.25f, 0.22f, 0.2f), 150.f, 0.7f), false);
	Pebbles.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("grassrock"), FLinearColor(1.4f, 1.0f, 0.66f), 300.f), false);
	// Dry scrub.
	Scatter(R, 500, TEXT("bush"), 4, 45.f, 130.f, 15000.f, FLinearColor(1.5f, 0.55f, 0.28f), true, false);
}

void AArena::BuildField(FRandomStream& R)
{
	FKit Kit;
	FMeshBuilder Rocks, Pebbles;
	for (int32 i = 0; i < 30; i++)
	{
		const float X = R.FRandRange(-12500.f, 12500.f), Y = R.FRandRange(-12500.f, 12500.f), S = R.FRandRange(110.f, 300.f);
		if (!FarFromSpawns(X, Y, S)) continue;
		Rock(Rocks, R, X, Y, S);
		Rubble(Pebbles, R, X, Y, S * 1.6f, 6);
	}
	for (int32 i = 0; i < 9; i++)
	{
		const float X = R.FRandRange(-9000.f, 9000.f), Y = R.FRandRange(-9000.f, 9000.f);
		if (!FarFromSpawns(X, Y, 800)) continue;
		const float HX = R.FRandRange(450.f, 700.f), HY = R.FRandRange(300.f, 450.f), H = R.FRandRange(420.f, 650.f);
		const bool bWhite = R.FRand() < 0.4f;
		House(Kit, bWhite ? Kit.Plaster : Kit.Brick, R, X, Y, HX, HY, H, true, true);
		// A post and rail fence around part of the yard.
		for (float T = -HX - 400; T <= HX + 400; T += 160)
		{
			const float FX = X + T, FY = Y - HY - 450, Z = HeightAt(FX, FY);
			Kit.Wood.Box(FVector(FX, FY, Z + 55), FVector(7, 7, 65));
			if (T + 160 > HX + 400) continue;
			const float Next = HeightAt(FX + 160, FY);
			for (const float Rail : { 60.f, 100.f }) Kit.Wood.Cylinder(FVector(FX, FY, Z + Rail), FVector(FX + 160, FY, Next + Rail), 4.5f, 4.5f, 5);
		}
	}
	// Spruce forest, then bushes and tufts of long grass.
	Scatter(R, 520, TEXT("spruce"), 5, 650.f, 1250.f, 19000.f, FLinearColor(1.25f, 1.32f, 1.2f), true, true);
	Scatter(R, 450, TEXT("bush"), 4, 80.f, 190.f, 15000.f, FLinearColor(0.7f, 0.78f, 0.65f), true, false);
	Scatter(R, 2600, TEXT("bush"), 4, 22.f, 48.f, 15000.f, FLinearColor(1.15f, 1.05f, 0.55f), false, false);
	Rocks.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("grassrock"), FLinearColor(0.85f, 0.85f, 0.85f), 420.f), true);
	Pebbles.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("grassrock"), FLinearColor(0.8f, 0.8f, 0.8f), 300.f), false);
	Kit.Brick.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("brick"), FLinearColor::White, 260.f), true);
	Kit.Plaster.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(1.5f, 1.42f, 1.25f), 350.f), true);
	Kit.Trim.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.7f, 0.68f, 0.62f), 250.f), false);
	Kit.Roof.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("brick"), FLinearColor(0.75f, 0.4f, 0.32f), 130.f), true);
	Kit.Glass.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.05f, 0.08f, 0.11f), 600.f, 0.85f, 0.1f), false);
	Kit.Frame.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(1.3f, 1.3f, 1.25f), 200.f), false);
	Kit.Metal.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("rust"), FLinearColor::White, 150.f, 0.6f), false);
	Kit.Wood.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("rust"), FLinearColor(0.5f, 0.38f, 0.24f), 140.f), true);
}

void AArena::BuildCity(FRandomStream& R)
{
	FKit Kit;
	FMeshBuilder Kerb, Stones, White, Yellow, Pebbles;
	for (int32 i = -3; i < 3; i++)
		for (int32 j = -3; j < 3; j++)
		{
			const float X = (i + 0.5f) * 4000.f, Y = (j + 0.5f) * 4000.f;
			if (FVector2D(X, Y).Size() > 12000) continue;
			Kerb.Box(FVector(X, Y, 8), FVector(1350, 1350, 8));
			// Street lamps at two corners.
			for (int32 s = -1; s <= 1; s += 2)
			{
				const FVector L(X + s * 1280.f, Y + s * 1280.f, 16);
				Kit.Frame.Cylinder(L, L + FVector(0, 0, 520), 11, 7, 10);
				Kit.Frame.Box(L + FVector(s * 55.f, 0, 520), FVector(65, 5, 5));
				Kit.Glass.Box(L + FVector(s * 105.f, 0, 508), FVector(26, 16, 8));
			}
			if (R.FRand() < 0.18f)
			{
				// A bombed-out plot: heaps of rubble and broken wall stumps.
				for (int32 k = 0; k < 6; k++) Rock(Stones, R, X + R.FRandRange(-900.f, 900.f), Y + R.FRandRange(-900.f, 900.f), R.FRandRange(90.f, 210.f));
				Rubble(Pebbles, R, X, Y, 1200.f, 70);
				for (int32 k = 0; k < 40; k++)
				{
					const float H = R.FRandRange(30.f, 260.f);
					Kit.Brick.Box(FVector(X - 1100 + k * 55, Y + 1100, H / 2), FVector(27, 30, H / 2));
				}
				continue;
			}
			const float Pick = R.FRand();
			FMeshBuilder& Wall = Pick < 0.45f ? Kit.Brick : Pick < 0.75f ? Kit.Stone : Kit.Plaster;
			House(Kit, Wall, R, X, Y, R.FRandRange(850.f, 1180.f), R.FRandRange(850.f, 1180.f), R.FRandRange(800.f, 2300.f), false, true);
		}
	// Lane markings and crossings.
	for (int32 k = -3; k <= 3; k++)
	{
		const float Lane = k * 4000.f;
		for (float T = -12500; T < 12500; T += 420)
		{
			if (FMath::Abs(T - FMath::RoundToFloat(T / 4000.f) * 4000.f) < 800) continue;
			Yellow.Box(FVector(Lane, T, 1), FVector(9, 110, 1));
			Yellow.Box(FVector(T, Lane, 1), FVector(110, 9, 1));
		}
		for (int32 m = -2; m <= 2; m++)
			for (int32 n = -5; n <= 5; n++)
			{
				White.Box(FVector(Lane + n * 110.f, m * 4000.f + 850, 1.2f), FVector(28, 130, 1));
				White.Box(FVector(m * 4000.f + 850, Lane + n * 110.f, 1.2f), FVector(130, 28, 1));
			}
	}
	// A skyline around the battle area closes off the horizon.
	for (int32 i = -5; i <= 5; i++)
		for (int32 s = 0; s < 4; s++)
		{
			const float Along = i * 3600.f + (s < 2 ? 0.f : 1800.f), Out = (s % 2 ? 1.f : -1.f) * (17500.f + R.FRandRange(0.f, 1500.f));
			if (FMath::Abs(Along) > 17000) continue;
			FMeshBuilder& Wall = R.FRand() < 0.5f ? Kit.Brick : Kit.Stone;
			House(Kit, Wall, R, s < 2 ? Along : Out, s < 2 ? Out : Along, R.FRandRange(1100.f, 1500.f), R.FRandRange(1100.f, 1500.f), R.FRandRange(1200.f, 4200.f), false, false);
		}
	// Concrete barriers in the streets.
	for (int32 i = 0; i < 24; i++)
	{
		const float Lane = 4000.f * R.RandRange(-2, 2) + R.FRandRange(-350.f, 350.f), Along = R.FRandRange(-11000.f, 11000.f);
		const bool bX = R.FRand() < 0.5f;
		const float X = bX ? Along : Lane, Y = bX ? Lane : Along;
		if (!FarFromSpawns(X, Y, 250)) continue;
		const FVector H = bX ? FVector(55, 220, 0) : FVector(220, 55, 0), T = bX ? FVector(22, 220, 0) : FVector(220, 22, 0);
		const FVector P[8] = { {X - H.X, Y - H.Y, 0}, {X + H.X, Y - H.Y, 0}, {X + H.X, Y + H.Y, 0}, {X - H.X, Y + H.Y, 0},
			{X - T.X, Y - T.Y, 150}, {X + T.X, Y - T.Y, 150}, {X + T.X, Y + T.Y, 150}, {X - T.X, Y + T.Y, 150} };
		Kit.Stone.Solid(P);
		Rubble(Pebbles, R, X, Y, 260.f, 7);
		Footprints.Add(FBox2D(FVector2D(X - 150, Y - 150), FVector2D(X + 150, Y + 150)));
	}
	Kit.Brick.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("brick"), FLinearColor::White, 260.f), true);
	Kit.Stone.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.95f, 0.9f, 0.82f), 400.f), true);
	Kit.Plaster.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(1.35f, 1.05f, 0.7f), 450.f), true);
	Kit.Trim.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.6f, 0.58f, 0.55f), 300.f), false);
	Kit.Glass.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.08f, 0.13f, 0.18f), 600.f, 0.9f, 0.08f), false);
	Kit.Frame.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("rust"), FLinearColor(0.2f, 0.2f, 0.2f), 150.f, 0.5f), false);
	Kit.Metal.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("armor"), FLinearColor(1.6f, 0.7f, 0.5f), 200.f, 0.4f), false);
	Kit.Wood.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("rust"), FLinearColor(0.45f, 0.3f, 0.2f), 140.f), false);
	Kerb.Commit(NewMesh(true), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.6f, 0.6f, 0.6f), 350.f), false);
	White.Commit(NewMesh(true), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(1.7f, 1.7f, 1.6f), 250.f), false);
	Yellow.Commit(NewMesh(true), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(1.8f, 1.2f, 0.12f), 250.f), false);
	Stones.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.75f, 0.7f, 0.64f), 220.f), true);
	Pebbles.Commit(NewMesh(false), 0, MakeSurface(this, false, TEXT("concrete"), FLinearColor(0.7f, 0.65f, 0.6f), 200.f), false);
}

void AArena::TreesUnder(const FVector& Pos, float Yaw, TArray<int32>& Out) const
{
	const FRotator Back(0, -Yaw, 0);
	for (int32 i = 0; i < Trees.Num(); i++)
	{
		const FTree& T = Trees[i];
		if (T.bDown || FMath::Square(T.Base.X - Pos.X) + FMath::Square(T.Base.Y - Pos.Y) > FMath::Square(500.f)) continue;
		const FVector L = Back.RotateVector(FVector(T.Base.X - Pos.X, T.Base.Y - Pos.Y, 0));
		if (FMath::Abs(L.X) < 390.f && FMath::Abs(L.Y) < 220.f) Out.Add(i);
	}
}

void AArena::Fell(int32 Index, float DirectionYaw)
{
	if (!Trees.IsValidIndex(Index) || Trees[Index].bDown) return;
	FTree& T = Trees[Index];
	T.bDown = true;
	T.Away = FRotator(0, DirectionYaw, 0).Vector();
	T.Fallen = 4.f;
	T.Speed = 25.f;
	Falling.Add(Index);
	AFx::Puff(GetWorld(), T.Base + FVector(0, 0, 60), FLinearColor(0.2f, 0.16f, 0.08f), 320, 1.4f);
	FSfx::Play(GetWorld(), ESound::Clank, T.Base, 0.35f);
}

void AArena::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (int32 n = Falling.Num() - 1; n >= 0; n--)
	{
		FTree& T = Trees[Falling[n]];
		// Speeds up as it goes over, like a real fall, and stops just short of flat.
		T.Speed += (30.f + 220.f * FMath::Sin(FMath::DegreesToRadians(T.Fallen))) * DeltaSeconds;
		T.Fallen = FMath::Min(86.f, T.Fallen + T.Speed * DeltaSeconds);
		const FQuat Tip(FVector::CrossProduct(FVector::UpVector, T.Away), FMath::DegreesToRadians(T.Fallen));
		UInstancedStaticMeshComponent* Mesh = TreeMeshes[T.Kind];
		for (int32 k = 0; k < T.Standing.Num(); k++)
		{
			const FTransform& S = T.Standing[k];
			const FTransform Now(Tip * S.GetRotation(), T.Base + Tip.RotateVector(S.GetLocation() - T.Base), S.GetScale3D());
			Mesh->UpdateInstanceTransform(T.First + k, Now, true, true, true);
		}
		if (T.Fallen >= 86.f) Falling.RemoveAtSwap(n);
	}
}

void AArena::RaiseAllTrees()
{
	Falling.Reset();
	for (FTree& T : Trees)
	{
		if (!T.bDown) continue;
		T.bDown = false;
		for (int32 k = 0; k < T.Standing.Num(); k++) TreeMeshes[T.Kind]->UpdateInstanceTransform(T.First + k, T.Standing[k], true, true, true);
	}
}

float AArena::SupportAt(float X, float Y) const
{
	const float Ground = HeightAt(X, Y);
	float Best = Ground;
	for (const FMound& M : Mounds)
	{
		const float D2 = FMath::Square(M.X - X) + FMath::Square(M.Y - Y);
		if (D2 >= M.Radius * M.Radius) continue;
		// A broad flat crown with sloping shoulders.
		const float Rise = FMath::Clamp((1.f - FMath::Sqrt(D2) / M.Radius) * 1.8f, 0.f, 1.f);
		Best = FMath::Max(Best, HeightAt(M.X, M.Y) + M.Top * FMath::SmoothStep(0.f, 1.f, Rise));
	}
	return Best;
}
