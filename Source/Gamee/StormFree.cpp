// Free ride: roaming the district, small jobs, hidden parcels, and its part of the ride display.
#include "StormGame.h"
#include "StormPhone.h"
#include "RenderUtils.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "StormAudio.h"
#include "CanvasItem.h"
#include "Components/PrimitiveComponent.h"
#include "GlobalRenderResources.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "HAL/PlatformMisc.h"

namespace
{
	constexpr int32 PerParcel = 60, AllParcels = 1500, ScorePerCoin = 60;
	/** How close to a person to talk to them, and to a mark for it to count. */
	constexpr float TalkReach = 700.f, MarkReach = 430.f;
}

float AStormGameMode::HopsLong(const TArray<FHop>& Hops)
{
	float Long = 0.f;
	for (const FHop& H : Hops) Long += FMath::Abs(H.To - H.From);
	return Long;
}

int32 AStormGameMode::ParcelCount() const
{
	return World->Finds.FilterByPredicate([](const FFind& X) { return X.Kind == FFind::Stash; }).Num();
}

void AStormGameMode::StartFree()
{
	State = ERunState::Riding;
	Errand = NearErrand = INDEX_NONE;
	Mark = Banked = JobsNow = ParcelsNow = 0;
	CoinsAge = NoteAge = 99.f;
	SaveWait = 0.f;
	bUnsaved = false;
	bBigMap = false;
	Lead.Reset();
	World->MoveGoal(nullptr);
	ResetSquall();
	StopRace();
	{ float H = Save->Hour; FParse::Value(FCommandLine::Get(), TEXT("StormHour="), H); World->SetHour(H); }
	World->TrackBike(Bike->GetActorLocation(), FVector::ZeroVector, Bike->GetActorForwardVector());
	// Parcels found on other days stay found.
	int32 i = 0;
	for (FFind& X : World->Finds) if (X.Kind == FFind::Stash) World->ShowFind(X, !(Save->Found & (1 << i++)));
}

void AStormGameMode::Earn(int32 Coins)
{
	if (Coins <= 0) return;
	Save->Coins += Coins;
	Earned = CoinsAge < 2.f ? Earned + Coins : Coins;
	CoinsAge = 0.f;
	bUnsaved = true;
}

/** Turns stunt points into coins and puts everything on disk. */
void AStormGameMode::LeaveFree()
{
	if (!World || !World->IsFree()) return;
	Earn((Score - Banked) / ScorePerCoin);
	Banked = Score;
	if (bUnsaved) Save->Store(SaveSlot);
	bUnsaved = false;
}

void AStormGameMode::Note(const FString& Head, const FString& Line, bool bBad)
{
	NoteHead = Head;
	NoteLine = Line;
	bNoteBad = bBad;
	NoteAge = 0.f;
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM note: %s | %s"), *Head, *Line);
}

void AStormGameMode::StartErrand(int32 i)
{
	const FErrand& E = World->Errands()[i];
	Errand = i;
	Mark = 0;
	ErrandScore = Score;
	Glass = 100.f;
	ErrandTime = 0.f;
	// Time to allow, from the length of the way and how fast this bike is.
	const float Pace = 1500.f / Bike->Spec().TargetScale;
	float Long = 0.f, At = S;
	for (const FPlace& X : E.To) { const float To = World->PlaceS(X); Long += HopsLong(World->WayTo(At, To)); At = To; }
	ErrandLimit = E.Kind == EErrand::Show ? 60.f : E.Kind == EErrand::Race ? 40.f + 2.2f * Long / Pace : E.Kind == EErrand::Round ? (14.f + Long / Pace) * E.Need : 14.f + Long / Pace;
	if (E.Kind == EErrand::Race) StartRace(E);
	NextMark();
	Lead = E.To.Num() ? World->WayTo(S, World->PlaceS(E.To[0])) : TArray<FHop>();
	Note(E.Name, E.Kind == EErrand::Race ? FString(TEXT("First through all the green marks. The first three are paid")) : E.Kind == EErrand::Show ? FString::Printf(TEXT("Score %.0f from stunts in a minute"), E.Need) : E.Kind == EErrand::Round ? FString(TEXT("Ride through the green marks before time runs out")) : FString(TEXT("Follow the gold line on the map, and stop at the green mark")));
	Sound(TEXT("S_Rattle"), 0.7f, 1.4f);
}

void AStormGameMode::NextMark()
{
	LeadWait = 0.f;
	if (Errand == INDEX_NONE || Mark >= World->Errands()[Errand].To.Num()) { World->MoveGoal(nullptr); Lead.Reset(); return; }
	const FVector At = World->PlaceAt(World->Errands()[Errand].To[Mark]);
	World->MoveGoal(&At);
}

