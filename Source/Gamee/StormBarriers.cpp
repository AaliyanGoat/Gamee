// The newer districts, the barriers across the road, and everything that moves, falls or gets knocked about.
#include "StormWorld.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FName Made(TEXT("Generated"));
	const FVector Gone(0, 0, -100000.f);
	/** Length of road each piece takes up, in cm. */
	float LengthOf(EPiece K)
	{
		switch (K)
		{
		case EPiece::Chicane: return 15000.f;
		case EPiece::Works: return 2600.f;
		case EPiece::Stacks: return 2600.f;
		case EPiece::Barricade: return 4500.f;
		default: return 800.f;
		}
	}
	constexpr float TrainStart = 11000.f, TrainSpeed = 1650.f, TrainLong = 2750.f;
	constexpr float SwingReach = 470.f, SwingCable = 1040.f, SwingRate = 1.25f;
}

const TCHAR* AStormWorld::PieceWarning(EPiece K)
{
	static const TCHAR* W[] = { TEXT("ROAD BLOCKS"), TEXT("ROAD WORKS"), TEXT("WRECK AHEAD"), TEXT("PIPES ON THE ROAD"), TEXT("NARROW PASSAGE"), TEXT("BARRICADE  -  TAKE THE RAMP"), TEXT("LOW BEAM  -  HOLD C TO DUCK"),
		TEXT("TRAIN COMING  -  BEAT IT OR BRAKE"), TEXT("SWINGING LOAD"), TEXT("LOOSE BARRELS"), TEXT("FALLING ROCK"), TEXT("TRUCK PULLING OUT"), TEXT("THE CHIMNEY IS COMING DOWN") };
	return W[(int32)K];
}

// ---------------------------------------------------------------- districts

void AStormWorld::Stand(EGroup G, float S, float Lat, float Z, float Scale, float Yaw)
{
	FVector P, T, R;
	Sample(S, P, T, R);
	Pending[G].Add(FTransform(FRotator(0.f, T.Rotation().Yaw + Yaw, 0.f), P + R * Lat + FVector(0, 0, Z), FVector(Scale)));
}

bool AStormWorld::NeedsGap(float S, float Side, float Room) const
{
	for (const FGap& X : Gaps) if (X.bSide[Side > 0.f] && FMath::Abs(X.S - S) < X.Half + Room) return true;
	for (const FPiece& X : Job().Pieces)
	{
		const float At = PieceS(X);
		if (X.Kind == EPiece::Train && FMath::Abs(At - S) < 900.f + Room) return true;
		if ((X.Kind == EPiece::PullOut || X.Kind == EPiece::Topple) && X.Side * Side > 0.f && FMath::Abs(At - S) < 260.f + Room) return true;
	}
	return false;
}

void AStormWorld::BuildYard(const FRoadStretch& Z)
{
	int32 k = 0;
	for (float S = Z.From + 200.f; S < Z.To; S += 400.f, ++k)
	{
		const float L = HalfWidth(S) + Shoulder(S);
		for (float Side : { -1.f, 1.f })
		{
			Put(Trim, S, (L + 1300.f) * Side, -230.f, FVector(440, 2600, 220));
			for (float Row : { 300.f, 780.f, 1260.f }) for (float Y : { -72.f, 72.f }) Put(Metal, S, (L + Row + Y) * Side, -10.f, FVector(420, 9, 12));
		}
		// Signal gantries.
		if (k % 11 == 5 && !NeedsGap(S, 1.f, 200.f) && !NearCrossing(S, 300.f))
		{
			for (float Side : { -1.f, 1.f }) Put(Metal, S, (L + 60.f) * Side, 0.f, FVector(34, 34, 720));
			Put(Metal, S, 0.f, 690.f, FVector(60, 2.f * L + 200.f, 46));
			for (float Y : { -330.f, 330.f }) { Put(Metal, S - 20.f, Y, 560.f, FVector(18, 60, 140)); Put(Glow, S - 32.f, Y, 580.f, FVector(6, 26, 26)); }
		}
		if (k % 3 == 0) for (float Side : { -1.f, 1.f }) Put(Cable, S + 600.f, (L + 540.f) * Side, 620.f, FVector(1230, 5, 5));
		if (k % 6 == 1) AddLight(S, (k % 12 == 1 ? 1.f : -1.f) * L, 560.f, FLinearColor(1.f, .70f, .40f), 5.f, 1500.f);
	}
	// Standing goods trains, with gaps to look through.
	for (float Side : { -1.f, 1.f })
		for (float Row : { 300.f, 780.f, 1260.f })
			for (float S = Z.From + Rng.FRandRange(500.f, 1300.f); S < Z.To - 500.f; S += 900.f)
				if (Rng.FRand() < 0.72f && !NeedsGap(S, Side, 500.f)) Stand(Rng.FRand() < 0.5f ? Wagon0 : Wagon1, S, (HalfWidth(S) + Shoulder(S) + Row) * Side, 0.f, 1.f, 0.f);
	for (float S = Z.From + 1800.f; S < Z.To - 800.f; S += Rng.FRandRange(4500.f, 7000.f))
	{
		const float Side = Rng.FRand() < 0.5f ? -1.f : 1.f, L = HalfWidth(S) + Shoulder(S) + 2300.f;
		if (NeedsGap(S, Side, 900.f) || IsFree()) continue;
		Building(S, Side, L, Rng.FRandRange(900.f, 1600.f), Rng.FRandRange(500.f, 1000.f), -4200.f);
	}
}

