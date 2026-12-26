// The storm in free ride: every few minutes one blows in from the harbour. Light a beacon and it turns away, get under
// cover and it passes over, or stay out in it. First the four light towers and the shelters, then the rules.
#include "StormGame.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "StormAudio.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	enum { Quay, Sidings, Steps, Mill, Copper, Grand = 13, Parade = 15, Weaver = 17, Gate = 20, Chapel = 22 };
	/** The switch stands at the kerb, on the side Lat points to; the tower rises Back cm behind it. */
	struct FTower { const TCHAR* Name; FPlace At; float Back, Foot, Top; };
	const FTower Towers[] = {
		{ TEXT("HARBOUR LIGHT"), { Quay, 235, 1 }, 620.f, -900.f, 1500.f },
		{ TEXT("SIGNAL LIGHT"), { Sidings, 425, -1 }, 2950.f, -4250.f, 2100.f },
		{ TEXT("OLD STEPS LIGHT"), { Steps, 150, 1 }, 720.f, -4250.f, 2300.f },
		{ TEXT("FOUNDRY LIGHT"), { Mill, 240, -1 }, 720.f, -4250.f, 2300.f } };
	const FPlace Covers[] = { { Copper, 285, 1 }, { Sidings, 190, 1 }, { Quay, 385, -1 }, { Steps, 270, -1 }, { Weaver, 310, 1 }, { Parade, 110, -1 }, { Grand, 190, 1 }, { Chapel, 60, 1 }, { Gate, 230, 1 } };
	constexpr float CoverLong = 640.f, CoverDeep = 430.f, LightReach = 430.f;
	constexpr int32 LightPay = 300, LatePay = 150, EarlyPay = 100, SitPay = 40, BravePay = 120, AllPay = 1000;
}

// ---------------------------------------------------------------- the city's part

int32 AStormWorld::CoverCount() { return UE_ARRAY_COUNT(Covers); }
int32 AStormWorld::TowerCount() { return UE_ARRAY_COUNT(Towers); }
const TCHAR* AStormWorld::TowerName(int32 i) { return Towers[i].Name; }

FPlace AStormWorld::SwitchPlace(int32 i) const
{
	FPlace X = Towers[i].At;
	const float S = PlaceS(X);
	X.Lat *= HalfWidth(S) + Shoulder(S) - 110.f;
	return X;
}

FPlace AStormWorld::CoverPlace(int32 i) const
{
	FPlace X = Covers[i];
	const float S = PlaceS(X);
	X.Lat *= HalfWidth(S) + Shoulder(S) - CoverDeep * 0.5f - 20.f;
	return X;
}

bool AStormWorld::NearStormPlace(float S, float Room) const
{
	for (const FTower& X : Towers) if (FMath::Abs(PlaceS(X.At) - S) < Room) return true;
	for (const FPlace& X : Covers) if (FMath::Abs(PlaceS(X) - S) < Room) return true;
	return false;
}

bool AStormWorld::IsUnderCover(const FVector& At, float S) const
{
	if (ZoneAt(S) == EZone::Hall) return true;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Covers); ++i)
	{
		const FPlace X = CoverPlace(i);
		FVector P, T, R;
		Sample(PlaceS(X), P, T, R);
		const FVector Off = At - (P + R * X.Lat);
		if (FMath::Abs(FVector::DotProduct(Off, T)) < CoverLong * 0.5f && FMath::Abs(FVector::DotProduct(Off, R)) < CoverDeep * 0.5f + 40.f) return true;
	}
	return false;
}

float AStormWorld::NearestCover(float S) const
{
	float Best = 0.f, Least = TNumericLimits<float>::Max();
	auto Try = [&](float To)
	{
		float Long = 0.f;
		for (const FHop& H : WayTo(S, To)) Long += FMath::Abs(H.To - H.From);
		if (Long < Least) { Least = Long; Best = To; }
	};
	for (const FPlace& X : Covers) Try(PlaceS(X));
	for (const FRoadStretch& Z : Stretches) if (Z.Zone == EZone::Hall) { Try(Z.From + 1200.f); Try(Z.To - 1200.f); }
	return Best;
}

