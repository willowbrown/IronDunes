#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

enum class EMapKind : uint8 { Desert, Field, City };
enum class EModeKind : uint8 { Deathmatch, Team };

inline const TCHAR* MapName(int32 M) { return M == 0 ? TEXT("Desert") : M == 1 ? TEXT("Open Field") : TEXT("City"); }
inline const TCHAR* ModeName(int32 M) { return M == 0 ? TEXT("Deathmatch") : TEXT("Team Battle"); }

static constexpr float ArenaHalf = 15000.f;
static constexpr float ShellSpeed = 14000.f;
static constexpr float Gravity = 980.f;

/** Flat shaded mesh from convex solids, in real centimetres so the tri-planar materials tile evenly. */
struct FMeshBuilder
{
	TArray<FVector> Verts, Normals;
	TArray<int32> Tris;

	void Tri(const FVector& A, const FVector& B, const FVector& C, const FVector& NA, const FVector& NB, const FVector& NC, const FVector& Out)
	{
		const int32 I = Verts.Num();
		Verts.Append({ A, B, C });
		Normals.Append({ NA, NB, NC });
		// Unreal's front face normal is (C-A)x(B-A).
		if (FVector::DotProduct(FVector::CrossProduct(C - A, B - A), Out) >= 0) Tris.Append({ I, I + 1, I + 2 });
		else Tris.Append({ I, I + 2, I + 1 });
	}

	void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Center)
	{
		const FVector Out = (A + B + C + D) / 4 - Center;
		FVector N = FVector::CrossProduct(C - A, D - B).GetSafeNormal();
		if (FVector::DotProduct(N, Out) < 0) N = -N;
		Tri(A, B, C, N, N, N, N);
		Tri(A, C, D, N, N, N, N);
	}

	/** Eight corners: bottom loop 0-3, top loop 4-7 in the same order. */
	void Solid(const FVector (&P)[8])
	{
		FVector C = FVector::ZeroVector;
		for (const FVector& V : P) C += V / 8;
		Quad(P[0], P[1], P[2], P[3], C);
		Quad(P[4], P[5], P[6], P[7], C);
		for (int32 i = 0; i < 4; i++) Quad(P[i], P[(i + 1) % 4], P[(i + 1) % 4 + 4], P[i + 4], C);
	}

	/** Box or wedge: bottom rectangle X0..X1 +-Y0 at Z0, top rectangle TX0..TX1 +-Y1 at Z1. */
	void Wedge(float X0, float X1, float Y0, float Z0, float TX0, float TX1, float Y1, float Z1)
	{
		const FVector P[8] = { {X0, -Y0, Z0}, {X1, -Y0, Z0}, {X1, Y0, Z0}, {X0, Y0, Z0}, {TX0, -Y1, Z1}, {TX1, -Y1, Z1}, {TX1, Y1, Z1}, {TX0, Y1, Z1} };
		Solid(P);
	}

	void Box(const FVector& C, const FVector& Half, float Yaw = 0)
	{
		const FRotator R(0, Yaw, 0);
		FVector P[8];
		for (int32 i = 0; i < 8; i++)
		{
			const int32 K = i % 4;
			P[i] = C + R.RotateVector(FVector((K == 1 || K == 2) ? Half.X : -Half.X, K >= 2 ? Half.Y : -Half.Y, i < 4 ? -Half.Z : Half.Z));
		}
		Solid(P);
	}

	void BoxRot(const FVector& C, const FVector& Half, const FRotator& R)
	{
		FVector P[8];
		for (int32 i = 0; i < 8; i++)
		{
			const int32 K = i % 4;
			P[i] = C + R.RotateVector(FVector((K == 1 || K == 2) ? Half.X : -Half.X, K >= 2 ? Half.Y : -Half.Y, i < 4 ? -Half.Z : Half.Z));
		}
		Solid(P);
	}

	/** Cylinder from A to B. */
	void Cylinder(const FVector& A, const FVector& B, float RadA, float RadB, int32 Sides = 16)
	{
		const FVector Axis = (B - A).GetSafeNormal();
		FVector U, V;
		Axis.FindBestAxisVectors(U, V);
		for (int32 i = 0; i < Sides; i++)
		{
			const float T0 = 2 * PI * i / Sides, T1 = 2 * PI * (i + 1) / Sides;
			const FVector N0 = U * FMath::Cos(T0) + V * FMath::Sin(T0), N1 = U * FMath::Cos(T1) + V * FMath::Sin(T1);
			const FVector A0 = A + N0 * RadA, A1 = A + N1 * RadA, B0 = B + N0 * RadB, B1 = B + N1 * RadB;
			const FVector Out = N0 + N1;
			Tri(A0, A1, B1, N0, N1, N1, Out);
			Tri(A0, B1, B0, N0, N1, N0, Out);
			Tri(A, A0, A1, -Axis, -Axis, -Axis, -Axis);
			Tri(B, B0, B1, Axis, Axis, Axis, Axis);
		}
	}

	void Commit(UProceduralMeshComponent* Mesh, int32 Section, UMaterialInterface* Mat, bool bCollide) const
	{
		if (Verts.Num() == 0) return;
		Mesh->CreateMeshSection_LinearColor(Section, Verts, Tris, Normals, {}, {}, {}, bCollide);
		Mesh->SetMaterial(Section, Mat);
	}
};

/** Textured material instance. Parent is M_World (world space) or M_Tank (moves with the object). */
UMaterialInstanceDynamic* MakeSurface(UObject* Outer, bool bLocal, const TCHAR* Tex, FLinearColor Tint, float Tile, float Metal = 0.f, float RoughScale = 1.f);
UMaterialInstanceDynamic* MakeGlow(UObject* Outer, FLinearColor Color);
UMaterialInstanceDynamic* MakeSmoke(UObject* Outer, FLinearColor Color, float Opacity);
