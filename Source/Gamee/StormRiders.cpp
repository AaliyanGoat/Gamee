// The other riders on the road: raiders who come up and swing at you, and the ghost of the best ride. Also the first-time hints.
#include "StormGame.h"
#include "StormPhone.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "StormAudio.h"
#include "Components/PrimitiveComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

void AStormGameMode::ResetRiders()
{
	NextRaid = Downed = Shaken = Rammed = 0;
	for (int32 i = 0; i < 2; ++i) { Raiders[i] = FRaider(); World->HideBike(World->Raiders[i]); }
	HintLeft = 0.f;
	HintWait = 3.f;

	Way.Reset();
	GhostAt = 0;
	GhostGap = GhostLean = RestHeight = 0.f;
	BestWay = Cast<UStormGhost>(!World->IsFree() && UGameplayStatics::DoesSaveGameExist(GhostSlot(), 0) ? UGameplayStatics::LoadGameFromSlot(GhostSlot(), 0) : nullptr);
	if (BestWay && (BestWay->Road != RoadMark() || BestWay->Way.Num() < 20)) BestWay = nullptr;
	// One ghost for each bike, or the slower one would never have a race.
	if (BestWay && World->Ghost.Root && World->Ghost.Kind != BestWay->Bike) World->DropBike(World->Ghost);
	if (BestWay && !World->Ghost.Root) World->Ghost = World->MakeBike(BestWay->Bike, FLinearColor::White, FLinearColor::White, true);
	World->HideBike(World->Ghost);
}

float AStormGameMode::SteerClear(float FromS, float FromLat, float Speed, float Want, float Pull, bool bSeeBike) const
{
	// The faster it goes the further ahead it looks.
	const float Look = FMath::Max(4200.f, Speed * 1.9f);
	float Best = FromLat, Least = TNumericLimits<float>::Max();
	const float Room = FMath::Min(World->HalfWidth(FromS), World->HalfWidth(FromS + 2500.f)) - 110.f;
	for (int32 i = -9; i <= 9; ++i)
	{
		const float L = Room * i / 9.f;
		float Cost = FMath::Abs(L - FromLat) * 0.6f + FMath::Abs(L - Want) * Pull;
		auto Avoid = [&](float OS, float OL, float V, float Radius)
		{
			const float D = OS - FromS, Meet = D * Speed / FMath::Max(Speed - V, 200.f);
			if (D < -350.f || Meet > Look || FMath::Abs(OL - L) > Radius + 75.f) return;
			Cost += 900.f * (1.2f - FMath::Max(Meet, 0.f) / Look);
		};
		for (const FObstacle& O : World->Obstacles) Avoid(O.S, O.Lat, O.V, O.Radius);
		if (bSeeBike) Avoid(S, Lat, Bike->ForwardCms(), 90.f);
		if (Cost < Least) { Least = Cost; Best = L; }
	}
	return Best;
}

/** Open road, with nothing on it that a raider could not ride through. */
bool AStormGameMode::RoadOpen(float From, float To) const
{
	if (To > World->BeaconS() - 6000.f || World->BarrierBetween(From, To)) return false;
	for (float At = From; At <= To; At += 1000.f) if (World->ZoneAt(At) == EZone::Pipe || World->ZoneAt(At) == EZone::Hall) return false;
	for (const FJump& J : World->Job().Jumps) if (const float At = World->GetStretches()[J.Stretch].From + J.At; At > From - 1500.f && At < To + 1500.f) return false;
	return true;
}

void AStormGameMode::DropRaider(FRaider& X, const FString& Name, int32 Points)
{
	X.State = FRaider::Down;
	X.Clock = 0.f;
	FVector P, T, R;
	World->Sample(X.S, P, T, R);
	const FVector At = P + R * X.Lat + FVector(0, 0, 60.f);
	World->Crash(At, T * X.Speed, 0.8f);
	if (Audio) Audio->PlayAt(TEXT("S_Crash"), At, 1.f, 1.1f);
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM raider: %s at %.0f m"), *Name, S / 100.f);
	if (FMath::Abs(X.S - S) > 2500.f) return;
	++Downed;
	Award(Name, Points);
}