void AStormWorld::BuildQuay(const FRoadStretch& Z)
{
	int32 k = 0;
	for (float S = Z.From + 200.f; S < Z.To; S += 400.f, ++k)
	{
		const float L = HalfWidth(S) + Shoulder(S);
		// Water on the right, the container yard on the left.
		Put(Water, S, L + 9000.f, -560.f, FVector(1400, 18000, 50));
		Put(Wall3, S, L + 45.f, -900.f, FVector(440, 90, 890));
		Put(Trim, S, L + 45.f, -14.f, FVector(440, 100, 40));
		if (k % 2) Put(Metal, S, L + 20.f, 26.f, FVector(34, 34, 42));
		Put(Trim, S, -(L + 1500.f), -230.f, FVector(440, 3000, 220));
		if (k % 6 == 3) { Put(LampPost, S, L - 55.f, 0.f, FVector(68, 191, 627), 180.f); AddLight(S, L - 130.f, 560.f, FLinearColor(1.f, .74f, .46f), 5.f, 1500.f); }
	}
	for (float S = Z.From + 500.f; S < Z.To - 400.f; S += 640.f)
		for (int32 Row = 0; Row < 3; ++Row)
		{
			const int32 High = Rng.RandRange(Row ? 1 : 0, Row == 2 ? 4 : 3);
			if (NeedsGap(S, -1.f, 400.f)) continue;
			for (int32 h = 0; h < High; ++h) Stand((EGroup)(Container0 + Rng.RandRange(0, 2)), S + Rng.FRandRange(-12.f, 12.f), -(HalfWidth(S) + Shoulder(S) + 260.f + Row * 420.f), h * 262.f, 1.f, Rng.FRandRange(-1.f, 1.f));
		}
	// Travelling cranes straddling the road.
	for (float S = Z.From + 2600.f; S < Z.To - 1500.f; S += 9000.f)
	{
		if (NeedsGap(S, 1.f, 700.f) || NearCrossing(S, 700.f)) continue;
		const float L = HalfWidth(S) + Shoulder(S);
		for (float Side : { -1.f, 1.f })
		{
			for (float X : { -260.f, 260.f }) Put(Metal, S + X, (L + 10.f) * Side, 0.f, FVector(60, 60, 1500));
			for (float H : { 300.f, 900.f }) Put(Metal, S, (L + 10.f) * Side, H, FVector(560, 34, 40));
		}
		for (float X : { -200.f, 200.f }) Put(Metal, S + X, 500.f, 1500.f, FVector(70, 2.f * L + 2400.f, 110));
		Put(Cloth1, S, 200.f, 1400.f, FVector(300, 260, 190));
		for (float Y : { -60.f, 60.f }) Put(Cable, S, 200.f + Y, 900.f, FVector(5, 5, 520));
		Stand(Container0, S, 200.f, 640.f, 1.f, 90.f);
	}
	const float Mid = (Z.From + Z.To) * 0.5f;
	Stand(Ship, Mid, HalfWidth(Mid) + Shoulder(Mid) + 760.f, -510.f, 1.f, 0.f);
}

void AStormWorld::BuildQuarry(const FRoadStretch& Z)
{
	for (float S = Z.From + 100.f; S < Z.To; S += 400.f)
	{
		const float L = HalfWidth(S) + Shoulder(S);
		for (float Side : { -1.f, 1.f }) Put(Wall3, S, (L + 700.f) * Side, -260.f, FVector(440, 1420, 245));
	}
	// Cut faces stepping up on both sides, open here and there.
	for (float Side : { -1.f, 1.f })
		for (float S = Z.From + 300.f; S < Z.To - 200.f; S += Rng.FRandRange(420.f, 640.f))
		{
			const float L = HalfWidth(S) + Shoulder(S), Big = Rng.FRandRange(3.6f, 5.6f);
			const bool bLow = NeedsGap(S, Side, 500.f) || FMath::Fmod(S, 9000.f) < 1500.f;
			Stand(Rock, S, (L + Big * 122.f) * Side, bLow ? -Big * 70.f : Big * 20.f, Big, Rng.FRandRange(0.f, 360.f));
			if (!bLow) Stand(Rock, S + 200.f, (L + 1250.f) * Side, Rng.FRandRange(300.f, 800.f), Rng.FRandRange(6.f, 9.f), Rng.FRandRange(0.f, 360.f));
			if (Rng.FRand() < 0.6f) Stand(Rubble, S, (L - 30.f) * Side, -6.f, Rng.FRandRange(1.f, 1.7f), Rng.FRandRange(0.f, 360.f));
		}
	// Conveyors carrying stone across.
	for (float S = Z.From + 5200.f; S < Z.To - 3000.f; S += 13000.f)
	{
		const float L = HalfWidth(S) + Shoulder(S);
		Put(Metal, S, 0.f, 860.f, FVector(150, 2.f * L + 1700.f, 26), 0.f, 0.f, 9.f);
		for (float X : { -80.f, 80.f }) Put(Metal, S + X, 0.f, 880.f, FVector(12, 2.f * L + 1700.f, 60), 0.f, 0.f, 9.f);
		for (float Side : { -1.f, 1.f }) for (float X : { -90.f, 90.f }) Put(Metal, S + X, (L + 40.f) * Side, 0.f, FVector(24, 24, Side > 0.f ? 780.f : 1010.f));
		for (float Y = -L; Y < L; Y += 170.f) Stand(Rubble, S, Y, 890.f - Y * 0.158f, .5f, Y);
	}
	for (float S = Z.From + 1500.f; S < Z.To - 500.f; S += 2600.f) AddLight(S, 0.f, 620.f, FLinearColor(1.f, .74f, .46f), 3.f, 1700.f);
}

void AStormWorld::BuildAlley(const FRoadStretch& Z)
{
	// Tall old houses, close together, with arches between them.
	for (float Side : { -1.f, 1.f })
		for (float S = Z.From + (Z.From > 0.f ? 500.f : 200.f); S < Z.To - 300.f;)
		{
			const float W = Rng.FRandRange(520.f, 820.f), Mid = S + W * 0.5f, L = HalfWidth(Mid) + Shoulder(Mid) + 40.f;
			// Some houses stand out into the street: their corners are real and hard.
			const float Out = Rng.FRand() < 0.3f ? 110.f : 0.f;
			Building(Mid, Side, L - Out, W - 10.f, Rng.FRandRange(1300.f, 2300.f), -4200.f);
			if (Out > 0.f) Put(Guard, Mid, (L + 100.f - Out) * Side, 0.f, FVector(W - 10.f, 200.f, 500.f));
			S += W;
		}
	int32 k = 0;
	for (float S = Z.From + 2300.f; S < Z.To - 700.f; S += Rng.FRandRange(3600.f, 5200.f), ++k)
	{
		const float W = 2.f * (HalfWidth(S) + Shoulder(S)) + 60.f;
		Put(Arch, S, 0.f, 0.f, FVector(170.f, W, 860.f));
		AddLight(S + 300.f, 0.f, 430.f, FLinearColor(1.f, .58f, .26f), 5.f, 1400.f);
	}
	// Lanterns and washing strung between the walls.
	for (float S = Z.From + 900.f; S < Z.To - 300.f; S += Rng.FRandRange(520.f, 900.f))
	{
		const float L = HalfWidth(S) + Shoulder(S), H = Rng.FRandRange(520.f, 760.f);
		Put(Cable, S, 0.f, H, FVector(4, 2.f * L, 4));
		if (Rng.FRand() < 0.55f) for (float Y = -L + 160.f; Y < L; Y += 250.f) { Put(Glow, S, Y, H - 46.f, FVector(22, 22, 32)); Put(Metal, S, Y, H - 14.f, FVector(26, 26, 8)); }
		else for (float Y = -L + 120.f; Y < L - 60.f; Y += Rng.FRandRange(110.f, 190.f)) Put((EGroup)(Cloth0 + Rng.RandRange(0, 2)), S, Y, H - 100.f, FVector(3.f, Rng.FRandRange(60.f, 100.f), 98.f));
	}
}