void AStormWorld::BuildStormPlaces()
{
	UStaticMesh* Head = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/StormRun/Meshes/SM_DamTower.SM_DamTower"));
	const float High = Head ? Head->GetBoundingBox().Max.Z : 900.f;
	LanternAt.Reset();
	for (int32 i = 0; i < UE_ARRAY_COUNT(Towers); ++i)
	{
		const FTower& X = Towers[i];
		const FPlace Box = SwitchPlace(i);
		const float S = PlaceS(X.At), Lat = X.At.Lat * (HalfWidth(S) + Shoulder(S) + X.Back);
		FVector P, T, R;
		Sample(S, P, T, R);
		Put(Wall3, S, Lat, X.Foot, FVector(600.f, 600.f, X.Top - X.Foot));
		Put(Trim, S, Lat, X.Top - 40.f, FVector(700.f, 700.f, 50.f));
		const FVector At = P + R * Lat + FVector(0, 0, X.Top);
		Pending[DamTower].Add(FTransform(FRotator(0.f, T.Rotation().Yaw, 0.f), At));
		// The lantern: a big lens between four posts, with a cap on.
		const float Up = X.Top + High - 30.f;
		Put(Trim, S, Lat, Up, FVector(420.f, 420.f, 40.f));
		for (float A : { -170.f, 170.f }) for (float B : { -170.f, 170.f }) Put(Metal, S + A, Lat + B, Up + 40.f, FVector(22.f, 22.f, 360.f));
		Put(Metal, S, Lat, Up + 400.f, FVector(460.f, 460.f, 36.f));
		Put(Metal, S, Lat, Up + 436.f, FVector(230.f, 230.f, 60.f));
		LanternAt.Add(At + FVector(0, 0, High - 30.f + 220.f));
		Pending[Lens].Add(FTransform(FQuat::Identity, LanternAt.Last()));
		// The switch box at the kerb, with its own small lamp.
		Put(Metal, S, Box.Lat, 0.f, FVector(64.f, 46.f, 128.f));
		Put(Trim, S, Box.Lat, 128.f, FVector(76.f, 58.f, 10.f));
		Put(Glow, S, Box.Lat - 25.f * X.At.Lat, 78.f, FVector(30.f, 8.f, 30.f));
	}
	for (int32 i = 0; i < UE_ARRAY_COUNT(Covers); ++i)
	{
		const FPlace X = CoverPlace(i);
		const float S = PlaceS(X);
		for (float A : { -1.f, 0.f, 1.f }) for (float B : { -1.f, 1.f }) Put(Metal, S + A * (CoverLong * 0.5f - 20.f), X.Lat + B * (CoverDeep * 0.5f - 10.f), 0.f, FVector(16.f, 16.f, 330.f));
		Put(Trim, S, X.Lat, 330.f, FVector(CoverLong + 60.f, CoverDeep + 60.f, 16.f));
		Put(Metal, S, X.Lat, 346.f, FVector(CoverLong + 90.f, CoverDeep + 90.f, 9.f));
		for (float A : { -180.f, 180.f }) Put(Glow, S + A, X.Lat, 300.f, FVector(70.f, 16.f, 14.f));
		AddLight(S, X.Lat, 270.f, FLinearColor(1.f, .74f, .46f), 4.f, 900.f);
	}
}

void AStormWorld::LightTower(int32 i)
{
	if (!LanternAt.IsValidIndex(i)) return;
	PutOut();
	LensAt = i;
	if (BeamPivot) BeamPivot->SetWorldLocationAndRotation(LanternAt[i], FRotator(0.f, 40.f, 0.f));
	if (BeaconLight) BeaconLight->SetWorldLocation(PlaceAt(SwitchPlace(i)) + FVector(0, 0, 1300.f));
	LightBeacon();
}

void AStormWorld::PutOut()
{
	LitTime = -1.f;
	if (Groups.IsValidIndex(Lens) && Groups[Lens] && Groups[Lens]->GetInstanceCount() > LensAt) Groups[Lens]->SetCustomDataValue(LensAt, 0, 0.f, true);
	if (BeaconLight) BeaconLight->SetIntensity(0.f);
	if (BeamMat) BeamMat->SetScalarParameterValue(TEXT("Strength"), 0.f);
}

// ---------------------------------------------------------------- the rules

/** -StormSquall=1 lights every beacon in turn, 2 takes cover from four storms, 3 stays out in four. */
static int32 SquallTest()
{
	static const int32 Mode = [] { int32 V = 0; FParse::Value(FCommandLine::Get(), TEXT("StormSquall="), V); return V; }();
	return Mode;
}

int32 AStormGameMode::SquallMode() const { return bFreeTest ? SquallTest() : 0; }