void AStormGameMode::UpdateRaiders(float Dt)
{
	STORM_COST("UpdateRaiders");
	const TArray<FRaid>& Raids = World->Job().Raids;
	const bool bFree = Raiders[0].State == FRaider::Gone && Raiders[1].State == FRaider::Gone;
	if (Raids.IsValidIndex(NextRaid) && S > Raids[NextRaid].At * World->BeaconS() && bFree && Grace <= 0.f && WreckTime <= 0.f && Bike->ForwardCms() > 1200.f && RoadOpen(S, S + (S > (Raids[NextRaid].At + 0.12f) * World->BeaconS() ? 12000.f : 20000.f)))
	{
		for (int32 i = 0; i < FMath::Min(Raids[NextRaid].Count, 2); ++i)
		{
			FRaider& X = Raiders[i];
			X = FRaider();
			X.State = FRaider::Chase;
			X.Side = (i == 0) == (Lat < 0.f) ? 1.f : -1.f;
			X.S = S - 2300.f - 1100.f * i;
			X.Lat = FMath::Clamp(Lat + X.Side * 200.f, -300.f, 300.f);
			X.Speed = Bike->ForwardCms();
			X.Rest = 0.6f + 1.2f * i;
		}
		++NextRaid;
		Sound(TEXT("S_Horn"), 0.5f, 0.6f);
		if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM raid %d begins at %.0f m"), NextRaid, S / 100.f);
	}

	FVector P, T, R;
	World->Sample(S, P, T, R);
	const float Forward = Bike->ForwardCms(), Across = FVector::DotProduct(Bike->GetVelocity(), R);
	// Beside the wide car they keep further out, and it takes less to knock them down.
	const FBikeSpec& Me = Bike->Spec();
	const float More = Me.Half - 62.f, Apart = 240.f + More, Touch = 122.f + More, Reach = 87.f + Me.Long;
	const bool bOpen = RoadOpen(S, S + 3500.f);
	for (int32 i = 0; i < 2; ++i)
	{
		FRaider& X = Raiders[i];
		if (X.State == FRaider::Gone) continue;
		X.Clock += Dt;
		X.Age += Dt;
		X.Rest -= Dt;
		const float OldLat = X.Lat, Room = FMath::Min(World->HalfWidth(X.S), World->HalfWidth(X.S + 2500.f)) - 70.f;
		float Lean = 0.f, Turn = 0.f, Up = 0.f;
		if (X.State == FRaider::Down)
		{
			X.Speed = FMath::FInterpConstantTo(X.Speed, 0.f, Dt, 1500.f);
			X.Lat = FMath::Clamp(X.Lat + X.Side * 180.f * FMath::Max(0.f, 1.f - X.Clock) * Dt, -Room, Room);
			X.S += X.Speed * Dt;
			X.Lean = FMath::FInterpTo(X.Lean, X.Side * 82.f, Dt, 9.f);
			Up = 45.f * FMath::Max(0.f, FMath::Sin(FMath::Min(X.Clock * 5.f, PI))) - 12.f * FMath::Min(X.Clock * 4.f, 1.f);
			Turn = X.Side * 150.f * (1.f - FMath::Exp(-1.6f * X.Clock)) - X.Lean * 0.4f;
			World->ShowBike(World->Raiders[i], X.S, X.Lat, X.Speed, X.Lean, Dt, Up, Turn);
			if (X.Clock > 5.f || X.S < S - 1500.f) { X.State = FRaider::Gone; World->HideBike(World->Raiders[i]); }
			continue;
		}

		const float Ds = X.S - S, Dl = X.Lat - Lat;
		if (X.State != FRaider::Leave && (!bOpen || X.Age > 16.f || X.Swings >= 3 || WreckTime > 0.f || FMath::Abs(Ds) > 9000.f)) { X.State = FRaider::Leave; X.Clock = 0.f; }
		if (X.State == FRaider::Swing)
		{
			// Draws back first, then comes across. The speed is fixed, so braking or boosting leaves it swinging at nothing.
			const bool bBack = X.Clock < 0.42f;
			X.Lat += X.Side * (bBack ? 150.f : -640.f) * Dt;
		}
		else
		{
			const bool bLeave = X.State == FRaider::Leave;
			// The other side, if there is no room on this one.
			if (!bLeave && FMath::Abs(Lat + X.Side * Apart) > Room && FMath::Abs(Lat - X.Side * Apart) < Room && FMath::Abs(Ds) > 330.f) X.Side *= -1.f;
			const float Pace = bLeave ? FMath::Max(Forward - 900.f, 0.f) : Forward + FMath::Clamp((70.f - Ds) * 0.8f, -700.f, 1100.f);
			X.Speed = FMath::FInterpConstantTo(X.Speed, Pace, Dt, 1700.f);
			const float Want = SteerClear(X.S, X.Lat, X.Speed, FMath::Clamp(Lat + X.Side * Apart, -Room, Room), 1.4f, false);
			X.Lat += FMath::Clamp((Want - X.Lat) * 3.f, -520.f, 520.f) * Dt;
			if (!bLeave && X.Rest <= 0.f && FMath::Abs(Ds) < 170.f && FMath::Abs(FMath::Abs(Dl) - Apart) < 75.f && !Bike->IsAirborne() && !Bike->IsTipped())
			{
				X.State = FRaider::Swing;
				X.Side = FMath::Sign(Dl);
				X.Clock = 0.f;
				++X.Swings;
				if (Audio) Audio->PlayAt(TEXT("S_Rattle"), P + R * X.Lat, 1.f, 1.3f);
			}
		}
		X.S += X.Speed * Dt;

		// Anything solid, or the edge of the road, is the end of it.
		const bool bSwing = X.State == FRaider::Swing && X.Clock > 0.42f;
		bool bHitThing = bSwing && FMath::Abs(X.Lat) > World->HalfWidth(X.S) - 45.f;
		// Nothing happens to them out of sight behind the rider.
		if (X.S > S - 420.f) for (const FObstacle& O : World->Obstacles) bHitThing |= FMath::Abs(O.S - X.S) < O.Radius + 60.f && FMath::Abs(O.Lat - X.Lat) < O.Radius + 28.f;
		if (bHitThing) { DropRaider(X, TEXT("RAIDER WRECKED"), 400); continue; }

		// Side against side: whoever is pushing harder stays up.
		const float Side = FMath::Sign(X.Lat - Lat);
		if (X.State != FRaider::Leave && FMath::Abs(X.S - S) < Reach && FMath::Abs(X.Lat - Lat) < Touch && !Bike->IsAirborne())
		{
			if (Across * Side > (Me.bCar ? 60.f : 130.f)) { X.Side = Side; DropRaider(X, TEXT("RAIDER DOWN"), 350); continue; }
			if (bSwing)
			{
				++Rammed;
				Cast<UPrimitiveComponent>(Bike->GetRootComponent())->AddImpulse(R * -Side * 430.f * Me.Tough, NAME_None, true);
				Bike->Knock(0.25f * Me.Tough, 0.92f);
				Bike->Hurt(7.f * Me.Tough * FGarage::Breakage(Save->Level(EPart::Padding)));
				World->Crash(P + R * (Lat + X.Lat) * 0.5f + FVector(0, 0, 60.f), Bike->GetVelocity(), 0.3f);
				Sound(TEXT("S_Crash"), 0.6f, 1.2f);
				HitCooldown = 0.8f;
				if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM raider rammed the bike at %.0f m"), S / 100.f);
				Damage(6.f);
				if (State != ERunState::Riding) return;
				Popup = TEXT("RAMMED"); bPopupBad = true; PopupAge = 0.f;
				X.State = FRaider::Chase;
				X.Side = Side;
				X.Rest = 2.2f;
			}
			X.Lat = Lat + Side * Touch;
		}
		else if (X.State == FRaider::Swing && (X.Clock > 1.15f || (X.Lat - Lat) * X.Side < -125.f))
		{
			++Shaken;
			X.State = FRaider::Chase;
			X.Side = FMath::Sign(X.Lat - Lat);
			X.Rest = 1.7f;
			Award(TEXT("SHOOK A RAIDER"), 200);
			if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM raider missed at %.0f m"), S / 100.f);
		}
		if (X.State == FRaider::Leave && (X.S < S - 5000.f || X.Clock > 8.f)) { X.State = FRaider::Gone; World->HideBike(World->Raiders[i]); continue; }

		Lean = FMath::Clamp((X.Lat - OldLat) / FMath::Max(Dt, 0.001f) * 0.055f, -32.f, 32.f);
		X.Lean = FMath::FInterpTo(X.Lean, Lean, Dt, 9.f);
		World->ShowBike(World->Raiders[i], X.S, X.Lat, X.Speed, X.Lean, Dt);
	}
}