// ---------------------------------------------------------------- barriers

UBoxComponent* AStormWorld::Mover(FVector Extent)
{
	UBoxComponent* Box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	Box->ComponentTags.Add(Made);
	Box->SetupAttachment(RootComponent);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(Extent);
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Movers.Add(Box);
	return Box;
}

UStaticMeshComponent* AStormWorld::Dress(USceneComponent* On, const TCHAR* Model, FTransform At, const FLinearColor* Main)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->ComponentTags.Add(Made);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(On);
	C->SetRelativeTransform(At);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->bAffectDistanceFieldLighting = false;
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/StormRun/Meshes/%s.%s"), Model, Model)))
	{
		C->SetStaticMesh(Mesh);
		for (int32 i = 0; i < Mesh->GetStaticMaterials().Num(); ++i) C->SetMaterial(i, PartMaterial(this, Mesh->GetStaticMaterials()[i].MaterialSlotName, Main));
	}
	else UE_LOG(LogTemp, Error, TEXT("STORM missing model %s"), Model);
	C->RegisterComponent();
	MoverParts.Add(C);
	return C;
}

/** Marks a solid wall across part of the road, from one side to another. Only its inner end can be scored as a near miss. */
void AStormWorld::Wall(float S, float From, float To, float Radius, bool bBig)
{
	const int32 N = FMath::Max(1, FMath::CeilToInt(FMath::Abs(To - From) / (Radius * 1.6f)));
	for (int32 i = 0; i <= N; ++i) Obstacles.Add({ S, FMath::Lerp(From, To, (float)i / N), Radius, bBig, i > 0 });
}

void AStormWorld::Loosen(EGroup G, FVector Extent, float Kg, bool bUnit, bool bSolid)
{
	Loose.Add({ G, Pending[G].Num() - 1, bSolid ? Pending[Guard].Num() - 1 : INDEX_NONE, bSolid ? Obstacles.Num() - 1 : INDEX_NONE, Extent, Kg, bUnit, false });
}

void AStormWorld::ParkTruck(float S, float Lat, float Yaw)
{
	FVector P, T, R;
	Sample(S, P, T, R);
	const FQuat Q = FRotator(0.f, T.Rotation().Yaw + Yaw, 0.f).Quaternion();
	const FVector At = P + R * Lat;
	// Drawn after the moving trucks, which own the first places in each list.
	Parked.Add(FTransform(Q, At));
	Put(Guard, S, Lat, 0.f, FVector(636, 216, 250), Yaw);
	const FVector Fwd = Q.GetForwardVector();
	for (float Off : { -240.f, -80.f, 80.f, 240.f }) Obstacles.Add({ S + Off * (float)FVector::DotProduct(Fwd, T), Lat + Off * (float)FVector::DotProduct(Fwd, R), 125.f, true, Off != -240.f });
}

