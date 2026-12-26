// Street races in free ride: three rivals who know the streets, a countdown, and prize money for the first three home.
#include "StormGame.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace { constexpr float Gap = 200.f, Corner = 1050.f, GridAt = 700.f; }

// ---------------------------------------------------------------- the way round

void AStormWorld::BuildRacers()
{
	const FLinearColor Paint[] = { { .02f, .16f, .10f }, { .58f, .27f, .015f }, { .20f, .035f, .20f } }, Suit[] = { { .035f, .034f, .038f }, { .10f, .06f, .035f }, { .06f, .06f, .09f } };
	const int32 Kind[] = { 1, 2, 3 };
	for (int32 i = 0; i < 3; ++i) { Racers[i] = MakeBike(Kind[i], Paint[i], Suit[i]); HideBike(Racers[i]); }
}

TArray<FRaceSpot> AStormWorld::RaceWay(float From, const TArray<FPlace>& Marks) const
{
	// Every street of it in order, legs along the same street run together.
	TArray<FHop> Hops;
	float At = From;
	for (const FPlace& M : Marks)
	{
		for (const FHop& H : WayTo(At, PlaceS(M)))
		{
			if (FMath::Abs(H.To - H.From) < 1.f) continue;
			if (Hops.Num() && StreetAt(Hops.Last().To) == StreetAt(H.From)) Hops.Last().To = H.To; else Hops.Add(H);
		}
		At = PlaceS(M);
	}
	TArray<FRaceSpot> Way;
	auto Spot = [&](float S, float Dir, bool bTurn)
	{
		FRaceSpot X;
		FVector T, R;
		Sample(S, X.P, T, R);
		X.F = T * Dir; X.S = S; X.Dir = Dir; X.Half = FMath::Max(HalfWidth(S) - 100.f, 60.f); X.bTurn = bTurn;
		return X;
	};
	for (int32 h = 0; h < Hops.Num(); ++h)
	{
		const float Dir = FMath::Sign(Hops[h].To - Hops[h].From), Long = FMath::Abs(Hops[h].To - Hops[h].From);
		// Lined up a little back from the start, and on past the finish.
		const float A = h ? FMath::Min(Corner, Long * 0.45f) : -GridAt, B = h + 1 < Hops.Num() ? Long - FMath::Min(Corner, Long * 0.45f) : Long + 3000.f;
		if (h)
		{
			// Round the corner on a curve.
			const FRaceSpot In = Way.Last(), Out = Spot(Hops[h].From + Dir * A, Dir, true);
			FVector Mid, T, R;
			Sample(Hops[h].From, Mid, T, R);
			for (int32 k = 1; k < 9; ++k)
			{
				const float t = k / 9.f, n = 1.f - t;
				FRaceSpot X = Out;
				X.P = In.P * n * n + Mid * 2.f * n * t + Out.P * t * t;
				X.F = ((Mid - In.P) * n + (Out.P - Mid) * t).GetSafeNormal();
				X.Half = FMath::Min(In.Half, Out.Half) * 0.6f;
				Way.Add(X);
			}
		}
		for (float D = A; D <= B; D += Gap) Way.Add(Spot(Hops[h].From + Dir * D, Dir, false));
	}
	for (int32 i = 1; i < Way.Num(); ++i) Way[i].U = Way[i - 1].U + FVector::Dist(Way[i].P, Way[i - 1].P);
	return Way;
}

void AStormWorld::ShowRacer(int32 i, const FRaceSpot& A, const FRaceSpot& B, float K, float Lat, float Speed, float Lean, float Slide, float Dt)
{
	FRoadBike& X = Racers[i];
	if (!X.Root) return;
	const FVector F = FMath::Lerp(A.F, B.F, K).GetSafeNormal(), R = FVector::CrossProduct(FVector::UpVector, F).GetSafeNormal();
	X.Root->SetVisibility(true, true);
	X.Root->SetWorldLocationAndRotation(FMath::Lerp(A.P, B.P, K) + R * Lat, FRotator(F.Rotation().Pitch, F.Rotation().Yaw + Slide, Lean));
	X.Spin = FMath::Fmod(X.Spin - FMath::RadiansToDegrees(Speed * Dt / 32.f), 360.f);
	for (UStaticMeshComponent* W : X.Wheels) W->SetRelativeRotation(FRotator(X.Spin, 0.f, 0.f));
}

