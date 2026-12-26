// The look of the tank: an M1E3 Abrams for the host's side and a Soviet-era tank for the enemy, with camouflage and moving tracks.
#include "IronTank.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"

static constexpr float ModelDrop = 170.f; // the body box centre is this far above the ground
static constexpr int32 LinksPerSide = 74;
static constexpr float WheelX = 295.f, WheelZ = 58.f, WheelR = 52.f;
static constexpr float TrackLength = 4 * WheelX + 2 * PI * WheelR;
static constexpr float TrackY = 154.f;

/** Top of the sloped front plate at a distance X along the hull. */
static float GlacisZ(float X) { return 112.f + (355.f - X) * 0.55f; }

void AIronTank::BuildModel()
{
	auto Scene = [this](USceneComponent* Parent, const FVector& At)
	{
		USceneComponent* C = NewObject<USceneComponent>(this);
		C->SetupAttachment(Parent);
		C->SetRelativeLocation(At);
		C->RegisterComponent();
		return C;
	};
	auto Commit = [this](const FMeshBuilder& B, USceneComponent* Parent, UMaterialInterface* Mat)
	{
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this);
		M->SetupAttachment(Parent);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->RegisterComponent();
		B.Commit(M, 0, Mat, false);
		return M;
	};
	PaintMat = MakeSurface(this, true, TEXT("armor"), FLinearColor::White, 260.f, 0.25f);
	TurretMat = MakeSurface(this, true, TEXT("armor"), FLinearColor::White, 260.f, 0.25f);
	MarkMat = MakeSurface(this, true, TEXT("armor"), FLinearColor::White, 200.f, 0.2f);
	UMaterialInstanceDynamic* Steel = MakeSurface(this, true, TEXT("rust"), FLinearColor(0.2f, 0.19f, 0.18f), 120.f, 0.8f);
	UMaterialInstanceDynamic* Rubber = MakeSurface(this, true, TEXT("concrete"), FLinearColor(0.03f, 0.03f, 0.03f), 100.f);
	UMaterialInstanceDynamic* Canvas = MakeSurface(this, true, TEXT("concrete"), FLinearColor(0.16f, 0.13f, 0.08f), 70.f);
	UMaterialInstanceDynamic* Wood = MakeSurface(this, true, TEXT("rust"), FLinearColor(0.55f, 0.4f, 0.25f), 90.f);
	UMaterialInstanceDynamic* Lamp = MakeGlow(this, FLinearColor(2.f, 1.8f, 1.2f));
	UMaterialInstanceDynamic* Tail = MakeGlow(this, FLinearColor(1.5f, 0.05f, 0.02f));

	// The model is built with the ground at zero.
	Hull = Scene(RootComponent, FVector(0, 0, -ModelDrop));
	FMeshBuilder HP, HS, HR, HC, HW, HL, HT, HM;
	auto Bolt = [](FMeshBuilder& B, const FVector& At, const FVector& Out) { B.Cylinder(At, At + Out * 3.5f, 3.2f, 2.4f, 6); };

	HP.Wedge(-310, 290, 112, 40, -340, 330, 112, 112);
	HP.Wedge(-345, 355, 185, 112, -330, 250, 168, 170);
	const bool bAbrams = Kind == 1;
	const int32 Wheels = bAbrams ? 7 : 6;
	const float Tyre = bAbrams ? 36.f : 43.f, Spacing = bAbrams ? 75.f : 90.f, Axle = Tyre + 6;
	for (int32 s = -1; s <= 1; s += 2)
	{
		if (bAbrams)
		{
			// Deep flat side skirts in seven panels.
			for (int32 i = 0; i < 7; i++)
			{
				const float X = -267 + i * 89;
				HP.Box(FVector(X, s * 189, 108), FVector(43, 4, 36));
				for (int32 k = -1; k <= 1; k += 2) Bolt(HS, FVector(X + k * 32, s * 193, 132), FVector(0, s, 0));
				HS.Box(FVector(X, s * 192, 142), FVector(14, 3, 3));
			}
		}
		else
		{
			// A thin fender with a short rubber flap, so the big wheels show.
			HP.Box(FVector(0, s * 170, 135), FVector(340, 24, 3));
			for (int32 i = 0; i < 6; i++) HR.Box(FVector(-260 + i * 104, s * 192, 121), FVector(50, 2, 12));
		}
		HR.Box(FVector(362, s * 155, 92), FVector(3, 30, 24));
		HR.Box(FVector(-354, s * 155, 90), FVector(3, 30, 26));
		// Stowage bins or external fuel cells with lids and latches.
		for (int32 i = 0; i < 3; i++)
		{
			const float X = -230 + i * 112;
			const float Y = bAbrams ? 147.f : 166.f;
			HP.Box(FVector(X, s * Y, bAbrams ? 181 : 152), FVector(52, 22, bAbrams ? 12 : 15));
			HP.Box(FVector(X, s * Y, bAbrams ? 195 : 169), FVector(54, 24, 2.5f));
			HS.Box(FVector(X - 24, s * (Y + 24), bAbrams ? 188 : 160), FVector(4, 2.5f, 6));
			HS.Box(FVector(X + 24, s * (Y + 24), bAbrams ? 188 : 160), FVector(4, 2.5f, 6));
		}
		// Headlights with guards, tail lamps and tow hooks.
		HS.Cylinder(FVector(322, s * 135, 135), FVector(344, s * 135, 135), 16, 16, 12);
		HL.Cylinder(FVector(344, s * 135, 135), FVector(346, s * 135, 135), 11, 11, 12);
		for (int32 k = -1; k <= 1; k++) HS.Box(FVector(350, s * 135 + k * 11, 135), FVector(2, 1.5f, 20));
		HT.Box(FVector(-346, s * 160, 128), FVector(2, 12, 6));
		for (const float X : { 342.f, -348.f })
		{
			HS.Box(FVector(X, s * 62, 92), FVector(14, 5, 12));
			HS.Cylinder(FVector(X + (X > 0 ? 12 : -12), s * 62 - 9, 88), FVector(X + (X > 0 ? 12 : -12), s * 62 + 9, 88), 7, 7, 8);
		}
		// Road wheels with tyres, dished hubs and bolts.
		for (int32 i = 0; i < Wheels; i++)
		{
			const float X = (i - (Wheels - 1) * 0.5f) * Spacing;
			HR.Cylinder(FVector(X, s * 130, Axle), FVector(X, s * 148, Axle), Tyre, Tyre, 24);
			HR.Cylinder(FVector(X, s * 160, Axle), FVector(X, s * 178, Axle), Tyre, Tyre, 24);
			HP.Cylinder(FVector(X, s * 176, Axle), FVector(X, s * 180, Axle), Tyre - 8, Tyre - 10, 24);
			HS.Cylinder(FVector(X, s * 180, Axle), FVector(X, s * 182, Axle), Tyre - 18, Tyre - 20, 20);
			HP.Cylinder(FVector(X, s * 182, Axle), FVector(X, s * 188, Axle), 12, 8, 12);
			if (bAbrams)
				for (int32 b = 0; b < 8; b++)
				{
					const float A = b * PI / 4;
					Bolt(HS, FVector(X + FMath::Cos(A) * 14, s * 182, Axle + FMath::Sin(A) * 14), FVector(0, s, 0));
				}
			else
				// Six raised ribs, the star pattern on Soviet road wheels.
				for (int32 b = 0; b < 6; b++)
				{
					const float A = b * PI / 3;
					const FVector D(FMath::Cos(A), 0, FMath::Sin(A));
					HP.Cylinder(FVector(X, s * 182, Axle) + D * 8, FVector(X, s * 182, Axle) + D * (Tyre - 10), 5, 4, 8);
				}
		}
		for (int32 i = 0; i < 3; i++) HS.Cylinder(FVector(-150 + i * 150, s * 128, 95), FVector(-150 + i * 150, s * 176, 95), 11, 11, 10);
		// Drive sprocket with teeth at the back, spoked idler at the front.
		for (int32 e = -1; e <= 1; e += 2)
		{
			const float X = e * WheelX;
			HS.Cylinder(FVector(X, s * 134, WheelZ), FVector(X, s * 142, WheelZ), 45, 45, 24);
			HS.Cylinder(FVector(X, s * 166, WheelZ), FVector(X, s * 174, WheelZ), 45, 45, 24);
			HS.Cylinder(FVector(X, s * 142, WheelZ), FVector(X, s * 168, WheelZ), 20, 20, 12);
			HP.Cylinder(FVector(X, s * 174, WheelZ), FVector(X, s * 185, WheelZ), 20, 12, 14);
			for (int32 b = 0; b < (e < 0 ? 16 : 6); b++)
			{
				const float A = b * 2 * PI / (e < 0 ? 16 : 6);
				const FVector D(FMath::Cos(A), 0, FMath::Sin(A));
				const FVector C(X, s * 176, WheelZ);
				if (e < 0) HS.Cylinder(C + D * 42, C + D * 55, 5, 2, 6);
				else HP.Cylinder(C + D * 14, C + D * 41, 5, 5, 8);
			}
		}
		// Tow cable lying along the deck edge.
		for (int32 i = 0; i < 10; i++)
		{
			const float X = -250 + i * 45;
			HS.Cylinder(FVector(X, s * 119, 173 + 2 * (i % 2)), FVector(X + 45, s * 119, 173 + 2 * ((i + 1) % 2)), 3.5f, 3.5f, 6);
		}
	}
	const float Slope = -FMath::RadiansToDegrees(FMath::Atan(0.55f));
	if (bAbrams)
	{
		// Engine deck with louvred grilles, and a wide exhaust grille across the back.
		for (int32 s = -1; s <= 1; s += 2)
		{
			for (int32 i = 0; i < 9; i++) HS.Box(FVector(-318 + i * 14, s * 55, 172), FVector(4, 46, 2.5f));
			HP.Box(FVector(-262, s * 105, 173), FVector(68, 3, 4));
			HP.Cylinder(FVector(-165, s * 62, 170), FVector(-165, s * 62, 176), 34, 32, 20);
		}
		for (int32 i = 0; i < 6; i++) HS.Box(FVector(-346, 0, 118 + i * 9), FVector(3, 100, 2.5f));
		// Three crew hatches side by side in the front of the hull, each with periscopes, and cameras.
		for (int32 c = -1; c <= 1; c++)
		{
			HP.Cylinder(FVector(196, c * 74, 170), FVector(196, c * 74, 179), 31, 29, 20);
			HS.Box(FVector(168, c * 74, 178), FVector(5, 12, 3));
			HP.Box(FVector(232, c * 74, 177), FVector(8, 14, 7));
			HR.Box(FVector(241, c * 74, 179), FVector(1, 11, 3));
		}
		for (int32 s = -1; s <= 1; s += 2)
		{
			HP.Box(FVector(292, s * 150, GlacisZ(292) + 12), FVector(12, 12, 9));
			HR.Box(FVector(305, s * 150, GlacisZ(292) + 13), FVector(1, 8, 5));
		}
		for (int32 i = -2; i <= 2; i++) HP.BoxRot(FVector(300, i * 52, GlacisZ(300) + 3), FVector(30, 24, 2.5f), FRotator(Slope, 0, 0));
		for (int32 s = -1; s <= 1; s += 2) HM.Box(FVector(155, s * 194, 112), FVector(14, 1, 26));
	}
	else
	{
		// Engine deck with a round cooling fan and a side exhaust.
		for (int32 i = 0; i < 7; i++) HS.Box(FVector(-312 + i * 15, 0, 172), FVector(4, 90, 2.5f));
		HP.Cylinder(FVector(-175, -48, 170), FVector(-175, -48, 177), 48, 45, 24);
		HS.Cylinder(FVector(-175, -48, 177), FVector(-175, -48, 179), 30, 30, 20);
		HS.Box(FVector(-250, -183, 150), FVector(48, 14, 13));
		HR.Box(FVector(-300, -183, 150), FVector(3, 11, 9));
		// One driver's hatch in the middle, a V-shaped splash guard and rows of reactive armour.
		HP.Cylinder(FVector(212, 0, 170), FVector(212, 0, 177), 34, 32, 20);
		HP.Box(FVector(244, 0, 176), FVector(8, 13, 7));
		HR.Box(FVector(253, 0, 178), FVector(1, 10, 3));
		for (int32 s = -1; s <= 1; s += 2) HP.BoxRot(FVector(322, s * 62, GlacisZ(322) + 9), FVector(5, 72, 9), FRotator(Slope, s * -22.f, 0));
		for (int32 row = 0; row < 2; row++)
			for (int32 i = -3; i <= 3; i++)
			{
				const float X = 300 - row * 36;
				HP.BoxRot(FVector(X, i * 42, GlacisZ(X) + 7), FVector(16, 19, 6), FRotator(Slope, 0, 0));
			}
		// Two long-range fuel drums on the back, with the unditching log below them.
		for (int32 s = -1; s <= 1; s += 2)
		{
			HP.Cylinder(FVector(-384, s * 8, 176), FVector(-384, s * 150, 176), 38, 38, 20);
			for (const float Y : { 30.f, 128.f }) HS.Cylinder(FVector(-384, s * Y, 176), FVector(-384, s * (Y + 7), 176), 40, 40, 20);
			HS.Box(FVector(-358, s * 80, 140), FVector(22, 5, 4));
		}
		HW.Cylinder(FVector(-374, -165, 108), FVector(-374, 165, 108), 19, 18, 12);
		for (int32 s = -1; s <= 1; s += 2) HM.Box(FVector(155, s * 196, 137), FVector(20, 1, 9));
	}
	Commit(HP, Hull, PaintMat);
	Commit(HS, Hull, Steel);
	Commit(HR, Hull, Rubber);
	Commit(HW, Hull, Wood);
	Commit(HL, Hull, Lamp);
	Commit(HT, Hull, Tail);
	HullMarks = Commit(HM, Hull, MarkMat);

	Turret = Scene(Hull, FVector(-10, 0, 174));
	FMeshBuilder TP, TS, TR, TC, TM;
	TP.Cylinder(FVector(-10, 0, -6), FVector(-10, 0, 6), 128, 128, 40);
	if (bAbrams)
	{
		// M1E3: a short, flat, unmanned turret with pointed cheeks and a big ammunition magazine behind.
		TP.Wedge(-115, 110, 104, 4, -112, 70, 82, 80);
		for (int32 s = -1; s <= 1; s += 2)
		{
			const float In = s * 26.f, Out = s * 112.f;
			const FVector Cheek[8] = { {110, In, 6}, {188, In, 22}, {128, Out, 6}, {80, Out, 6}, {68, In, 80}, {126, In, 66}, {90, s * 90.f, 66}, {56, s * 90.f, 80} };
			TP.Solid(Cheek);
			// Side armour panels, smoke launchers and protection-system radar plates.
			for (int32 i = 0; i < 3; i++) TP.Box(FVector(-82 + i * 62, s * 108, 34), FVector(28, 6, 24));
			for (int32 i = 0; i < 4; i++)
				for (int32 k = 0; k < 2; k++)
					TS.Cylinder(FVector(20 + i * 17, s * 112, 60 + k * 17), FVector(36 + i * 17, s * 134, 70 + k * 17), 7, 7, 8);
			TR.BoxRot(FVector(96, s * 100, 72), FVector(15, 2.5f, 13), FRotator(0, s * 40.f, 0));
			TR.BoxRot(FVector(-240, s * 112, 72), FVector(15, 2.5f, 13), FRotator(0, s * 135.f, 0));
			TM.Box(FVector(-180, s * 121.5f, 68), FVector(40, 1, 5));
			// Aerials.
			TS.Cylinder(FVector(-224, s * 92, 80), FVector(-224, s * 92, 96), 6, 5, 8);
			TS.Cylinder(FVector(-224, s * 92, 96), FVector(-248, s * 98, s > 0 ? 340 : 270), 1.8f, 0.8f, 5);
		}
		TP.Box(FVector(-180, 0, 45), FVector(70, 120, 36));
		for (int32 i = -1; i <= 1; i++) TP.Box(FVector(-178, i * 76, 83), FVector(54, 34, 2.5f));
		for (int32 i = 0; i < 7; i++) TS.Box(FVector(-253, -96.f + i * 32.f, 45), FVector(3, 2.5f, 28));
		// Remote weapon station: grenade launcher, machine gun, missile tube and sensor box.
		TP.Cylinder(FVector(-55, -38, 80), FVector(-55, -38, 112), 24, 18, 16);
		TS.Box(FVector(-55, -38, 120), FVector(24, 30, 7));
		TS.Box(FVector(-48, -50, 134), FVector(20, 9, 9));
		TS.Cylinder(FVector(-28, -50, 136), FVector(24, -50, 136), 7, 7, 10);
		TS.Box(FVector(-52, -26, 133), FVector(16, 5, 5));
		TS.Cylinder(FVector(-36, -26, 135), FVector(38, -26, 135), 2.5f, 2.5f, 8);
		TP.Cylinder(FVector(-92, -74, 134), FVector(-6, -74, 134), 13, 13, 14);
		TS.Box(FVector(-55, -62, 126), FVector(8, 8, 4));
		TP.Box(FVector(-56, -6, 134), FVector(14, 11, 13));
		TR.Box(FVector(-41, -6, 135), FVector(1.5f, 8, 9));
		// Two sight masts.
		for (const float Y : { 52.f, 0.f })
		{
			const float H = Y > 0 ? 128.f : 108.f, X = Y > 0 ? -10.f : -120.f;
			TS.Cylinder(FVector(X, Y, 78), FVector(X, Y, H), 8, 8, 10);
			TP.Box(FVector(X, Y, H + 11), FVector(15, 14, 12));
			TR.Box(FVector(X + 16, Y, H + 12), FVector(1.5f, 10, 7));
		}
		TM.Box(FVector(-262, 98, 322), FVector(17, 0.8f, 10));
	}
	else
	{
		// Soviet cast turret: a low rounded dome.
		const float Z[6] = { 2, 28, 50, 66, 76, 81 }, R[6] = { 130, 122, 103, 76, 48, 14 };
		for (int32 i = 0; i < 5; i++) TP.Cylinder(FVector(-10, 0, Z[i]), FVector(-10, 0, Z[i + 1]), R[i], R[i + 1], 32);
		for (int32 s = -1; s <= 1; s += 2)
		{
			// Reactive armour bricks in a V over the front of the dome.
			for (int32 i = 0; i < 4; i++)
			{
				const float A = s * (18.f + i * 19.f);
				const FRotator Yaw(0, A, 0);
				TP.BoxRot(FVector(-10, 0, 0) + Yaw.RotateVector(FVector(130, 0, 24)), FVector(9, 19, 13), FRotator(18, A, 0));
				TP.BoxRot(FVector(-10, 0, 0) + Yaw.RotateVector(FVector(110, 0, 48)), FVector(8, 17, 11), FRotator(36, A, 0));
			}
			TM.Box(FVector(-150, s * 85.5f, 40), FVector(26, 1, 6));
		}
		// Stowage boxes and the snorkel tube across the back.
		TP.Box(FVector(-148, 0, 32), FVector(22, 84, 22));
		TS.Cylinder(FVector(-182, -110, 44), FVector(-182, 110, 44), 14, 14, 14);
		for (int32 s = -1; s <= 1; s += 2) TS.Box(FVector(-174, s * 70, 44), FVector(12, 3, 17));
		// Infra-red searchlight beside the gun.
		TS.Box(FVector(108, 52, 46), FVector(12, 4, 4));
		TS.Cylinder(FVector(112, 56, 56), FVector(142, 56, 56), 19, 19, 16);
		TR.Cylinder(FVector(142, 56, 56), FVector(144, 56, 56), 16, 16, 16);
		// Commander's cupola with a heavy machine gun, gunner's hatch and sight.
		TP.Cylinder(FVector(-35, -52, 62), FVector(-35, -52, 92), 40, 36, 20);
		TP.Cylinder(FVector(-35, -52, 92), FVector(-35, -52, 99), 28, 24, 20);
		TS.Cylinder(FVector(2, -52, 92), FVector(2, -52, 114), 4, 4, 8);
		TS.Box(FVector(6, -52, 118), FVector(24, 7, 8));
		TS.Box(FVector(0, -68, 114), FVector(11, 9, 10));
		TS.Cylinder(FVector(30, -52, 120), FVector(130, -52, 120), 3.5f, 3.5f, 8);
		TP.Cylinder(FVector(-35, 52, 68), FVector(-35, 52, 82), 32, 30, 20);
		TP.Box(FVector(48, 48, 70), FVector(20, 17, 12));
		TR.Box(FVector(69, 48, 71), FVector(1.5f, 12, 7));
		// Smoke mortars on the left side, grab rails and aerial.
		for (int32 i = 0; i < 6; i++) TS.Cylinder(FVector(-30 - i * 16, -112 + i * 4, 44), FVector(-22 - i * 16, -140 + i * 4, 58), 7, 7, 8);
		TS.Cylinder(FVector(-110, 98, 52), FVector(10, 112, 52), 2.5f, 2.5f, 6);
		TS.Cylinder(FVector(-92, 56, 66), FVector(-92, 56, 82), 6, 5, 8);
		TS.Cylinder(FVector(-92, 56, 82), FVector(-112, 62, 330), 1.8f, 0.8f, 5);
		TM.Box(FVector(-128, 62, 312), FVector(17, 0.8f, 10));
	}
	Commit(TP, Turret, TurretMat);
	Commit(TS, Turret, Steel);
	Commit(TR, Turret, Rubber);
	Commit(TC, Turret, Canvas);
	TurretMarks = Commit(TM, Turret, MarkMat);

	for (int32 s = -1; s <= 1; s += 2)
	{
		UTextRenderComponent* Number = NewObject<UTextRenderComponent>(this);
		Number->SetupAttachment(Turret);
		if (bAbrams) Number->SetRelativeLocationAndRotation(FVector(-180, s * 123.f, 48), FRotator(0, s * 90.f, 0));
		else Number->SetRelativeLocationAndRotation(FVector(-18, s * 127.f, 26), FRotator(14, s * 90.f, 0));
		Number->SetHorizontalAlignment(EHTA_Center);
		Number->SetVerticalAlignment(EVRTA_TextCenter);
		Number->SetWorldSize(36);
		Number->SetTextRenderColor(FColor(225, 225, 215));
		Number->RegisterComponent();
		Numbers.Add(Number);
	}

	Gun = Scene(Turret, FVector(160, 0, 42));
	FMeshBuilder GP, GS, GC;
	if (bAbrams)
	{
		// 120 mm smoothbore: thick thermal sleeve, bore evacuator and muzzle sensor.
		GP.Box(FVector(24, 0, 0), FVector(30, 26, 22));
		GC.Cylinder(FVector(52, 0, 0), FVector(72, 0, 0), 19, 15, 12);
		GP.Cylinder(FVector(70, 0, 0), FVector(466, 0, 0), 13, 11.5f, 20);
		GP.Cylinder(FVector(90, 0, 0), FVector(228, 0, 0), 15.5f, 15, 20);
		GP.Cylinder(FVector(232, 0, 0), FVector(318, 0, 0), 21, 21, 20);
		GP.Cylinder(FVector(322, 0, 0), FVector(446, 0, 0), 14, 13.5f, 20);
		for (const float X : { 90.f, 160.f, 228.f, 322.f, 384.f, 446.f }) GS.Cylinder(FVector(X, 0, 0), FVector(X + 4, 0, 0), 16.5f, 16.5f, 20);
		GS.Box(FVector(456, 0, 15), FVector(9, 5, 4));
		GS.Cylinder(FVector(40, 22, 8), FVector(92, 22, 8), 4, 4, 8);
	}
	else
	{
		// 125 mm gun: long and slim with a fume extractor half way, and no muzzle brake.
		GP.Box(FVector(6, 0, 0), FVector(20, 22, 19));
		GC.Cylinder(FVector(22, 0, 0), FVector(72, 0, 0), 24, 14, 14);
		GP.Cylinder(FVector(65, 0, 0), FVector(466, 0, 0), 11, 9.5f, 20);
		GP.Cylinder(FVector(258, 0, 0), FVector(320, 0, 0), 18, 18, 20);
		for (const float X : { 90.f, 138.f, 186.f, 234.f, 322.f, 370.f, 418.f }) GS.Cylinder(FVector(X, 0, 0), FVector(X + 5, 0, 0), 13.5f, 13.5f, 16);
		GS.Cylinder(FVector(459, 0, 0), FVector(466, 0, 0), 11.5f, 11.5f, 16);
	}
	GC.Cylinder(FVector(466, 0, 0), FVector(467, 0, 0), 7, 7, 12);
	Commit(GP, Gun, TurretMat);
	Commit(GS, Gun, Steel);
	Commit(GC, Gun, Canvas);

	auto Links = [this](UMaterialInterface* Mat)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(Hull);
		C->RegisterComponent();
		return C;
	};
	TrackSteel = Links(Steel);
	TrackPads = Links(Rubber);
	for (int32 i = 0; i < LinksPerSide * 2; i++)
	{
		for (int32 k = 0; k < 4; k++) TrackSteel->AddInstance(FTransform::Identity);
		TrackPads->AddInstance(FTransform::Identity);
	}
	PoseTracks();
}