void AStormWorld::BuildPieces()
{
	for (const FPiece& X : Job().Pieces)
	{
		const float S = PieceS(X), Side = X.Side, H = HalfWidth(S), L = H + Shoulder(S);
		Signs.Add({ S, X.Kind });
		UE_LOG(LogTemp, Display, TEXT("STORM piece %d at %.0f m half=%.0f edge=%.0f"), (int32)X.Kind, S / 100.f, H, L);
		auto Row = [&](float At, float From, float To)
		{
			// Concrete blocks from the wall inwards.
			const float Dir = FMath::Sign(To - From);
			for (float Y = To - Dir * 150.f; (Y - From) * Dir > -150.f; Y -= Dir * 302.f) { Stand(Jersey, At, Y, 0.f, 1.f, 0.f); Put(Guard, At, Y, 0.f, FVector(60, 302, 95)); }
			Wall(At, To - Dir * 40.f, From, 48.f, false);
		};
		FHazard Z;
		Z.Kind = X.Kind; Z.S = S; Z.Side = Side; Z.FirstObstacle = Obstacles.Num(); Z.FirstBody = Movers.Num(); Z.FirstPart = MoverParts.Num();
		switch (X.Kind)
		{
		case EPiece::Chicane:
			for (int32 k = 0; k < 4; ++k)
			{
				const float At = S + k * 4800.f, D = k % 2 ? -Side : Side, W = HalfWidth(At) + Shoulder(At);
				Row(At, W * D, -70.f * D);
				Put(Glow, At - 32.f, -70.f * D, 104.f, FVector(14, 14, 18));
			}
			break;
		case EPiece::Works:
		{
			for (float Y = 60.f; Y < L - 100.f; Y += 270.f) { Stand(Trestle, S, (Y + 90.f) * Side, 0.f, 1.f, 0.f); Put(Guard, S, (Y + 90.f) * Side, 0.f, FVector(44, 250, 105)); Obstacles.Add({ S, (Y + 90.f) * Side, 125.f, false, Y > 60.f }); Loosen(Trestle, FVector(24, 118, 52), 34.f, false, true); }
			for (float At = S + 500.f; At < S + 2300.f; At += 304.f) { Stand(Jersey, At, 90.f * Side, 0.f, 1.f, 90.f); Put(Guard, At, 90.f * Side, 0.f, FVector(304, 60, 95)); Obstacles.Add({ At, 100.f * Side, 60.f, false, true }); Obstacles.Add({ At, 420.f * Side, 190.f, false, true }); }
			for (float At = S + 700.f; At < S + 2200.f; At += 420.f) { Stand(Rubble, At, Rng.FRandRange(300.f, H - 60.f) * Side, -4.f, Rng.FRandRange(1.6f, 2.4f), Rng.FRandRange(0.f, 360.f)); }
			Put(Metal, S + 1500.f, 420.f * Side, 0.f, FVector(260, 130, 170), 20.f); Put(Pipe, S + 1080.f, 430.f * Side, 0.f, FVector(60, 60, 420), 0.f, 90.f);
			Put(Guard, S + 1400.f, 480.f * Side, 0.f, FVector(1500, 500, 160));
			AddLight(S - 60.f, 300.f * Side, 170.f, FLinearColor(1.f, .5f, .12f), 7.f, 900.f);
			break;
		}
		case EPiece::Wreck:
			ParkTruck(S, 260.f * Side, 68.f * Side);
			for (int32 k = 0; k < 5; ++k) { const float At = S + Rng.FRandRange(300.f, 1100.f), Y = Rng.FRandRange(40.f, H - 80.f) * Side; Block(k % 2 ? Barrel : Crate, At, Y, k % 2 ? FVector(70, 70, 100) : FVector(110, 110, 95), k % 2 ? 45.f : 72.f, false, Rng.FRandRange(0.f, 90.f)); }
			Smokers.Add(FVector2f(S - 130.f, 190.f * Side));
			break;
		case EPiece::Pipes:
			for (int32 k = 0; k < 3; ++k)
			{
				const float In = k == 2 ? 120.f : 0.f, Long = L - In - 20.f, Mid = (In + Long * 0.5f) * Side, At = S + (k == 2 ? 50.f : k * 100.f);
				Put(Pipe, At, Mid, (k == 2 ? 86.f : 0.f) + 50.f - Long * 0.5f, FVector(100, 100, Long), 0.f, 0.f, 90.f);
			}
			Put(Guard, S + 50.f, L * 0.5f * Side, 0.f, FVector(200, L, 150));
			Wall(S + 50.f, 50.f * Side, L * Side, 100.f, false);
			break;
		case EPiece::Stacks:
			for (int32 k = 0; k < 4; ++k)
			{
				const float At = S + 320.f + k * 620.f, C = 125.f * Side * FMath::Sin(k * 1.35f);
				for (float D : { -1.f, 1.f })
				{
					const float Y = C + D * 440.f;
					for (int32 h = 0; h <= (k + (D > 0.f)) % 2; ++h) Stand((EGroup)(Container0 + (k + h + (D > 0.f)) % 3), At, Y, h * 262.f, 1.f, 0.f);
					Put(Guard, At, Y, 0.f, FVector(602, 244, 262));
					for (float O : { -240.f, -120.f, 0.f, 120.f, 240.f }) Obstacles.Add({ At + O, Y, 122.f, true, O != 0.f || k > 0 });
				}
			}
			break;
		case EPiece::Barricade:
			Put(Ramp, S, 0.f, 33.f, FVector(1000, 460, 40), 0.f, 9.f);
			for (float Side2 : { -1.f, 1.f })
				for (float Y = 330.f; Y < L - 40.f; Y += 126.f)
				{
					Block(Crate, S + 420.f + Rng.FRandRange(-20.f, 20.f), Y * Side2, FVector(122, 122, 110), 78.f, false, Rng.FRandRange(-8.f, 8.f));
					Obstacles.Last().bScored = Y > 330.f;
					Put(Crate, S + 420.f, (Y + 20.f) * Side2, 110.f, FVector(100, 100, 90), Rng.FRandRange(-20.f, 20.f)); Loosen(Crate, FVector(50, 50, 45), 28.f, true, false);
				}
			break;
		case EPiece::Train:
		{
			for (float X2 : { -72.f, 72.f }) for (float Y = -12000.f; Y < 12001.f; Y += 1600.f) Put(Metal, S + X2, Y, -9.f, FVector(9, 1610, 11));
			for (float D : { -1.f, 1.f })
			{
				Put(Trim, S, (L + 6000.f) * D, -240.f, FVector(520, 12000, 232));
				for (float Y = L + 900.f; Y < 12000.f; Y += 1700.f) Put(Wall3, S, Y * D, -4200.f, FVector(260, 300, 3970));
				for (float X2 : { -420.f, 420.f }) { Put(Metal, S + X2, (H + 30.f) * D, 0.f, FVector(16, 16, 330)); Put(Metal, S + X2, (H + 30.f) * D, 290.f, FVector(12, 170, 20), 0.f, 0.f, 38.f); Put(Metal, S + X2, (H + 30.f) * D, 290.f, FVector(12, 170, 20), 0.f, 0.f, -38.f); }
			}
			const FLinearColor Green(.045f, .11f, .07f), Rust(.24f, .075f, .035f);
			for (int32 k = 0; k < 3; ++k) { UBoxComponent* B = Mover(FVector(430, 128, 190)); Dress(B, k ? TEXT("SM_Wagon") : TEXT("SM_Loco"), FTransform(FVector(0, 0, -190.f)), k ? &Rust : &Green); }
			for (float D : { -1.f, 1.f }) { UStaticMeshComponent* C = Dress(RootComponent, TEXT("SM_Barrel"), FTransform::Identity, nullptr); C->SetMaterial(0, Tint(FLinearColor(1.f, .04f, .02f), .5f, 14.f)); C->SetMaterial(1, C->GetMaterial(0)); FVector P, T, R; Sample(S - 432.f, P, T, R); C->SetWorldTransform(FTransform(T.Rotation(), P + R * (H + 30.f) * D + FVector(0, 0, 235.f), FVector(.42f))); C->SetCastShadow(false); }
			break;
		}
		case EPiece::Low:
		{
			// A striped beam at the height of a rider's head. Trucks are kept away from barriers, so only people have to stoop.
			const float Half = H + 40.f, Bar = 92.f;
			const int32 N = FMath::CeilToInt(2.f * Half / Bar);
			for (int32 k = 0; k < N; ++k) Put(k % 2 ? Trim : Cloth0, S, -Half + (k + .5f) * 2.f * Half / N, 156.f, FVector(26, 2.f * Half / N, 26));
			for (float D : { -1.f, 1.f })
			{
				Put(Metal, S, (Half + 14.f) * D, 0.f, FVector(30, 30, 330));
				Put(Guard, S, (Half + 14.f) * D, 0.f, FVector(30, 30, 330));
				Put(Glow, S - 20.f, (Half + 14.f) * D, 200.f, FVector(14, 24, 24));
				Put(Cable, S, (Half * .5f + 7.f) * D, 250.f, FVector(6, Half * 1.05f, 6), 0.f, 0.f, -D * 9.f);
			}
			for (float Y = -Half + 120.f; Y < Half; Y += 240.f) Put(Cloth0, S, Y, 132.f, FVector(3, 26, 26));
			Lows.Add(S);
			break;
		}
		case EPiece::Swing:
		{
			for (float D : { -1.f, 1.f }) for (float X2 : { -130.f, 130.f }) Put(Metal, S + X2, (L + 8.f) * D, 0.f, FVector(46, 46, 1200));
			for (float X2 : { -130.f, 130.f }) Put(Metal, S + X2, 0.f, 1180.f, FVector(46, 2.f * L + 90.f, 70));
			Put(Cloth1, S, 0.f, 1150.f, FVector(230, 200, 110));
			const FLinearColor Ochre(.42f, .25f, .075f);
			UBoxComponent* B = Mover(FVector(105, 105, 90));
			Dress(B, TEXT("SM_Crate"), FTransform(FQuat::Identity, FVector::ZeroVector, FVector(2.1f, 2.1f, 1.8f)), &Ochre);
			UStaticMeshComponent* C = Dress(B, TEXT("SM_Barrel"), FTransform(FQuat::Identity, FVector(0, 0, SwingCable * 0.5f + 60.f), FVector(.06f, .06f, SwingCable / 100.f)), nullptr);
			C->SetCastShadow(false);
			Obstacles.Add({ S, 0.f, 120.f, false, false, 0.f, true });
			break;
		}
		case EPiece::Roll:
			// The truck that lost them, pulled in at the side. An alley has no room for one.
			if (ZoneAt(S) != EZone::Alley) ParkTruck(S + 700.f, (L + 25.f) * Side, 180.f);
			for (int32 k = 0; k < 6; ++k)
			{
				UBoxComponent* B = Mover(FVector(36, 52, 36));
				Dress(B, TEXT("SM_Barrel"), FTransform(FRotator(0, 0, 90.f).Quaternion(), FVector::ZeroVector, FVector(.74f, .74f, 1.f)), nullptr);
				Obstacles.Add({ S, FMath::Lerp(-H * .72f, H * .72f, ((k * 5) % 6) / 5.f), 62.f, false });
			}
			break;
		case EPiece::Cross:
			for (int32 k = 0; k < 2; ++k)
			{
				UBoxComponent* B = Mover(FVector(78, 78, 78));
				Dress(B, TEXT("SM_Boulder"), FTransform(FQuat::Identity, FVector::ZeroVector, FVector(k ? .8f : 1.05f)), nullptr);
				Obstacles.Add({ S + k * 900.f, L * Side, 100.f, true, false, 0.f, true });
			}
			break;
		case EPiece::PullOut:
		{
			Put(Trim, S, (L + 700.f) * Side, -230.f, FVector(560, 1420, 222));
			UBoxComponent* B = Mover(FVector(318, 108, 125));
			const FLinearColor Blue(.05f, .10f, .16f);
			Dress(B, TEXT("SM_Truck"), FTransform(FVector(0, 0, -125.f)), &Blue);
			for (float D : { -1.f, 1.f }) for (float Along : { 250.f, -110.f, -210.f }) Dress(B, TEXT("SM_TruckWheel"), FTransform(FRotator(0.f, D > 0.f ? 0.f : 180.f, 0.f), FVector(Along, 80.f * D, 46.f - 125.f)), nullptr);
			for (float O : { -240.f, -80.f, 80.f, 240.f }) Obstacles.Add({ S, (230.f + O) * Side, 125.f, true, O != -240.f });
			break;
		}
		case EPiece::Topple:
		{
			Put(Trim, S, (L + 500.f) * Side, -230.f, FVector(560, 1020, 222));
			const float Base = L + 170.f, Tall = Base + 130.f, Fat = Tall / 2100.f;
			UBoxComponent* B = Mover(FVector(100.f * Fat, 100.f * Fat, Tall * .5f));
			Dress(B, TEXT("SM_Chimney"), FTransform(FQuat::Identity, FVector(0, 0, -Tall * .5f), FVector(Fat)), nullptr);
			Wall(S, -90.f * Side, L * Side, 100.f, true);
			break;
		}
		}
		Z.Obstacles = Obstacles.Num() - Z.FirstObstacle;
		if (X.Kind >= EPiece::Train) Hazards.Add(Z);
	}
	// A dressing pool for sparks, splinters and smoke.
	for (EGroup G : { Spark, Chip, Puff }) { Pending[G].Init(FTransform(FQuat::Identity, Gone, FVector(0.001f)), BitPool); }
	Bits.SetNum(BitPool * 3);
	// The warnings and the beams are read in the order they come up.
	Signs.Sort([](const TPair<float, EPiece>& A, const TPair<float, EPiece>& B) { return A.Key < B.Key; });
	Lows.Sort();
}