const AStormGameMode::FRaider* AStormGameMode::NearRaider() const
{
	const FRaider* Best = nullptr;
	for (const FRaider& X : Raiders) if ((X.State == FRaider::Chase || X.State == FRaider::Swing) && (!Best || X.State > Best->State)) Best = &X;
	return Best;
}

// ---------------------------------------------------------------- ghost

FString AStormGameMode::GhostSlot() const { return FString::Printf(TEXT("%sGhost%d_%d"), *SaveSlot, Delivery + 1, Save->Bike); }
void AStormGameMode::DropTestGhosts()
{
	if (SaveSlot != TEXT("StormRunTest")) return;
	for (int32 i = 0; i < FDelivery::All().Num() * FBikeSpec::Count; ++i) UGameplayStatics::DeleteGameInSlot(FString::Printf(TEXT("%sGhost%d_%d"), *SaveSlot, i / FBikeSpec::Count + 1, i % FBikeSpec::Count), 0);
}
int32 AStormGameMode::RoadMark() const { return World->Job().Seed * 100000 + FMath::RoundToInt(World->BeaconS() / 100.f); }

void AStormGameMode::UpdateGhost()
{
	STORM_COST("UpdateGhost");
	FVector P, T, R;
	World->Sample(S, P, T, R);
	const float Over = Bike->GetActorLocation().Z - P.Z;
	if (Way.Num() == 0) RestHeight = Over;
	while (Way.Num() * UStormGhost::Step <= RunTime && Way.Num() < 6000)
		Way.Add(FVector4f(S, Lat, FMath::Max(0.f, Over - RestHeight), FRotator::NormalizeAxis(Bike->GetActorRotation().Yaw - T.Rotation().Yaw)));

	if (!BestWay || !Save->bGhost) { World->HideBike(World->Ghost); return; }
	const TArray<FVector4f>& W = BestWay->Way;
	const float At = FMath::Min(RunTime / UStormGhost::Step, W.Num() - 1.001f);
	const int32 i = (int32)At;
	const FVector4f A = W[i], B = W[i + 1];
	// Put back on the road after a crash: do not slide there.
	const float K = FMath::Abs(B.X - A.X) > 1000.f ? 0.f : At - i;
	const float Gs = FMath::Lerp(A.X, B.X, K), Gl = FMath::Lerp(A.Y, B.Y, K), Speed = K > 0.f ? (B.X - A.X) / UStormGhost::Step : 0.f;
	GhostLean = !FBikeSpec::Get(BestWay->Bike).bSide && !FBikeSpec::Get(BestWay->Bike).bCar ? FMath::Lerp(GhostLean, FMath::Clamp((B.Y - A.Y) / UStormGhost::Step * 0.05f, -28.f, 28.f), 0.08f) : 0.f;
	GhostS = Gs;
	const float Off = FVector2D(Gs - S, Gl - Lat).Size(), Seen = FMath::Clamp((Off - 260.f) / 500.f, 0.f, 1.f);
	if (Seen <= 0.f || Gs < S - 1500.f || Gs > S + 40000.f) World->HideBike(World->Ghost);
	else
	{
		World->ShowBike(World->Ghost, Gs, Gl, Speed, GhostLean, GetWorld()->GetDeltaSeconds(), FMath::Lerp(A.Z, B.Z, K), A.W);
		if (World->Ghost.Glass) World->Ghost.Glass->SetScalarParameterValue(TEXT("Opacity"), 0.8f * Seen);
	}
	while (GhostAt < W.Num() - 1 && W[GhostAt].X < S) ++GhostAt;
	GhostGap = RunTime - GhostAt * UStormGhost::Step;
}