// ---------------------------------------------------------------- the race

void AStormGameMode::StartRace(const FErrand& E)
{
	const float From = World->PlaceS(E.From);
	RaceWay = World->RaceWay(From, E.To);
	RaceGo = 3.6f;
	RacePlace = 4;
	const float Half = RaceWay[0].Half;
	const FVector2f Grid[] = { { GridAt + 420.f, -0.5f }, { GridAt + 420.f, 0.5f }, { GridAt, 0.5f } };
	const float Skill[] = { 0.86f, 0.95f, 1.02f };
	static const float Ease = [] { float V = 1.f; FParse::Value(FCommandLine::Get(), TEXT("StormRivals="), V); return V; }(); // for tests
	for (int32 i = 0; i < 3; ++i)
	{
		FRacer& X = Racing[i];
		X = FRacer();
		X.U = Grid[i].X; X.Lat = X.Want = Grid[i].Y * FMath::Min(Half, 260.f); X.Skill = Skill[i] * Ease; X.Rethink = 0.1f * i;
	}
	// The rider goes on the second row, facing the right way.
	SafeS = From; SafeFace = RaceWay[0].Dir;
	Bike->PlaceAt(World, From, -0.5f * FMath::Min(Half, 260.f) * SafeFace, SafeFace < 0.f);
	S = LastS = From;
	RaceLong = 0.f;
	for (const FHop& H : World->WayTo(From, World->PlaceS(E.To[0]))) RaceLong += FMath::Abs(H.To - H.From);
	RaceMark = 0;
	RaceBase = GridAt;
}

void AStormGameMode::StopRace()
{
	RaceGo = 0.f;
	RaceWay.Reset();
	for (FRoadBike& B : World->Racers) AStormWorld::HideBike(B);
}

/** How far round the rider is, measured along the same way as the rivals. */
float AStormGameMode::RaceDone() const
{
	return RaceBase + RaceLong - HopsLong(Lead);
}