void AStormWorld::CallStrike(float S, float Lat)
{
	StrikeS = S; StrikeLat = Lat; StrikeIn = StrikeWarn;
	if (StrikeParts.Num()) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInstanceDynamic* Mark = Tint(FLinearColor(.35f, .62f, 1.f), .4f, 9.f);
	UMaterialInstanceDynamic* Hot = Tint(FLinearColor(.72f, .84f, 1.f), .4f, 60.f);
	for (int32 i = 0; i < 24; ++i)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->ComponentTags.Add(Made);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Cube);
		C->SetMaterial(0, i < 14 ? Mark : Hot);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetVisibility(false);
		C->RegisterComponent();
		StrikeParts.Add(C);
	}
	StrikeLight = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	StrikeLight->ComponentTags.Add(Made);
	StrikeLight->SetMobility(EComponentMobility::Movable);
	StrikeLight->SetupAttachment(RootComponent);
	StrikeLight->bUseInverseSquaredFalloff = false;
	StrikeLight->SetAttenuationRadius(6500.f);
	StrikeLight->SetLightColor(FLinearColor(.66f, .80f, 1.f));
	StrikeLight->SetCastShadows(false);
	StrikeLight->SetIntensity(0.f);
	StrikeLight->RegisterComponent();
}

bool AStormWorld::UpdateStrike(float Dt)
{
	if (StrikeParts.Num() == 0 || (StrikeIn < 0.f && StrikeFlash <= 0.f)) return false;
	FVector P, T, R;
	Sample(StrikeS, P, T, R);
	const FVector At = P + R * StrikeLat;
	bool bLanded = false;
	if (StrikeIn >= 0.f)
	{
		StrikeIn -= Dt;
		bLanded = StrikeIn < 0.f;
		// The ring closes on the spot, and stops at the edge of the danger.
		const float Left = FMath::Clamp(StrikeIn / StrikeWarn, 0.f, 1.f), Wide = StrikeReach * (1.f + 1.3f * Left);
		for (int32 i = 0; i < 14; ++i)
		{
			const float A = i * 2.f * PI / 14.f + HazardClock * 1.2f;
			const FVector Out = T * FMath::Cos(A) + R * FMath::Sin(A);
			StrikeParts[i]->SetWorldLocationAndRotation(At + Out * Wide + FVector(0, 0, 7.f), Out.Rotation());
			StrikeParts[i]->SetWorldScale3D(FVector(.16f, .62f, .05f));
			StrikeParts[i]->SetVisibility(!bLanded);
		}
		if (bLanded)
		{
			StrikeFlash = 1.f;
			FVector From = At;
			for (int32 i = 14; i < 24; ++i)
			{
				const FVector To = At + FVector(FMath::FRandRange(-130.f, 130.f), FMath::FRandRange(-130.f, 130.f), (i - 13) * 520.f), Way = To - From;
				StrikeParts[i]->SetWorldLocationAndRotation((From + To) * 0.5f, Way.Rotation());
				StrikeParts[i]->SetWorldScale3D(FVector(Way.Size() / 100.f, .13f, .13f));
				From = To;
			}
			StrikeLight->SetWorldLocation(At + FVector(0, 0, 420.f));
			Crash(At + FVector(0, 0, 20.f), FVector::ZeroVector, 1.f);
		}
	}
	else StrikeFlash = FMath::Max(0.f, StrikeFlash - Dt * 3.2f);
	// Flickers twice as it dies.
	const bool bShow = StrikeFlash > 0.35f && FMath::Fmod(StrikeFlash * 5.f, 1.f) > 0.25f;
	for (int32 i = 14; i < 24; ++i) StrikeParts[i]->SetVisibility(bShow);
	StrikeLight->SetIntensity(StrikeFlash * StrikeFlash * 22.f);
	return bLanded;
}