void AStormGameMode::KeepGhost()
{
	if (BestWay && BestWay->Time <= RunTime) return;
	UStormGhost* New = Cast<UStormGhost>(UGameplayStatics::CreateSaveGameObject(UStormGhost::StaticClass()));
	New->Road = RoadMark();
	New->Time = RunTime;
	New->Bike = Save->Bike;
	New->Way = Way;
	const bool bOk = UGameplayStatics::SaveGameToSlot(New, GhostSlot(), 0);
	if (bAuto || !bOk) UE_LOG(LogTemp, Display, TEXT("STORM ghost of %.1f s %s, %d points"), RunTime, bOk ? TEXT("kept") : TEXT("COULD NOT BE SAVED"), Way.Num());
}

// ---------------------------------------------------------------- hints

void AStormGameMode::UpdateHints(float Dt)
{
	STORM_COST("UpdateHints");
	enum { Raid, Bolt, Air, Slow, Honk, Fast, Slide };
	HintLeft = FMath::Max(0.f, HintLeft - Dt);
	HintWait -= Dt;
	auto Show = [&](int32 Which, bool bNow, const FString& Say)
	{
		// Twice each is enough. What is about to hit you does not wait its turn.
		if (!bNow || Save->Taught[Which] >= 2 || (HintLeft > 0.f && (Which > Bolt || HintKind <= Which)) || (HintWait > 0.f && Which > Bolt)) return false;
		// Not the same one twice running.
		if (HintKind == Which && HintWait > -8.f) return false;
		++Save->Taught[Which];
		HintKind = Which;
		Hint = Say;
		HintLeft = 4.5f;
		HintWait = 13.f;
		if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM hint at %.0f m: %s"), S / 100.f, *Hint);
		return true;
	};
	auto Key = [this](const TCHAR* Board, const TCHAR* Pad)
	{
		const FString K = bPad ? Pad : Board;
		if (!StormPhone::On() || bPad) return K;
		return FString(K == TEXT("SPACE") ? TEXT("DRIFT") : K == TEXT("CTRL") ? TEXT("SLOW") : K == TEXT("SHIFT") ? TEXT("BOOST") : K == TEXT("H") ? TEXT("HORN") : K == TEXT("C") ? TEXT("DUCK") : *K);
	};
	const float Fwd = FMath::Max(Bike->ForwardCms(), 600.f);
	const FRaider* X = NearRaider();
	if (Show(Raid, X && X->S > S - 1500.f, TEXT("RAIDER    Steer into it to knock it down, or brake when it swings"))) return;
	if (Show(Bolt, World->StrikeIn > 0.f, TEXT("LIGHTNING    It strikes inside the glowing ring. Steer round it"))) return;
	bool bJump = false;
	for (const FJump& J : World->Job().Jumps) if (const float At = World->GetStretches()[J.Stretch].From + J.At; At > S && At < S + Fwd * 4.f) bJump = true;
	if (Show(Air, bJump && !Bike->Spec().bCar, FString::Printf(TEXT("JUMP    %s in the air for a trick. Let go before you land"), *Key(TEXT("SPACE"), TEXT("B"))))) return;
	if (Show(Slow, Boost > 0.35f && World->BarrierBetween(S + 1500.f, S + Fwd * 3.f), FString::Printf(TEXT("TIGHT GAP    Hold %s to slow time. It uses up boost"), *Key(TEXT("CTRL"), TEXT("LB"))))) return;
	const bool bTruck = World->Trucks.ContainsByPredicate([&](const FTruck& K) { return K.Dir > 0.f && K.S > S && K.S < S + 4500.f && FMath::Abs(K.Lat - Lat) < 260.f; });
	if (Show(Honk, bTruck, FString::Printf(TEXT("%s sounds the horn. Trucks and people give way"), *Key(TEXT("H"), TEXT("X"))))) return;
	if (Show(Fast, RunTime > 8.f && Boost > 0.6f, FString::Printf(TEXT("BOOST READY    Hold %s. Close passes and tricks fill it"), *Key(TEXT("SHIFT"), TEXT("RB"))))) return;
	Show(Slide, RunTime > 25.f && Boost < 0.4f && Fwd > 1500.f, FString::Printf(TEXT("Hold %s in a bend to slide. Sliding fills the boost"), *Key(TEXT("SPACE"), TEXT("B"))));
}