void AStormGameMode::ResetSquall()
{
	Squall = ESquall::Clear;
	SquallClock = SquallGoal = CoverTime = 0.f;
	bCovered = false;
	SquallIn = SquallMode() ? 4.f : FMath::FRandRange(90.f, 130.f);
	World->Alarm = 0.f;
	World->PutOut();
	World->ShowCovers(false);
}

void AStormGameMode::StartSquall()
{
	Squall = ESquall::Coming;
	SquallClock = CoverTime = 0.f;
	SquallWrecks = Wrecks;
	NextStrike = 4.f;
	// A beacon worth riding to: neither round the corner nor right across the district, and not the same one twice.
	const int32 Last = SquallAt;
	auto Long = [&](int32 i) { return HopsLong(World->WayTo(S, World->PlaceS(World->SwitchPlace(i)))); };
	TArray<int32> Fit;
	for (int32 i = 0; i < AStormWorld::TowerCount(); ++i) if (const float L = Long(i); i != Last && L > 18000.f && L < 75000.f) Fit.Add(i);
	if (Fit.Num() == 0) for (int32 i = 0; i < AStormWorld::TowerCount(); ++i) if (i != Last) Fit.Add(i);
	SquallAt = SquallMode() ? SquallCount % AStormWorld::TowerCount() : Fit[FMath::RandRange(0, Fit.Num() - 1)];
	++SquallCount;
	SquallLimit = FMath::Clamp(18.f + Long(SquallAt) / (1350.f / Bike->Spec().TargetScale), 34.f, 95.f);
	World->PutOut();
	World->ShowCovers(true);
	const FVector At = World->PlaceAt(World->SwitchPlace(SquallAt));
	World->MoveGoal(&At);
	LeadWait = 0.f;
	Note(TEXT("STORM COMING"), FString::Printf(TEXT("Light the %s to turn it away, or get under cover at a blue mark"), AStormWorld::TowerName(SquallAt)), true);
	Sound(TEXT("S_Siren"), 0.8f);
}

void AStormGameMode::LightUp()
{
	const bool bLate = Squall == ESquall::Raging, bEarly = !bLate && SquallClock < SquallLimit * 0.6f;
	const int32 Bit = 1 << SquallAt, All = (1 << AStormWorld::TowerCount()) - 1;
	int32 Fee = bLate ? LatePay : LightPay + (bEarly ? EarlyPay : 0);
	const bool bLast = (Save->Lights | Bit) == All && Save->Lights != All;
	Save->Lights |= Bit;
	if (bLast) Fee += AllPay;
	World->LightTower(SquallAt);
	World->Smoke(World->PlaceAt(World->SwitchPlace(SquallAt)) + FVector(0, 0, 130.f), FVector(0, 0, 120.f), 0.2f);
	Sound(TEXT("S_Beacon"));
	Earn(Fee);
	Bike->Repair(35.f);
	Note(FString::Printf(TEXT("%s LIT"), AStormWorld::TowerName(SquallAt)), bLast ? FString::Printf(TEXT("+%d coins. Every light in the district has burned!"), Fee) : FString::Printf(TEXT("+%d coins%s. The storm is turning away"), Fee, bEarly ? TEXT(", quick work") : TEXT("")));
	EndSquall();
}

/** The sky clears from here. */
void AStormGameMode::EndSquall()
{
	Squall = ESquall::Passing;
	SquallClock = 0.f;
	Lead.Reset();
	World->MoveGoal(nullptr);
	World->ShowCovers(false);
	Save->Store(SaveSlot);
	bUnsaved = false;
}