void AStormGameMode::EndErrand(bool bDone, const FString& Why)
{
	if (Errand == INDEX_NONE) return;
	const FErrand& E = World->Errands()[Errand];
	const int32 Bit = 1 << Errand;
	const bool bRace = E.Kind == EErrand::Race;
	const int32 Place = RacePlace;
	Errand = INDEX_NONE;
	NextMark();
	Glass = 100.f;
	if (bRace) StopRace();
	if (bAuto && bRace) UE_LOG(LogTemp, Display, TEXT("STORM race %s: %s, place %d in %.1f s, rivals %+.0f %+.0f %+.0f m"), E.Name, bDone ? TEXT("finished") : TEXT("left"), Place, ErrandTime, RaceGaps[0], RaceGaps[1], RaceGaps[2]);
	if (bRace && bDone && Place > 3) { Note(TEXT("LAST HOME"), TEXT("Nothing for fourth. They will race you again any time"), true); Sound(TEXT("S_Lost"), 0.6f, 1.2f); return; }
	if (!bDone) { Note(E.Name, Why, true); Sound(TEXT("S_Lost"), 0.6f, 1.2f); return; }
	const bool bFirst = !(Save->JobsDone & Bit), bQuick = E.Kind == EErrand::Carry && ErrandTime < ErrandLimit;
	float Fee = E.Pay * (bFirst ? 1.f : 0.5f) * (bRace && Place > 1 ? Place == 2 ? 0.5f : 0.25f : 1.f);
	if (E.Kind == EErrand::Carry) Fee *= (0.5f + 0.5f * ErrandGlass / 100.f) * Bike->Spec().Pay;
	if (bQuick) Fee *= 1.3f;
	if (!bRace || Place == 1) Save->JobsDone |= Bit;
	++JobsNow;
	Earn(FMath::RoundToInt(Fee));
	// They see to the bike as well.
	Bike->Repair(35.f);
	if (bRace) Note(Place == 1 ? TEXT("YOU WON THE RACE") : Place == 2 ? TEXT("SECOND PLACE") : TEXT("THIRD PLACE"), FString::Printf(TEXT("+%d coins in %.1f seconds%s"), FMath::RoundToInt(Fee), ErrandTime, Place > 1 ? TEXT(". Win it for the full prize") : TEXT("")));
	else Note(FString::Printf(TEXT("%s DONE"), E.Name), FString::Printf(TEXT("+%d coins%s, and your repairs done"), FMath::RoundToInt(Fee), bQuick ? TEXT(" with extra for being quick") : TEXT("")));
	Sound(TEXT("S_Horn"), 0.45f, 1.9f);
	LeaveFree();
}

void AStormGameMode::UpdateFree(float Dt)
{
	const FVector Me = Bike->GetActorLocation();
	CoinsAge += Dt;
	NoteAge += Dt;
	SaveWait += Dt;
	// Stunts are paid for when the run of them ends.
	if (Combo == 0 && Score - Banked >= ScorePerCoin) { const int32 Fee = (Score - Banked) / ScorePerCoin; Banked += Fee * ScorePerCoin; Earn(Fee); }
	if (bUnsaved && SaveWait > 20.f && FMath::Abs(Bike->ForwardCms()) < 200.f) { SaveWait = 0.f; Save->Store(SaveSlot); bUnsaved = false; }

	// ---- things lying about
	NearErrand = INDEX_NONE;
	int32 Parcel = 0, Giver = 0;
	for (FFind& X : World->Finds)
	{
		const int32 i = X.Kind == FFind::Stash ? Parcel++ : X.Kind == FFind::Giver ? Giver++ : 0;
		const float D = FVector::Dist2D(X.At, Me);
		if (X.Kind == FFind::Giver)
		{
			// Everybody waits while there is a job on.
			const bool bOut = Errand == INDEX_NONE && !IsSquall() && Wins() >= World->Errands()[i].Wins && (!World->Errands()[i].bNight || World->IsNight() || (bFreeTest && !SquallMode()));
			if (X.bShown != bOut) World->ShowFind(X, bOut);
			if (bOut && D < TalkReach) NearErrand = i;
			continue;
		}
		if (!X.bShown || X.Kind == FFind::Goal || X.Kind == FFind::Cover || D > 175.f || FMath::Abs(X.At.Z - Me.Z) > 190.f) continue;
		World->ShowFind(X, false);
		PopupAge = 0.f;
		bPopupBad = false;
		if (X.Kind == FFind::Stash)
		{
			Save->Found |= 1 << i;
			++ParcelsNow;
			const int32 Have = FMath::CountBits((uint32)Save->Found), All = ParcelCount();
			Earn(PerParcel);
			Popup.Empty();
			if (Have == All) { Earn(AllParcels); Note(TEXT("EVERY PARCEL FOUND"), FString::Printf(TEXT("+%d coins"), AllParcels + PerParcel)); }
			else Note(FString::Printf(TEXT("HIDDEN PARCEL  %d / %d"), Have, All), FString::Printf(TEXT("+%d coins"), PerParcel));
			Sound(TEXT("S_Horn"), 0.4f, 2.2f);
			Save->Store(SaveSlot);
			bUnsaved = false;
			continue;
		}
		X.Back = 45.f;
		++Taken;
		if (X.Kind == FFind::Can) { Boost = FMath::Min(1.f, Boost + 0.5f); Popup = TEXT("BOOST CAN"); Sound(TEXT("S_Boost"), 0.5f, 1.4f); }
		else { Bike->Repair(45.f); Popup = FString::Printf(TEXT("%s REPAIRED"), Bike->Spec().Called()); Sound(TEXT("S_Rattle"), 0.8f, 1.3f); }
	}

	// ---- the job in hand
	UpdateRace(Dt);
	if (Errand != INDEX_NONE)
	{
		const FErrand& E = World->Errands()[Errand];
		ErrandTime += Dt;
		ErrandGlass = Glass;
		if (E.Kind == EErrand::Show) { if (Score - ErrandScore >= E.Need) EndErrand(true); }
		else if (FVector::Dist2D(World->PlaceAt(E.To[Mark]), Me) < MarkReach && (E.Kind == EErrand::Round || E.Kind == EErrand::Race || FMath::Abs(Bike->SpeedKmh()) < 22.f))
		{
			if (++Mark >= E.To.Num()) EndErrand(true);
			else { Sound(TEXT("S_Horn"), 0.35f, 2.f); NextMark(); }
		}
		if (Errand != INDEX_NONE && E.Kind != EErrand::Carry && ErrandTime > ErrandLimit) EndErrand(false, TEXT("Out of time. They will still be there if you want another go"));
	}

	UpdateSquall(Dt);

	// ---- the way there, looked up a few times a second
	LeadWait -= Dt;
	if (LeadWait <= 0.f && IsSquall())
	{
		LeadWait = 0.25f;
		if (bCovered && Squall == ESquall::Raging) Lead.Reset();
		else Lead = World->WayTo(S, Squall == ESquall::Raging ? World->NearestCover(S) : World->PlaceS(World->SwitchPlace(SquallAt)));
	}
	if (LeadWait <= 0.f && Errand != INDEX_NONE && Mark < World->Errands()[Errand].To.Num())
	{
		LeadWait = 0.25f;
		Lead = World->WayTo(S, World->PlaceS(World->Errands()[Errand].To[Mark]));
	}
}

