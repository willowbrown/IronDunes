#pragma once

#include "IronCommon.h"
#include "GameFramework/Actor.h"
#include "IronArena.generated.h"

class UInstancedStaticMeshComponent;

/** Mesh builders shared by the buildings. */
struct FKit
{
	FMeshBuilder Brick, Stone, Plaster, Trim, Glass, Frame, Roof, Wood, Metal;
};

/** The battlefield. Not replicated: every machine builds the same one from the map and seed. */
UCLASS()
class AArena : public AActor
{
	GENERATED_BODY()
public:
	AArena();
	void Build(EMapKind InMap, int32 Seed);

	/** Terrain height, identical on every machine. */
	static float Height(EMapKind Map, float X, float Y);
	float HeightAt(float X, float Y) const { return Height(Map, X, Y); }

	EMapKind Map = EMapKind::Desert;
	/** Boulders as solid circles (X, Y, radius). The same on every machine. */
	TArray<FVector> Boulders;
	/** Rocks lower than a tank, which its tracks ride over. */
	struct FMound { float X, Y, Radius, Top; };
	TArray<FMound> Mounds;
	/** Ground height including low rocks: what a track rests on. */
	float SupportAt(float X, float Y) const;
	/** How deep a tank hull at this spot reaches into the boulders; 0 when clear. */
	float BoulderDepth(const FVector& Pos, float Yaw) const;
	/** How far a gun barrel pointing that way, reaching that far from the tank, is inside boulders. */
	float BarrelDepth(const FVector& Pos, float Yaw, float Reach) const;
	/** A forest tree: where it stands and which cards draw it. */
	struct FTree
	{
		FVector Base = FVector::ZeroVector;
		int32 Kind = 0, First = 0;
		float Fallen = 0, Speed = 0; // tilt in degrees
		FVector Away = FVector::ForwardVector;
		bool bDown = false;
		TArray<FTransform, TInlineAllocator<3>> Standing;
	};
	TArray<FTree> Trees;
	virtual void Tick(float DeltaSeconds) override;
	/** Trees under a tank hull at this spot that are still standing. */
	void TreesUnder(const FVector& Pos, float Yaw, TArray<int32>& Out) const;
	/** Topples a tree toward a compass direction. */
	void Fell(int32 Index, float DirectionYaw);
	void RaiseAllTrees();

	/** Obstacle footprints for the radar. */
	TArray<FBox2D> Footprints;

private:
	FMeshBuilder LowRocks;
	UPROPERTY() TArray<UInstancedStaticMeshComponent*> TreeMeshes;
	TArray<int32> Falling;
	UProceduralMeshComponent* NewMesh(bool bGround);
	void BuildSky();
	void BuildGround();
	void BuildDesert(FRandomStream& R);
	void BuildField(FRandomStream& R);
	void BuildCity(FRandomStream& R);
	void Rock(FMeshBuilder& B, FRandomStream& R, float X, float Y, float Size, bool bFootprint = true);
	void House(FKit& Kit, FMeshBuilder& Walls, FRandomStream& R, float X, float Y, float HX, float HY, float H, bool bPitched, bool bDetail);
	void Window(FKit& Kit, const FVector& Centre, int32 Face, float HalfW, float HalfH, bool bDetail);
	void Rubble(FMeshBuilder& B, FRandomStream& R, float X, float Y, float Spread, int32 Count);
	UInstancedStaticMeshComponent* Plants(const TCHAR* Picture, float Aspect, const TArray<FTransform>& Spots, FLinearColor Tint, bool bShadow);
	void Scatter(FRandomStream& R, int32 Count, const TCHAR* Kind, int32 Variants, float MinH, float MaxH, float Half, FLinearColor Tint, bool bShadow, bool bTrees);
	bool FarFromSpawns(float X, float Y, float Size) const;
};