void AStormGameMode::UpdateSquall(float Dt)
{
	if (World->UpdateStrike(Dt)) StrikeLanded();
	if (State != ERunState::Riding || !World->IsFree()) return;
	SquallClock += Dt;
	const FVector Me = Bike->GetActorLocation();
	bCovered = World->IsUnderCover(Me, S);
	const float K = FMath::Clamp(SquallClock / FMath::Max(SquallLimit, 1.f), 0.f, 1.f);

	if (Squall == ESquall::Clear || Squall == ESquall::Passing)
	{
		SquallGoal = 0.f;
		World->Alarm = Squall == ESquall::Passing && SquallClock < 6.f ? World->Alarm : FMath::Max(0.f, World->Alarm - Dt * 0.25f);
		if (Squall == ESquall::Passing && SquallClock > (SquallMode() ? 9.f : 50.f))
		{
			World->PutOut();
			Squall = ESquall::Clear;
			SquallIn = SquallMode() ? 2.f : FMath::FRandRange(130.f, 210.f);
			if (SquallMode() && SquallCount >= 4) { UE_LOG(LogTemp, Display, TEXT("STORM SQUALL DONE mode=%d lights=%d coins=%d wrecks=%d strikes=%d dodged=%d time=%.0f"), SquallMode(), FMath::CountBits((uint32)Save->Lights), Save->Coins, Wrecks, Strikes, Dodges, AutoTime); AutoTime = AutoLimit; }
		}
		// Never in the middle of a job, and not at all in the plain tour.
		if (Squall == ESquall::Clear && Errand == INDEX_NONE && (!bFreeTest || SquallMode()) && (SquallIn -= Dt) <= 0.f) StartSquall();
		return;
	}

	World->Alarm = FMath::Min(1.f, World->Alarm + Dt * 0.12f);
	const bool bAtSwitch = FVector::Dist2D(World->PlaceAt(World->SwitchPlace(SquallAt)), Me) < LightReach && FMath::Abs(Bike->SpeedKmh()) < 22.f;
	if (bAtSwitch) { LightUp(); return; }

	if (Squall == ESquall::Coming)
	{
		SquallGoal = 0.10f + 0.42f * K * K;
		if (SquallClock >= SquallLimit)
		{
			Squall = ESquall::Raging;
			SquallClock = 0.f;
			LeadWait = 0.f;
			Note(TEXT("THE STORM IS HERE"), bCovered ? TEXT("Stay under the roof until it has gone over") : TEXT("Get under cover! Follow the line to the nearest roof"), true);
			Sound(TEXT("S_Thunder"));
		}
	}
	else
	{
		SquallGoal = 0.74f;
		if (bCovered) CoverTime += Dt;
		// Flying grit wears the bike down, but never wrecks it by itself.
		else if (Bike->Condition > 12.f) Bike->Hurt(0.8f * Dt * FGarage::Breakage(Save->Level(EPart::Padding)));
		if (SquallClock >= SquallRage)
		{
			const bool bSat = CoverTime > SquallRage * 0.5f, bBrave = !bSat && Wrecks == SquallWrecks;
			if (bSat) { Earn(SitPay); Note(TEXT("IT HAS GONE OVER"), FString::Printf(TEXT("Safe and dry. +%d coins"), SitPay)); }
			else if (bBrave) { Earn(BravePay); Note(TEXT("YOU RODE OUT THE STORM"), FString::Printf(TEXT("They will talk about that. +%d coins"), BravePay)); }
			else Note(TEXT("THE STORM HAS PASSED"), TEXT("Next time light the beacon, or find a roof"));
			EndSquall();
			return;
		}
	}

	// ---- lightning, from half way through the warning
	if (World->StrikeIn >= 0.f || (Squall == ESquall::Coming && K < 0.45f) || bCovered || WreckTime > 0.f) return;
	NextStrike -= Dt;
	if (NextStrike > 0.f || Bike->IsAirborne()) return;
	const FStreet& Street = World->Streets[World->StreetAt(S)];
	const float Ahead = S + Face * FMath::Max(Bike->ForwardCms(), 700.f) * AStormWorld::StrikeWarn;
	NextStrike = 0.4f;
	if (Ahead < Street.From + 800.f || Ahead > Street.To - 800.f || World->ZoneAt(Ahead) == EZone::Hall || World->HasRamp(Ahead, 1500.f)) return;
	const float Room = World->HalfWidth(Ahead) + World->Shoulder(Ahead) * 0.5f - 60.f, Aim = FMath::Clamp(Lat + FMath::FRandRange(-130.f, 130.f), -Room, Room);
	// There has to be a clear way round it on at least one side.
	bool bWay = false;
	for (const float D : { -1.f, 1.f })
	{
		const float Y = Aim + D * (AStormWorld::StrikeReach + 130.f);
		bWay |= FMath::Abs(Y) < Room && !World->Obstacles.ContainsByPredicate([&](const FObstacle& O) { return FMath::Abs(O.S - Ahead) < 1200.f && FMath::Abs(O.Lat - Y) < O.Radius + 100.f; });
	}
	if (!bWay) return;
	NextStrike = Squall == ESquall::Raging ? FMath::FRandRange(3.f, 5.f) : FMath::FRandRange(6.f, 9.f);
	++Strikes;
	World->CallStrike(Ahead, Aim);
	Sound(TEXT("S_Rattle"), 0.6f, 0.6f);
}