// ---------------------------------------------------------------- display

void AStormHUD::DrawFree(AStormGameMode* G)
{
	const AStormWorld* World = G->World;
	const float Mid = Canvas->SizeX / U * 0.5f;
	const FLinearColor Cream(1.f, .92f, .8f), Dim(1.f, .85f, .68f, .75f), Gold(1.f, .67f, .22f), Red(1.f, .16f, .08f), Green(.25f, 1.f, .45f);

	// Money, and what there is left to find
	Text(FString::Printf(TEXT("%s COINS"), *FString::FormatAsNumber(G->Save->Coins)), 60, 44, 34, Gold);
	if (G->CoinsAge < 2.f) Text(FString::Printf(TEXT("+%d"), G->Earned), 330, 44, 34, FLinearColor(.35f, .95f, .50f, FMath::Clamp((2.f - G->CoinsAge) * 2.f, 0.f, 1.f)));
	Text(FString::Printf(TEXT("PARCELS  %d / %d"), FMath::CountBits((uint32)G->Save->Found), G->ParcelCount()), 60, 94, 24, Dim);
	if (const int32 Up = G->StreetsAwake(); Up < 7 && G->Errand == INDEX_NONE) Text(FString::Printf(TEXT("STREETS AWAKE  %d / 7"), Up), 60, 198, 22, Dim);
	Text(FString::Printf(TEXT("JOBS  %d / %d"), FMath::CountBits((uint32)G->Save->JobsDone), World->Errands().Num()), 60, 126, 24, Dim);
	Text(FString::Printf(TEXT("LIGHTS  %d / %d"), FMath::CountBits((uint32)G->Save->Lights), AStormWorld::TowerCount()), 60, 158, 24, Dim);

	// Which way at the next corner, or round if it lies behind.
	auto Guide = [&](float Y)
	{
		if (!G->Lead.Num()) return;
		FVector P, T, R, P2, T2, R2;
		const FHop& H = G->Lead[0];
		World->Sample(H.From, P, T, R);
		const float Dir = H.To >= H.From ? 1.f : -1.f, Corner = FMath::Abs(H.To - H.From) / 100.f;
		FString Turn;
		if (FVector::DotProduct(G->Bike->GetActorForwardVector(), T * Dir) < -0.35f && Corner > 12.f) Turn = TEXT("TURN ROUND");
		else if (G->Lead.Num() > 1 && Corner < 160.f)
		{
			const FHop& N = G->Lead[1];
			World->Sample(H.To, P, T, R);
			World->Sample(N.From, P2, T2, R2);
			const bool bRight = FVector::DotProduct(T2 * (N.To >= N.From ? 1.f : -1.f), R * Dir) > 0.f;
			Turn = bRight ? FString::Printf(TEXT("RIGHT IN %.0f M  >>>"), Corner) : FString::Printf(TEXT("<<<  LEFT IN %.0f M"), Corner);
		}
		Text(Turn, Mid, Y, 34, Gold, .5f);
	};

	// The storm
	if (G->IsSquall())
	{
		const FLinearColor Blue(.40f, .78f, 1.f);
		const bool bHere = G->Squall == AStormGameMode::ESquall::Raging;
		const float Left = (bHere ? AStormGameMode::SquallRage : G->SquallLimit) - G->SquallClock, Long = AStormGameMode::HopsLong(G->Lead) / 100.f;
		Text(bHere ? TEXT("THE STORM PASSES IN") : TEXT("THE STORM HITS IN"), Mid, 34, 26, Dim, .5f);
		Text(FString::Printf(TEXT("%.0f"), FMath::Max(Left, 0.f)), Mid, 60, 50, !bHere && Left < 12.f ? Red : Cream, .5f);
		if (G->bCovered) Text(bHere ? TEXT("SAFE UNDER COVER") : TEXT("GOOD COVER HERE"), Mid, 124, 30, Blue, .5f);
		else if (bHere) Text(FString::Printf(TEXT("NEAREST ROOF  %.0f M"), Long), Mid, 124, 28, Blue, .5f);
		else Text(Long < 60.f ? FString(TEXT("STOP ON THE GREEN MARK TO LIGHT IT")) : FString::Printf(TEXT("LIGHT THE %s  %.0f M"), AStormWorld::TowerName(G->SquallAt), Long), Mid, 124, 28, Green, .5f);
		if (!G->bCovered) Guide(166);
	}
	// The job in hand
	else if (G->Errand != INDEX_NONE)
	{
		const FErrand& E = World->Errands()[G->Errand];
		const float Left = G->ErrandLimit - G->ErrandTime;
		Text(E.Name, Mid, 34, 26, Dim, .5f);
		if (E.Kind == EErrand::Race)
		{
			static const TCHAR* Places[] = { TEXT("1ST"), TEXT("2ND"), TEXT("3RD"), TEXT("4TH") };
			Text(FString::Printf(TEXT("%s"), Places[FMath::Clamp(G->RacePlace, 1, 4) - 1]), Mid, 64, 52, G->RacePlace == 1 ? Gold : G->RacePlace == 4 ? Red : Cream, .5f);
			Text(FString::Printf(TEXT("%.1f"), G->ErrandTime), Mid + 110, 74, 28, Dim);
			if (G->RaceGo > 0.6f) Text(FString::Printf(TEXT("%d"), FMath::CeilToInt(G->RaceGo - 0.6f)), Mid, 430, 150, Gold, .5f);
			else if (G->ErrandTime < 1.f) Text(TEXT("GO"), Mid, 430, 150, Green, .5f);
		}
		else if (E.Kind == EErrand::Carry) Text(Left > 0.f ? FString::Printf(TEXT("QUICK BONUS  %.0f"), Left) : FString(TEXT("NO HURRY NOW")), Mid, 64, 40, Left > 0.f ? Cream : Dim, .5f);
		else Text(FString::Printf(TEXT("%.1f"), FMath::Max(Left, 0.f)), Mid, 60, 50, Left < 8.f ? Red : Cream, .5f);
		if (E.Kind == EErrand::Show) Text(FString::Printf(TEXT("%d / %.0f"), G->Score - G->ErrandScore, E.Need), Mid, 124, 34, Gold, .5f);
		else
		{
			const float Long = AStormGameMode::HopsLong(G->Lead) / 100.f;
			FString Say = FString::Printf(TEXT("%.0f M"), Long);
			if (E.Kind == EErrand::Round || E.Kind == EErrand::Race) Say = FString::Printf(TEXT("MARK %d / %d     "), G->Mark + 1, E.To.Num()) + Say;
			Text(Say, Mid, 124, 28, Green, .5f);
			Guide(166);
		}
		Text(G->bPad ? TEXT("D-PAD DOWN  give up the job") : TEXT("Q  give up the job"), 60, 194, 21, Dim);
	}
	else if (G->NearErrand != INDEX_NONE)
	{
		const FErrand& E = World->Errands()[G->NearErrand];
		const bool bDone = (G->Save->JobsDone & (1 << G->NearErrand)) != 0;
		DrawRect(FLinearColor(0, 0, 0, .55f), (Mid - 520) * U, 748 * U, 1040 * U, 122 * U);
		DrawRect(Gold, (Mid - 520) * U, 748 * U, 5 * U, 122 * U);
		Text(FString::Printf(TEXT("%s     %d coins%s"), E.Name, bDone ? E.Pay / 2 : E.Pay, bDone ? TEXT("  (done before)") : TEXT("")), Mid, 754, 30, Gold, .5f);
		Text(E.Say, Mid, 794, 25, Cream, .5f);
		Text(G->bPad ? TEXT("A  take the job") : TEXT("E  take the job"), Mid, 830, 25, Green, .5f);
	}
	if (G->NoteAge < 4.f)
	{
		const float A = FMath::Clamp((4.f - G->NoteAge) * 2.f, 0.f, 1.f);
		DrawRect(FLinearColor(0, 0, 0, .45f * A), 0, 300 * U, Canvas->SizeX, 118 * U);
		FLinearColor C = G->bNoteBad ? Red : Gold, L = Cream;
		C.A = L.A = A;
		Text(G->NoteHead, Mid, 308, 48, C, .5f);
		Text(G->NoteLine, Mid, 372, 27, L, .5f);
	}
	else if (G->RunTime < 9.f && G->Errand == INDEX_NONE)
	{
		DrawRect(FLinearColor(0, 0, 0, .45f), 0, 300 * U, Canvas->SizeX, 150 * U);
		Text(TEXT("FREE RIDE"), Mid, 308, 48, Cream, .5f);
		Text(TEXT("Ride where you like. Stop by people under a gold mark for a job, and look out for hidden parcels."), Mid, 372, 26, Cream, .5f);
		Text(TEXT("W / S  ride and brake     A / D  steer     SPACE  drift     SHIFT  boost     H  horn     M  map     R  reset     P  pause"), Mid, 408, 24, Dim, .5f);
	}

	DrawMap(G, G->bBigMap);
}

