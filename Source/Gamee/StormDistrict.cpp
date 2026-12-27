// Free ride: a district of real streets instead of one road. The streets are laid end to end in the same distance S the
// deliveries use, with wide gaps between them, so scenery, traffic and people work the same way on both.
#include "StormWorld.h"
#include "StormPhone.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FName DistrictTag(TEXT("Generated"));
	/** How far buildings, and goods yards, reach back from the street. */
	constexpr float RowDeep = 1300.f, YardDeep = 1650.f;
	enum { Quay, Sidings, Steps, Mill, Copper, Lantern, Glass, Bakers, Needle, Smith, Soot, Rope, Candle, Grand, Brick, Parade, Tinker, Weaver, Pin, Cinder, Gate, Herring, Chapel, Thimble, Hob, Cut, Wax };
	/** Which sides look out over the edge of the city. */
	enum { NoEdge = 0, LeftOut = 1, RightOut = 2 };

	/** Written in metres. Streets listed first own the corners where they meet later ones. */
	struct FPlan
	{
		const TCHAR* Name;
		FVector2D From, To;
		/** Sideways bends: metres along, metres to the right. */
		TArray<FVector2f> Bends;
		/** Humps: metres along, half length, height. */
		TArray<FVector3f> Humps;
		TArray<TPair<EZone, float>> Zones;
		/** Carries on past the corner at its start and its end, to fill it. */
		float Past = 0.f, PastTo = 0.f;
		int32 Out = NoEdge;
		/** Half the road and one pavement in cm, or 0 for the usual. */
		float Half = 0.f, Walk = 0.f;
	};

	const TArray<FPlan>& Plans()
	{
		static const TArray<FPlan> P = {
			{ TEXT("SALT QUAY"), { -330, 190 }, { 330, 190 }, {}, {}, { { EZone::Quay, 0.f } }, 9.5f, 9.5f },
			{ TEXT("THE SIDINGS"), { -330, -200 }, { 330, -200 }, {}, {}, { { EZone::Yard, 0.f } }, 9.5f, 9.5f },
			{ TEXT("LOW STEPS"), { -330, -200 }, { -330, 190 }, { { 30, 0 }, { 100, 7 }, { 170, 0 } }, { { 295, 30, 2.6f } }, { { EZone::Steps, 0.f } } },
			{ TEXT("FOUNDRY ROAD"), { 330, -200 }, { 330, 190 }, {}, {}, { { EZone::Steps, 0.f }, { EZone::Hall, 48.f }, { EZone::Steps, 152.f } } },
			{ TEXT("COPPER ROW"), { -330, 0 }, { 330, 0 }, { { 225, 0 }, { 315, 11 }, { 405, 0 } }, {}, { { EZone::Market, 0.f } } },
			{ TEXT("LANTERN ALLEY"), { -120, -200 }, { -120, 190 }, { { 20, 0 }, { 100, 13 }, { 180, 0 }, { 220, 0 }, { 295, -11 }, { 370, 0 } }, {}, { { EZone::Alley, 0.f } } },
			{ TEXT("GLASS LANE"), { 90, -200 }, { 90, 190 }, { { 220, 0 }, { 295, 12 }, { 370, 0 } }, { { 100, 28, 3.f } }, { { EZone::Alley, 0.f } } },
			// Back lanes through the old blocks.
			{ TEXT("BAKERS PASSAGE"), { -337, -100 }, { -133, -100 }, { { 20, 0 }, { 100, 8 }, { 180, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 330, 130 },
			{ TEXT("NEEDLE LANE"), { -109, 95 }, { 78, 95 }, { { 20, 0 }, { 95, -6 }, { 165, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 280, 90 },
			{ TEXT("BLACKSMITH LANE"), { 83.4, 60 }, { 330, 60 }, { { 30, 0 }, { 120, -8 }, { 215, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 390, 170 },
			{ TEXT("SOOT ALLEY"), { 240, -200 }, { 240, 0 }, { { 25, 0 }, { 100, 11 }, { 170, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 310, 110 },
			{ TEXT("THE ROPEWALK"), { -200, 0 }, { -200, 190 }, { { 25, 0 }, { 95, -7 }, { 160, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 430, 190 },
			{ TEXT("CANDLE COURT"), { -126.5, -60 }, { 90, -60 }, { { 25, 0 }, { 105, 7 }, { 190, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 290, 100 },
			// The new town, in the east: wide roads, laid out with a ruler.
			{ TEXT("GRAND AVENUE"), { 330, 130 }, { 700, 130 }, {}, {}, { { EZone::Market, 0.f } }, 0, 13.2f, RightOut, 1050, 480 },
			{ TEXT("BRICKFIELD ROAD"), { 450, -170 }, { 700, -170 }, {}, {}, { { EZone::Steps, 0.f } }, 8.9f, 13.2f, LeftOut, 720, 330 },
			{ TEXT("EAST PARADE"), { 700, -170 }, { 700, 130 }, {}, {}, { { EZone::Steps, 0.f } }, 0, 0, LeftOut, 900, 420 },
			{ TEXT("TINKER STREET"), { 450, -170 }, { 450, 130 }, {}, {}, { { EZone::Steps, 0.f } }, 0, 0, NoEdge, 600, 290 },
			{ TEXT("WEAVER STREET"), { 330, -20 }, { 700, -20 }, {}, { { 185, 28, 2.6f } }, { { EZone::Market, 0.f } }, 0, 0, NoEdge, 640, 360 },
			{ TEXT("PIN ALLEY"), { 575, -20 }, { 575, 130 }, { { 25, 0 }, { 70, 6 }, { 115, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 300, 100 },
			{ TEXT("CINDER LANE"), { 450, -95 }, { 700, -95 }, { { 25, 0 }, { 125, -9 }, { 225, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 400, 170 },
			// The old quarter, in the west: small, crooked and close.
			{ TEXT("WEST GATE ROAD"), { -600, -150 }, { -600, 150 }, {}, {}, { { EZone::Steps, 0.f } }, 4.7f, 9.5f, RightOut, 820, 380 },
			{ TEXT("HERRING STREET"), { -600, 150 }, { -330, 150 }, {}, {}, { { EZone::Steps, 0.f } }, 0, 0, RightOut, 620, 330 },
			{ TEXT("CHAPEL ROAD"), { -600, 0 }, { -330, 0 }, {}, { { 112, 24, 2.4f } }, { { EZone::Market, 0.f } }, 0, 0, NoEdge, 700, 420 },
			{ TEXT("THIMBLE ALLEY"), { -600, -150 }, { -331.4, -150 }, { { 15, 0 }, { 75, 7 }, { 138, 0 }, { 162, 0 }, { 210, -7 }, { 255, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, LeftOut, 340, 130 },
			{ TEXT("HOB LANE"), { -450, -150 }, { -450, 150 }, { { 10, 0 }, { 38, -5 }, { 66, 0 }, { 165, 0 }, { 225, 9 }, { 285, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 420, 190 },
			{ TEXT("CUTPURSE ROW"), { -525, 0 }, { -525, 150 }, { { 20, 0 }, { 75, 6 }, { 130, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 280, 90 },
			{ TEXT("WAX LANE"), { -600, -75 }, { -450, -75 }, { { 20, 0 }, { 75, -6 }, { 130, 0 } }, {}, { { EZone::Alley, 0.f } }, 0, 0, NoEdge, 310, 110 } };
		return P;
	}

	float Bend(const TArray<FVector2f>& B, float At)
	{
		if (!B.Num() || At <= B[0].X || At >= B.Last().X) return 0.f;
		int32 i = 0;
		while (At > B[i + 1].X) ++i;
		return FMath::Lerp(B[i].Y, B[i + 1].Y, FMath::SmoothStep(B[i].X, B[i + 1].X, At));
	}

	/** Ramps up one side and down the other, so they work both ways. Street, metres along, cm right of the middle. */
	const FPlace Ramps[] = { { Quay, 105, 0 }, { Quay, 535, 0 }, { Sidings, 110, 0 }, { Sidings, 315, 0 }, { Sidings, 545, 0 }, { Copper, 105, 0 }, { Copper, 540, 0 }, { Steps, 105, 0 }, { Mill, 300, 0 },
		{ Grand, 60, 0 }, { Grand, 320, 0 }, { Brick, 125, 0 }, { Parade, 230, 0 }, { Gate, 112, 0 }, { Herring, 215, 0 } };

	const FPlace Stashed[] = {
		// In the air over the ramps and humps.
		{ Quay, 105, 0, 270 }, { Sidings, 315, 0, 280 }, { Copper, 540, 0, 270 }, { Steps, 295, 0, 130 }, { Glass, 100, 0, 150 },
		// Behind stalls, in corners and at the water's edge.
		{ Quay, 20, 770, 70 }, { Quay, 330, 780, 70 }, { Quay, 640, 780, 70 }, { Sidings, 8, -690, 70 }, { Sidings, 262, 700, 70 }, { Sidings, 652, -690, 70 },
		{ Steps, 62, 880, 70 }, { Steps, 245, -880, 70 }, { Mill, 100, 620, 70 }, { Mill, 250, -880, 70 }, { Copper, 160, -1050, 70 },
		{ Copper, 372, 1050, 70 }, { Lantern, 62, -560, 70 }, { Lantern, 300, 560, 70 }, { Glass, 330, -560, 70 },
		// In the lanes and the two new quarters.
		{ Grand, 320, 0, 280 }, { Weaver, 150, -560, 70 }, { Needle, 95, 300, 70 }, { Soot, 100, -350, 70 }, { Brick, 200, -980, 70 },
		{ Pin, 70, 340, 70 }, { Cinder, 200, 500, 70 }, { Cut, 75, -310, 70 }, { Thimble, 75, -400, 70 }, { Gate, 285, 1120, 70 } };

	/** Cans of boost and tool boxes, which come back after a while. */
	const FPlace Cans[] = { { Copper, 60, 260 }, { Quay, 270, -300 }, { Sidings, 200, 300 }, { Mill, 215, 260 }, { Lantern, 250, 0 }, { Copper, 470, -260 }, { Quay, 590, 300 }, { Sidings, 480, -300 }, { Steps, 215, -260 }, { Glass, 60, 0 },
		{ Grand, 180, 400 }, { Parade, 60, -350 }, { Brick, 60, 300 }, { Weaver, 60, -260 }, { Smith, 120, 0 }, { Gate, 200, 300 }, { Chapel, 210, -260 }, { Herring, 120, 240 }, { Hob, 110, 0 } };
}

const TArray<FErrand>& AStormWorld::Errands()
{
	static const TArray<FErrand> E = {
		{ TEXT("BREAD FOR THE DOCKERS"), TEXT("The dockers eat at six. Take this to Salt Quay."), EErrand::Carry, { Copper, 145, 780 }, { { Quay, 160, -560 } }, 0, 140 },
		{ TEXT("SPARE FUSES"), TEXT("The signal box is dark. Fuses to the Sidings, quick as you like."), EErrand::Carry, { Lantern, 290, 510 }, { { Sidings, 90, 520 } }, 0, 170 },
		{ TEXT("LANTERN ROUND"), TEXT("Four lamps want lighting before dark. Ride through each one."), EErrand::Round, { Lantern, 120, -510 }, { { Lantern, 30, 0 }, { Copper, 310, 0 }, { Glass, 300, 0 }, { Quay, 330, 0 } }, 1.f, 220 },
		{ TEXT("SHOW THE KIDS"), TEXT("They say nobody can ride like the old couriers. Prove them wrong."), EErrand::Show, { Copper, 500, -780 }, {}, 1200.f, 200 },
		{ TEXT("GLASS EYES"), TEXT("Lenses for the eye doctor on Low Steps. They scratch if you breathe on them."), EErrand::Carry, { Glass, 285, 510 }, { { Steps, 250, 690 } }, 1.f, 260 },
		{ TEXT("THE LATE SHIFT"), TEXT("My husband left his supper. He is in Foundry Nine."), EErrand::Carry, { Steps, 240, 690 }, { { Mill, 118, 480 } }, 0, 240 },
		{ TEXT("DOCK RACE"), TEXT("Once round the big ring. The harbour master holds the watch."), EErrand::Round, { Quay, 470, -780 }, { { Quay, 100, 0 }, { Steps, 200, 0 }, { Sidings, 100, 0 }, { Sidings, 560, 0 }, { Mill, 200, 0 }, { Quay, 560, 0 } }, .86f, 320 },
		{ TEXT("CASTINGS"), TEXT("Two castings, still warm. The yard crane is waiting."), EErrand::Carry, { Mill, 180, 690 }, { { Sidings, 360, -520 } }, 0, 160 },
		{ TEXT("NIGHT POST"), TEXT("Three doors, one bag of letters. No need to stop."), EErrand::Round, { Sidings, 470, 740 }, { { Glass, 60, 0 }, { Copper, 540, 0 }, { Mill, 330, 0 } }, .95f, 240 },
		{ TEXT("THE BIG SHOW"), TEXT("There is a crowd on the quay and nothing to look at. Give them a show."), EErrand::Show, { Quay, 250, -780 }, {}, 2000.f, 380 },
		{ TEXT("COPPER SPRINT"), TEXT("Three of us, once round the block for money. You in?"), EErrand::Race, { Copper, 262, -780 }, { { Copper, 380 }, { Glass, 330 }, { Quay, 270 }, { Lantern, 290 }, { Copper, 262 } }, 1.f, 350, false, 1 },
		{ TEXT("ALLEY CATS"), TEXT("Tight corners and no brakes. That is the whole rule book."), EErrand::Race, { Glass, 130, -510 }, { { Glass, 300 }, { Quay, 300 }, { Lantern, 300 }, { Lantern, 60 }, { Sidings, 330 }, { Glass, 130 } }, 1.f, 420, false, 3 },
		{ TEXT("THE BIG RING"), TEXT("Quay, Foundry Road, the Sidings, Low Steps. Flat out all the way."), EErrand::Race, { Sidings, 240, -520 }, { { Sidings, 560 }, { Mill, 200 }, { Quay, 560 }, { Quay, 100 }, { Steps, 200 }, { Sidings, 100 }, { Sidings, 240 } }, 1.f, 600, false, 5 },
		{ TEXT("MIDNIGHT RUN"), TEXT("We only ride after dark. Winner takes the lot."), EErrand::Race, { Quay, 300, -780 }, { { Quay, 560 }, { Mill, 300 }, { Copper, 500 }, { Copper, 120 }, { Steps, 300 }, { Quay, 100 }, { Quay, 300 } }, 1.f, 900, true, 8 },
		{ TEXT("THE WEDDING CAKE"), TEXT("Four floors of icing for East Parade. If it leans, so do you."), EErrand::Carry, { Weaver, 60, 780 }, { { Parade, 265, -1080 } }, 1.f, 300 },
		{ TEXT("CANDLES FOR THE CHAPEL"), TEXT("Two boxes, from the fish street to the chapel door. They are waiting to begin."), EErrand::Carry, { Herring, 120, 780 }, { { Chapel, 45, -900 } }, 0, 180 },
		{ TEXT("BACK ALLEY POST"), TEXT("Nobody takes a bike down there. That is why it pays."), EErrand::Round, { Bakers, 60, 380 }, { { Bakers, 150, 0 }, { Candle, 110, 0 }, { Soot, 90, 0 }, { Smith, 120, 0 }, { Needle, 90, 0 } }, 1.1f, 340 },
		{ TEXT("THE GRAND PARADE"), TEXT("Half the new town is out for a walk. Wake them up."), EErrand::Show, { Grand, 200, -1280 }, {}, 1600.f, 320 },
		{ TEXT("NEW TOWN CUP"), TEXT("Wide roads, long straights. Once round, first home."), EErrand::Race, { Grand, 28, -1280 }, { { Grand, 330 }, { Parade, 90 }, { Brick, 120 }, { Tinker, 150 }, { Grand, 28 } }, 1.f, 700, false, 6 },
		{ TEXT("OLD QUARTER SCRAMBLE"), TEXT("If you can touch both walls, you are on the right road."), EErrand::Race, { Chapel, 235, 900 }, { { Chapel, 190 }, { Hob, 240 }, { Herring, 60 }, { Gate, 200 }, { Wax, 75 }, { Hob, 110 }, { Chapel, 235 } }, 1.f, 750, false, 4 } };
	return E;
}

const FDelivery& FDelivery::Get(int32 i)
{
	static const FDelivery District = []
	{
		FDelivery D;
		D.Name = TEXT("FREE RIDE"); D.Brief = TEXT("Ride where you like."); D.Cargo = TEXT("PARCEL"); D.Broken = TEXT("THE PARCEL IS BROKEN");
		D.CargoColor = FLinearColor(.45f, .30f, .14f); D.CargoMetal = 0.f;
		D.bFree = true; D.Seed = 61;
		D.Front = 999.f; D.SecondWall = 999.f; D.Fragile = 1.f; D.TruckGap = 26000.f; D.ClutterGap = 1.f; D.Target = 0.f;
		D.Mood.SunPitch = -23.f; D.Mood.SunYaw = 118.f; D.Mood.Sky = 2.6f; D.Mood.LitWindows = .2f;
		return D;
	}();
	return i == Free ? District : All()[FMath::Clamp(i, 0, All().Num() - 1)];
}

// ---------------------------------------------------------------- streets

void AStormWorld::BuildStreets()
{
	Route.Reset();
	Stretches.Reset();
	float S = 0.f;
	for (const FPlan& X : Plans())
	{
		const FVector2D Line = X.To - X.From;
		const float Long = Line.Size();
		const FVector T0(Line / Long, 0.f), R0 = FVector::CrossProduct(FVector::UpVector, T0);
		const int32 First = Route.Num(), N = FMath::CeilToInt((Long + X.Past + X.PastTo) / 3.f);
		FStreet Me{ X.Name, S, S, S, First, 0, X.Half, X.Walk };
		for (int32 i = 0; i <= N; ++i)
		{
			const float At = FMath::Lerp(-X.Past, Long + X.PastTo, (float)i / N);
			float Up = 0.f;
			for (const FVector3f& H : X.Humps) if (FMath::Abs(At - H.X) < H.Y) Up += H.Z * 0.5f * (1.f + FMath::Cos(PI * (At - H.X) / H.Y));
			FRoutePoint Q;
			Q.P = (FVector(X.From, 0.f) + T0 * At + R0 * Bend(X.Bends, At) + FVector(0, 0, Up)) * 100.f;
			if (i) S += FVector::Dist(Q.P, Route.Last().P);
			Q.S = S;
			if (At <= 0.f) Me.Start = S - At * 100.f;
			Route.Add(Q);
		}
		for (int32 i = First; i < Route.Num(); ++i)
		{
			Route[i].T = (Route[FMath::Min(i + 1, Route.Num() - 1)].P - Route[FMath::Max(i - 1, First)].P).GetSafeNormal();
			Route[i].R = FVector::CrossProduct(FVector::UpVector, Route[i].T).GetSafeNormal();
		}
		Me.To = S;
		Me.Last = Route.Num() - 1;
		for (int32 z = 0; z < X.Zones.Num(); ++z) Stretches.Add({ X.Zones[z].Key, z ? Me.Start + X.Zones[z].Value * 100.f : Me.From, z + 1 < X.Zones.Num() ? Me.Start + X.Zones[z + 1].Value * 100.f : S });
		Streets.Add(Me);
		S += 60000.f;
	}
	Seen.SetNum(Streets.Num());

	// Where they meet.
	int32 Cross = 0;
	for (int32 a = 0; a < Streets.Num(); ++a) for (int32 b = a + 1; b < Streets.Num(); ++b)
	{
		float Best = FMath::Square(450.f);
		int32 Ia = INDEX_NONE, Ib = 0;
		for (int32 i = Streets[a].First; i <= Streets[a].Last; ++i) for (int32 j = Streets[b].First; j <= Streets[b].Last; ++j)
			if (const float D = FVector::DistSquared2D(Route[i].P, Route[j].P); D < Best) { Best = D; Ia = i; Ib = j; }
		if (Ia == INDEX_NONE) continue;
		const FRoutePoint& A = Route[Ia];
		const FRoutePoint& B = Route[Ib];
		const FVector P = A.P + A.T * FVector::DotProduct(B.P - A.P, A.T);
		float Unused;
		const float Sa = ProjectOn(a, P, Unused), Sb = ProjectOn(b, P, Unused);
		auto Side = [&](int32 Me, float MyS, int32 Other, float OtherS)
		{
			FGap G{ MyS, HalfWidth(OtherS) + Shoulder(OtherS), Me, Other, OtherS, Cross };
			FVector O, T, R, Q, T2, R2;
			Sample(MyS, O, T, R);
			const float Reach = HalfWidth(MyS) + Shoulder(MyS) + 600.f;
			for (float D : { -Reach, Reach })
			{
				if (!FMath::IsWithin(OtherS + D, Streets[Other].From, Streets[Other].To)) continue;
				Sample(OtherS + D, Q, T2, R2);
				G.bSide[FVector::DotProduct(Q - O, R) > 0.f] = true;
			}
			Gaps.Add(G);
		};
		Side(a, Sa, b, Sb);
		Side(b, Sb, a, Sa);
		++Cross;
	}
}

int32 AStormWorld::StreetAt(float S) const
{
	int32 Lo = 0, Hi = Streets.Num() - 1;
	while (Lo < Hi) { const int32 M = (Lo + Hi) / 2; if (S < (Streets[M].To + Streets[M + 1].From) * 0.5f) Hi = M; else Lo = M + 1; }
	return Lo;
}

int32 AStormWorld::WakesWith(int32 Street)
{
	static const int32 With[] = { Quay, Sidings, Steps, Mill, Copper, Lantern, Glass, Steps, Lantern, Glass, Mill, Quay, Lantern, Mill, Sidings, Quay, Mill, Copper, Glass, Sidings, Steps, Quay, Copper, Steps, Lantern, Lantern, Glass };
	static_assert(UE_ARRAY_COUNT(With) == Wax + 1);
	return With[FMath::Clamp(Street, 0, (int32)Wax)];
}

float AStormWorld::PlaceS(const FPlace& X) const { return FMath::Clamp(Streets[X.Street].Start + X.Along * 100.f, Streets[X.Street].From, Streets[X.Street].To); }

FVector AStormWorld::PlaceAt(const FPlace& X) const
{
	FVector P, T, R;
	Sample(PlaceS(X), P, T, R);
	return P + R * X.Lat + FVector(0, 0, X.Z);
}

const TCHAR* AStormWorld::PlaceName(float S) const
{
	return IsFree() && ZoneAt(S) != EZone::Hall ? Streets[StreetAt(S)].Name : ZoneName(ZoneAt(S));
}

/** Not held to the ends of the street, so the caller can tell when a point is past them. */
float AStormWorld::ProjectOn(int32 Street, const FVector& Pos, float& OutLat) const
{
	float Best = TNumericLimits<float>::Max();
	const FRoutePoint* Q = &Route[Streets[Street].First];
	for (int32 i = Streets[Street].First; i <= Streets[Street].Last; ++i) if (const float D = FVector::DistSquared2D(Route[i].P, Pos); D < Best) { Best = D; Q = &Route[i]; }
	const FVector T = Q->T.GetSafeNormal2D(), Off = Pos - Q->P;
	OutLat = FVector::DotProduct(Off, Q->R);
	return Q->S + FVector::DotProduct(Off, T);
}

bool AStormWorld::Inside(int32 Street, float S, float Lat, float Margin) const
{
	return S > Streets[Street].From - Margin && S < Streets[Street].To + Margin && FMath::Abs(Lat) < HalfWidth(S) + Shoulder(S) + Margin;
}

/** Stays with the street the rider is on until it is really left, then takes the one he has turned into. */
float AStormWorld::ProjectFree(const FVector& Pos, float Hint, float& OutLat) const
{
	const int32 Was = StreetAt(Hint);
	int32 Now = Was;
	float Least = TNumericLimits<float>::Max(), Lat = 0.f, S = ProjectOn(Was, Pos, OutLat);
	if (!Inside(Was, S, OutLat, 0.f))
	{
		for (int32 k = 0; k < Streets.Num(); ++k)
		{
			const float At = ProjectOn(k, Pos, Lat), Past = FMath::Max3(Streets[k].From - At, At - Streets[k].To, 0.f);
			const float Cost = FMath::Max(FMath::Abs(Lat) - HalfWidth(At) - Shoulder(At), 0.f) + Past + FMath::Abs(Lat) * 0.01f;
			if (Cost < Least) { Least = Cost; Now = k; }
		}
		S = ProjectOn(Now, Pos, OutLat);
	}
	return FMath::Clamp(S, Streets[Now].From, Streets[Now].To);
}

float AStormWorld::Nearest(const FVector& Pos, float& OutLat) const
{
	float Best = TNumericLimits<float>::Max(), S = 0.f, Lat;
	for (int32 k = 0; k < Streets.Num(); ++k)
	{
		const float At = ProjectOn(k, Pos, Lat);
		if (!Inside(k, At, Lat, 20.f) || FMath::Abs(Lat) > Best) continue;
		Best = FMath::Abs(Lat);
		S = At;
		OutLat = Lat;
	}
	return S;
}

void AStormWorld::TrackBike(const FVector& Pos, const FVector& Vel, const FVector& Fwd)
{
	STORM_COST("TrackBike");
	RiderAt = Pos;
	RiderFwd = Fwd.GetSafeNormal2D();
	for (int32 k = 0; k < Streets.Num(); ++k)
	{
		FOn& X = Seen[k];
		X.S = ProjectOn(k, Pos, X.Lat);
		X.bIn = Inside(k, X.S, X.Lat, 0.f);
		FVector P, T, R;
		Sample(X.S, P, T, R);
		X.Speed = FVector::DotProduct(Vel, T);
		const float Way = FMath::Abs(X.Speed) > 150.f ? X.Speed : (float)FVector::DotProduct(RiderFwd, T) * 150.f;
		// Pointing across the road is no reason to change your mind.
		if (FMath::Abs(Way) > 40.f) X.Dir = FMath::Sign(Way);
	}
}

bool AStormWorld::HasRamp(float S, float Room) const
{
	for (const FPlace& X : Ramps) if (FMath::Abs(PlaceS(X) - S) < 985.f + Room) return true;
	return false;
}

bool AStormWorld::NearCrossing(float S, float Room) const
{
	return Gaps.ContainsByPredicate([=](const FGap& X) { return FMath::Abs(X.S - S) < X.Half + Room; });
}

float AStormWorld::DistrictWeather(float S, EWeather W) const
{
	// Snow blows in over the Sidings and rain comes off the harbour in the east.
	FVector P, T, R;
	Sample(S, P, T, R);
	const float Snow = FMath::SmoothStep(8500.f, 15500.f, (float)-P.Y);
	return W == EWeather::Snow ? Snow : W == EWeather::Rain ? FMath::SmoothStep(15000.f, 25000.f, (float)P.X) * (1.f - Snow) * FMath::SmoothStep(-4000.f, 5000.f, (float)P.Y) : 0.f;
}

TArray<FHop> AStormWorld::WayTo(float From, float To) const
{
	const int32 A = StreetAt(From), B = StreetAt(To), N = Gaps.Num() / 2;
	TArray<float> D; D.Init(1e9f, N);
	TArray<int32> Prev; Prev.Init(INDEX_NONE, N);
	for (const FGap& X : Gaps) if (X.Street == A) D[X.Cross] = FMath::Abs(X.S - From);
	for (int32 Pass = 0; Pass < N; ++Pass)
	{
		bool bBetter = false;
		for (const FGap& X : Gaps) for (const FGap& Y : Gaps)
			if (X.Street == Y.Street && X.Cross != Y.Cross && D[X.Cross] + FMath::Abs(X.S - Y.S) < D[Y.Cross] - 1.f) { D[Y.Cross] = D[X.Cross] + FMath::Abs(X.S - Y.S); Prev[Y.Cross] = X.Cross; bBetter = true; }
		if (!bBetter) break;
	}
	float Best = A == B ? FMath::Abs(To - From) : 1e9f;
	int32 End = INDEX_NONE;
	for (const FGap& X : Gaps) if (X.Street == B && D[X.Cross] + FMath::Abs(X.S - To) < Best - 1.f) { Best = D[X.Cross] + FMath::Abs(X.S - To); End = X.Cross; }
	TArray<int32> Line;
	for (int32 c = End; c != INDEX_NONE; c = Prev[c]) Line.Insert(c, 0);
	TArray<FHop> Out;
	int32 Street = A;
	float At = From;
	for (int32 i = 0; i < Line.Num(); ++i)
	{
		const FGap* Here = Gaps.FindByPredicate([&](const FGap& X) { return X.Cross == Line[i] && X.Street == Street; });
		if (!Here) break;
		// Which street leads on from here: the one that also meets the next crossing, or the last one.
		int32 On2 = Here->Other;
		if (i + 1 < Line.Num() ? Gaps.ContainsByPredicate([&](const FGap& X) { return X.Cross == Line[i + 1] && X.Street == Street; }) : B == Street) continue;
		Out.Add({ At, Here->S });
		Street = On2;
		At = Here->OtherS;
	}
	Out.Add({ At, To });
	return Out;
}

// ---------------------------------------------------------------- scenery

/** Doors and windows on the end of a corner house. Dir is the way it looks along the street. */
void AStormWorld::EndWall(float S, float Dir, float Side, float Lat, float Depth, float Height)
{
	const int32 Floors = FMath::Max(1, (int32)(Height / 330.f)), Cols = FMath::Max(1, (int32)(Depth / 260.f));
	for (int32 f = 0; f < Floors; ++f)
	{
		const float Z = 100.f + f * 330.f;
		if (f) Put(Trim, S + 12.f * Dir, (Lat + Depth * 0.5f) * Side, f * 330.f - 20.f, FVector(30.f, Depth, 22.f));
		if (Z + 170.f > Height) continue;
		for (int32 c = 0; c < Cols; ++c)
		{
			const float Lit = Rng.FRand();
			const bool bLit = Lit < Job().Mood.LitWindows, bDusk = !bLit && Lit < (IsAwake(S) ? 0.58f : 0.24f);
			const float Y = (Lat + (c + 0.5f) * Depth / Cols) * Side;
			if (f) Put(bLit ? WindowLit : bDusk ? WindowDusk : Window, S + 7.f * Dir, Y, Z - 4.f, FVector(214, 17, 159), 90.f * Dir);
			else Put(bLit ? ShopLit : bDusk ? ShopDusk : Shop, S + 6.f * Dir, Y, 6.f, FVector(170, 22, 262), 90.f * Dir);
		}
	}
}

void AStormWorld::BuildRow(const FRoadStretch& Z, float Side, bool bOuter)
{
	const bool bAlley = Z.Zone == EZone::Alley;
	const int32 Me = StreetAt(Z.From);
	// The street front, less the side streets and the corner houses that belong to them.
	TArray<FVector2f> Free = { FVector2f(Z.From, Z.To) };
	for (const FGap& X : Gaps)
	{
		if (X.Street != Me || !X.bSide[Side > 0.f]) continue;
		const EZone Other = ZoneAt(X.OtherS);
		const float Room = X.Half + 40.f + (X.Other < Me ? Other == EZone::Yard || Other == EZone::Quay ? YardDeep : RowDeep : 0.f);
		TArray<FVector2f> Next;
		for (const FVector2f& F : Free)
		{
			if (X.S + Room <= F.X || X.S - Room >= F.Y) { Next.Add(F); continue; }
			if (X.S - Room > F.X + 50.f) Next.Add(FVector2f(F.X, X.S - Room));
			if (X.S + Room < F.Y - 50.f) Next.Add(FVector2f(X.S + Room, F.Y));
		}
		Free = Next;
	}
	for (const FVector2f& F : Free)
	{
		const float Long = F.Y - F.X;
		const int32 N = FMath::Max(1, FMath::RoundToInt(Long / (bAlley ? 680.f : 850.f)));
		TArray<float> Cut;
		for (int32 i = 0; i <= N; ++i) Cut.Add(F.X + Long * i / N + (i && i < N ? Rng.FRandRange(-110.f, 110.f) : 0.f));
		for (int32 i = 0; i < N; ++i)
		{
			const float W = Cut[i + 1] - Cut[i], Mid = (Cut[i] + Cut[i + 1]) * 0.5f, L = HalfWidth(Mid) + Shoulder(Mid) + 40.f;
			const bool bFirst = i == 0 && NeedsGap(Cut[i] - 60.f, Side, 0.f), bLast = i == N - 1 && NeedsGap(Cut[i + 1] + 60.f, Side, 0.f);
			if (bOuter && !bFirst && !bLast && Rng.FRand() < 0.28f) { Put(Trim, Mid, L * Side, -300.f, FVector(W, 40.f, 395.f)); continue; }
			// Corner houses fill their plot, so nothing shows behind them.
			const float Deep = bFirst || bLast ? RowDeep : Rng.FRandRange(800.f, RowDeep), High = bAlley ? Rng.FRandRange(1250.f, 2200.f) : Rng.FRandRange(750.f, bOuter ? 1500.f : 2400.f);
			Building(Mid, Side, L, W - (bFirst || bLast ? 0.f : 16.f), High, bOuter ? -4200.f : -20.f, Deep);
			if (bFirst) EndWall(Cut[i], -1.f, Side, L, Deep, High);
			if (bLast) EndWall(Cut[i + 1], 1.f, Side, L, Deep, High);
			if (bAlley) continue;
			if (Rng.FRand() < 0.6f && W > 560.f)
			{
				const float X = Mid + Rng.FRandRange(-100.f, 100.f), Y = (L - 150.f) * Side, Turn = Side > 0.f ? 0.f : 180.f;
				if (!NearPlace(X, 330.f))
				{
					Stalls.Add(FVector2f(X, Y));
					Put(Stall, X, Y, 0.f, FVector(260, 90, 104), Turn);
					Put((EGroup)(Awning0 + Rng.RandRange(0, 2)), X, Y - 30.f * Side, 222.f, FVector(330, 240, 44), Turn, 0.f, -8.f);
					for (float O : { -150.f, 150.f }) Put(Metal, X + O, Y - 130.f * Side, 0.f, FVector(7, 7, 235));
				}
			}
			if (Rng.FRand() < 0.5f) Put(Sign, Mid + W * 0.3f, (L - 130.f) * Side, Rng.FRandRange(420.f, 640.f), FVector(16, 217, 99));
		}
	}
}

/** Is a job, a parcel or a can close to here on this street? */
bool AStormWorld::NearPlace(float S, float Room) const
{
	auto Hit = [&](const FPlace& X) { return FMath::Abs(PlaceS(X) - S) < Room; };
	for (const FErrand& E : Errands()) { if (Hit(E.From)) return true; for (const FPlace& X : E.To) if (Hit(X)) return true; }
	for (const FPlace& X : Stashed) if (Hit(X)) return true;
	for (const FPlace& X : Cans) if (Hit(X)) return true;
	return NearStormPlace(S, Room);
}

void AStormWorld::BuildDistrict()
{
	// ---- the ground: the lower city far below, and the block the district stands on
	auto Box = [this](EGroup G, FVector Low, FVector High) { Pending[G].Add(FTransform(FQuat::Identity, (Low + High) * 0.5f, (High - Low) / 100.f)); };
	Box(Ground, FVector(-300000, -300000, -4400), FVector(300000, 300000, -4300));
	Box(Ground, FVector(-61500, -20700, -4290), FVector(71600, 19700, -12));
	// Nothing ever falls through, whatever happens at a corner.
	Box(Guard, FVector(-64000, -23000, -400), FVector(74000, 22000, -40));

	// ---- smooth invisible edges, open where another street comes in
	for (int32 k = 0; k < Streets.Num(); ++k)
	{
		const FStreet& X = Streets[k];
		for (float S = X.From + 95.f; S < X.To; S += 190.f) for (float Side : { -1.f, 1.f })
		{
			const float L = (HalfWidth(S) + Shoulder(S) + 10.f) * Side;
			FVector P, T, R;
			Sample(S, P, T, R);
			bool bOpen = false;
			for (int32 j = 0; j < Streets.Num() && !bOpen; ++j) if (float Lat; j != k) { const float At = ProjectOn(j, P + R * L, Lat); bOpen = Inside(j, At, Lat, -40.f); }
			if (!bOpen) Put(Guard, S, L, -50.f, FVector(204, 40, 500));
		}
		for (float S : { X.From + 10.f, X.To - 10.f })
		{
			if ((S < X.From + 20.f ? Plans()[k].Past : Plans()[k].PastTo) <= 0.f) continue;
			const float W = 2.f * (HalfWidth(S) + Shoulder(S)) + 80.f;
			Put(Guard, S, 0.f, -50.f, FVector(40, W, 500));
			Put(Trim, S, 0.f, -300.f, FVector(50, W, 395));
		}
	}

	// ---- fronts, and what hangs between them
	for (const FRoadStretch& Z : Stretches)
	{
		const int32 k = StreetAt(Z.From);
		if (Z.Zone == EZone::Hall) BuildHall(Z);
		if (Z.Zone == EZone::Yard) BuildYard(Z);
		if (Z.Zone == EZone::Quay) BuildQuay(Z);
		const bool bAlley = Z.Zone == EZone::Alley;
		if (!bAlley && Z.Zone != EZone::Market && Z.Zone != EZone::Steps) continue;
		for (float Side : { -1.f, 1.f }) BuildRow(Z, Side, (Plans()[k].Out & (Side > 0.f ? RightOut : LeftOut)) != 0);
		for (float S = Z.From + 400.f; S < Z.To - 300.f; S += Rng.FRandRange(bAlley ? 620.f : 900.f, bAlley ? 1000.f : 1500.f))
		{
			if (NearCrossing(S, 450.f)) continue;
			const float L = HalfWidth(S) + Shoulder(S);
			if (!bAlley)
			{
				for (int32 c = 0; c < 3; ++c) Put(Cable, S + c * 60.f, 0.f, 700.f + c * 55.f, FVector(4, 2.f * L + 200, 4), Rng.FRandRange(-9, 9));
				if (HalfWidth(S) < 800.f && Rng.FRand() < 0.5f) Put((EGroup)(Canopy0 + Rng.RandRange(0, 2)), S, Rng.FRandRange(-250, 250), 640.f, FVector(420, L * 1.1f, 75), 0.f, 0.f, Rng.FRandRange(-5, 5));
				continue;
			}
			const float H = Rng.FRandRange(520.f, 760.f), What = Rng.FRand();
			if (What < 0.16f) { Put(Arch, S, 0.f, 0.f, FVector(170.f, 2.f * L + 60.f, 860.f)); continue; }
			Put(Cable, S, 0.f, H, FVector(4, 2.f * L, 4));
			if (What < 0.6f) for (float Y = -L + 160.f; Y < L; Y += 250.f) { Put(Glow, S, Y, H - 46.f, FVector(22, 22, 32)); Put(Metal, S, Y, H - 14.f, FVector(26, 26, 8)); }
			else for (float Y = -L + 120.f; Y < L - 60.f; Y += Rng.FRandRange(110.f, 190.f)) Put((EGroup)(Cloth0 + Rng.RandRange(0, 2)), S, Y, H - 100.f, FVector(3.f, Rng.FRandRange(60.f, 100.f), 98.f));
		}
	}

	// The avenue: lamps down both kerbs and two pairs of tram rails.
	{
		const FStreet& X = Streets[Grand];
		int32 k = 0;
		for (float S = X.From + 900.f; S < X.To - 1500.f; S += 1800.f, ++k) for (float Side : { -1.f, 1.f })
		{
			if (NearCrossing(S, 250.f)) continue;
			Put(LampPost, S, (HalfWidth(S) + 30.f) * Side, 0.f, FVector(68, 191, 627), Side > 0.f ? 180.f : 0.f);
			if ((k % 2 == 0) == (Side > 0.f)) AddLight(S, (HalfWidth(S) - 120.f) * Side, 560.f, FLinearColor(1.f, .74f, .46f), 5.f, 1700.f);
		}
		for (float S = X.From + 1400.f; S < X.To - 1500.f; S += 390.f) for (float Y : { -330.f, -186.f, 186.f, 330.f }) Put(Metal, S, Y, -9.f, FVector(396, 9, 11));
	}

	// A lamp at every corner, so junctions can be seen from a way off.
	for (const FGap& X : Gaps)
	{
		if (X.Street > X.Other) continue;
		const float S = X.S + X.Half * (X.S + X.Half + 200.f < Streets[X.Street].To ? 1.f : -1.f), Side = X.bSide[1] ? 1.f : -1.f, L = HalfWidth(S) + 20.f;
		Put(LampPost, S, L * Side, 0.f, FVector(68, 191, 627), Side > 0.f ? 180.f : 0.f);
		AddLight(S, (L - 130.f) * Side, 560.f, FLinearColor(1.f, .70f, .40f), 6.f, 1700.f);
	}
	for (const FPlace& X : { FPlace{ Lantern, 100 }, FPlace{ Lantern, 300 }, FPlace{ Glass, 100 }, FPlace{ Glass, 300 }, FPlace{ Copper, 315 }, FPlace{ Steps, 295 }, FPlace{ Bakers, 100 }, FPlace{ Needle, 95 }, FPlace{ Smith, 120 }, FPlace{ Soot, 100 }, FPlace{ Rope, 95 }, FPlace{ Candle, 105 },
		FPlace{ Weaver, 185 }, FPlace{ Pin, 75 }, FPlace{ Cinder, 125 }, FPlace{ Thimble, 75 }, FPlace{ Thimble, 210 }, FPlace{ Hob, 225 }, FPlace{ Cut, 75 }, FPlace{ Wax, 75 }, FPlace{ Tinker, 60 }, FPlace{ Tinker, 220 }, FPlace{ Brick, 125 },
		FPlace{ Parade, 75 }, FPlace{ Parade, 230 }, FPlace{ Gate, 112 }, FPlace{ Gate, 225 }, FPlace{ Herring, 210 }, FPlace{ Chapel, 210 } }) AddLight(PlaceS(X), 0.f, 520.f, FLinearColor(1.f, .60f, .28f), 5.f, 1700.f);

	// ---- the insides of the blocks, and the city beyond
	for (float X = -58000.f; X <= 68000.f; X += 2300.f) for (float Y = -18000.f; Y <= 17000.f; Y += 2300.f)
	{
		const FVector At(X + Rng.FRandRange(-250.f, 250.f), Y + Rng.FRandRange(-250.f, 250.f), 0.f);
		const FVector Size(Rng.FRandRange(1300.f, 2000.f), Rng.FRandRange(1300.f, 2000.f), Rng.FRandRange(700.f, 2500.f));
		bool bClear = true;
		for (int32 k = 0; k < Streets.Num() && bClear; ++k)
		{
			float Lat;
			const float S = ProjectOn(k, At, Lat);
			if (S > Streets[k].From - 1000.f && S < Streets[k].To + 1000.f) bClear = FMath::Abs(Lat) > HalfWidth(S) + Shoulder(S) + YardDeep + 1050.f;
		}
		if (!bClear) continue;
		Box((EGroup)(Far0 + Rng.RandRange(0, 1)), At - FVector(Size.X, Size.Y, 40.f) * 0.5f, At + FVector(Size.X * 0.5f, Size.Y * 0.5f, Size.Z));
		if (Rng.FRand() < 0.5f) Box(Trim, At + FVector(-300, -300, Size.Z), At + FVector(300, 300, Size.Z + 320.f));
	}
	for (int32 i = 0; i < 760; ++i)
	{
		const FVector At(Rng.FRandRange(-98000.f, 108000.f), Rng.FRandRange(-50000.f, 45000.f), -4200.f);
		const FVector Size(Rng.FRandRange(900, 2400), Rng.FRandRange(900, 2400), Rng.FRandRange(1500, 5200));
		if ((At.X > -66500.f && At.X < 76500.f && At.Y > -25500.f) || At.Y > 17000.f) continue;
		Box((EGroup)(Far0 + Rng.RandRange(0, 1)), At - FVector(Size.X, Size.Y, 0.f) * 0.5f, At + FVector(Size.X * 0.5f, Size.Y * 0.5f, Size.Z));
	}
	// The harbour carries on past both ends of the quay.
	Box(Water, FVector(-150000, 19900, -640), FVector(150000, 90000, -590));
	for (int32 i = 0; i < 6; ++i)
	{
		const FVector At(-46000.f + i * 18000.f, -31000.f - (i % 3) * 5000.f, -4200.f);
		Box(Metal, At - FVector(75, 75, 0), At + FVector(75, 75, 9500));
		Pending[Metal].Add(FTransform(FRotator(0.f, i * 23.f, 0.f), At + FVector(0, 0, 9450), FVector(1.1f, 52.f, 1.3f)));
	}

	// ---- in the road
	for (const FPlace& X : Ramps)
	{
		const float S = PlaceS(X), Len = 1000.f, Deg = 9.f, Up = FMath::Sin(FMath::DegreesToRadians(Deg)) * Len * 0.5f - 45.f;
		Put(Ramp, S - 492.f, X.Lat, Up, FVector(Len, 420.f, 40), 0.f, Deg);
		Put(Ramp, S + 492.f, X.Lat, Up, FVector(Len, 420.f, 40), 0.f, -Deg);
	}
	for (const FRoadStretch& Z : Stretches)
	{
		const float Gap = Z.Zone == EZone::Alley ? 5200.f : 3500.f;
		for (float S = Z.From + 1500.f; S < Z.To - 1000.f; S += Rng.FRandRange(Gap * 0.7f, Gap * 1.3f))
		{
			if (HalfWidth(S) < 360.f || NearCrossing(S, 1200.f) || HasRamp(S, 2200.f) || NearPlace(S, 700.f) || FMath::Abs(S - PlaceS({ Copper, 48.f })) < 1800.f) continue;
			const float H = FMath::Max(LaneLat(S) - 217.f, 60.f), Lat = Rng.FRandRange(-H, H);
			if (Rng.FRand() < 0.5f)
			{
				Block(Barrel, S, Lat, FVector(70, 70, 100), 45.f, false);
				if (Rng.FRand() < 0.6f) Block(Barrel, S + 80.f, Lat + 50.f, FVector(70, 70, 100), 45.f, false);
			}
			else
			{
				Block(Crate, S, Lat, FVector(130, 130, 110), 85.f, false, Rng.FRandRange(0, 45));
				Put(Crate, S, Lat, 110.f, FVector(80, 80, 70), 20.f);
				Loosen(Crate, FVector(40, 40, 35), 20.f, true, false);
			}
		}
	}
	for (int32 i = 0; i < 170; ++i)
	{
		Specks.Add(FVector(Rng.FRandRange(-3000, 3000), Rng.FRandRange(-3000, 3000), Rng.FRandRange(-300, 900)));
		Pending[Dust].Add(FTransform(FQuat::Identity, FVector(0, 0, -100000.f), FVector(0.001f)));
	}
	BuildPieces(); // none stand here, but it makes ready the sparks and dust
	BuildLaps();
	BuildRacers();
	BuildStormPlaces();
	MakeBeam(FTransform(LanternAt[0]), LanternAt[0]);
	BuildFinds();
}

// ---------------------------------------------------------------- traffic: round the old ring and the new town's, both ways

void AStormWorld::BuildLaps()
{
	const TPair<int32, float> Legs[LapCount][4] = { { { Sidings, 1.f }, { Mill, 1.f }, { Quay, -1.f }, { Steps, -1.f } }, { { Sidings, -1.f }, { Steps, 1.f }, { Quay, 1.f }, { Mill, -1.f } },
		{ { Brick, 1.f }, { Parade, 1.f }, { Grand, -1.f }, { Tinker, -1.f } }, { { Brick, -1.f }, { Tinker, 1.f }, { Grand, 1.f }, { Parade, -1.f } } };
	for (int32 l = 0; l < LapCount; ++l)
	{
		FLap& Lap = Laps[l];
		Lap = FLap();
		for (int32 i = 0; i < 4; ++i)
		{
			const int32 Me = Legs[l][i].Key, Before = Legs[l][(i + 3) % 4].Key, After = Legs[l][(i + 1) % 4].Key;
			const float Dir = Legs[l][i].Value;
			auto Meet = [&](int32 Other) { const FGap* X = Gaps.FindByPredicate([&](const FGap& G) { return G.Street == Me && G.Other == Other; }); return X ? X->S : 0.f; };
			FLap::FLeg& Leg = Lap.Legs[i];
			Leg = { Dir, Meet(Before) + Dir * TurnRoom, Meet(After) - Dir * TurnRoom, Lap.Long };
			Lap.Long += FMath::Abs(Leg.Out - Leg.In) + TurnLong;
		}
		for (float U = Rng.FRandRange(0.f, 9000.f); U < Lap.Long - 9000.f; U += Rng.FRandRange(0.8f, 1.2f) * Job().TruckGap)
		{
			AddTruck(0.f, l % 2 ? -1.f : 1.f, 0.f, 0.f);
			Trucks.Last().Lap = l;
			Trucks.Last().U = U;
		}
	}
}

/** Where a truck this far round is, which way it faces, and its place on the street it is on or turning into. */
void AStormWorld::OnLap(const FLap& Lap, float U, FVector& P, FVector& Fwd, float& S, float& Dir, bool& bTurning) const
{
	int32 i = 3;
	while (i > 0 && U < Lap.Legs[i].Start) --i;
	const FLap::FLeg& A = Lap.Legs[i];
	const float Along = U - A.Start, Long = FMath::Abs(A.Out - A.In);
	FVector P0, T0, R0;
	bTurning = Along > Long;
	S = bTurning ? A.Out : A.In + A.Dir * Along;
	Dir = A.Dir;
	Sample(S, P0, T0, R0);
	P0 += R0 * Dir * LaneLat(S);
	P = P0;
	Fwd = T0 * Dir;
	if (!bTurning) return;
	const FLap::FLeg& B = Lap.Legs[(i + 1) % 4];
	FVector P1, T1, R1;
	Sample(B.In, P1, T1, R1);
	P1 += R1 * B.Dir * LaneLat(B.In);
	// Out of one lane and into the other along a curve through the point where they cross.
	const FVector Mid = P0 + Fwd * FVector::DotProduct(P1 - P0, Fwd);
	const float t = FMath::Clamp((Along - Long) / TurnLong, 0.f, 1.f), n = 1.f - t;
	P = P0 * n * n + Mid * 2.f * n * t + P1 * t * t;
	Fwd = ((Mid - P0) * n + (P1 - Mid) * t).GetSafeNormal();
	Dir = B.Dir;
	float Lat;
	S = ProjectOn(StreetAt(B.In), P, Lat);
}

void AStormWorld::UpdateLaps(float Dt)
{
	STORM_COST("UpdateLaps");
	TArray<FTransform> X[4], W[2];
	for (int32 i = 0; i < Trucks.Num(); ++i)
	{
		FTruck& T = Trucks[i];
		const FLap& Lap = Laps[T.Lap];
		float Want = T.Cruise;
		T.bHonk = false;
		T.HornWait -= Dt;
		for (const FTruck& O : Trucks)
		{
			if (&O == &T || O.Lap != T.Lap) continue;
			const float Gap = FMath::Fmod(O.U - T.U + Lap.Long, Lap.Long);
			if (Gap < 1800.f) Want = FMath::Min(Want, FMath::Max(0.f, O.Speed + (Gap - 1000.f) * 0.8f));
		}
		FVector P, Fwd;
		float Dir;
		bool bTurning;
		OnLap(Lap, T.U, P, Fwd, T.S, Dir, bTurning);
		// Slow for the corners.
		for (const FLap::FLeg& L : Lap.Legs)
		{
			const float To = FMath::Fmod(L.Start + FMath::Abs(L.Out - L.In) - T.U + Lap.Long, Lap.Long);
			Want = FMath::Min(Want, bTurning ? 430.f : FMath::Sqrt(FMath::Square(430.f) + 2.f * 260.f * To));
		}
		// And for the rider, wherever he comes from.
		const FVector Off = RiderAt - P;
		const float Ahead = FVector::DotProduct(Off, Fwd), Aside = FMath::Abs(FVector::CrossProduct(Fwd, Off).Z);
		if (Ahead > 0.f && Ahead < 1500.f && Aside < 225.f && Seen[StreetAt(T.S)].bIn)
		{
			const float Along = FMath::Max(Seen[StreetAt(T.S)].Speed * Dir, 0.f), Closing = T.Speed - Seen[StreetAt(T.S)].Speed * Dir;
			Want = FMath::Min(Want, FMath::Max(0.f, Along + (Ahead - 700.f)));
			if (Closing > 250.f && Ahead < 700.f + Closing * 1.1f && T.HornWait <= 0.f) { T.bHonk = true; T.HornWait = 3.5f; }
		}
		T.Speed = FMath::FInterpConstantTo(T.Speed, Want, Dt, Want < T.Speed ? 900.f : 220.f);
		T.U = FMath::Fmod(T.U + T.Speed * Dt, Lap.Long);
		T.Spin = FMath::Fmod(T.Spin - FMath::RadiansToDegrees(T.Speed * Dt / (T.bCar ? 32.f : 46.f)), 360.f);

		OnLap(Lap, T.U, P, Fwd, T.S, Dir, bTurning);
		T.Dir = Dir;
		// Pulls over for the horn if the rider is close behind.
		const bool bGive = HornTime > 0.f && Ahead < 0.f && Ahead > -4500.f && Aside < 700.f && !bTurning && RiderAt.Z > -500.f;
		T.Yield = FMath::FInterpTo(T.Yield, bGive ? 1.f : 0.f, Dt, HornTime > 0.f ? 2.5f : 0.8f);
		T.Pos = P + FVector::CrossProduct(FVector::UpVector, Fwd) * 75.f * T.Yield;
		ProjectOn(StreetAt(T.S), T.Pos, T.Lat);
		PlaceTruck(i, Fwd, X, W, Dt <= 0.f);
	}
	FinishTrucks(X, W, Dt <= 0.f);
}

// ---------------------------------------------------------------- people

void AStormWorld::BuildFreeCrowd()
{
	auto Add = [this](float S, float Lat, float Speed, float Stand, EHabit Habit)
	{
		FWalker W{ S, Lat, S, Lat, Speed, Stand, Habit };
		W.Gait = Rng.FRand();
		W.Clock = Rng.FRandRange(0.f, 60.f);
		W.Facing = Speed ? (Speed > 0.f ? 0.f : 180.f) : Stand;
		W.Street = StreetAt(S);
		FVector P, T, R;
		Sample(S, P, T, R);
		W.At = P + R * Lat;
		Walkers.Add(W);
	};
	// Whoever has a job to give stands at the kerb, facing the road.
	for (const FErrand& E : Errands()) Add(PlaceS(E.From), E.From.Lat, 0.f, E.From.Lat > 0.f ? -90.f : 90.f, EHabit::Talk);
	for (const FVector2f& T : Stalls)
	{
		const float Side = FMath::Sign(T.Y);
		Add(T.X + Rng.FRandRange(-60.f, 60.f), T.Y + 80.f * Side, 0.f, -90.f * Side, Rng.FRand() < 0.6f ? EHabit::Talk : EHabit::Fold);
		for (int32 k = Rng.RandRange(0, 2); k > 0; --k) Add(T.X + (k == 1 ? -55.f : 50.f) + Rng.FRandRange(-20.f, 20.f), T.Y - 82.f * Side, 0.f, 90.f * Side + Rng.FRandRange(-20.f, 20.f), (EHabit)Rng.RandRange(1, 2));
	}
	for (const FRoadStretch& Z : Stretches)
	{
		const float PerMetre = Z.Zone == EZone::Market ? .85f : Z.Zone == EZone::Steps ? .45f : Z.Zone == EZone::Alley ? .38f : Z.Zone == EZone::Hall ? 0.f : .13f;
		for (int32 Left = FMath::RoundToInt((Z.To - Z.From) / 100.f * PerMetre * (IsAwake((Z.From + Z.To) * 0.5f) ? 1.f : 0.3f)), Tries = Left * 3; Left > 0 && Tries > 0; --Tries)
		{
			const float S = Rng.FRandRange(Z.From + 200.f, Z.To - 200.f), Side = Rng.FRand() < 0.5f ? -1.f : 1.f, H = HalfWidth(S), Dice = Rng.FRand();
			const float Kerb = H + 25.f, Inner = H + FMath::Max(Shoulder(S) - 190.f, 60.f);
			const bool bWalk = Dice < 0.68f;
			// Strollers cover eleven metres either way, and must not end up in the middle of a junction.
			if (NearCrossing(S, bWalk ? 1150.f : 80.f) || (!bWalk && NearPlace(S, 260.f))) continue;
			if (bWalk)
			{
				const bool bRoad = Dice < (Z.Zone == EZone::Market ? 0.10f : 0.05f);
				Add(S, Side * (bRoad ? Rng.FRandRange(H * 0.4f, H) : FMath::Lerp(Kerb, NoEdge, Rng.FRand())), Rng.FRandRange(75.f, 150.f) * (Rng.FRand() < 0.5f ? -1.f : 1.f), 0.f, EHabit::Walk);
				--Left;
				continue;
			}
			const int32 N = Rng.RandRange(2, 4);
			const float Turn = Rng.FRandRange(0.f, 360.f), Lat = FMath::Lerp(Kerb + 40.f, Inner - 20.f, Rng.FRand()) * Side;
			for (int32 k = 0; k < N; ++k)
			{
				const float A = Turn + 360.f * k / N + Rng.FRandRange(-14.f, 14.f), Rad = FMath::DegreesToRadians(A), Reach = N == 2 ? 46.f : 62.f;
				Add(S + FMath::Cos(Rad) * Reach, Lat + FMath::Sin(Rad) * Reach, 0.f, A + 180.f, k == 0 ? EHabit::Talk : (EHabit)Rng.RandRange(1, 3));
			}
			Left -= N;
		}
	}
	const FTransform Nowhere(FQuat::Identity, FVector(0, 0, -100000.f), FVector(0.001f));
	for (int32 G = Person0; G <= PersonEli; ++G) Pending[G].Init(Nowhere, G >= PersonNell ? 1 : Pool() / 6);
	for (int32 k = 0; k < 6; ++k)
	{
		Bodies[k].Reset();
		for (int32 i = Pool() / 6 - 1; i >= 0; --i) Bodies[k].Add(i * 6 + k);
	}
}

/** Gives a body to anybody near enough to be seen and takes it back when they are not. Returns the distance, or a negative number. */
float AStormWorld::Dressed(FWalker& W, int32 i, float Far)
{
	const FVector Off = W.At - RiderAt;
	const float D = Off.Size2D();
	const bool bSeen = D < Far && (D < 2600.f || FVector::DotProduct(Off, RiderFwd) > -0.1f * D);
	if (bSeen && W.Slot == INDEX_NONE && Bodies[i % 6].Num()) W.Slot = Bodies[i % 6].Pop();
	if (!bSeen && W.Slot != INDEX_NONE) { Bodies[i % 6].Add(W.Slot); W.Slot = INDEX_NONE; }
	return bSeen && W.Slot != INDEX_NONE ? D : -1.f;
}

// ---------------------------------------------------------------- things to find

int32 AStormWorld::Thing(const TCHAR* Model, FVector At, FVector Size, FRotator Turn, UMaterialInterface* M, float Cull)
{
	const bool bModel = FCString::Strncmp(Model, TEXT("SM_"), 3) == 0;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->ComponentTags.Add(DistrictTag);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(RootComponent);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, bModel ? *FString::Printf(TEXT("/Game/StormRun/Meshes/%s.%s"), Model, Model) : Model);
	C->SetStaticMesh(Mesh);
	if (M) C->SetMaterial(0, M);
	else for (int32 i = 0; i < Mesh->GetStaticMaterials().Num(); ++i) C->SetMaterial(i, PartMaterial(this, Mesh->GetStaticMaterials()[i].MaterialSlotName));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(bModel);
	C->bAffectDistanceFieldLighting = false;
	C->SetCullDistance(Cull);
	C->SetWorldLocationAndRotation(At, Turn);
	C->SetWorldScale3D(Size / 100.f);
	C->RegisterComponent();
	return PickupParts.Add(C);
}

void AStormWorld::BuildFinds()
{
	const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	UMaterialInterface* Violet = Tint(FLinearColor(.62f, .25f, 1.f), .5f, 6.f);
	UMaterialInterface* Gold = Tint(FLinearColor(1.f, .60f, .12f), .5f, 7.f);
	UMaterialInterface* Green = Tint(FLinearColor(.10f, 1.f, .32f), .5f, 7.f);
	UMaterialInterface* Orange = Tint(FLinearColor(1.f, .36f, .05f), .5f, 6.f);
	UMaterialInterface* Blue = Tint(FLinearColor(.25f, .75f, 1.f), .5f, 6.f);
	const FRotator Point(45.f, 0.f, 45.f);
	Finds.Reset();
	auto Add = [this](FFind::EKind Kind, FVector At, int32 First) { Finds.Add({ Kind, At, First, PickupParts.Num() - First }); };
	for (const FPlace& X : Stashed)
	{
		const FVector At = PlaceAt(X);
		const int32 First = Thing(TEXT("SM_Crate"), At, FVector(52, 52, 44), FRotator::ZeroRotator, nullptr, 9000.f);
		Thing(Cube, At + FVector(0, 0, 60.f), FVector(16, 16, 16), Point, Violet, 9000.f);
		Add(FFind::Stash, At, First);
	}
	for (int32 i = 0; i < UE_ARRAY_COUNT(Cans); ++i)
	{
		const FVector At = PlaceAt(Cans[i]) + FVector(0, 0, 85.f);
		const bool bBoost = i % 3 != 2;
		const int32 First = Thing(bBoost ? TEXT("SM_Barrel") : TEXT("SM_Crate"), At, bBoost ? FVector(48, 48, 70) : FVector(62, 62, 52), FRotator::ZeroRotator, nullptr, 12000.f);
		Thing(Cube, At - FVector(0, 0, 82.f), FVector(110, 110, 3), FRotator(0, 45, 0), bBoost ? Orange : Blue, 12000.f);
		Add(bBoost ? FFind::Can : FFind::Tools, At, First);
	}
	for (const FErrand& E : Errands())
	{
		const FVector At = PlaceAt(E.From);
		const int32 First = Thing(Cube, At + FVector(0, 0, 265.f), FVector(34, 34, 34), Point, Gold, 26000.f);
		Thing(Cube, At + FVector(0, 0, 330.f), FVector(6, 6, 60), FRotator::ZeroRotator, Gold, 26000.f);
		Add(FFind::Giver, At + FVector(0, 0, 265.f), First);
	}
	// Roofs to hide under, marked only while there is a storm about.
	for (int32 i = 0; i < CoverCount(); ++i)
	{
		const FVector At = PlaceAt(CoverPlace(i));
		// An outline on the ground.
		const FRotator Turn(0.f, Route[Streets[CoverPlace(i).Street].First].T.Rotation().Yaw, 0.f);
		const int32 First = PickupParts.Num();
		for (float A : { -1.f, 1.f })
		{
			Thing(Cube, At + FVector(0, 0, 4.f) + Turn.RotateVector(FVector(0.f, A * 172.f, 0.f)), FVector(560, 12, 4), Turn, Blue, 0.f);
			Thing(Cube, At + FVector(0, 0, 4.f) + Turn.RotateVector(FVector(A * 274.f, 0.f, 0.f)), FVector(12, 340, 4), Turn, Blue, 0.f);
		}
		Thing(Cube, At + FVector(0, 0, 2100.f), FVector(26, 26, 3400), FRotator::ZeroRotator, Blue, 0.f);
		Add(FFind::Cover, At, First);
		ShowFind(Finds.Last(), false);
	}
	// The mark for where to go next. Its column stands above the roofs.
	const int32 First = Thing(Cube, FVector::ZeroVector, FVector(300, 300, 4), FRotator::ZeroRotator, Green, 0.f);
	Thing(Cube, FVector(0, 0, 2400.f), FVector(26, 26, 4000), FRotator::ZeroRotator, Green, 0.f);
	Add(FFind::Goal, FVector::ZeroVector, First);
	ShowFind(Finds.Last(), false);
}

void AStormWorld::ShowFind(FFind& X, bool bShow)
{
	X.bShown = bShow;
	for (int32 i = X.First; i < X.First + X.Parts; ++i) PickupParts[i]->SetVisibility(bShow);
}

void AStormWorld::MoveGoal(const FVector* At)
{
	FFind& X = Finds.Last();
	ShowFind(X, At != nullptr);
	if (!At) return;
	X.At = *At;
	PickupParts[X.First]->SetWorldLocation(*At + FVector(0, 0, 4.f));
	PickupParts[X.First + 1]->SetWorldLocation(*At + FVector(0, 0, 2400.f));
}

void AStormWorld::UpdateFinds(float Dt)
{
	STORM_COST("UpdateFinds");
	for (FFind& X : Finds)
	{
		if (X.Back > 0.f && (X.Back -= Dt) <= 0.f) ShowFind(X, true);
		if (!X.bShown || X.Kind == FFind::Goal || X.Kind == FFind::Cover || FVector::DistSquared2D(X.At, RiderAt) > FMath::Square(12000.f)) continue;
		PickupParts[X.First]->SetWorldLocationAndRotation(X.At + FVector(0, 0, 9.f * FMath::Sin(PickupClock * 2.4f + X.First)), FRotator(X.Kind == FFind::Giver ? 45.f : 0.f, PickupClock * 80.f, X.Kind == FFind::Giver ? 45.f : 0.f));
	}
}