float AStormWorld::PieceS(const FPiece& X) const { return Stretches[X.Leg].From + X.At * 100.f; }

TArray<FVector2f> AStormWorld::PieceRanges() const
{
	TArray<FVector2f> Out;
	for (const FPiece& X : Job().Pieces) { const float S = PieceS(X); Out.Add(FVector2f(S - (X.Kind == EPiece::Roll ? 9000.f : 0.f), S + LengthOf(X.Kind))); }
	return Out;
}

// ---------------------------------------------------------------- things that move

bool AStormWorld::WillBlock(const FHazard& Z, float Lat, float In) const
{
	switch (Z.Kind)
	{
	case EPiece::Swing: return FMath::Abs(Lat - SwingReach * FMath::Sin((HazardClock + In) * SwingRate + Z.S)) < 200.f;
	case EPiece::Train:
	{
		if (Z.T < 0.f) return false;
		const float Front = -TrainStart + TrainSpeed * (Z.T + In), At = Lat * Z.Side;
		return At < Front + 260.f && At > Front - TrainLong - 160.f;
	}
	case EPiece::Cross:
	{
		if (Z.T < 0.f) return false;
		for (int32 k = 0; k < 2; ++k) { const float Y = CrossLat(Z, k, Z.T + In); if (FMath::Abs(Lat - Y) < 190.f) return true; }
		return false;
	}
	default: return false;
	}
}

float AStormWorld::CrossLat(const FHazard& Z, int32 k, float T) const
{
	const float L = HalfWidth(Z.S) + Shoulder(Z.S);
	return Z.Side * FMath::Max(L + 700.f - 560.f * FMath::Max(T - k * 0.9f, 0.f), -L + 90.f);
}

void AStormWorld::UpdateHazards(float Dt, float BikeS, float BikeLat, float BikeSpeed, float TopSpeed)
{
	STORM_COST("UpdateHazards");
	HazardClock += Dt;
	Noise.Reset();
	for (FHazard& Z : Hazards)
	{
		const float Away = Z.S - BikeS;
		if (Away > 45000.f && Z.bPlaced) continue;
		if (Away < -9000.f) continue;
		Z.bPlaced = true;
		FVector P, T, R;
		Sample(Z.S, P, T, R);
		// How long before the rider arrives the thing should start.
		const float Lead = Z.Kind == EPiece::Train ? 7.1f : Z.Kind == EPiece::Roll ? 3.6f : Z.Kind == EPiece::Cross ? 2.9f : Z.Kind == EPiece::PullOut ? 3.0f : 2.7f;
		if (Z.T < 0.f && Z.Kind != EPiece::Swing && Away < Lead * FMath::Max(BikeSpeed, TopSpeed * 0.8f) && Away > -200.f)
		{
			Z.T = 0.f;
			Noise.Add({ P + R * Z.Side * 700.f + FVector(0, 0, 200.f), Z.Kind });
		}
		else if (Z.T >= 0.f) Z.T += Dt;
		const float At = FMath::Max(Z.T, 0.f);
		const bool bStill = Dt <= 0.f;
		auto Set = [&](int32 i, FVector Where, FQuat Q) { if (Movers[Z.FirstBody + i]) Movers[Z.FirstBody + i]->SetWorldLocationAndRotation(Where, Q, false, nullptr, bStill ? ETeleportType::TeleportPhysics : ETeleportType::None); };
		switch (Z.Kind)
		{
		case EPiece::Swing:
		{
			const float Y = SwingReach * FMath::Sin(HazardClock * SwingRate + Z.S), Ang = FMath::Asin(Y / SwingCable);
			Set(0, P + R * Y + FVector(0, 0, 112.f + SwingCable * (1.f - FMath::Cos(Ang))), FQuat(T, -Ang) * T.Rotation().Quaternion());
			Obstacles[Z.FirstObstacle].Lat = Y;
			break;
		}
		case EPiece::Train:
		{
			const float Front = -TrainStart + TrainSpeed * At;
			const FQuat Q = (R * Z.Side).Rotation().Quaternion();
			for (int32 k = 0; k < 3; ++k) Set(k, P + R * Z.Side * (Front - 430.f - k * 905.f) + FVector(0, 0, Front - TrainLong > TrainStart ? -90000.f : 190.f), Q);
			if (Z.T >= 0.f && Front < TrainStart && FMath::FRand() < Dt * 14.f) Emit(Puff, P + R * Z.Side * (Front - 130.f) + FVector(0, 0, 430.f), FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 260.f), 2.2f, 130.f, FLinearColor(.5f, .48f, .45f));
			const bool bLit = Z.T >= 0.f && Front - TrainLong < 900.f;
			for (int32 k = 0; k < 2; ++k) MoverParts[Z.FirstPart + 3 + k]->SetVisibility(bLit && (FMath::Fmod(At * 1.7f, 1.f) < .5f) == (k == 0));
			break;
		}
		case EPiece::Roll:
			for (int32 k = 0; k < 6; ++k)
			{
				FObstacle& O = Obstacles[Z.FirstObstacle + k];
				UBoxComponent* B = Movers[Z.FirstBody + k];
				if (!B || B->IsSimulatingPhysics()) continue;
				const float Go = FMath::Max(At - k * 0.28f, 0.f), Speed = 560.f + 60.f * ((k * 3) % 5), Run = FMath::Min(Speed * FMath::Max(Go - 0.4f, 0.f), 12000.f);
				O.V = Run > 0.f && Run < 12000.f ? -Speed : 0.f;
				O.S = Z.S - Run;
				FVector A, F, G;
				Sample(O.S, A, F, G);
				const float Hop = FMath::Abs(FMath::Sin(Go * 5.f + k)) * 9.f * (O.V != 0.f);
				Set(k, A + G * O.Lat + FVector(0, 0, 37.f + Hop), F.Rotation().Quaternion() * FRotator(Run / 36.f * 57.3f, 0.f, 0.f).Quaternion());
				// Hit one and it goes flying.
				const float Gap = O.S - BikeS;
				if (Gap > -120.f && Gap < 200.f + (BikeSpeed - O.V) * 0.05f && FMath::Abs(O.Lat - BikeLat) < 125.f) { Free(B, 55.f, F * O.V); O.S = -99999.f; }
			}
			break;
		case EPiece::Cross:
			for (int32 k = 0; k < 2; ++k)
			{
				const float Y = CrossLat(Z, k, At), Wide = HalfWidth(Z.S), Up = FMath::Max(FMath::Abs(Y) - Wide, 0.f) * (Y * Z.Side > 0.f ? 0.75f : 0.f), Turn = -Y / 80.f;
				FVector A, F, G;
				Sample(Z.S + k * 900.f, A, F, G);
				const bool bGoing = Z.T > k * 0.9f && Y * Z.Side > -Wide;
				Set(k, A + G * Y + FVector(0, 0, 72.f + Up + (bGoing ? 24.f * FMath::Abs(FMath::Sin(At * 6.f)) : 0.f)), FQuat(F, -Turn) * F.Rotation().Quaternion());
				Obstacles[Z.FirstObstacle + k].Lat = Y;
				if (bGoing && FMath::FRand() < Dt * 16.f) Emit(Puff, A + G * Y + FVector(0, 0, 30.f), FVector(0, 0, 70.f), 1.3f, 90.f, FLinearColor(.46f, .34f, .23f));
			}
			break;
		case EPiece::PullOut:
		{
			const float L = HalfWidth(Z.S) + Shoulder(Z.S), K = FMath::Clamp(At / 2.4f, 0.f, 1.f), Y = FMath::Lerp(L + 420.f, 230.f, 1.f - FMath::Square(1.f - K));
			Set(0, P + R * Y * Z.Side + FVector(0, 0, 125.f), (R * -Z.Side).Rotation().Quaternion());
			break;
		}
		case EPiece::Topple:
		{
			const float L = HalfWidth(Z.S) + Shoulder(Z.S), Base = L + 170.f, Tall = Base + 130.f, K = FMath::Clamp(At / 1.7f, 0.f, 1.f);
			const float Ang = FMath::DegreesToRadians(K < 1.f ? 88.f * K * K * K : 88.f - 3.f * FMath::Abs(FMath::Sin((At - 1.7f) * 9.f)) * FMath::Exp(-(At - 1.7f) * 4.f));
			// Tips over about its foot, towards the road.
			const FVector Foot = P + R * Z.Side * Base, Lie = R * -Z.Side, Dir = FVector::UpVector * FMath::Cos(Ang) + Lie * FMath::Sin(Ang);
			Set(0, Foot + Dir * Tall * .5f + FVector(0, 0, 60.f * FMath::Sin(Ang)), FRotationMatrix::MakeFromZX(Dir, T).ToQuat());
			if (K >= 1.f && !Z.bLanded)
			{
				Z.bLanded = true;
				Noise.Add({ P, EPiece::Wreck });
				for (float Y = -100.f; Y < Base; Y += 90.f) { Emit(Puff, P + R * Z.Side * Y + FVector(0, 0, 40.f), FVector(FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(40.f, 160.f)), 2.4f, 190.f, FLinearColor(.42f, .30f, .21f)); for (int32 k = 0; k < 3; ++k) Emit(Chip, P + R * Z.Side * Y + FVector(0, 0, 90.f), FVector(FMath::FRandRange(-420.f, 420.f), FMath::FRandRange(-420.f, 420.f), FMath::FRandRange(120.f, 480.f)), 2.5f, FMath::FRandRange(8.f, 22.f), FLinearColor::White); }
			}
			break;
		}
		default: break;
		}
	}
	for (const FVector2f& X : Smokers) if (FMath::Abs(X.X - BikeS) < 16000.f && FMath::FRand() < Dt * 7.f) { FVector P, T, R; Sample(X.X, P, T, R); Emit(Puff, P + R * X.Y + FVector(0, 0, 150.f), WindDir() * 120.f + FVector(0, 0, 170.f), 3.f, 120.f, FLinearColor(.07f, .065f, .06f)); }
	UpdateLoose(BikeS, BikeLat, BikeSpeed);
	UpdateBits(Dt, BikeS);
}