/** The streets round about, moving with the rider, or the whole city at once with its names. */
void AStormHUD::DrawMap(AStormGameMode* G, bool bBig)
{
	const AStormWorld* World = G->World;
	const FLinearColor Cream(1.f, .92f, .8f), Dim(1.f, .85f, .68f, .75f), Gold(1.f, .67f, .22f), Red(1.f, .16f, .08f), Green(.25f, 1.f, .45f);
	const float K = bBig ? 0.0122f : 0.0074f, Wide = bBig ? 1700.f : 380.f, High = bBig ? 620.f : 236.f;
	const FVector2D Corner = bBig ? FVector2D(Canvas->SizeX / U * 0.5f - Wide * 0.5f, 246.f) : FVector2D(60.f, StormPhone::On() ? 246.f : 690.f), Zero = Corner + FVector2D(Wide, High) * 0.5f;
	const FVector Middle = bBig ? FVector(5000.f, -500.f, 0.f) : G->Bike->GetActorLocation();
	const FVector2D Low = (Corner + FVector2D(3, 3)) * U, Top = (Corner + FVector2D(Wide - 3, High - 3)) * U;
	auto At = [&](const FVector& P) { return (Zero + FVector2D(P.X - Middle.X, P.Y - Middle.Y) * K) * U; };
	DrawRect(FLinearColor(.006f, .005f, .004f, bBig ? .93f : .86f), Corner.X * U, Corner.Y * U, Wide * U, High * U);
	// Cuts a line off at the edges of the map.
	auto Line = [&](FVector2D A, FVector2D B, const FLinearColor& C, float Thick)
	{
		const FVector2D D = B - A;
		double In = 0., Out = 1.;
		for (int32 k = 0; k < 2; ++k)
		{
			if (FMath::Abs(D[k]) < 1e-6) { if (A[k] < Low[k] || A[k] > Top[k]) return; continue; }
			double X = (Low[k] - A[k]) / D[k], Y = (Top[k] - A[k]) / D[k];
			if (X > Y) Swap(X, Y);
			In = FMath::Max(In, X); Out = FMath::Min(Out, Y);
		}
		if (In < Out) DrawLine(A.X + D.X * In, A.Y + D.Y * In, A.X + D.X * Out, A.Y + D.Y * Out, C, Thick * U);
	};
	const TArray<FRoutePoint>& Way = World->GetRoute();
	for (const FStreet& X : World->Streets)
	{
		const float Mid = (X.From + X.To) * 0.5f, Thick = FMath::Max(2.f * World->HalfWidth(Mid) * K, 3.f);
		const FLinearColor C = World->HalfWidth(Mid) > 550.f ? FLinearColor(.34f, .275f, .21f) : FLinearColor(.20f, .16f, .125f);
		for (int32 i = X.First; i < X.Last; i += 6) Line(At(Way[i].P), At(Way[FMath::Min(i + 6, X.Last)].P), C, Thick);
	}
	// What lies off the map waits at its edge, if it matters.
	auto Dot = [&](const FVector& P, float Size, const FLinearColor& C, bool bHold = false)
	{
		FVector2D A = At(P);
		const FVector2D Near(FMath::Clamp(A.X, Low.X + 6. * U, Top.X - 6. * U), FMath::Clamp(A.Y, Low.Y + 6. * U, Top.Y - 6. * U));
		if (!Near.Equals(A, 0.5)) { if (!bHold) return; A = Near; }
		DrawRect(C, A.X - Size * 0.5f * U, A.Y - Size * 0.5f * U, Size * U, Size * U);
	};
	for (const FHop& H : G->Lead)
	{
		const int32 N = FMath::Max(1, FMath::CeilToInt(FMath::Abs(H.To - H.From) / 2500.f));
		FVector P, T, R;
		World->Sample(H.From, P, T, R);
		for (int32 i = 1; i <= N; ++i)
		{
			const FVector2D A = At(P);
			World->Sample(FMath::Lerp(H.From, H.To, (float)i / N), P, T, R);
			Line(A, At(P), Gold, 3.5f);
		}
	}
	int32 Giver = 0;
	for (const FFind& X : World->Finds)
	{
		if (X.Kind == FFind::Giver) { const bool bDone = (G->Save->JobsDone & (1 << Giver++)) != 0; if (X.bShown) Dot(X.At, 11.f, bDone ? FLinearColor(1.f, .67f, .22f, .45f) : Gold); }
		if (X.Kind == FFind::Goal && X.bShown) Dot(X.At, FMath::Fmod(G->RunTime, 0.7f) < 0.45f ? 14.f : 9.f, Green, true);
		if (X.Kind == FFind::Cover && X.bShown) Dot(X.At, 11.f, FLinearColor(.40f, .78f, 1.f));
		// The last few parcels give themselves away when the rider is near.
		if (X.Kind == FFind::Stash && X.bShown && FVector::Dist2D(X.At, G->Bike->GetActorLocation()) < 5000.f) Dot(X.At, 7.f, FLinearColor(.75f, .45f, 1.f, FMath::Fmod(G->RunTime, 1.f) < 0.6f ? .95f : .3f));
	}
	for (const FTruck& T : World->Trucks) Dot(T.Pos, 4.f, FLinearColor(1.f, .85f, .68f, .55f));
	if (G->IsRace()) for (const FRoadBike& B : World->Racers) if (B.Root) Dot(B.Root->GetComponentLocation(), 9.f, Red, true);
	{
		// What time it is, on the map's corner.
		const int32 Min = FMath::FloorToInt(World->Hour * 6.f) * 10;
		Text(FString::Printf(TEXT("%02d:%02d"), Min / 60 % 24, Min % 60), Corner.X + Wide, Corner.Y - 32.f, 24, Cream, 1.f);
		if (!bBig) Text(G->bPad ? TEXT("D-PAD UP  city map") : TEXT("M  city map"), Corner.X, Corner.Y - 30.f, 20, Dim);
	}
	// The storm comes across the city from the east.
	if (G->IsSquall())
	{
		const float In = Wide * (G->Squall == AStormGameMode::ESquall::Raging ? 1.f : FMath::Clamp(G->SquallClock / G->SquallLimit, 0.f, 1.f));
		DrawRect(FLinearColor(1.f, .42f, .10f, .26f), (Corner.X + Wide - In) * U, Corner.Y * U, In * U, High * U);
		if (In < Wide) DrawRect(FLinearColor(1.f, .60f, .22f, .9f), (Corner.X + Wide - In) * U, Corner.Y * U, 3 * U, High * U);
	}
	if (bBig)
	{
		Text(TEXT("THE CITY"), Corner.X + Wide * .5f, Corner.Y - 52.f, 40, Cream, .5f);
		for (int32 i = 0; i < World->Streets.Num(); ++i)
		{
			const FStreet& X = World->Streets[i];
			FVector P, T, R;
			// Names stand beside the street, away from the crossings in its middle.
			World->Sample(FMath::Lerp(X.From, X.To, i % 2 ? .32f : .70f), P, T, R);
			const FVector2D A = At(P) / U;
			const bool bAcross = FMath::Abs(T.X) > .7f;
			Text(X.Name, A.X + (bAcross ? 0.f : 10.f), A.Y + (bAcross ? 7.f : -9.f), 16, World->HalfWidth((X.From + X.To) * .5f) > 550.f ? Cream : Dim, bAcross ? .5f : 0.f);
		}
		Text(TEXT("GOLD  jobs       GREEN  where to go       SMALL DOTS  traffic"), Corner.X + Wide * .5f, Corner.Y + High + 10.f, 22, Dim, .5f);
	}
	const FVector Nose = G->Bike->GetActorForwardVector().GetSafeNormal2D();
	const FVector2D C = At(G->Bike->GetActorLocation()), F(Nose.X, Nose.Y), Side(-Nose.Y, Nose.X);
	FCanvasTriangleItem Me(C + F * 17.f * U, C - F * 10.f * U + Side * 10.f * U, C - F * 10.f * U - Side * 10.f * U, GWhiteTexture);
	Me.SetColor(FLinearColor::White);
	Me.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Me);
}