void AStormGameMode::UpdateRace(float Dt)
{
	if (Errand == INDEX_NONE || World->Errands()[Errand].Kind != EErrand::Race || RaceWay.Num() < 3) return;
	const FErrand& E = World->Errands()[Errand];
	if (RaceMark != Mark)
	{
		// Past a mark: count on from there.
		RaceBase += RaceLong;
		RaceMark = Mark;
		RaceLong = HopsLong(World->WayTo(World->PlaceS(E.To[Mark - 1]), World->PlaceS(E.To[Mark])));
		Lead = World->WayTo(S, World->PlaceS(E.To[Mark]));
	}
	const float Was = RaceGo;
	RaceGo = FMath::Max(0.f, RaceGo - Dt);
	if (RaceGo > 0.6f) { ErrandTime = 0.f; if (FMath::CeilToInt(Was - 0.6f) != FMath::CeilToInt(RaceGo - 0.6f)) Sound(TEXT("S_Horn"), 0.3f, 1.5f); }
	else if (Was > 0.6f) Sound(TEXT("S_Horn"), 0.6f, 2.2f);

	const float Me = RaceDone(), Finish = RaceWay.Last().U - 3000.f;
	int32 Ahead = 0;
	const FVector At = Bike->GetActorLocation();
	for (int32 i = 0; i < 3; ++i)
	{
		FRacer& X = Racing[i];
		while (X.Spot < RaceWay.Num() - 2 && RaceWay[X.Spot + 1].U < X.U) ++X.Spot;
		const FRaceSpot& A = RaceWay[X.Spot];
		const FRaceSpot& B = RaceWay[X.Spot + 1];
		if (X.U > Me) ++Ahead;
		RaceGaps[i] = (X.U - Me) / 100.f;

		// As fast as the rider's own bike allows, easing off a little when well ahead and trying harder when behind.
		float V = Bike->TopSpeed * 0.77f * X.Skill * FMath::Clamp(1.f - (X.U - Me) / 32000.f, 0.70f, 1.10f);
		for (int32 k = X.Spot; k < RaceWay.Num() && RaceWay[k].U < X.U + 6000.f; ++k)
			if (RaceWay[k].bTurn) { V = FMath::Min(V, FMath::Sqrt(FMath::Square(1050.f * X.Skill) + 2.f * 900.f * FMath::Max(RaceWay[k].U - X.U, 0.f))); break; }
		if (X.U > Finish) V = FMath::Min(V, FMath::Max(0.f, 3000.f + Finish - X.U));
		if (RaceGo > 0.6f - 0.12f * i) V = 0.f;
		X.Speed = V > X.Speed ? FMath::Min(V, X.Speed + Bike->Acceleration * 0.85f * Dt) : FMath::Max(V, X.Speed - 1500.f * Dt);
		X.U += X.Speed * Dt;

		// The clearest line, thought about a few times a second.
		if ((X.Rethink -= Dt) <= 0.f && !A.bTurn)
		{
			X.Rethink = 0.18f;
			const float Reach = FMath::Max(1800.f, X.Speed * 1.5f), Like = (i - 1) * 0.55f * A.Half;
			float Least = TNumericLimits<float>::Max();
			for (int32 k = -6; k <= 6; ++k)
			{
				const float L = A.Half * k / 6.f;
				float Cost = FMath::Abs(L - Like) * 0.12f + FMath::Abs(L - X.Lat) * 0.35f;
				for (const FObstacle& O : World->Obstacles)
				{
					const float D = (O.S - A.S) * A.Dir;
					if (D < -350.f || D > Reach + FMath::Max(0.f, O.V * A.Dir) || FMath::Abs(O.Lat * A.Dir - L) > O.Radius + 95.f) continue;
					Cost += 900.f * (1.2f - FMath::Max(D, 0.f) / (Reach * 1.4f));
				}
				for (float D = 0.f; D < 2600.f; D += 500.f) if (FMath::Abs(L) < 330.f && World->HasRamp(A.S + A.Dir * D, 0.f)) { Cost += 800.f; break; }
				for (int32 j = 0; j < 3; ++j) if (j != i && FMath::Abs(Racing[j].U - X.U) < 420.f && FMath::Abs(Racing[j].Lat - L) < 130.f) Cost += 260.f;
				if (Cost < Least) { Least = Cost; X.Want = L; }
			}
		}
		const FVector F = B.F, R = FVector::CrossProduct(FVector::UpVector, F).GetSafeNormal(), Off = At - (A.P + R * X.Lat);
		const float Along = FVector::DotProduct(Off, F), Side = FVector::DotProduct(Off, R);
		// Shoulder to shoulder: they give way, and lose a little for it.
		if (FMath::Abs(Along) < 230.f && FMath::Abs(Side) < 125.f && RaceGo <= 0.f)
		{
			X.Want = FMath::Clamp(X.Lat - FMath::Sign(Side) * 170.f, -A.Half, A.Half);
			X.Speed = FMath::Max(X.Speed - 700.f * Dt, 300.f);
			if (X.Rub <= 0.f) { X.Rub = 1.5f; Sound(TEXT("S_Rattle"), 0.7f, 1.2f); }
		}
		X.Rub -= Dt;
		const float Limit = FMath::Lerp(A.Half, B.Half, 0.5f), Move = FMath::Clamp((FMath::Clamp(X.Want, -Limit, Limit) - X.Lat) * 2.6f, -430.f, 430.f) * FMath::Clamp(X.Speed / 900.f, 0.f, 1.f);
		X.Lat += Move * Dt;
		const FRaceSpot& Next = RaceWay[FMath::Min(X.Spot + 3, RaceWay.Num() - 1)];
		const float Bend = FMath::FindDeltaAngleDegrees(A.F.Rotation().Yaw, Next.F.Rotation().Yaw);
		X.Lean = FMath::FInterpTo(X.Lean, FMath::Clamp(Bend * 0.9f + Move * 0.045f, -34.f, 34.f) * FMath::Clamp(X.Speed / 900.f, 0.f, 1.f), Dt, 6.f);
		World->ShowRacer(i, A, B, FMath::Clamp((X.U - A.U) / FMath::Max(B.U - A.U, 1.f), 0.f, 1.f), X.Lat, X.Speed, X.Lean, Move * 0.02f, Dt);
	}
	RacePlace = Ahead + 1;
}