/** A point on the track loop. Pitch keeps the link's local +Z pointing into the loop. */
static void TrackPoint(float D, float& X, float& Z, float& Pitch)
{
	const float Straight = 2 * WheelX, Arc = PI * WheelR;
	D = FMath::Fmod(D, TrackLength);
	if (D < 0) D += TrackLength;
	if (D < Straight) { X = WheelX - D; Z = WheelZ - WheelR; Pitch = 0; return; }
	D -= Straight;
	if (D < Arc) { const float A = D / WheelR; X = -WheelX - FMath::Sin(A) * WheelR; Z = WheelZ - FMath::Cos(A) * WheelR; Pitch = -FMath::RadiansToDegrees(A); return; }
	D -= Arc;
	if (D < Straight) { X = -WheelX + D; Z = WheelZ + WheelR; Pitch = 180; return; }
	D -= Straight;
	const float A = D / WheelR;
	X = WheelX + FMath::Sin(A) * WheelR; Z = WheelZ + FMath::Cos(A) * WheelR; Pitch = -180 - FMath::RadiansToDegrees(A);
}

void AIronTank::PoseTracks()
{
	if (!TrackSteel) return;
	TArray<FTransform> Steel, Pads;
	Steel.Reserve(LinksPerSide * 8);
	Pads.Reserve(LinksPerSide * 2);
	for (int32 s = 0; s < 2; s++)
	{
		const float Y = (s == 0 ? -1.f : 1.f) * TrackY;
		for (int32 i = 0; i < LinksPerSide; i++)
		{
			float X, Z, Pitch;
			TrackPoint(TrackPhase[s] + i * TrackLength / LinksPerSide, X, Z, Pitch);
			const FTransform Link(FRotator(Pitch, 0, 0), FVector(X, Y, Z));
			auto Part = [&](TArray<FTransform>& To, const FVector& At, const FVector& Size)
			{
				To.Add(FTransform(FQuat::Identity, At, Size / 100) * Link);
			};
			Part(Steel, FVector(0, 0, 0), FVector(17, 54, 5));      // plate
			Part(Steel, FVector(9.5f, 0, -1), FVector(5, 62, 8));   // hinge pin and end connectors
			Part(Steel, FVector(0, 0, 8), FVector(9, 6, 12));       // guide horn
			Part(Steel, FVector(-2, 0, -4), FVector(4, 50, 4));     // grouser
			Part(Pads, FVector(2, 0, -4), FVector(9, 40, 4));       // rubber pad
		}
	}
	TrackSteel->BatchUpdateInstancesTransforms(0, Steel, false, true, true);
	TrackPads->BatchUpdateInstancesTransforms(0, Pads, false, true, true);
}