// ---------------------------------------------------------------- automated tour: every job, then every parcel

void AStormGameMode::AutoFree(float Dt)
{
	const TArray<FErrand>& Jobs = World->Errands();
	bWantBoost = bWantFocus = false;
	if (State != ERunState::Riding) { Bike->SetControls(0, 1, 0, true); return; }
	if (bCrash) { Bike->SetControls(1.f, 0.f, 0.12f * FMath::Sin(AutoTime * 0.5f), false); return; }
	const int32 Parcels = ParcelCount();
	// The next thing on the list, and where it is.
	auto Listed = [&]
	{
		if (TourAt < Jobs.Num()) return true;
		while (TourAt < Jobs.Num() + Parcels && (Save->Found & (1 << (TourAt - Jobs.Num())))) { ++TourAt; TourClock = 0.f; }
		return TourAt < Jobs.Num() + Parcels;
	};
	if (!Listed() && !SquallMode()) { UE_LOG(LogTemp, Display, TEXT("STORM TOUR DONE jobs=%d of %d parcels=%d of %d time=%.0f skipped=%d"), FMath::CountBits((uint32)Save->JobsDone), Jobs.Num(), FMath::CountBits((uint32)Save->Found), Parcels, AutoTime, TourSkips); AutoTime = AutoLimit + 1.f; return; }
	FVector Goal;
	bool bStop = false;
	const bool bShow = Errand != INDEX_NONE && Jobs[Errand].Kind == EErrand::Show;
	const bool bStorm = IsSquall() && SquallMode() < 3;
	if (bStorm)
	{
		// The switch, or the nearest roof.
		if (SquallMode() == 2 && bCovered) { Bike->SetControls(0, 1, 0, true); return; }
		Goal = World->PlaceAt(World->SwitchPlace(SquallAt));
		bStop = true;
		TourClock = 0.f;
		if (SquallMode() == 2)
		{
			float Least = TNumericLimits<float>::Max();
			for (int32 i = 0; i < AStormWorld::CoverCount(); ++i) { const FVector X = World->PlaceAt(World->CoverPlace(i)); const float L = HopsLong(World->WayTo(S, World->PlaceS(World->CoverPlace(i)))); if (L < Least) { Least = L; Goal = X; } }
		}
	}
	else if (bShow)
	{
		// Up and down over the ramps of the street it is on.
		const int32 Home = Jobs[Errand].From.Street;
		const FStreet& X = World->Streets[Home];
		FVector T, R;
		const FOn& O = World->Seen[Home];
		World->Sample(O.Dir > 0.f ? X.To - 4000.f : X.From + 4000.f, Goal, T, R);
		if (O.Dir > 0.f ? S > X.To - 6000.f : S < X.From + 6000.f) World->Sample(O.Dir > 0.f ? X.From + 4000.f : X.To - 4000.f, Goal, T, R);
	}
	else if (Errand != INDEX_NONE) { Goal = World->PlaceAt(Jobs[Errand].To[Mark]); bStop = Jobs[Errand].Kind == EErrand::Carry; }
	else if (TourAt < Jobs.Num())
	{
		Goal = World->PlaceAt(Jobs[TourAt].From);
		bStop = true;
		if (NearErrand == TourAt) { StartErrand(TourAt); TourClock = 0.f; bTourOn = true; return; }
	}
	else { int32 i = 0; for (const FFind& X : World->Finds) if (X.Kind == FFind::Stash && i++ == TourAt - Jobs.Num()) Goal = X.At; }
	if (bTourOn && Errand == INDEX_NONE) { bTourOn = false; ++TourAt; TourClock = 0.f; return; }
	TourClock += Dt;
	if (TourClock > (IsRace() ? 240.f : 130.f))
	{
		UE_LOG(LogTemp, Display, TEXT("STORM TOUR gave up on %d (%s), %.0f m short, at %s %.0f"), TourAt, TourAt < Jobs.Num() ? Jobs[TourAt].Name : TEXT("parcel"), FVector::Dist2D(Goal, Bike->GetActorLocation()) / 100.f, World->PlaceName(S), S / 100.f);
		if (Errand != INDEX_NONE) EndErrand(false, TEXT("given up"));
		bTourOn = false;
		++TourSkips; ++TourAt; TourClock = 0.f;
		return;
	}

	float GoalLat, GoalS = World->Nearest(Goal, GoalLat);
	if (Goal.Z > 100.f && Errand == INDEX_NONE)
	{
		// Up in the air over a ramp: get back far enough for a straight run at it.
		const float Side = S < GoalS ? -1.f : 1.f, From = GoalS + Side * 4300.f;
		FVector P, T, R;
		World->Sample(GoalS, P, T, R);
		const bool bHere = World->StreetAt(S) == World->StreetAt(GoalS), bStraight = FVector::DotProduct(Bike->GetActorForwardVector(), T) * -Side > 0.93f && FMath::Abs(Lat) < 130.f;
		if (!bHere || (FMath::Abs(S - GoalS) < 2000.f && !bStraight)) bTourRun = true;
		if (bHere && FMath::Abs(S - From) < 450.f) bTourRun = false;
		if (bTourRun) GoalS = From;
	}
	const TArray<FHop> Hops = World->WayTo(S, GoalS);
	const float Speed = Bike->ForwardCms(), V = FMath::Max(Speed, 400.f), Left = HopsLong(Hops), Look = 450.f + FMath::Max(Speed, 0.f) * 0.32f;
	const float Dir = Hops[0].To >= Hops[0].From ? 1.f : -1.f, First = FMath::Abs(Hops[0].To - Hops[0].From);
	// The clearest line across this street.
	const float Edge = World->HalfWidth(S) - 130.f, Reach = FMath::Max(3500.f, V * 1.7f);
	float Best = 0.f, Least = TNumericLimits<float>::Max();
	for (int32 i = -8; i <= 8; ++i)
	{
		const float L = Edge * i / 8.f;
		float Cost = FMath::Abs(L) * 0.10f + FMath::Abs(L - Lat) * 0.20f;
		for (const FObstacle& O : World->Obstacles)
		{
			const float D = (O.S - S) * Dir, Meet = D * V / FMath::Max(V - O.V * Dir, 200.f);
			if (D < -300.f || Meet > Reach || FMath::Abs(O.Lat - L) > O.Radius + 43.f + Bike->Spec().Half) continue;
			Cost += 900.f * (1.2f - FMath::Max(Meet, 0.f) / Reach);
		}
		for (float D = 0.f; D < 3000.f; D += 500.f) if (FMath::Abs(L) > 110.f && FMath::Abs(L) < 345.f && World->HasRamp(S + Dir * D, 0.f)) { Cost += 700.f; break; }
		if (Cost < Least) { Least = Cost; Best = L; }
	}
	// A point some way along, round the corner if need be.
	float Go = Look, Aim = GoalS, AimLat = GoalLat;
	for (int32 h = 0; h < Hops.Num(); ++h)
	{
		const float Long = FMath::Abs(Hops[h].To - Hops[h].From);
		// Never at anything inside the turning circle, or it would ride round it for ever.
		bool bFar = false;
		for (; Go < Long && !bFar; Go += 100.f)
		{
			FVector P, T, R;
			Aim = Hops[h].From + FMath::Sign(Hops[h].To - Hops[h].From) * Go;
			AimLat = h == 0 ? Best : 0.f;
			World->Sample(Aim, P, T, R);
			bFar = FVector::Dist2D(P + R * AimLat, Bike->GetActorLocation()) > Look * 0.8f;
		}
		if (bFar) break;
		Aim = GoalS; AimLat = GoalLat;
		Go = FMath::Max(Go - Long, 0.f);
	}
	if (Hops.Num() == 1 && Left < 1700.f) AimLat = GoalLat;
	FVector P, T, R;
	World->Sample(Aim, P, T, R);
	const FVector To = Bike->GetActorTransform().InverseTransformPosition(P + R * AimLat);
	const float Angle = FMath::Atan2(To.Y, To.X), Yaw = Cast<UPrimitiveComponent>(Bike->GetRootComponent())->GetPhysicsAngularVelocityInRadians().Z;
	float Target = FMath::Min(Bike->TopSpeed * 0.85f, 3000.f);
	if (Hops.Num() > 1) Target = FMath::Min(Target, FMath::Sqrt(FMath::Square(720.f) + 2.f * 650.f * FMath::Max(First - 1300.f, 0.f)));
	if (bStop) Target = FMath::Min(Target, FMath::Sqrt(2.f * 550.f * FMath::Max(Left - 150.f, 0.f)) + 90.f);
	else if (Errand == INDEX_NONE) Target = FMath::Min(Target, FMath::Sqrt(2.f * 550.f * Left) + 420.f);
	if (FMath::Abs(Angle) > 0.9f) Target = FMath::Min(Target, 520.f);
	const bool bTight = FMath::Abs(Lat - GoalLat) > 200.f && Left < 900.f;
	if (bTight) Target = FMath::Min(Target, 480.f);
	// Nose against a wall: back out on the opposite lock.
	TourStuck = FMath::Abs(Speed) < 70.f && Target > 120.f && TourBack <= 0.f ? TourStuck + Dt : 0.f;
	if (TourStuck > 0.9f) { TourBack = 1.5f; TourStuck = 0.f; }
	TourBack = FMath::Max(0.f, TourBack - Dt);
	// Still turning hard after a while: it is going round in circles.
	TourSpin = FMath::Abs(Angle) > 0.8f && TourBack <= 0.f ? TourSpin + Dt : 0.f;
	if (TourSpin > 3.5f) { TourBack = 1.8f; TourSpin = 0.f; }
	if (TourBack > 0.f) { Bike->SetControls(0.f, 1.f, (Angle > 0.f) == (Speed > 0.f) ? 1.f : -1.f, false); return; }
	Bike->SetControls(Speed < Target ? 1.f : 0.f, Speed > Target + 150.f ? 1.f : 0.f, Angle * 3.f - Yaw * 0.8f, false);
	bWantBoost = Left > 9000.f && First > 7000.f && Least < 80.f && Boost > 0.5f;
	for (const FTruck& K : World->Trucks) if (K.Dir * Dir > 0.f && (K.S - S) * Dir > 0.f && (K.S - S) * Dir < 3000.f && FMath::Abs(K.Lat - Lat) < 260.f) { SoundHorn(); break; }
	const float Rise = Bike->GetVelocity().Z;
	if (Bike->IsAirborne() && AirClock > 0.02f && Bike->Trick == ETrick::None && TrickCount == 0 && Rise > 200.f) bWantTrick = true;
	else if (bTrickFull || !Bike->IsAirborne()) bWantTrick = false;
}