void AStormWorld::Free(UBoxComponent* Box, float Kg, FVector Velocity)
{
	Box->SetCollisionProfileName(TEXT("PhysicsActor"));
	// The bike's wheels feel for the road, not for the wreckage lying on it.
	Box->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Box->SetSimulatePhysics(true);
	Box->SetMassOverrideInKg(NAME_None, Kg, true);
	Box->SetPhysicsLinearVelocity(Velocity);
	Flying.Add(Box);
	if (Flying.Num() > 26)
	{
		if (UBoxComponent* Old = Flying[0])
		{
			TArray<USceneComponent*> Kids;
			Old->GetChildrenComponents(true, Kids);
			for (USceneComponent* K : Kids) K->SetVisibility(false);
			Old->SetSimulatePhysics(false);
			Old->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Flying.RemoveAt(0);
	}
}

/** Crates, barrels and trestles are scenery until the bike is about to touch them; then they become real, heavy objects. */
void AStormWorld::UpdateLoose(float BikeS, float BikeLat, float BikeSpeed)
{
	STORM_COST("UpdateLoose");
	const FVector Bike = [&] { FVector P, T, R; Sample(BikeS, P, T, R); return P + R * BikeLat; }();
	const float Reach = 230.f + FMath::Abs(BikeSpeed) * 0.05f;
	for (FLoose& X : Loose)
	{
		if (X.bFreed || !Groups[X.G]) continue;
		FTransform Now;
		if (!Groups[X.G]->GetInstanceTransform(X.Index, Now, true)) continue;
		if (FVector::DistSquared2D(Now.GetLocation(), Bike) > FMath::Square(Reach + X.Extent.GetMax())) continue;
		if (X.Obstacle != INDEX_NONE)
		{
			const FObstacle& O = Obstacles[X.Obstacle];
			// Leave alone what the bike is going to miss, or has passed.
			if (FMath::Abs(O.Lat - BikeLat) > O.Radius + 95.f || (O.S - BikeS) * (IsFree() ? Seen[StreetAt(BikeS)].Dir : 1.f) < -160.f) continue;
		}
		else if (!Loose.ContainsByPredicate([&](const FLoose& Y) { return Y.bFreed && FVector::DistSquared(Y.At, Now.GetLocation()) < FMath::Square(170.f); })) continue;
		X.bFreed = true;
		X.At = Now.GetLocation();
		const FTransform Hide(FQuat::Identity, Gone, FVector(0.001f));
		Groups[X.G]->UpdateInstanceTransform(X.Index, Hide, true, true, true);
		if (X.Guard != INDEX_NONE) Groups[Guard]->UpdateInstanceTransform(X.Guard, Hide, true, true, true);
		if (X.Obstacle != INDEX_NONE) { Obstacles[X.Obstacle].S = -99999.f; Obstacles[X.Obstacle].bScored = true; }
		UBoxComponent* B = Mover(X.Extent);
		const FVector Mid = X.bUnit ? FVector::ZeroVector : FVector(0, 0, X.Extent.Z);
		B->SetWorldLocationAndRotation(Now.GetLocation() + Mid, Now.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->ComponentTags.Add(Made);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(B);
		C->SetRelativeTransform(FTransform(FQuat::Identity, -Mid, Now.GetScale3D()));
		C->SetStaticMesh(Groups[X.G]->GetStaticMesh());
		for (int32 i = 0; i < Groups[X.G]->GetNumMaterials(); ++i) C->SetMaterial(i, Groups[X.G]->GetMaterial(i));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->RegisterComponent();
		Free(B, X.Kg, FVector::ZeroVector);
	}
}

void AStormWorld::Emit(EGroup G, FVector At, FVector Vel, float Life, float Size, FLinearColor Color)
{
	const int32 Kind = G - Spark;
	FBit& B = Bits[Kind * BitPool + NextBit[Kind]];
	NextBit[Kind] = (NextBit[Kind] + 1) % BitPool;
	const float Day = FMath::Clamp(Job().Mood.Haze.GetLuminance() / 0.28f, 0.2f, 1.f);
	B = { At, Vel, FMath::VRand() * 9.f, Life * FMath::FRandRange(.7f, 1.2f), 0.f, Size, Color * Day };
}

void AStormWorld::Crash(FVector At, FVector Along, float Hard)
{
	const int32 Sparks = FMath::Clamp(FMath::RoundToInt(Hard * 34.f), 2, 40), Chips = Hard > .25f ? FMath::RoundToInt(Hard * 14.f) : 0;
	for (int32 i = 0; i < Sparks; ++i) Emit(Spark, At, Along * FMath::FRandRange(.1f, .7f) + FMath::VRand() * 420.f + FVector(0, 0, 260.f), .75f, FMath::FRandRange(2.f, 4.f), FLinearColor::White);
	for (int32 i = 0; i < Chips; ++i) Emit(Chip, At, Along * FMath::FRandRange(.1f, .6f) + FMath::VRand() * 330.f + FVector(0, 0, 330.f), 3.f, FMath::FRandRange(4.f, 13.f), FLinearColor::White);
	if (Hard > .3f) for (int32 i = 0; i < 4; ++i) Emit(Puff, At, FMath::VRand() * 90.f + FVector(0, 0, 80.f), 1.1f, 80.f, FLinearColor(.30f, .25f, .20f));
}

void AStormWorld::Splash(FVector At, FVector Vel, float Deep)
{
	Emit(Puff, At, Vel + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), 150.f + 130.f * Deep), 0.55f, 42.f, FLinearColor(.40f, .43f, .46f));
}