void AIronTank::AnimateTracks(float Moved, float TurnedRadians)
{
	// Each track runs at its own speed from how the hull actually moved.
	if (FMath::Abs(Moved) < 0.01f && FMath::Abs(TurnedRadians) < 0.0001f) return;
	for (int32 s = 0; s < 2; s++)
		TrackPhase[s] = FMath::Fmod(TrackPhase[s] + Moved - (s == 0 ? -1.f : 1.f) * TurnedRadians * TrackY, TrackLength);
	PoseTracks();
}

void AIronTank::OnRep_Look()
{
	if (Kind == 0) return; // the side is not known yet
	if (Kind != BuiltKind)
	{
		if (Hull)
		{
			TArray<USceneComponent*> Parts;
			Hull->GetChildrenComponents(true, Parts);
			for (USceneComponent* Part : Parts) Part->DestroyComponent();
			Hull->DestroyComponent();
			Numbers.Empty();
		}
		BuildModel();
		BuiltKind = Kind;
	}
	// Camouflage: woodland, desert, winter. Red teams fight in desert colours, blue in grey-blue.
	static const FLinearColor Schemes[5][3] = {
		{ {0.085f, 0.125f, 0.045f}, {0.11f, 0.06f, 0.028f}, {0.014f, 0.014f, 0.011f} },
		{ {0.46f, 0.32f, 0.16f}, {0.2f, 0.11f, 0.05f}, {0.14f, 0.15f, 0.07f} },
		{ {0.3f, 0.32f, 0.33f}, {0.62f, 0.64f, 0.63f}, {0.06f, 0.07f, 0.08f} },
		{ {0.13f, 0.2f, 0.29f}, {0.045f, 0.075f, 0.13f}, {0.34f, 0.39f, 0.44f} },
		{ {0.055f, 0.085f, 0.035f}, {0.075f, 0.1f, 0.045f}, {0.035f, 0.055f, 0.025f} } };
	// Without teams the Abrams is desert tan and the Soviet tanks are plain dark olive.
	const int32 Scheme = Team == 1 ? 1 : Team == 2 ? 3 : Kind == 1 ? 1 : 4;
	const FLinearColor Burnt = bDead ? FLinearColor(0.07f, 0.06f, 0.05f) : FLinearColor::White;
	for (UMaterialInstanceDynamic* M : { PaintMat, TurretMat })
	{
		M->SetScalarParameterValue(TEXT("Camo"), 1.f);
		M->SetScalarParameterValue(TEXT("AvgLum"), 0.063f); // average brightness of the armour photo
		M->SetScalarParameterValue(TEXT("DustTop"), M == PaintMat ? 150.f : -1000.f);
		M->SetVectorParameterValue(TEXT("ColA"), Schemes[Scheme][0]);
		M->SetVectorParameterValue(TEXT("ColB"), Schemes[Scheme][1]);
		M->SetVectorParameterValue(TEXT("ColC"), Schemes[Scheme][2]);
		M->SetVectorParameterValue(TEXT("Tint"), Burnt);
	}
	const FLinearColor Mark = Team == 1 ? FLinearColor(7.f, 0.3f, 0.2f) : FLinearColor(0.2f, 1.4f, 9.f);
	MarkMat->SetVectorParameterValue(TEXT("Tint"), Mark);
	HullMarks->SetVisibility(Team != 0 && !bDead);
	TurretMarks->SetVisibility(Team != 0 && !bDead);
	for (UTextRenderComponent* N : Numbers)
	{
		N->SetText(FText::FromString(FString::FromInt(101 + Paint)));
		N->SetVisibility(!bDead);
	}
}