float AStormWorld::PuddleAt(const FVector& At, float S) const
{
	const float Wet = WeatherAt(S, EWeather::Rain) * (1.f - WeatherAt(S, EWeather::Snow));
	if (Wet < 0.05f) return 0.f;
	const float X = At.X * 0.01f, Y = At.Y * 0.01f;
	const float A = FMath::Sin(X * .61f + FMath::Sin(Y * .37f) * 1.9f) * FMath::Sin(Y * .53f + FMath::Sin(X * .29f) * 2.3f) * .5f + .5f;
	const float B = FMath::Sin(X * 2.3f + A * 4.f) * FMath::Sin(Y * 1.9f - A * 3.f) * .5f + .5f;
	return Wet * FMath::SmoothStep(.52f, .70f, A * .7f + B * .3f);
}

void AStormWorld::Smoke(FVector At, FVector Vel, float Soot)
{
	Emit(Puff, At, Vel + WindDir() * 80.f + FVector(0, 0, 130.f), 1.5f, 60.f, FMath::Lerp(FLinearColor(.20f, .195f, .19f), FLinearColor(.035f, .032f, .03f), Soot));
}

void AStormWorld::UpdateBits(float Dt, float BikeS)
{
	STORM_COST("UpdateBits");
	FVector Road, T, R;
	Sample(BikeS, Road, T, R);
	for (int32 k = 0; k < 3; ++k)
	{
		const EGroup G = (EGroup)(Spark + k);
		if (!Groups.IsValidIndex(G) || !Groups[G]) continue;
		TArray<FTransform> X;
		X.Reserve(BitPool);
		bool bAny = false;
		for (int32 i = 0; i < BitPool; ++i)
		{
			FBit& B = Bits[k * BitPool + i];
			if (B.Age >= B.Life) { X.Add(FTransform(FQuat::Identity, Gone, FVector(.001f))); continue; }
			bAny = true;
			B.Age += Dt;
			const float Part = FMath::Clamp(B.Age / B.Life, 0.f, 1.f);
			if (G == Puff)
			{
				B.Vel *= FMath::Exp(-0.8f * Dt);
				B.At += B.Vel * Dt;
				Groups[G]->SetCustomDataValue(i, 0, FMath::Square(1.f - Part) * FMath::Min(1.f, B.Age * 6.f) * .6f, false);
				for (int32 c = 0; c < 3; ++c) Groups[G]->SetCustomDataValue(i, 1 + c, B.Color.Component(c), false);
				X.Add(FTransform(FQuat::Identity, B.At, FVector(B.Size / 100.f * (0.5f + 2.f * FMath::Sqrt(Part)))));
				continue;
			}
			B.Vel.Z -= 980.f * Dt;
			B.At += B.Vel * Dt;
			if (B.At.Z < Road.Z + 3.f && B.At.Z > Road.Z - 60.f && B.Vel.Z < 0.f) { B.At.Z = Road.Z + 3.f; B.Vel *= FVector(.55f, .55f, -.35f); B.Spin *= .5f; }
			if (G == Spark) X.Add(FTransform(B.Vel.Rotation(), B.At, FVector(FMath::Clamp(B.Vel.Size() * .0005f, .03f, .5f), B.Size / 100.f, B.Size / 100.f) * (1.f - Part)));
			else X.Add(FTransform(FQuat(B.Spin.GetSafeNormal(), B.Spin.Size() * B.Age), B.At, FVector(1.6f, 1.f, .35f) * B.Size / 100.f * FMath::Min(1.f, 4.f * (1.f - Part))));
		}
		if (bAny || bBitsShown[k]) Groups[G]->BatchUpdateInstancesTransforms(0, X, true, false, true);
		bBitsShown[k] = bAny;
	}
}
