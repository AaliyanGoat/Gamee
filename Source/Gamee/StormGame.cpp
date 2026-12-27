#include "StormGame.h"
#include "StormPhone.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "StormAudio.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "CanvasItem.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RenderTimer.h"
#include "RenderCore.h"
#include "DynamicRHI.h"
#include "RHIStats.h"

AStormGameMode::AStormGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	DefaultPawnClass = ASidecarBike::StaticClass();
	HUDClass = AStormHUD::StaticClass();
	PlayerControllerClass = APlayerController::StaticClass();
}

void AStormGameMode::StartPlay()
{
	Super::StartPlay();
	bAuto = FParse::Param(FCommandLine::Get(), TEXT("StormAuto"));
	bShots = FParse::Param(FCommandLine::Get(), TEXT("StormShots"));
	bScenes = FParse::Param(FCommandLine::Get(), TEXT("StormScenes"));
	bCrash = FParse::Param(FCommandLine::Get(), TEXT("StormCrash"));
	FParse::Value(FCommandLine::Get(), TEXT("StormSecs="), AutoLimit);
	bWatch = FParse::Param(FCommandLine::Get(), TEXT("StormWatch"));
	bRecord = FParse::Param(FCommandLine::Get(), TEXT("StormRecord"));
	if (bRecord) FApp::SetUnfocusedVolumeMultiplier(1.f); // test runs have no focused window
	Audio = GetWorld()->SpawnActor<AStormAudio>();
	bMenuTest = FParse::Param(FCommandLine::Get(), TEXT("StormMenu"));
	FParse::Value(FCommandLine::Get(), TEXT("StormDelivery="), Delivery); // counted from 1
	Delivery = FMath::Clamp(Delivery - 1, 0, FDelivery::All().Num() - 1);
	bFreeTest = bAuto && FParse::Param(FCommandLine::Get(), TEXT("StormFree"));
	FParse::Value(FCommandLine::Get(), TEXT("StormTour="), TourAt);
	// Tests never touch the player's own progress.
	SaveSlot = bAuto || bMenuTest || FParse::Param(FCommandLine::Get(), TEXT("StormTouchTest")) ? TEXT("StormRunTest") : TEXT("StormRun");
	if (SaveSlot != TEXT("StormRun")) UGameplayStatics::DeleteGameInSlot(SaveSlot, 0);
	if (bMenuTest) DropTestGhosts();
	Save = UStormSave::LoadFrom(SaveSlot);
	StormPhone::Start();
	SetDrawScale();
	if (int32 Kind = 0; FParse::Value(FCommandLine::Get(), TEXT("StormBike="), Kind)) { Save->Bike = FMath::Clamp(Kind, 0, FBikeSpec::Count - 1); Save->Owned[(int32)ELook::Bike] |= 1 << Save->Bike; }
	if (FParse::Param(FCommandLine::Get(), TEXT("StormSport"))) { Save->Bike = 1; Save->Owned[(int32)ELook::Bike] |= 2; }
	// Tests can ride with every upgrade at a level.
	int32 Fitted = 0;
	if (bAuto && FParse::Value(FCommandLine::Get(), TEXT("StormUpgrades="), Fitted)) for (int32& L : Save->Levels) L = FMath::Clamp(Fitted, 0, FGarage::MaxLevel);
	ApplyVolume();
}

void AStormGameMode::Sound(const TCHAR* Name, float Volume, float Pitch)
{
	if (Audio) Audio->Play(Name, Volume, Pitch);
	if (bRecord) UE_LOG(LogTemp, Display, TEXT("STORM sound %s at %.2f"), Name, AutoTime);
}

void AStormGameMode::Restart()
{
	ClosePage();
	State = ERunState::Ready;
	Front = World->Job().Front;
	SecondWall = World->Job().SecondWall;
	Glass = 100.f;
	RunTime = S = Lat = StormAlpha = HitCooldown = StuckTime = StateTime = 0.f;
	Score = 0;
	SafeS = World->IsFree() ? World->PlaceS({ 4, 35.f }) : 1200.f;
	Face = SafeFace = 1.f;
	if (bAuto && !World->IsFree()) { float From = 0.f; if (FParse::Value(FCommandLine::Get(), TEXT("StormFrom="), From)) SafeS = From * 100.f; }
	LastHook = -99.f;
	Boost = 0.5f; // enough for a flying start
	DriftTime = Slipstream = ComboLeft = HornWait = 0.f;
	NextSign = Wrecks = 0;
	WreckTime = SmokeWait = ScrapeWait = 0.f;
	WarnAge = ZoneAge = 99.f;
	Warning.Empty();
	LastPlace = nullptr;
	Bike->Repair(100.f);
	Combo = Dropped = Missed = 0;
	Perfects = Tricks = Ducks = Dodges = Nears = BestCombo = GoalsMet = GoalsPaid = TrickPoints = TrickCount = Resets = 0;
	DriftSum = AirClock = 0.f;
	GoalAge = 99.f;
	NextStrike = FParse::Param(FCommandLine::Get(), TEXT("StormBolts")) ? 1.f : 8.f;
	World->StrikeIn = -1.f;
	bWantTrick = bTrickWas = bTrickFull = Bike->bTuck = false;
	TrickName.Empty();
	Pressure = 100.f;
	Grace = 6.f;
	WallS = SafeS - World->Job().WallBack;
	RivalS = SafeS + 700.f;
	RivalLat = -160.f;
	RivalSpeed = RivalLean = 0.f;
	bRivalAhead = true;
	SetFocus(false);
	World->ShowBike(World->Rival, RivalS, RivalLat, 0.f, 0.f, 0.f);
	ResetRiders();
	bWantBoost = false;
	PipeStart = -1.f;
	bSecondWall = bAtBeacon = false;
	BoomsDone = Stars = 0;
	bNewBest = false;
	Pay = FPay();
	Popup.Empty();
	FitBike();
	Bike->PlaceAt(World, SafeS);
	S = LastS = SafeS;
	World->SetStorm(0.f, 0.f);
	if (World->IsFree()) StartFree();
}

void AStormGameMode::Award(const FString& Name, int32 Points)
{
	if (bIntro) return;
	// Keep the tricks coming and each is worth more.
	Combo = ComboLeft > 0.f ? FMath::Min(Combo + 1, 5) : 1;
	ComboLeft = 2.8f;
	BestCombo = FMath::Max(BestCombo, Combo);
	Score += Points * Combo;
	Boost = FMath::Min(1.f, Boost + Points / 900.f);
	Sound(TEXT("S_Whoosh"), 1.0f, FMath::FRandRange(0.9f, 1.15f));
	// A small thing does not wipe out the news of a big one.
	if (!bPopupBad && PopupAge < 0.9f && Points < LastAward) return;
	LastAward = Points;
	Popup = Combo > 1 ? FString::Printf(TEXT("%s  +%d  x%d"), *Name, Points, Combo) : FString::Printf(TEXT("%s  +%d"), *Name, Points);
	bPopupBad = false;
	PopupAge = 0.f;
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM stunt: %s"), *Popup);
}

void AStormGameMode::Damage(float Amount)
{
	if (State != ERunState::Riding || Amount < 0.5f || bIntro) return;
	// Nothing to break unless there is a parcel in the sidecar.
	if (World->IsFree() && (Errand == INDEX_NONE || World->Errands()[Errand].Kind != EErrand::Carry)) { Combo = 0; ComboLeft = 0.f; return; }
	if (World->IsFree()) Amount *= 1.f + 0.6f * World->Errands()[Errand].Need;
	Amount *= World->Job().Fragile * Bike->Spec().Shake * FGarage::Breakage(Save->Level(EPart::Padding));
	Glass = FMath::Max(0.f, Glass - Amount);
	Pressure = FMath::Max(1.f, Pressure - Amount);
	Combo = 0;
	ComboLeft = 0.f;
	Popup = FString::Printf(TEXT("%s  -%d"), World->Job().Cargo, FMath::RoundToInt(Amount));
	bPopupBad = true;
	PopupAge = 0.f;
	Sound(TEXT("S_Glass"), FMath::GetMappedRangeValueClamped(FVector2f(1.f, 18.f), FVector2f(0.35f, 1.f), Amount), FMath::FRandRange(0.92f, 1.08f));
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM damage: -%.1f at %.0f m, glass %.0f"), Amount, S / 100.f, Glass);
	if (Glass > 0.f) return;
	if (World->IsFree()) EndErrand(false, TEXT("The parcel is broken. They will find another if you go back"));
	else Finish(ERunState::Lost, World->Job().Broken);
}

void AStormGameMode::Finish(ERunState Result, const FString& Why)
{
	if (State == ERunState::Won || State == ERunState::Lost || bIntro) return;
	ClosePage();
	State = Result;
	StateTime = 0.f;
	SetFocus(false);
	LossReason = Why;
	if (Result == ERunState::Won)
	{
		World->LightBeacon();
		Sound(TEXT("S_Beacon"));
		// Settle the bonuses before the prizes for arriving go into the score.
		for (int32 i = 0; i < World->Job().Goals.Num(); ++i) if (GoalMet(World->Job().Goals[i])) GoalsMet |= 1 << i;
		FBestRide& Done = Save->Best[Delivery];
		GoalsPaid = GoalsMet & ~Done.Goals;
		Done.Goals |= GoalsMet;
		const int32 Stunts = Score, Before = Save->Best[Delivery].Stars;
		Score += FMath::RoundToInt(Glass) * 10;
		Stars = World->Job().StarsFor(RunTime, Glass, Bike->Spec().TargetScale);
		Score += Stars * 250;
		KeepGhost();
		bFirstWin = Before == 0;
		bNewBest = Save->Record(Delivery, Stars, RunTime, Glass, Score);
		FPay P = FPay::ForWin(Delivery, Glass, Stunts, Stars, Before);
		// A bigger load pays better. What is only ever won once stays the same.
		P.Fee = FMath::RoundToInt(P.Fee * Bike->Spec().Pay);
		P.Cargo = FMath::RoundToInt(P.Cargo * Bike->Spec().Pay);
		P.Stars = FMath::RoundToInt(P.Stars * Bike->Spec().Pay);
		P.Bonus = FPay::PerGoal * FMath::CountBits(GoalsPaid);
		PayOut(P);
	}
	else { PayOut(FPay::ForLoss(S / World->BeaconS())); Sound(TEXT("S_Lost")); }
}

void AStormGameMode::Recover(bool bPenalty)
{
	++Recoveries;
	++Resets;
	StuckTime = 0.f;
	PipeStart = -1.f;
	Bike->PlaceAt(World, SafeS, 0.f, SafeFace < 0.f);
	S = LastS = SafeS;
	TrickPoints = TrickCount = 0;
	TrickName.Empty();
	AirClock = 0.f;
	// Put back on the road, but not into the mouth of the storm wall.
	WallS = FMath::Min(WallS, SafeS - 7000.f);
	HitCooldown = 1.f;
	Grace = 5.f;
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM recover at %.0f m"), SafeS / 100.f);
	if (bPenalty) Damage(10.f);
}

void AStormGameMode::UpdateBike(float Dt)
{
	STORM_COST("UpdateBike");
	ScrapeWait = FMath::Max(0.f, ScrapeWait - Dt);
	WarnAge += Dt;
	ZoneAge += Dt;
	const float Bad = Bike->Ruin();
	SmokeWait -= Dt;
	{
		// Smoother in the works and on the dam, rougher on broken stone and up on the pavement.
		const EZone Z = World->ZoneAt(S);
		const float Kerb = FMath::Clamp((FMath::Abs(Lat) - World->HalfWidth(S)) / 60.f, 0.f, 1.f);
		Bike->Rough = FMath::Lerp(Z == EZone::Quarry ? 0.8f : Z == EZone::Market || Z == EZone::Steps || Z == EZone::Alley ? 0.5f : 0.22f, 1.f, Kerb) * (1.f - 0.5f * World->SnowNow);
		// Dust, or spray off a wet road, from a tyre that has let go.
		SkidWait -= Dt;
		if (Bike->Skid > 0.45f && SkidWait <= 0.f && !Bike->IsAirborne() && FMath::Abs(Bike->ForwardCms()) > 500.f) { SkidWait = 0.07f; World->Smoke(Bike->TailAt(), Bike->GetVelocity() * 0.35f + FVector(0, 0, 60.f), 0.08f); }
	}
	if (Bad > 0.35f && SmokeWait <= 0.f) { SmokeWait = FMath::Lerp(0.22f, 0.07f, Bad); World->Smoke(Bike->EngineAt(), Bike->GetVelocity() * 0.25f, FMath::Clamp(Bad * 1.3f - 0.4f, 0.f, 1.f)); }
	for (const TPair<FVector, EPiece>& N : World->Noise)
	{
		const bool bTrain = N.Value == EPiece::Train, bFell = N.Value == EPiece::Wreck;
		if (Audio) Audio->PlayAt(bFell ? TEXT("S_Crash") : bTrain || N.Value == EPiece::PullOut ? TEXT("S_Horn") : TEXT("S_Rattle"), N.Key, bFell ? 1.3f : 1.1f, bFell ? 0.55f : bTrain ? 0.55f : 0.8f);
	}
	if (State != ERunState::Riding) return;
	if (const TCHAR* Z = World->PlaceName(S); Z != LastPlace) { LastPlace = Z; ZoneAge = 0.f; }
	while (World->Signs.IsValidIndex(NextSign) && World->Signs[NextSign].Key < S) ++NextSign;
	if (World->Signs.IsValidIndex(NextSign) && World->Signs[NextSign].Key - S < FMath::Max(Bike->ForwardCms() * 4.f, 6500.f)) { Warning = AStormWorld::PieceWarning(World->Signs[NextSign].Value); WarnAge = 0.f; }
	{ FVector P, T, R; World->Sample(S, P, T, R); Bike->RoadDir = T.GetSafeNormal2D() * Face;
		// Somebody turning round or taking a corner on purpose is left to it.
		if (World->IsFree() && (World->NearCrossing(S, 0.f) || FMath::Abs(Bike->ForwardCms()) < 800.f || FVector::DotProduct(Bike->GetActorForwardVector(), Bike->RoadDir) < 0.7f)) Bike->RoadDir = FVector::ZeroVector; }
	if (WreckTime > 0.f)
	{
		WreckTime -= Dt;
		if (WreckTime <= 0.f)
		{
			Bike->Condition = 45.f;
			Recover(false);
			Damage(12.f);
		}
	}
	else if (Bike->Condition <= 0.f)
	{
		++Wrecks;
		WreckTime = 1.9f;
		Bike->Wreck();
		World->Crash(Bike->GetActorLocation(), Bike->GetVelocity(), 1.f);
		Popup = FString::Printf(TEXT("THE %s IS WRECKED"), Bike->Spec().Called()); bPopupBad = true; PopupAge = 0.f;
		if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM wrecked at %.0f m"), S / 100.f);
	}
}

void AStormGameMode::ReadInput()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || bAuto || bIntro || bScene) return;
	if (IsMenu() || LoadNext != INDEX_NONE) { Bike->SetControls(0.f, Bike->ForwardCms() > 60.f ? 1.f : 0.f, 0.f, true); return; }
	auto Down = [PC](const FKey& A, const FKey& B) { return PC->IsInputKeyDown(A) || PC->IsInputKeyDown(B) ? 1.f : 0.f; };
	const float Throttle = FMath::Max(Down(EKeys::W, EKeys::Up), PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis));
	const float Brake = FMath::Max(Down(EKeys::S, EKeys::Down), PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis));
	float Stick = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
	if (FMath::Abs(Stick) < 0.15f) Stick = 0.f;
	const float Steer = Down(EKeys::D, EKeys::Right) - Down(EKeys::A, EKeys::Left) + Stick + TouchSteer;
	if (Down(EKeys::W, EKeys::A) + Down(EKeys::S, EKeys::D) + Down(EKeys::Up, EKeys::Down) > 0.f) bPad = false;
	else if (Stick != 0.f || PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) > 0.1f) bPad = true;
	const bool bOver = State == ERunState::Won || State == ERunState::Lost;
	if (State == ERunState::Ready && Throttle > 0.1f) SetOff();
	if (bOver) Bike->SetControls(0.f, Bike->ForwardCms() > 60.f ? 1.f : 0.f, 0.f, true);
	else
	{
		// On the ground this key slides the back wheel; in the air it starts a trick, and the way you lean picks which.
		bWantTrick = Down(EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Right) > 0.f;
		WantSide = Steer;
		bWantFlip = Brake > 0.3f;
		Bike->SetControls(Throttle, Brake, Bike->Trick == ETrick::None ? Steer : 0.f, bWantTrick);
	}
	Bike->bTuck = !bOver && Down(EKeys::C, EKeys::Gamepad_RightThumbstick) > 0.f;

	bWantBoost = Down(EKeys::LeftShift, EKeys::Gamepad_RightShoulder) > 0.f;
	bWantFocus = Down(EKeys::LeftControl, EKeys::Gamepad_LeftShoulder) > 0.f;
	if (PC->WasInputKeyJustPressed(EKeys::H) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Left)) SoundHorn();
	if (bAtBeacon && (PC->WasInputKeyJustPressed(EKeys::E) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom))) Finish(ERunState::Won);
	if (World->IsFree() && State == ERunState::Riding)
	{
		if (Errand == INDEX_NONE && NearErrand != INDEX_NONE && (PC->WasInputKeyJustPressed(EKeys::E) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom))) StartErrand(NearErrand);
		else if (Errand != INDEX_NONE && (PC->WasInputKeyJustPressed(EKeys::Q) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Down))) EndErrand(false, TEXT("Given up"));
	}
	if (World->IsFree() && (PC->WasInputKeyJustPressed(EKeys::M) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Up))) bBigMap = !bBigMap;
	if (PC->WasInputKeyJustPressed(EKeys::R) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Top))
	{
		if (bOver) StartDelivery(Delivery);
		else if (State == ERunState::Riding) Recover(true);
	}
}

void AStormGameMode::SetOff()
{
	const float At = Needle();
	State = ERunState::Riding;
	if (At < NeedleFrom || At > NeedleTo) return;
	++Perfects;
	Award(TEXT("PERFECT START"), 200);
	Boost = 1.f;
	Bike->Shove(1300.f);
	Sound(TEXT("S_Boost"), 1.f, 0.85f);
}

float AStormGameMode::GoalNow(const FGoal& X) const
{
	switch (X.Kind)
	{
	case EGoal::Perfect: return Perfects;
	case EGoal::Tricks: return Tricks;
	case EGoal::Ducks: return Ducks;
	case EGoal::Dodges: return Dodges;
	case EGoal::Near: return Nears;
	case EGoal::Drift: return DriftSum;
	case EGoal::Combo: return BestCombo;
	case EGoal::Score: return Score;
	case EGoal::Cargo: return Glass;
	default: return Resets + Wrecks == 0 ? 1.f : 0.f;
	}
}

void AStormGameMode::UpdateTricks(float Dt)
{
	const bool bPress = bWantTrick && !bTrickWas;
	bTrickWas = bWantTrick;
	TrickAsked = bPress ? 0.f : TrickAsked + Dt;
	AirClock = Bike->IsAirborne() ? AirClock + Dt : 0.f;
	if (Bike->Spec().bCar) return;
	if (AirClock <= 0.f || State != ERunState::Riding) { if (!Bike->IsAirborne()) Bike->Trick = ETrick::None; Bike->TrickPose = 0.f; return; }
	if (Bike->Trick == ETrick::None)
	{
		// Pressed in the air, or in the last moment before take-off, but not held over from a slide.
		if (TrickAsked > 0.28f || !bWantTrick || Bike->IsTipped()) return;
		TrickAsked = 9.f;
		Bike->Trick = bWantFlip ? ETrick::Flip : WantSide < -0.4f ? ETrick::WhipLeft : WantSide > 0.4f ? ETrick::WhipRight : ETrick::Superman;
		Bike->TrickPose = 0.f;
		bTrickFull = false;
		Sound(TEXT("S_Whoosh"), 0.7f, 0.8f);
	}
	const bool bFlip = Bike->Trick == ETrick::Flip;
	if (bFlip) Bike->TrickPose += Dt / 0.72f;
	else Bike->TrickPose = FMath::Clamp(Bike->TrickPose + (bWantTrick ? 4.8f : -5.5f) * Dt, 0.f, 1.f);
	if (Bike->TrickPose >= 1.f && !bTrickFull)
	{
		bTrickFull = true;
		TrickPoints += bFlip ? 450 : 200;
		++TrickCount;
		TrickName += (TrickName.IsEmpty() ? TEXT("") : TEXT(" + ")) + FString(bFlip ? TEXT("BACKFLIP") : Bike->Trick == ETrick::Superman ? TEXT("SUPERMAN") : TEXT("WHIP"));
	}
	// Holding it out is worth more, and leaves less time to get back on.
	if (bTrickFull && !bFlip && bWantTrick) TrickPoints += FMath::RoundToInt(400.f * Dt);
	if (bFlip ? Bike->TrickPose >= 1.f : !bWantTrick && Bike->TrickPose <= 0.f) { Bike->Trick = ETrick::None; Bike->TrickPose = 0.f; }
}

bool AStormGameMode::LandTrick(float Air)
{
	const bool bFlip = Bike->Trick == ETrick::Flip;
	const bool bBad = Bike->Trick != ETrick::None && (bFlip ? Bike->TrickPose > 0.10f && Bike->TrickPose < 0.86f : Bike->TrickPose > 0.45f);
	if (bFlip && !bBad && Bike->TrickPose >= 0.86f && !bTrickFull) { TrickPoints += 450; ++TrickCount; TrickName += (TrickName.IsEmpty() ? TEXT("") : TEXT(" + ")) + FString(TEXT("BACKFLIP")); }
	Bike->Trick = ETrick::None;
	Bike->TrickPose = 0.f;
	const int32 Points = TrickPoints + FMath::RoundToInt(Air * 20.f) * 10, Count = TrickCount;
	const FString Name = TrickName;
	TrickPoints = TrickCount = 0;
	TrickName.Empty();
	if (bBad)
	{
		Bike->Knock(0.7f, 0.6f);
		Bike->Hurt(10.f);
		World->Crash(Bike->GetActorLocation() - FVector(0, 0, 40.f), Bike->GetVelocity(), 0.5f);
		Sound(TEXT("S_Crash"), 0.6f, 0.9f);
		Damage(9.f);
		if (State == ERunState::Riding) { Popup = TEXT("BAD LANDING"); bPopupBad = true; PopupAge = 0.f; }
		if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM bad landing at %.0f m"), S / 100.f);
		return true;
	}
	if (Count == 0) return false;
	Tricks += Count;
	Award(Name, Points);
	return true;
}

void AStormGameMode::UpdateDangers(float Dt)
{
	STORM_COST("UpdateDangers");
	// Beams at head height.
	for (const float At : World->Lows)
	{
		if (LastS >= At || S < At || S - LastS > 3000.f || FMath::Abs(Lat) > World->HalfWidth(At) + 20.f) continue;
		if (Bike->Tucked > 0.55f) { ++Ducks; Award(TEXT("DUCKED"), 150); continue; }
		const bool bCar = Bike->Spec().bCar;
		const FVector Head = Bike->GetActorLocation() + FVector(0, 0, bCar ? 135.f : 100.f);
		World->Crash(Head, Bike->GetVelocity(), 0.45f);
		Sound(TEXT("S_Crash"), 0.7f, 1.15f);
		Bike->Knock(0.6f, 0.5f);
		Bike->Hurt(5.f);
		HitCooldown = 1.f;
		Damage(bCar ? 6.f : 9.f);
		if (State != ERunState::Riding) return;
		Popup = bCar ? TEXT("THE ROOF HIT THE BEAM") : TEXT("DUCK UNDER THE BEAMS"); bPopupBad = true; PopupAge = 0.f;
		if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM beam hit at %.0f m"), S / 100.f);
	}
	LastS = S;

	for (int32 i = 0; i < World->Job().Goals.Num(); ++i)
	{
		const FGoal& X = World->Job().Goals[i];
		if ((GoalsMet & (1 << i)) || X.Kind >= EGoal::Cargo || !GoalMet(X)) continue;
		GoalsMet |= 1 << i;
		GoalSay = X.Say();
		GoalAge = 0.f;
		Sound(TEXT("S_Horn"), 0.35f, 2.f);
		if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM bonus done: %s"), *GoalSay);
	}
	GoalAge += Dt;

	// Lightning, once the storm is overhead or it is raining hard.
	const EZone Zone = World->ZoneAt(S);
	const bool bOpen = Zone != EZone::Pipe && Zone != EZone::Hall && (StormAlpha > 0.32f || FParse::Param(FCommandLine::Get(), TEXT("StormBolts")) || World->RainNow > 0.6f);
	if (World->StrikeIn < 0.f && bOpen && Grace <= 0.f)
	{
		NextStrike -= Dt;
		const float Ahead = S + FMath::Max(Bike->ForwardCms(), 900.f) * AStormWorld::StrikeWarn;
		// Never on top of a barrier, a jump or the beacon: one thing to deal with at a time.
		bool bFair = NextStrike <= 0.f && !Bike->IsAirborne() && Ahead < World->BeaconS() - 6000.f && World->ZoneAt(Ahead) != EZone::Pipe && World->ZoneAt(Ahead) != EZone::Hall;
		if (bFair && World->BarrierBetween(S - 1000.f, Ahead + 5000.f)) bFair = false;
		for (const FJump& J : World->Job().Jumps) if (const float At = World->GetStretches()[J.Stretch].From + J.At; At > S - 3000.f && At < Ahead + 4000.f) bFair = false;
		for (const FPickup& X : World->Pickups) if (X.Kind == EPickup::Drop && !X.bDone && X.S > S && X.S < Ahead + 4500.f) bFair = false;
		if (bFair)
		{
			const float Room = World->HalfWidth(Ahead) - 60.f, Aim = FMath::Clamp(Lat + FMath::FRandRange(-110.f, 110.f), -Room, Room);
			// There has to be a clear way round it on at least one side.
			bool bWay = false;
			for (const float D : { -1.f, 1.f })
			{
				const float Y = Aim + D * (AStormWorld::StrikeReach + 130.f);
				bWay |= FMath::Abs(Y) < Room && !World->Obstacles.ContainsByPredicate([&](const FObstacle& O) { return FMath::Abs(O.S - Ahead) < 1200.f && FMath::Abs(O.Lat - Y) < O.Radius + 100.f; });
			}
			if (!bWay) { NextStrike = 0.4f; return; }
			NextStrike = FMath::FRandRange(6.f, 10.f) * (World->Job().Wall > 0.f ? 2.2f : 1.f);
			World->CallStrike(Ahead, Aim);
			Sound(TEXT("S_Rattle"), 0.6f, 0.6f);
			if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM lightning called at %.0f m"), Ahead / 100.f);
		}
	}
	if (World->UpdateStrike(Dt)) StrikeLanded();
}

void AStormGameMode::StrikeLanded()
{
	Sound(TEXT("S_Thunder"));
	const float Off = FVector2D(World->StrikeS - S, World->StrikeLat - Lat).Size();
	if (Off < AStormWorld::StrikeReach)
	{
		Bike->Knock(0.7f, 0.55f);
		Bike->Hurt(16.f);
		Damage(10.f);
		if (State == ERunState::Riding) { Popup = TEXT("STRUCK BY LIGHTNING"); bPopupBad = true; PopupAge = 0.f; }
	}
	// The air is full of it: close by, some goes into the boost.
	else if (Off < 1100.f) { ++Dodges; Award(TEXT("DODGED LIGHTNING"), 250); }
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM lightning landed %.0f away"), Off);
}

/** What the music should be doing: calm in the menus, moving on the road, and the storm on top as it closes in. */
void AStormGameMode::SetMusic()
{
	if (!Audio) return;
	const bool bRide = State == ERunState::Riding && !IsMenu(), bFree = World->IsFree();
	float Drive = 0.f, Tense = 0.f;
	if (bRide && bFree)
	{
		Drive = Errand != INDEX_NONE || IsSquall() ? 1.f : FMath::Clamp((FMath::Abs(Bike->SpeedKmh()) - 25.f) / 50.f, 0.f, 0.55f);
		if (IsRace()) Tense = 0.4f;
		else Tense = Squall == ESquall::Coming ? 0.15f + 0.6f * SquallClock / SquallLimit : Squall == ESquall::Raging ? (bCovered ? 0.6f : 1.f) : 0.f;
		if (bCovered && IsSquall()) Drive = 0.3f;
	}
	else if (bRide)
	{
		Drive = 1.f;
		Tense = FMath::Max3(FMath::Clamp(StormAlpha * 1.7f, 0.f, 1.f), FMath::Clamp(1.f - Front / 25.f, 0.f, 1.f) * 0.7f, NearRaider() ? 0.5f : 0.f);
	}
	Audio->Drive = Drive;
	Audio->Tense = Tense;
	// Eli's song is in another key, so the riding music makes way for it.
	Audio->MusicLevel = bIntro || bScene ? 0.f : FMath::Square(Save->Music / 8.f) * (PageNow != INDEX_NONE ? 0.06f : 1.f);
	Audio->Quiet = bScene || bEnding;
}

void AStormGameMode::UpdateRiding(float Dt)
{
	STORM_COST("UpdateRiding");
	const EZone Zone = World->ZoneAt(S);
	Bike->GripScale = 1.f - (0.16f * World->RainNow + 0.30f * World->SnowNow) * Bike->Spec().Weather * FGarage::WetLoss(Save->Level(EPart::Tyres));
	const bool bRiding = State == ERunState::Riding;
	// Standing water, just where it can be seen: less to hold on to, and it drags.
	Bike->Puddle = bRiding && !Bike->IsAirborne() ? World->PuddleAt(Bike->GetActorLocation(), S) : 0.f;
	Bike->GripScale *= 1.f - 0.24f * Bike->Puddle * FMath::Min(Bike->Spec().Weather, 1.f);
	if (Bike->Puddle > 0.35f && Bike->ForwardCms() > 700.f && SkidWait <= 0.f) { SkidWait = 0.05f; World->Splash(Bike->TailAt(), Bike->GetVelocity() * 0.3f, Bike->Puddle); }

	// The wind leans on the rider, hardest in the gusts, and there is no wall to hide behind on the conduit.
	FVector P, T, R;
	World->Sample(S, P, T, R);
	const float Gust = FMath::Max(0.f, World->WindNow - 0.45f) / 0.55f;
	bGust = bRiding && Gust > 0.35f;
	GustSide = FMath::Sign(FVector::DotProduct(R, AStormWorld::WindDir()));
	Bike->WindPush = bRiding && !Bike->IsAirborne() ? R * FMath::Sign(FVector::DotProduct(R, AStormWorld::WindDir())) * Gust * Bike->Spec().Wind * (Zone == EZone::Pipe ? 420.f : 620.f) * FMath::Clamp(Bike->ForwardCms() / 1200.f, 0.f, 1.f) : FVector::ZeroVector;
	// So does a lorry going by: its nose pushes the air out of the way, its tail pulls it back in.
	if (bRiding && !Bike->IsAirborne()) for (const FTruck& K : World->Trucks)
	{
		const float Along = (K.S - S) * Face / (K.HalfLong() + 220.f), Apart = FMath::Abs(K.Lat - Lat) - K.Wide() - Bike->Spec().Half;
		if (FMath::Abs(Along) > 1.f || Apart > 220.f) continue;
		const float Rush = FMath::Clamp(FMath::Abs(Bike->ForwardCms() - K.Dir * K.Speed * Face) / 3000.f, 0.f, 1.2f);
		Bike->WindPush += R * FMath::Sign(Lat - K.Lat) * FMath::Sin(PI * Along) * (1.f - FMath::Max(Apart, 0.f) / 220.f) * Rush * Rush * 700.f * (K.bCar ? 0.4f : 1.f) * Bike->Spec().Wind;
	}
	// A hard knock can hook the bike under a truck's tail. Let it drop back rather than be dragged along.
	bool bHooked = false;
	float Pull = 0.f;
	for (const FTruck& K : World->Trucks) if (const float Gap = (K.S - S) * Face; bRiding && Gap > 0.f && Gap < K.HalfLong() + Bike->Spec().Long + 54.f && FMath::Abs(K.Lat - Lat) < K.Wide() + Bike->Spec().Half - 2.f && FMath::Abs(Bike->ForwardCms() - K.Dir * K.Speed * Face) < 220.f) { bHooked = true; Pull = K.Dir * K.Speed * Face; }
	HookedTime = bHooked ? HookedTime + Dt : 0.f;
	if (HookedTime > 0.6f)
	{
		HookedTime = Boost = 0.f;
		// Wedged against the same truck again: lift the bike clear instead of knocking it back and forth.
		const bool bAgain = RunTime - LastHook < 6.f;
		LastHook = RunTime;
		HitCooldown = 1.2f;
		if (bAgain) { UE_LOG(LogTemp, Display, TEXT("STORM lifted clear at %.0f m"), S / 100.f); LastHook = -99.f; Recover(false); return; }
		Cast<UPrimitiveComponent>(Bike->GetRootComponent())->SetPhysicsLinearVelocity(T * Face * (Pull - 750.f));
		UE_LOG(LogTemp, Display, TEXT("STORM unhook at %.0f m"), S / 100.f);
	}
	if (!bRiding) { Bike->Boost = 0.f; bWantBoost = bWantFocus = false; Slipstream = Bike->Draft = Bike->Puddle = 0.f; SetFocus(false); return; }

	// Sliding the back end charges the boost.
	const bool bDrift = !Bike->IsAirborne() && Bike->SlideCms() > 260.f && Bike->ForwardCms() > 900.f;
	if (bDrift) { DriftTime += Dt; DriftSum += Dt; DriftRest = 0.f; Boost = FMath::Min(1.f, Boost + 0.30f * Dt); }
	// Swinging from one side to the other is still the same slide.
	else if ((DriftRest += Dt) > 0.35f || HitCooldown > 0.f) { if (DriftTime > 0.7f && HitCooldown <= 0.f) Award(FString::Printf(TEXT("DRIFT %.1f S"), DriftTime), FMath::RoundToInt(DriftTime * 10.f) * 10); DriftTime = 0.f; }

	// So does sitting in the still air behind a truck that is going your way.
	bool bBehind = false;
	for (const FTruck& K : World->Trucks) if (K.Dir * Face > 0.f && (K.S - S) * Face > K.HalfLong() + 162.f && (K.S - S) * Face < 2000.f && FMath::Abs(K.Lat - Lat) < 150.f && Bike->ForwardCms() > 500.f) bBehind = true;
	if (World->Job().Rival > 0.f && RivalS - S > 250.f && RivalS - S < 1500.f && FMath::Abs(RivalLat - Lat) < 120.f && Bike->ForwardCms() > 500.f) bBehind = true;
	if (bBehind)
	{
		const float Was = Slipstream;
		Slipstream += Dt;
		Boost = FMath::Min(1.f, Boost + 0.35f * Dt);
		if (Was < 0.5f && Slipstream >= 0.5f) Award(TEXT("SLIPSTREAM"), 100);
	}
	else Slipstream = 0.f;
	Bike->Draft = FMath::FInterpTo(Bike->Draft, bBehind ? 1.f : 0.f, Dt, bBehind ? 2.f : 3.5f);

	const float Drain = FGarage::BoostDrain(Save->Level(EPart::Tank));
	const bool bGo = bWantBoost && (Bike->Boost > 0.f ? Boost > 0.f : Boost > 0.2f);
	if (bGo && Bike->Boost <= 0.f) { ++Boosts; Sound(TEXT("S_Boost"), 0.9f); }
	Bike->Boost = bGo ? 1.f : 0.f;
	if (bGo) Boost = FMath::Max(0.f, Boost - 0.38f * Drain * Dt);

	// Concentration: the world slows, the boost drains instead. Costs are in real seconds.
	const float Slow = bFocus ? 0.5f : 1.f;
	const bool bThink = bWantFocus && !bGo && Boost > (bFocus ? 0.f : 0.12f);
	if (bThink) Boost = FMath::Max(0.f, Boost - 0.26f * Drain * Dt / Slow);
	SetFocus(bThink);
}

void AStormGameMode::SetFocus(bool bOn)
{
	if (bOn == bFocus) return;
	bFocus = bOn;
	if (bOn) { ++Focuses; Sound(TEXT("S_Whoosh"), 0.8f, 0.55f); }
	UGameplayStatics::SetGlobalTimeDilation(this, bOn ? 0.5f : 1.f);
}

void AStormGameMode::SoundHorn()
{
	if (HornWait > 0.f || State != ERunState::Riding) return;
	HornWait = 2.2f;
	World->HornTime = 1.3f;
	++Horns;
	Sound(TEXT("S_Horn"), 0.7f, 1.45f);
}

void AStormGameMode::UpdateMission(float Dt)
{
	STORM_COST("UpdateMission");
	const FDelivery& Job = World->Job();
	const float Quick = 1.f / Bike->Spec().TargetScale;
	Grace = FMath::Max(0.f, Grace - Dt);
	HornWait = FMath::Max(0.f, HornWait - Dt);
	ComboLeft = FMath::Max(0.f, ComboLeft - Dt);
	if (ComboLeft <= 0.f) Combo = 0;
	if (World->IsFree()) { UpdateFree(Dt); return; }

	for (FPickup& X : World->Pickups)
	{
		if (X.bDone || X.S > S + 140.f) continue;
		const float Off = FMath::Abs(X.Lat - Lat);
		if (X.Kind == EPickup::Drop)
		{
			if (X.S > S) continue;
			const bool bGot = Off < 175.f;
			World->Take(X, bGot);
			if (bGot) { ++Dropped; Award(FString::Printf(TEXT("HANDED OVER %d / %d"), Dropped, Job.Drops - Job.DropsSpare), 200); }
			else
			{
				++Missed;
				Popup = TEXT("GATE MISSED"); bPopupBad = true; PopupAge = 0.f;
				if (Missed > Job.DropsSpare) { Finish(ERunState::Lost, TEXT("TOO MANY GATES MISSED")); return; }
			}
			if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM gate %s at %.0f m, off by %.0f"), bGot ? TEXT("made") : TEXT("missed"), S / 100.f, Off);
			continue;
		}
		if (S - X.S > 200.f || Off > 125.f) continue;
		World->Take(X, true);
		++Taken;
		bPopupBad = false;
		PopupAge = 0.f;
		if (X.Kind == EPickup::Repair) Bike->Repair(35.f);
		if (X.Kind == EPickup::Boost) { Boost = FMath::Min(1.f, Boost + 0.5f); Popup = TEXT("BOOST CAN"); Sound(TEXT("S_Boost"), 0.5f, 1.4f); }
		else { Glass = FMath::Min(100.f, Glass + 12.f); Popup = FString::Printf(TEXT("%s AND %s REPAIRED"), Job.Cargo, Bike->Spec().Called()); Sound(TEXT("S_Rattle"), 0.8f, 1.3f); }
	}

	if (Job.Rival > 0.f)
	{
		// The rival rides to win but is only human: a little quicker when behind, a little slower when far ahead.
		const float Pace = Job.Rival * Quick * FMath::Clamp(1.f - (RivalS - S) / 45000.f, 0.82f, 1.08f);
		RivalSpeed = FMath::FInterpConstantTo(RivalSpeed, Pace, Dt, 900.f);
		RivalS = FMath::Min(RivalS + RivalSpeed * Dt, World->BeaconS());
		const float Best = SteerClear(RivalS, RivalLat, RivalSpeed, 0.f, 0.15f, true);
		const float Shift = FMath::Clamp((Best - RivalLat) * 2.2f, -520.f, 520.f);
		RivalLat += Shift * Dt;
		RivalLean = FMath::FInterpTo(RivalLean, Shift * 0.055f, Dt, 6.f);
		World->ShowBike(World->Rival, RivalS, RivalLat, RivalSpeed, RivalLean, Dt);
		const bool bAheadNow = RivalS > S + (bRivalAhead ? -150.f : 150.f);
		if (bAheadNow != bRivalAhead)
		{
			bRivalAhead = bAheadNow;
			if (!bAheadNow) Award(TEXT("OVERTAKE"), 300);
			else { Popup = TEXT("THE RIVAL IS PAST YOU"); bPopupBad = true; PopupAge = 0.f; }
		}
		if (RivalS >= World->BeaconS() - 400.f && !bAtBeacon) { Finish(ERunState::Lost, TEXT("THE RIVAL GOT THERE FIRST")); return; }
	}

	if (Job.Wall > 0.f)
	{
		if (RunTime > 4.f) WallS += Job.Wall * Quick * Dt;
		// It never falls so far back that the rider can forget it.
		WallS = FMath::Max(WallS, S - 16000.f);
		if (WallS > S && !bAtBeacon)
		{
			Glass = FMath::Max(0.f, Glass - 9.f * Dt);
			if (Glass <= 0.f) { Finish(ERunState::Lost, TEXT("THE STORM WALL CAUGHT YOU")); return; }
		}
	}

	if (Job.KeepKmh > 0.f && S < World->BeaconS() - 9000.f)
	{
		const bool bSlow = Bike->SpeedKmh() < Job.KeepKmh * Quick;
		if (!bSlow) Pressure = FMath::Min(100.f, Pressure + 7.f * Dt);
		else if (Grace <= 0.f) Pressure -= 10.f * Dt;
		if (Pressure <= 0.f) Finish(ERunState::Lost, TEXT("THE LAMP HAS GONE OUT"));
	}
}

void AStormGameMode::CheckStunts()
{
	STORM_COST("CheckStunts");
	const float Kmh = Bike->SpeedKmh();
	// Streets are ridden more than once, so what was passed counts again later.
	if (World->IsFree())
	{
		// A sixteenth of them each frame: nobody comes back that soon.
		constexpr int32 Turns = 16;
		StuntTurn = (StuntTurn + 1) % Turns;
		for (int32 i = StuntTurn; i < World->Obstacles.Num(); i += Turns) if (FObstacle& O = World->Obstacles[i]; FMath::Abs(O.S - S) > 6000.f && O.Radius != 130.f && O.Radius != 95.f) O.bScored = false;
		for (const FTruck& K : World->Trucks) if (FMath::Abs(K.S - S) > 6000.f) World->Obstacles[K.FirstObstacle].bScored = false;
		for (int32 i = StuntTurn; i < World->Walkers.Num(); i += Turns) if (FMath::Abs(World->Walkers[i].S - S) > 6000.f) World->Walkers[i].bScored = false;
	}
	if (Kmh > 38.f && !Bike->IsAirborne())
	{
		for (FObstacle& O : World->Obstacles)
		{
			if (O.bScored || FMath::Abs(O.S - S) > 160.f) continue;
			const float Gap = FMath::Abs(O.Lat - Lat) - O.Radius - Bike->Spec().Half;
			O.bScored = true;
			if (Gap < 130.f && HitCooldown <= 0.f && ++Nears) Award(O.bBig ? TEXT("CLOSE PASS") : TEXT("NEAR MISS"), O.bBig ? 150 : 120);
		}
		for (FWalker& W : World->Walkers)
		{
			if (W.bScored || FMath::Abs(W.S - S) > 90.f || FMath::Abs(W.Lat - Lat) > 190.f) continue;
			W.bScored = true;
			// The streets are full: a knot of people counts once.
			if (PopupAge > 1.2f) { ++Nears; Award(TEXT("NEAR MISS"), 120); }
		}
	}
	if (World->Booms.IsValidIndex(BoomsDone) && S > World->Booms[BoomsDone])
	{
		++BoomsDone;
		if (Kmh > 40.f) Award(TEXT("UNDER THE BOOM"), 200);
	}
	if (World->ZoneAt(S) == EZone::Pipe)
	{
		if (PipeStart < 0.f) PipeStart = S;
		if (S - PipeStart > 10000.f) { PipeStart = S; Award(TEXT("HELD THE CONDUIT"), 150); }
	}
	else PipeStart = -1.f;
}

void AStormGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!World)
	{
		for (TActorIterator<AStormWorld> It(GetWorld()); It; ++It) World = *It;
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		Bike = PC ? Cast<ASidecarBike>(PC->GetPawn()) : nullptr;
		if (!World || !World->IsBuilt() || !Bike) { World = nullptr; return; }
		Bike->OnLanded = [this](float Air, float Fall)
		{
			if (State != ERunState::Riding) return;
			++Jumps;
			Sound(TEXT("S_Land"), FMath::Clamp(Fall / 700.f, 0.25f, 1.f));
			if (Fall > 250.f) Sound(TEXT("S_Rattle"), 0.7f);
			if (bAuto && Air > 0.35f) UE_LOG(LogTemp, Display, TEXT("STORM landed at %.0f m after %.2f s, fall %.0f, trick %d"), S / 100.f, Air, Fall, TrickCount);
			if (WreckTime > 0.f) return;
			const bool bTrick = LandTrick(Air);
			if (!bTrick && Air > 0.7f) Award(FString::Printf(TEXT("AIR %.1f S"), Air), FMath::RoundToInt(Air * 20.f) * 10);
			// A trick landed clean takes the sting out of the drop.
			if (Fall > 650.f && !bTrick) Damage((Fall - 650.f) * 0.022f);
			HitCooldown = FMath::Max(HitCooldown, 0.25f);
		};
		Bike->OnScrape = [this](const FVector& At)
		{
			if (State != ERunState::Riding || ScrapeWait > 0.f) return;
			ScrapeWait = 0.05f;
			World->Crash(At, Bike->GetVelocity(), 0.08f);
			Bike->Hurt(0.12f * FGarage::Breakage(Save->Level(EPart::Padding)));
		};
		Bike->OnImpact = [this](float DeltaV, const FVector& At)
		{
			World->Crash(At, Bike->GetVelocity(), FMath::Clamp((DeltaV - 200.f) / 1600.f, 0.12f, 1.f));
			if (State == ERunState::Riding && WreckTime <= 0.f) Bike->Hurt(FMath::Clamp((DeltaV - 220.f) * 0.020f, 1.f, 55.f) * FGarage::Breakage(Save->Level(EPart::Padding)));
			if (HitCooldown > 0.f) return;
			HitCooldown = 0.6f;
			if (bAuto)
			{
				const FObstacle* O = nullptr;
				for (const FObstacle& X : World->Obstacles) if (!O || FMath::Square(X.S - S) + FMath::Square(X.Lat - Lat) < FMath::Square(O->S - S) + FMath::Square(O->Lat - Lat)) O = &X;
				if (O) UE_LOG(LogTemp, Display, TEXT("STORM hit dv=%.0f at s=%.0f lat=%.0f, nearest %s ds=%.0f lat=%.0f v=%.0f"), DeltaV, S / 100.f, Lat, O->bBig ? TEXT("truck") : TEXT("cargo"), O->S - S, O->Lat, O->V);
			}
			Sound(TEXT("S_Crash"), FMath::Clamp(DeltaV / 1000.f, 0.35f, 1.f), FMath::FRandRange(0.9f, 1.1f));
			Damage(FMath::Clamp((DeltaV - 200.f) * 0.012f, 1.f, 22.f));
		};
		if (bAuto && !bMenuTest && !FParse::Param(FCommandLine::Get(), TEXT("StormIntro"))) { WakeStreets(); World->Load(bFreeTest ? FDelivery::Free : Delivery); Restart(); Fade = 0.f; }
		else if (FParse::Param(FCommandLine::Get(), TEXT("StormNoIntro"))) GoToTitle();
		else StartIntro();
	}

	static const bool bBench = FParse::Param(FCommandLine::Get(), TEXT("StormBench"));
	if (bBench) { Bench(Dt); return; }
	StormPhone::Pace(FApp::GetDeltaTime());
	StormPhone::Closeup(bScene || bEnding);
	if (static bool bCount = FParse::Param(FCommandLine::Get(), TEXT("StormTriangles")); bCount && AutoTime > 8.f)
	{
		bCount = false;
		FVector Eye; FRotator Look;
		GetWorld()->GetFirstPlayerController()->GetPlayerViewPoint(Eye, Look);
		World->CountTriangles(Eye, Look.Vector());
	}
	TestTouch(FApp::GetDeltaTime());
	ReadTouch();
	if (bMenuTest) TestMenu();
	UpdateMenu(Dt);
	if (GetWorld()->IsPaused()) return;
	StateTime += Dt;
	PopupAge += Dt;
	HitCooldown = FMath::Max(0.f, HitCooldown - Dt);
	ReadInput();
	Bike->bLookUp = !bScene && (bAtBeacon || State == ERunState::Won);
	if (bScenes) TestScenes();
	if (bEnding) UpdateFilm(FApp::GetDeltaTime());
	else if (bIntro) UpdateIntro(FApp::GetDeltaTime());
	else if (bScene) UpdateScene(FApp::GetDeltaTime());
	else if (bScenes) Bike->SetControls(0.f, 1.f, 0.f, true);
	else if (bAuto) Autopilot(Dt);
	// On the starting line.
	if (RaceGo > 0.6f) { Bike->SetControls(0.f, 1.f, 0.f, true); bWantBoost = false; }
	UpdateTricks(Dt);
	UpdateRiding(Dt);
	S = World->Project(Bike->GetActorLocation(), S, Lat);
	const bool bFree = World->IsFree();
	if (bFree)
	{
		World->TrackBike(Bike->GetActorLocation(), Bike->GetVelocity(), Bike->GetActorForwardVector());
		Face = World->Seen[World->StreetAt(S)].Dir;
	}

	if (State == ERunState::Riding)
	{
		RunTime += Dt;
		if (!bFree && !bIntro) Front = FMath::Max(0.f, Front - Dt);
		if (!bIntro) CheckStunts();
		if (!bIntro) UpdateMission(Dt);
		if (State != ERunState::Riding) return;
		if (!bFree && !bIntro)
		{
			UpdateDangers(Dt);
			if (State != ERunState::Riding) return;
			UpdateRaiders(Dt);
			if (State != ERunState::Riding) return;
			UpdateGhost();
		}
		if (!bIntro) UpdateHints(Dt);
		if (!bFree && !bIntro) UpdatePage(Dt);
		if (State != ERunState::Riding) return;
		if (S > World->BeaconS() - 45000.f && !bSecondWall && !bIntro && World->ZoneAt(S) == EZone::Dam) bSecondWall = true;
		if (bSecondWall && !bAtBeacon)
		{
			if (World->Job().Wall <= 0.f) SecondWall -= Dt;
			if (SecondWall <= 0.f) Finish(ERunState::Lost, TEXT("THE SECOND WALL CAUGHT YOU"));
		}
		bAtBeacon = !bIntro && S > World->BeaconS() - 1500.f && FMath::Abs(Bike->SpeedKmh()) < 15.f;

		FVector P, T, R;
		World->Sample(S, P, T, R);
		const float Below = P.Z - Bike->GetActorLocation().Z;
		if (Below < 100.f && Below > -150.f && FMath::Abs(Lat) < World->HalfWidth(S) - 60.f && !Bike->IsTipped() && !Bike->IsAirborne() && (bFree ? FMath::Abs(S - SafeS) > 1500.f && !World->NearCrossing(S, 0.f) : S > SafeS + 1500.f))
		{
			// Only remember spots with nothing parked on them.
			bool bClear = true;
			for (const FHazard& Z : World->Hazards) if (S > Z.S - 1800.f && S < Z.S + 900.f) bClear = false;
			for (const FObstacle& O : World->Obstacles) if (O.V == 0.f && (O.S - S) * Face > -700.f && (O.S - S) * Face < 2000.f && FMath::Abs(O.Lat) < O.Radius + 130.f) bClear = false;
			if (bClear && !bIntro) { SafeS = S; SafeFace = Face; }
		}
		StuckTime = Bike->IsTipped() ? StuckTime + Dt : 0.f;
		// Caught on something: on the throttle, and not half a metre further for it. Rocking back and forth counts too.
		if (FVector::DistSquared2D(WedgedAt, Bike->GetActorLocation()) > FMath::Square(60.f)) { WedgedAt = Bike->GetActorLocation(); WedgedTime = 0.f; }
		else if (Bike->IsPushing()) WedgedTime += Dt;
		if (WreckTime > 0.f || bIntro) StuckTime = WedgedTime = 0.f;
		if (WedgedTime > 2.5f)
		{
			if (bAuto)
			{
				TArray<FOverlapResult> Near;
				const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Bike->GetRootComponent());
				FCollisionQueryParams Not(SCENE_QUERY_STAT(Wedged), false, Bike);
				GetWorld()->OverlapMultiByChannel(Near, Body->GetComponentLocation(), Body->GetComponentQuat(), ECC_PhysicsBody, FCollisionShape::MakeBox(Bike->Spec().bCar ? FVector(170, 90, 45) : FVector(120, 85, 40)), Not);
				FString Say;
				for (const FOverlapResult& X : Near) if (X.GetComponent()) { FTransform At = X.GetComponent()->GetComponentTransform(); if (const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(X.GetComponent())) { I->GetInstanceTransform(X.ItemIndex, At, true); Say += I->GetStaticMesh() ? I->GetStaticMesh()->GetName() : FString(); } const FVector To = Bike->GetActorTransform().InverseTransformPosition(At.GetLocation()); Say += FString::Printf(TEXT(" %s (%.0f %.0f %.0f x%.1f %.1f %.1f)"), *X.GetComponent()->GetName(), To.X, To.Y, To.Z, At.GetScale3D().X, At.GetScale3D().Y, At.GetScale3D().Z); }
				UE_LOG(LogTemp, Display, TEXT("STORM wedged at %.0f m, lat %.0f, against%s"), S / 100.f, Lat, *Say);
			}
			WedgedTime = 0.f;
			Recover(false);
		}
		if (!bIntro && (Below > 700.f || StuckTime > 2.f)) Recover(true);
	}

	const float Goal = bFree ? SquallGoal : State == ERunState::Won ? 0.34f : bAtBeacon ? 0.5f
		// Chased: the light goes as the wall closes in.
		: World->Job().Wall > 0.f ? FMath::Clamp(1.f - (S - WallS) / 13000.f, 0.f, 1.f) * 0.9f
		// The air thins over the last stretch, so the beacon looms out of the dust.
		: Front <= 0.f ? FMath::Lerp(0.6f, 1.f, FMath::Clamp((World->BeaconS() - S) / 14000.f, 0.f, 1.f)) : FMath::Clamp(1.f - Front / 12.f, 0.f, 1.f) * 0.45f;
	if (!bIntro) StormAlpha = FMath::FInterpConstantTo(StormAlpha, Goal, Dt, 0.28f);
	else if (World->UpdateStrike(Dt)) Sound(TEXT("S_Thunder"));
	if (bFree && !IsMenu() && !bEnding) { World->UpdateDay(Dt); Save->Hour = World->Hour; }
	Bike->SetNight(bFree ? World->Dark : 0.f);
	World->SetStorm(StormAlpha, RunTime);
	static const bool bParked = FParse::Param(FCommandLine::Get(), TEXT("StormParked"));
	if (bFree) World->UpdateFinds(Dt);
	World->UpdateHazards(State == ERunState::Ready ? 0.f : Dt, S, Lat, Bike->ForwardCms(), Bike->TopSpeed);
	UpdateBike(Dt);
	if (!bParked && !bScene) World->UpdateTrucks(Dt, S, Lat, Bike->ForwardCms());
	for (const FTruck& T : World->Trucks) if (T.bHonk)
	{
		++Honks;
		if (Audio) Audio->PlayAt(TEXT("S_Horn"), T.Pos + FVector(0, 0, 150.f), 1.f, 0.88f + 0.05f * (T.Skin % 2) + FMath::FRandRange(0.f, 0.12f));
	}
	SetMusic();
	if (Audio) Audio->UpdateMix(Dt, World, Bike, S, StormAlpha, State == ERunState::Riding);
	World->UpdateBeacon(Dt);
	World->UpdateCrowd(Dt, S, Lat, Bike->ForwardCms());
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		World->UpdatePickups(Dt, S);
		World->UpdateDust(Dt, PC->PlayerCameraManager->GetCameraLocation(), FMath::Max(0.12f, StormAlpha));
		World->UpdateWeather(Dt, PC->PlayerCameraManager->GetCameraLocation(), S);
	}
	if (bAuto) AutoReport(Dt);
}

// ---------------------------------------------------------------- automated playtest

/** The test track: a flat floor in the sky, where every machine does the same things and the numbers are written down. */
void AStormGameMode::Bench(float Dt)
{
	static UBoxComponent* Floor = nullptr;
	static int32 Kind = -1, Phase = 0;
	static float T = 0.f, T60 = 0.f, T100 = 0.f, Most = 0.f, Low = 0.f, V0 = 0.f, Turned = 0.f, Slip = 0.f, Held = 0.f, Top = 0.f;
	static FVector From, Last;
	UPrimitiveComponent* Solid = Cast<UPrimitiveComponent>(Bike->GetRootComponent());
	const FVector Start(0.f, 0.f, 90000.f);
	auto Put = [&](float Up, float Speed)
	{
		Bike->SetActorLocationAndRotation(Start + FVector(0, 0, 42.f + Up), FRotator::ZeroRotator, false, nullptr, ETeleportType::ResetPhysics);
		Solid->SetPhysicsLinearVelocity(FVector(Speed, 0, 0));
		Solid->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	};
	auto Next = [&] { ++Phase; T = Most = Turned = Slip = Held = 0.f; Low = 1e9f; From = Last = Bike->GetActorLocation(); V0 = Bike->ForwardCms(); };
	if (!Floor)
	{
		Floor = NewObject<UBoxComponent>(World, NAME_None, RF_Transient);
		Floor->SetBoxExtent(FVector(400000.f, 400000.f, 100.f));
		Floor->SetCollisionProfileName(TEXT("BlockAll"));
		Floor->SetWorldLocation(Start - FVector(0, 0, 100.f));
		Floor->RegisterComponent();
		Bike->OnLanded = [](float, float) {};
	}
	if (Kind < 0 || Phase >= 7)
	{
		if (++Kind >= FBikeSpec::Count) { FPlatformMisc::RequestExit(false); return; }
		Bike->SetBike(Kind);
		Bike->Boost = Bike->Draft = Bike->Puddle = 0.f;
		Bike->Rough = 0.f; Bike->GripScale = 1.f; Bike->WindPush = FVector::ZeroVector; Bike->RoadDir = FVector::ZeroVector;
		Put(0.f, 0.f);
		Phase = -1; Next(); T60 = T100 = 0.f;
	}
	T += Dt;
	const float V = Bike->ForwardCms(), Z = Bike->GetActorLocation().Z - Start.Z, Yaw = FMath::Abs(Solid->GetPhysicsAngularVelocityInRadians().Z);
	const TCHAR* Name = Bike->Spec().Name;
	Bike->GripScale = Phase == 6 ? 0.7f : 1.f;
	switch (Phase)
	{
	case 0: // flat out from a stand
		if (T < 1.f && T60 <= 0.f && Most == 0.f) { Put(0.f, 0.f); Bike->SetControls(0.f, 1.f, 0.f, false); if (T > 0.8f) { T = 0.f; Most = 1.f; } break; }
		Bike->SetControls(1.f, 0.f, 0.f, false);
		if (T60 <= 0.f && Bike->SpeedKmh() > 40.f) T60 = T;
		if (T100 <= 0.f && Bike->SpeedKmh() > 80.f) T100 = T;
		if (T > 14.f) { Top = V; UE_LOG(LogTemp, Display, TEXT("STORM bench %-12s 0-40 %.2f s  0-80 %.2f s  after 14 s %.0f km/h"), Name, T60, T100, V * 0.036f); Next(); }
		break;
	case 1: // stop
		Bike->SetControls(0.f, 1.f, 0.f, false);
		if (V < 60.f) { UE_LOG(LogTemp, Display, TEXT("STORM bench %-12s stops from %.0f km/h in %.2f s, %.1f m"), Name, V0 * 0.036f, T, FVector::Dist2D(From, Bike->GetActorLocation()) / 100.f); Put(0.f, Top * 0.8f); Next(); }
		break;
	case 2: case 3: case 6: // hold the bars over: dry, dry with the back wheel locked, wet
		Bike->SetControls(0.8f, 0.f, T < 0.2f ? 0.f : 1.f, Phase == 3);
		if (T > 0.7f) { Turned += Yaw * Dt; Slip = FMath::Max(Slip, Bike->SlideCms()); if (Bike->SlideCms() > 260.f) Held += Dt; Most += Dt; }
		if (T > 2.7f)
		{
			UE_LOG(LogTemp, Display, TEXT("STORM bench %-12s %s: yaw %.2f rad/s, pull %.2f g, most slide %.0f, sliding %.2f of 2 s, %.0f -> %.0f km/h"), Name, Phase == 2 ? TEXT("corner") : Phase == 3 ? TEXT("handbrake") : TEXT("wet corner"), Turned / Most, Turned / Most * Bike->GetVelocity().Size2D() / 980.f, Slip, Held, Top * 0.8f * 0.036f, Bike->GetVelocity().Size2D() * 0.036f);
			Put(Phase == 3 ? 200.f : 0.f, Top * 0.8f); Next();
		}
		break;
	case 4: // drop two metres while rolling
		Bike->SetControls(0.3f, 0.f, 0.f, false);
		if (T > 0.62f) { Low = FMath::Min(Low, Z); Most = FMath::Max(Most, T > 0.95f ? Z : 0.f); }
		if (T > 3.f) { UE_LOG(LogTemp, Display, TEXT("STORM bench %-12s landing: rides at %.1f, lowest %.1f, bounces to %.1f, pitch %.2f"), Name, Z, Low, Most, Bike->GetActorRotation().Pitch); Put(0.f, Top * 0.8f); Next(); }
		break;
	case 5: // quick left and right
		Bike->SetControls(0.6f, 0.f, FMath::Fmod(T, 1.2f) < 0.6f ? 1.f : -1.f, false);
		Most = FMath::Max(Most, FMath::Abs(FRotator::NormalizeAxis(Bike->GetActorRotation().Yaw)));
		Slip = FMath::Max(Slip, Bike->SlideCms());
		if (T > 3.6f) { UE_LOG(LogTemp, Display, TEXT("STORM bench %-12s slalom: heading to %.0f deg, most slide %.0f, ends %.0f deg off, side %.1f m"), Name, Most, Slip, FRotator::NormalizeAxis(Bike->GetActorRotation().Yaw), (Bike->GetActorLocation().Y - From.Y) / 100.f); Put(0.f, Top * 0.8f); Next(); }
		break;
	}
}

void AStormGameMode::Autopilot(float Dt)
{
	STORM_COST("Autopilot");
	if (bWatch) { Bike->SetControls(0, 0, 0, true); return; }
	if (World->IsFree()) { AutoFree(Dt); return; }
	if (State == ERunState::Ready && StateTime > 0.5f && Needle() > NeedleFrom + 0.05f && Needle() < NeedleTo - 0.05f) SetOff();
	if (State != ERunState::Riding) { Bike->SetControls(0, Bike->ForwardCms() > 60.f ? 1 : 0, 0, true); return; }
	if (bCrash) { Bike->SetControls(1.f, 0.f, 0.12f * FMath::Sin(AutoTime * 0.5f), false); return; }
	const float Speed = FMath::Max(Bike->ForwardCms(), 0.f);

	// Try each line across the road: simulate the bike really steering onto it, and keep the one that hits least.
	const float Edge = FMath::Min3(World->HalfWidth(S), World->HalfWidth(S + Speed), World->HalfWidth(S + 4500.f)) - 68.f - Bike->Spec().Half, V = FMath::Max(Speed, 400.f), Look = 500.f + Speed * 0.3f;
	const float Horizon = FMath::Max(5000.f, V * 1.9f);
	const float Turn = FMath::Min(FMath::Lerp(Bike->LowSpeedTurn, Bike->HighSpeedTurn, FMath::Sqrt(FMath::Clamp(Speed / Bike->TopSpeed, 0.f, 1.f))), Bike->Bite(Speed));
	FVector P0, T0, R0;
	World->Sample(S, P0, T0, R0);
	const FVector Nose = Bike->GetActorForwardVector(), Vel = Bike->GetVelocity();
	const FVector Going = Vel.Size2D() > 200.f ? Vel.GetSafeNormal2D() : Nose;
	const float Heading0 = FMath::Atan2(FVector::DotProduct(Nose, R0), FVector::DotProduct(Nose, T0)), Drift0 = FMath::Atan2(FVector::DotProduct(Going, R0), FVector::DotProduct(Going, T0));
	struct FNear { float Meet, Reach, Lat, Radius; };
	TArray<FNear, TInlineAllocator<48>> Around;
	for (const FObstacle& O : World->Obstacles)
	{
		const float D = O.S - S, Rate = V / FMath::Max(V - O.V, 100.f);
		if (!O.bMoves && D > -350.f && D * Rate < Horizon) Around.Add({ D * Rate, (O.Radius + 12.f + Bike->Spec().Long) * Rate, O.Lat, O.Radius + Bike->Spec().Half });
	}
	float BestLat = 0.f, BestCost = TNumericLimits<float>::Max();
	for (float L = -Edge; L <= Edge + 1.f; L += Edge / 14.f)
	{
		float Cost = FMath::Abs(L) * 0.05f + FMath::Abs(L - AutoLat) * 0.15f;
		float Y = Lat, Heading = Heading0, Drift = Drift0, Wheel = 0.f;
		constexpr float Step = 100.f;
		for (float X = 0.f; X < Horizon; X += Step)
		{
			const float Time = Step / V;
			Wheel += (FMath::Clamp((FMath::Atan2(L - Y, Look) - Heading) * 3.2f - Wheel * Turn * 0.9f, -1.f, 1.f) - Wheel) * FMath::Min(1.f, 7.f * Time);
			Heading += Wheel * Turn * Time;
			Drift += (Heading - Drift) * FMath::Min(1.f, 8.f * Bike->GripScale * Time);
			Y += FMath::Sin(Drift) * Step;
			// Soon matters far more than later: there will be time to change line again.
			const float Weight = FMath::Square(1500.f / FMath::Max(X, 500.f));
			for (const FHazard& Z : World->Hazards) if (FMath::Abs(Z.S - S - X) < 260.f && World->WillBlock(Z, Y, X / V)) Cost += Weight * 700.f;
			if (World->StrikeIn > 0.f && FMath::Abs(World->StrikeS - S - X) < 260.f && FMath::Abs(Y - World->StrikeLat) < 330.f) Cost += Weight * 260.f + 60.f;
			for (const FNear& N : Around)
			{
				if (FMath::Abs(X - N.Meet) > N.Reach) continue;
				const float Gap = FMath::Abs(Y - N.Lat) - N.Radius;
				Cost += Weight * (Gap < 8.f ? 1000.f - Gap * 4.f : Gap < 60.f ? (60.f - Gap) * 2.f : 0.f);
			}
			for (const FPickup& K : World->Pickups)
			{
				if (K.bDone || FMath::Abs(K.S - S - X) > Step * 0.5f) continue;
				Cost += FMath::Clamp(FMath::Abs(Y - K.Lat) - 70.f, 0.f, 400.f) * (K.Kind == EPickup::Drop ? 0.9f : 0.12f);
			}
			if (FMath::Abs(Y) > Edge + 60.f) Cost += Weight * (World->ZoneAt(S + X) == EZone::Pipe ? 800.f : 50.f);
		}
		if (Cost < BestCost) { BestCost = Cost; BestLat = L; }
	}
	AutoLat = BestLat;
	bWantFocus = BestCost > 500.f && Boost > 0.25f;
	for (const FTruck& K : World->Trucks) if (K.Dir > 0.f && K.S > S && K.S < S + 3000.f && FMath::Abs(K.Lat - Lat) < 260.f) { SoundHorn(); break; }
	bWantBoost = BestCost < 60.f && !Around.ContainsByPredicate([](const FNear& N) { return N.Meet > 0.f; }) && World->BeaconS() - S > 9000.f && !Bike->IsAirborne() && Bike->GripScale > 0.8f && (Bike->Boost > 0.f || Boost > 0.6f);
	FVector P, T, R;
	if (FParse::Param(FCommandLine::Get(), TEXT("StormTrace")) && FMath::Fmod(AutoTime, 0.2f) < Dt)
	{
		FString Near;
		for (const FObstacle& O : World->Obstacles) if (O.S > S - 150.f && O.S < S + 5000.f) Near += FString::Printf(TEXT(" [%.0f,%.0f,%.0f]"), O.S - S, O.Lat, O.V);
		UE_LOG(LogTemp, Display, TEXT("STORM plan s=%.0f lat=%.0f best=%.0f%s"), S / 100.f, Lat, BestLat, *Near);
	}
	World->Sample(S + Look, P, T, R);
	const FVector To = Bike->GetActorTransform().InverseTransformPosition(P + R * BestLat);
	const float Angle = FMath::Atan2(To.Y, To.X), Yaw = Cast<UPrimitiveComponent>(Bike->GetRootComponent())->GetPhysicsAngularVelocityInRadians().Z;
	const float Left = World->BeaconS() - 300.f - S;
	float Target = FMath::Min(Bike->TopSpeed * (Bike->Boost > 0.f ? 1.15f : 0.8545f), Left > 0.f ? FMath::Sqrt(2.f * Bike->Braking * 0.467f * Left) : 0.f);
	// Brake for a train or a load that will be in the way whatever the line, and for a gap that is too tight at this speed.
	for (const FHazard& Z : World->Hazards)
	{
		const float D = Z.S - S;
		if (D < 200.f || D > 9000.f) continue;
		bool bShut = false;
		for (float Early = -0.15f; Early < 0.6f; Early += 0.15f) if (World->WillBlock(Z, BestLat, D / V + Early)) bShut = true;
		if (bShut) { Target = FMath::Min(Target, FMath::Sqrt(2.f * Bike->Braking * 0.45f * FMath::Max(D - 1100.f, 0.f)) + 120.f); bWantBoost = false; }
	}
	// Heed the warnings: nobody goes through a barrier flat out on the fast bike.
	for (const auto& Sign : World->Signs) if (S > Sign.Key - 8000.f && S < Sign.Key + 2500.f && Bike->TopSpeed > 3300.f) { Target = FMath::Min(Target, 2700.f); bWantBoost = false; }
	if (BestCost > 420.f) { Target = FMath::Min(Target, FMath::Max(1150.f, Bike->TopSpeed * 0.42f)); bWantBoost = false; }
	// Ease off for a gate it is not lined up with, as anybody would.
	for (const FPickup& K : World->Pickups) if (!K.bDone && K.Kind == EPickup::Drop && K.S > S && K.S < S + 7000.f && FMath::Abs(K.Lat - Lat) > 130.f) { Target = FMath::Min(Target, 2700.f); bWantBoost = false; }
	// Half the raiders get pushed back, the other half swing at a bike that has braked.
	float Push = 0.f;
	for (const FRaider& X : Raiders) if (X.State == FRaider::Swing)
	{
		if ((Downed + Shaken + Rammed) % 2 == 0) Push = X.Side * 0.5f;
		else Target = FMath::Min(Target, Speed * 0.5f);
		bWantBoost = false;
	}
	Bike->SetControls(Speed < Target ? 1.f : 0.f, Speed > Target + 150.f || Left < 0.f && Speed > 60.f ? 1.f : 0.f, Angle * 3.2f - Yaw * 0.9f + Push, false);
	// Down for the beams, and a different trick off every jump that gives time for one.
	Bike->bTuck = World->Lows.ContainsByPredicate([&](float At) { return At > S - 200.f && At < S + FMath::Max(V, 800.f) * 0.8f; });
	const float Rise = Bike->GetVelocity().Z;
	if (Bike->IsAirborne() && AirClock > 0.02f && Bike->Trick == ETrick::None && TrickCount == 0 && Rise > 100.f) { static int32 First = 0; static const bool bPick = FParse::Value(FCommandLine::Get(), TEXT("StormTrick="), First); bWantTrick = true; bWantFlip = !bPick && Rise > 330.f; WantSide = (Jumps + First) % 3 == 1 ? 1.f : (Jumps + First) % 3 == 2 ? -1.f : 0.f; }
	else if (bTrickFull || !Bike->IsAirborne()) bWantTrick = false;
	if (bAtBeacon) Finish(ERunState::Won);
}

void AStormGameMode::Watch()
{
	if (!WatchCam)
	{
		WatchCam = GetWorld()->SpawnActor<ACameraActor>();
		WatchCam->GetCameraComponent()->SetFieldOfView(62.f);
		WatchCam->GetCameraComponent()->bConstrainAspectRatio = false;
		GetWorld()->GetFirstPlayerController()->SetViewTarget(WatchCam);
		for (int32 i = 0; i < World->Walkers.Num() && Watched == INDEX_NONE; ++i)
			if (World->Walkers[i].S > 4500.f && i % 3 == 1 && FMath::Abs(World->Walkers[i].Speed) > 95.f && World->Walkers[i].Lat > 740.f && World->Walkers[i].Lat < 800.f) Watched = i;
		if (Watched == INDEX_NONE) Watched = 10;
	}
	static const bool bFaces = FParse::Param(FCommandLine::Get(), TEXT("StormFaces"));
	if (bFaces && ShotIndex < 12)
	{
		// One portrait of each kind of head near the start, then their hands.
		for (int32 i = 0; i < World->Walkers.Num(); ++i)
			if (World->Walkers[i].HomeS > 2200.f && i % 6 == ShotIndex % 6 && World->Walkers[i].Speed == 0.f && FMath::Abs(World->Walkers[i].HomeLat) < 860.f) { Watched = i; break; }
	}
	if (bFaces && ShotIndex >= 12)
	{
		// Then Nell, Tomas, Kestrel and Eli, first at rest and then talking.
		static const int32 Who[4] = { 0, 1, 2, 4 };
		FWalker& X = World->Walkers[Watched];
		X.Role = Who[ShotIndex % 4];
		X.Speaks = ShotIndex >= 16 ? X.Clock + 1.f : 0.f;
	}
	const bool bHead = ShotIndex < 6 || ShotIndex >= 12;
	const FWalker& W = World->Walkers[Watched];
	FVector P, T, R;
	World->Sample(W.S, P, T, R);
	FVector At = P + R * W.Lat + FVector(0, 0, 92.f), From = At - R * 330.f + T * 90.f + FVector(0, 0, 25.f);
	if (bFaces)
	{
		const FVector Ahead = FRotator(0.f, T.Rotation().Yaw + W.Facing + 28.f + (bHead ? W.Look : 0.f), 0.f).Vector();
		At.Z = P.Z + (bHead ? 158.f : 100.f);
		From = At + Ahead * (bHead ? 75.f : 95.f);
	}
	WatchCam->SetActorLocationAndRotation(From, (At - From).Rotation());
	if (AutoTime > 6.f && AutoTime >= NextShot && ShotIndex < (bFaces ? 20 : 8))
	{
		NextShot = AutoTime + (bFaces ? 0.6f : 0.14f);
		UE_LOG(LogTemp, Display, TEXT("STORM watch t=%.2f walker %d s=%.1f gait=%.2f pace=%.0f"), AutoTime, Watched, W.S, W.Gait, W.Pace);
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/%s%02d.png"), bFaces ? TEXT("face") : TEXT("watch"), ShotIndex), false, false);
		bShotTaken = true;
	}
	else if (bShotTaken && AutoTime > NextShot - (bFaces ? 0.4f : 0.1f)) { bShotTaken = false; ++ShotIndex; }
}

void AStormGameMode::AutoReport(float Dt)
{
	if (bRecord && AutoTime == 0.f) UAudioMixerBlueprintLibrary::StartRecordingOutput(this, 200.f);
	const float Was = AutoTime;
	AutoTime += Dt;
	static const float ProfileAt = [] { float V = -1.f; FParse::Value(FCommandLine::Get(), TEXT("StormProfile="), V); return V; }();
	if (Was < ProfileAt && AutoTime >= ProfileAt) GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
	if ((Bike->IsAirborne() || Bike->IsTipped()) && AutoTime >= NextTrace)
	{
		NextTrace = AutoTime + 0.2f;
		UE_LOG(LogTemp, Display, TEXT("STORM air s=%.0f lat=%.1f z=%.0f up=%.2f rot=%s"), S / 100.f, Lat / 100.f, Bike->GetActorLocation().Z, Bike->GetActorUpVector().Z, *Bike->GetActorRotation().ToCompactString());
	}
	MaxKmh = FMath::Max(MaxKmh, Bike->SpeedKmh());
	if (AutoTime > 8.f)
	{
		if (Frames++ == 0) { WallStart = FPlatformTime::Seconds(); FStormCost::bOn = FParse::Param(FCommandLine::Get(), TEXT("StormCost")); }
		else
		{
			const float Ms = FApp::GetDeltaTime() * 1000.0;
			WorstMs = FMath::Max(WorstMs, Ms);
			SumGame += FPlatformTime::ToMilliseconds(GGameThreadTime);
			SumRender += FPlatformTime::ToMilliseconds(GRenderThreadTime);
			SumGpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
			static bool bProfiled = !FParse::Param(FCommandLine::Get(), TEXT("StormProfile"));
			if (!bProfiled && AutoTime > 14.f) { bProfiled = true; GEngine->Exec(GetWorld(), TEXT("ProfileGPU")); }
			if (Ms > 60.f) { ++Hitches; UE_LOG(LogTemp, Display, TEXT("STORM hitch %.0f ms at t=%.2f s=%.0f (shot due %.2f)"), Ms, AutoTime, S / 100.f, NextShot); }
		}
	}
	if (AutoTime >= NextLog)
	{
		NextLog += 5.f;
		UE_LOG(LogTemp, Display, TEXT("STORM t=%.0f s=%.0f lat=%.1f %s kmh=%.0f glass=%.0f score=%d front=%.0f vis=%.0f"), AutoTime, S / 100.f, Lat / 100.f,
			World->PlaceName(S), Bike->SpeedKmh(), Glass, Score, Front, World->VisibilityMetres());
	}
	if (bWatch) Watch();
	else if (bShots && AutoTime >= NextShot)
	{
		static const float ShotGap = [] { float G = 6.f; FParse::Value(FCommandLine::Get(), TEXT("StormShotGap="), G); return G; }();
		NextShot += ShotGap;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/shot%02d.png"), ShotIndex++), true, false);
	}
	if (bShots && State == ERunState::Won && NextShot > AutoTime + 1.6f) NextShot = AutoTime + 1.5f;
	const bool bOver = State == ERunState::Won || State == ERunState::Lost;
	if (bCrash && !bRestarted && State == ERunState::Lost && StateTime > 2.f)
	{
		UE_LOG(LogTemp, Display, TEXT("STORM lost (%s) after %d recoveries, restarting"), *LossReason, Recoveries);
		bRestarted = true;
		World->Load(Delivery);
		Restart();
		return;
	}
	if (bScenes) return;
	if ((bOver && StateTime > (State == ERunState::Won && bShots ? 9.f : 5.f)) || AutoTime > AutoLimit)
	{
		if (bRecord)
		{
			// Give the recording a few real seconds to reach the disk before quitting.
			if (RecordEnd == 0.0)
			{
				UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile, bCrash ? TEXT("crash") : TEXT("ride"), FPaths::ProjectSavedDir() / TEXT("StormSound"));
				RecordEnd = FPlatformTime::Seconds() + 5.0;
			}
			if (FPlatformTime::Seconds() < RecordEnd) return;
		}
		UE_LOG(LogTemp, Display, TEXT("STORM RESULT %s delivery=%d stars=%d time=%.1f glass=%.0f score=%d max=%.0f jumps=%d recoveries=%d honks=%d crowd peak=%d of %d boosts=%d focus=%d horn=%d taken=%d gates=%d/%d wrecks=%d bike=%.0f tricks=%d ducks=%d/%d dodges=%d nears=%d drift=%.1f goals=%d raiders=%d down %d shaken %d rammed ghost=%.1f rival=%.0f wall=%.0f pressure=%.0f pay=%d %s"),
			State == ERunState::Won ? TEXT("WON") : State == ERunState::Lost ? TEXT("LOST") : TEXT("TIMEOUT"), Delivery + 1, Stars, RunTime, Glass, Score, MaxKmh, Jumps, Recoveries, Honks, World->CrowdPeak, World->Walkers.Num(), Boosts, Focuses, Horns, Taken, Dropped, World->Job().Drops, Wrecks, Bike->Condition, Tricks, Ducks, World->Lows.Num(), Dodges, Nears, DriftSum, GoalsMet, Downed, Shaken, Rammed, BestWay ? GhostGap : 0.f, (S - RivalS) / 100.f, (S - WallS) / 100.f, Pressure, Pay.Total(), *LossReason);
		UE_LOG(LogTemp, Display, TEXT("STORM frame ms: game %.1f render %.1f gpu %.1f, %d hitches"), SumGame / FMath::Max(Frames, 1), SumRender / FMath::Max(Frames, 1), SumGpu / FMath::Max(Frames, 1), Hitches);
		if (FStormCost::bOn)
		{
			FStormCost::Spent.ValueSort([](double A, double B) { return A > B; });
			for (const auto& X : FStormCost::Spent) UE_LOG(LogTemp, Display, TEXT("STORM cost %-14s %6.3f ms"), (const TCHAR*)X.Key, X.Value * 1000.0 / FMath::Max(Frames, 1));
		}
		UE_LOG(LogTemp, Display, TEXT("STORM fps avg=%.0f worst frame=%.0f ms"), Frames / FMath::Max(FPlatformTime::Seconds() - WallStart, 0.001), WorstMs);
		FPlatformMisc::RequestExit(false);
		bAuto = false;
	}
}

// ---------------------------------------------------------------- HUD

void AStormHUD::Text(const FString& Say, float X, float Y, float Size, FLinearColor C, float AlignX)
{
	const FString T = StormPhone::On() ? StormPhone::Words(Say) : Say;
	if (T.IsEmpty()) return;
	// Slate fonts are rasterised at the size asked for, so they stay sharp at any resolution.
	UFont* Face = GEngine->GetLargeFont();
	const FSlateFontInfo Font(Face, FMath::Max(7, FMath::RoundToInt(Size * U * 0.72f)), TEXT("Bold"));
	FCanvasTextItem Item(FVector2D::ZeroVector, FText::FromString(T), Face, C);
	Item.SlateFontInfo = Font;
	Item.BlendMode = SE_BLEND_Translucent;
	// Dark ink on paper needs none.
	if (C.GetLuminance() > .06f) Item.EnableShadow(FLinearColor(0, 0, 0, C.A * 0.75f), FVector2D(2.f * U, 2.f * U));
	const FVector2D Extent = FSlateApplication::IsInitialized()
		? FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T, Font)) : FVector2D::ZeroVector;
	Canvas->DrawItem(Item, X * U - Extent.X * AlignX, Y * U);
}

void AStormHUD::DrawHUD()
{
	Super::DrawHUD();
	DrawAll();
	if (AStormGameMode* G = GetWorld()->GetAuthGameMode<AStormGameMode>(); G && G->World && G->Bike) DrawTouch(G);
}

void AStormHUD::DrawAll()
{
	AStormGameMode* G = GetWorld()->GetAuthGameMode<AStormGameMode>();
	if (!G || !G->World || !G->Bike || !Canvas) return;
	U = Canvas->SizeY / 1080.f;
	const float W = Canvas->SizeX / U, Mid = W * 0.5f;
	const FLinearColor Cream(1.f, .92f, .8f), Dim(1.f, .85f, .68f, .75f), Gold(1.f, .67f, .22f), Red(1.f, .16f, .08f);

	if (G->bEnding) { DrawEnding(G); return; }
	if (G->bIntro) { DrawIntro(G); return; }
	if (G->bScene) { DrawScene(G); return; }
	if (G->IsMenu()) { DrawMenu(G); return; }
	ON_SCOPE_EXIT { if (G->Fade > 0.f) DrawRect(FLinearColor(0, 0, 0, FMath::Min(G->Fade, 1.f)), 0, 0, Canvas->SizeX, Canvas->SizeY); };
	const FDelivery& Job = G->World->Job();

	const bool bFree = G->World->IsFree();
	if (bFree) DrawFree(G);
	else
	{
	// Objective
	const float Left = FMath::Max(0.f, G->World->BeaconS() - G->S) / 100.f;
	Text(FString::Printf(TEXT("%s TO THE BEACON"), *(Job.Twist ? FString(Job.Cargo) : FString(Job.Name).Replace(TEXT("THE "), TEXT("")))), 60, 44, 26, Dim);
	Text(G->bAtBeacon ? FString((G->State == ERunState::Won ? TEXT("LIT") : TEXT("LIGHT IT"))) : FString::Printf(TEXT("%.0f M"), Left), 60, 78, 30, Gold);
	DrawRect(FLinearColor(0, 0, 0, .4f), 60 * U, 118 * U, 300 * U, 4 * U);
	DrawRect(Gold, 60 * U, 118 * U, 300 * U * FMath::Clamp(G->S / G->World->BeaconS(), 0.f, 1.f), 4 * U);

	// Storm clock, then visibility, then the second wall
	auto Time = [](float T) { return FString::Printf(TEXT("%02d:%04.1f"), (int32)T / 60, FMath::Fmod(T, 60.f)); };
	if (Job.Wall > 0.f)
	{
		const float Behind = (G->S - G->WallS) / 100.f;
		Text(Behind > 0.f ? TEXT("STORM WALL BEHIND") : TEXT("IN THE STORM WALL"), Mid, 34, 26, Behind > 0.f ? Dim : Red, .5f);
		Text(FString::Printf(TEXT("%.0f M"), FMath::Max(Behind, 0.f)), Mid, 64, 50, Behind < 30.f ? Red : Behind < 80.f ? Gold : Cream, .5f);
	}
	else if (G->bSecondWall)
	{
		Text(TEXT("SECOND WALL"), Mid, 34, 26, Dim, .5f);
		Text(Time(FMath::Max(G->SecondWall, 0.f)), Mid, 64, 50, G->SecondWall < 10.f ? Red : Cream, .5f);
	}
	else if (G->Front > 0.f)
	{
		Text(TEXT("FRONT"), Mid, 34, 26, Dim, .5f);
		Text(Time(G->Front), Mid, 64, 50, G->Front < 5.f ? Red : G->Front < 12.f ? Gold : Cream, .5f);
	}
	else
	{
		Text(TEXT("VISIBILITY"), Mid, 34, 26, Dim, .5f);
		Text(FString::Printf(TEXT("%.0f M"), FMath::Min(G->World->VisibilityMetres(), 999.f)), Mid, 64, 50, Cream, .5f);
	}
	}

	Text(FString::FromInt(G->Score), W - 60, 48, 44, Cream, 1.f);
	if (G->Combo > 1)
	{
		Text(FString::Printf(TEXT("COMBO  x%d"), G->Combo), W - 60, 104, 34, Gold, 1.f);
		DrawRect(Gold, (W - 60 - 180 * G->ComboLeft / 2.8f) * U, 152 * U, 180 * G->ComboLeft / 2.8f * U, 5 * U);
	}
	// The special rule of this job
	float Line = 146.f;
	if (Job.Drops > 0)
	{
		Text(FString::Printf(TEXT("GATES  %d / %d"), G->Dropped, Job.Drops - Job.DropsSpare), 60, Line, 28, G->Dropped >= Job.Drops - Job.DropsSpare ? Gold : Cream);
		if (G->Missed) Text(FString::Printf(TEXT("missed %d, %d allowed"), G->Missed, Job.DropsSpare), 60, Line + 36, 22, G->Missed >= Job.DropsSpare ? Red : Dim);
		for (const FPickup& X : G->World->Pickups) if (!X.bDone && X.Kind == EPickup::Drop) { if (X.S - G->S < 12000.f) Text(FString::Printf(TEXT("%s GATE  %.0f M"), X.Lat - G->Lat < -170.f ? TEXT("<<") : X.Lat - G->Lat > 170.f ? TEXT(">>") : TEXT("^"), (X.S - G->S) / 100.f), Mid, 150, 32, FLinearColor(.25f, 1.f, .45f), .5f); break; }
		Line += 70.f;
	}
	if (Job.Rival > 0.f)
	{
		const float Lead = (G->S - G->RivalS) / 100.f;
		Text(FString::Printf(TEXT("RIVAL  %.0f M %s"), FMath::Abs(Lead), Lead >= 0.f ? TEXT("BEHIND") : TEXT("AHEAD")), 60, Line, 28, Lead >= 0.f ? Gold : Cream);
		DrawRect(FLinearColor(.1f, .9f, .5f), (60 + 300 * FMath::Clamp(G->RivalS / G->World->BeaconS(), 0.f, 1.f) - 3) * U, 112 * U, 6 * U, 16 * U);
	}
	if (Job.Rival > 0.f) Line += 40.f;
	const bool bGhost = G->BestWay && G->Save->bGhost && G->State == ERunState::Riding;
	if (Job.KeepKmh > 0.f)
	{
		const float Least = Job.KeepKmh / G->Bike->Spec().TargetScale;
		const FLinearColor C = G->Pressure < 35.f ? Red : G->Bike->SpeedKmh() < Least ? Gold : Cream;
		Text(FString::Printf(TEXT("LAMP PRESSURE     keep above %.0f km/h"), Least), 60, Line, 24, C);
		DrawRect(FLinearColor(0, 0, 0, .45f), 60 * U, (Line + 36) * U, 300 * U, 10 * U);
		DrawRect(C, 60 * U, (Line + 36) * U, 300 * G->Pressure / 100.f * U, 10 * U);
		Line += 58.f;
	}
	if (bGhost && G->RunTime > 1.f)
	{
		const FLinearColor Blue(.45f, .85f, 1.f);
		Text(FString::Printf(TEXT("BEST RIDE  %.1f S %s"), FMath::Abs(G->GhostGap), G->GhostGap <= 0.f ? TEXT("BEHIND YOU") : TEXT("AHEAD")), 60, Line, 24, G->GhostGap <= 0.f ? Gold : Blue);
		DrawRect(Blue, (60 + 300 * FMath::Clamp(G->GhostS / G->World->BeaconS(), 0.f, 1.f) - 2) * U, 112 * U, 4 * U, 16 * U);
	}
	if (G->bFocus) for (int32 i = 0; i < 10; ++i)
	{
		const float D = 12.f * U;
		const FLinearColor Edge(.02f, .05f, .10f, .055f * (10 - i));
		DrawRect(Edge, 0, i * D, Canvas->SizeX, D); DrawRect(Edge, 0, Canvas->SizeY - (i + 1) * D, Canvas->SizeX, D);
	}
	Text(G->World->PlaceName(G->S), 60, StormPhone::On() ? 536 : 980, 30, Cream);
	if (G->ZoneAge < 2.6f && !(bFree && (G->NoteAge < 4.f || G->RunTime < 9.f || G->Errand != INDEX_NONE)) && G->State == ERunState::Riding)
	{
		FLinearColor C = Cream;
		C.A = FMath::Clamp(FMath::Min(G->ZoneAge * 3.f, (2.6f - G->ZoneAge) * 1.8f), 0.f, 1.f);
		Text(G->World->PlaceName(G->S), Mid, G->PageNow != INDEX_NONE ? 232 : 205, 64, C, .5f);
	}
	if (G->WarnAge < 0.2f && G->State == ERunState::Riding && FMath::Fmod(G->RunTime * 2.4f, 1.f) < 0.75f) Text(FString::Printf(TEXT("!  %s  !"), *G->Warning), Mid, 296, 36, Gold, .5f);

	// Fingers cover the lower corners of a phone, so what is read there moves up.
	const float Up = StormPhone::On() ? -690.f : 0.f;
	Text(FString::Printf(TEXT("%.0f"), FMath::Abs(G->Bike->SpeedKmh())), W - 60, 930 + Up, 86, Cream, 1.f);
	Text(TEXT("KM/H"), W - 60, 1012 + Up, 24, Dim, 1.f);
	Text(FString::FromInt(G->Bike->Gear()), W - 250, 958 + Up, 50, Gold, 1.f);
	Text(TEXT("GEAR"), W - 240, 1012 + Up, 24, Dim, 1.f);
	if (!bFree || (G->Errand != INDEX_NONE && AStormWorld::Errands()[G->Errand].Kind == EErrand::Carry))
	{
		Text(FString::Printf(TEXT("%.0f"), G->Glass), W - 350, 958 + Up, 50, G->Glass < 35.f ? Red : Cream, 1.f);
		Text(Job.Cargo, W - 340, 1012 + Up, 24, Dim, 1.f);
	}
	const float Fit = G->Bike->Condition;
	Text(FString::Printf(TEXT("%.0f"), Fit), W - 480, 958 + Up, 50, Fit < 35.f ? Red : Fit < 65.f ? Gold : Cream, 1.f);
	Text(G->Bike->Spec().Called(), W - 480, 1012 + Up, 24, Dim, 1.f);
	// Boost: filled by close passes, air, drifts and slipstreams
	const bool bReady = G->Boost > 0.2f;
	Text(TEXT("BOOST"), W - 60 - 470, 890 + Up, 22, bReady ? Gold : Dim);
	DrawRect(FLinearColor(0, 0, 0, .45f), (W - 440) * U, (898 + Up) * U, 380 * U, 10 * U);
	DrawRect(G->Bike->Boost > 0.f ? FLinearColor(1.f, .45f, .1f) : bReady ? Gold : Dim, (W - 440) * U, (898 + Up) * U, 380 * G->Boost * U, 10 * U);
	const TCHAR* Road = G->World->SnowNow > .5f ? TEXT("SNOW  LOW GRIP") : G->World->RainNow > .5f ? TEXT("RAIN  WET ROAD") : TEXT("");
	Text(Road, 60, StormPhone::On() ? 500 : 940, 24, Dim);
	for (int32 i = 0; i < Job.Goals.Num() && G->State == ERunState::Riding || i < Job.Goals.Num() && G->State == ERunState::Ready; ++i)
	{
		const FGoal& X = Job.Goals[i];
		const bool bPaid = (G->Save->Best[G->Delivery].Goals & (1 << i)) != 0, bMet = G->GoalMet(X), bCounts = X.Kind < EGoal::Cargo && X.Need > 1.f && !bMet;
		// What is settled at the beacon only says it is still on.
		const FLinearColor C = !bMet ? Dim : X.Kind < EGoal::Cargo ? Gold : Cream;
		DrawRect(bMet && X.Kind < EGoal::Cargo ? Gold : FLinearColor(1.f, .85f, .68f, .22f), 60 * U, ((StormPhone::On() ? 359 : 829) + i * 30) * U, 12 * U, 12 * U);
		Text(X.Say() + (bCounts ? FString::Printf(TEXT("   %.0f"), G->GoalNow(X)) : FString()) + (bPaid ? TEXT("   paid") : TEXT("")), 82, (StormPhone::On() ? 350 : 820) + i * 30, 21, C);
	}
	if (G->PageNow != INDEX_NONE && G->State == ERunState::Riding) DrawPage(G);
	if (G->GoalAge < 2.8f && G->State == ERunState::Riding)
	{
		FLinearColor C(.35f, .95f, .50f, FMath::Clamp((2.8f - G->GoalAge) * 2.f, 0.f, 1.f));
		Text(FString::Printf(TEXT("BONUS DONE:  %s"), *G->GoalSay), Mid, 352, 34, C, .5f);
	}
	if (G->HintLeft > 0.f && G->State == ERunState::Riding)
	{
		const float A = FMath::Clamp(G->HintLeft * 3.f, 0.f, 1.f), Wide = 760.f, Low = StormPhone::On() ? -300.f : 0.f;
		DrawRect(FLinearColor(0, 0, 0, .55f * A), (Mid - Wide * .5f) * U, (996 + Low) * U, Wide * U, 50 * U);
		DrawRect(FLinearColor(1.f, .67f, .22f, A), (Mid - Wide * .5f) * U, (996 + Low) * U, 5 * U, 50 * U);
		Text(G->Hint, Mid, 1003 + Low, 25, FLinearColor(1.f, .92f, .8f, A), .5f);
	}
	if (const AStormGameMode::FRaider* X = G->State == ERunState::Riding ? G->NearRaider() : nullptr)
	{
		const bool bSwing = X->State == AStormGameMode::FRaider::Swing, bLeft = X->Lat < G->Lat;
		const FString Say = bSwing ? TEXT("RAIDER SWINGS") : X->S < G->S - 500.f ? FString::Printf(TEXT("RAIDER  %.0f M"), (G->S - X->S) / 100.f) : FString(TEXT("RAIDER"));
		Text(bLeft ? TEXT("<<<  ") + Say : Say + TEXT("  >>>"), Mid + (bLeft ? -170.f : 170.f), 880, bSwing ? 36 : 28, bSwing ? Red : Gold, .5f);
	}
	if (G->bGust) Text(G->GustSide < 0.f ? TEXT("<<<  GUST") : TEXT("GUST  >>>"), Mid, 930, 30, Gold, .5f);

	if (G->PopupAge < 1.8f && !G->Popup.IsEmpty())
	{
		FLinearColor C = G->bPopupBad ? Red : Gold;
		C.A = FMath::Clamp((1.8f - G->PopupAge) * 2.5f, 0.f, 1.f);
		Text(G->Popup, W * 0.66f, 400 - G->PopupAge * 22.f, 38, C);
	}
	auto Banner = [&](const FString& A, const FString& B, FLinearColor C, float Y = 300.f)
	{
		DrawRect(FLinearColor(0, 0, 0, .45f), 0, Y * U, Canvas->SizeX, 190 * U);
		Text(A, Mid, Y + 18, 84, C, .5f);
		Text(B, Mid, Y + 125, 32, Cream, .5f);
	};
	if (G->State == ERunState::Ready && !FParse::Param(FCommandLine::Get(), TEXT("StormWatch"))) 
	{
		Banner(Job.Name, G->Bike->Spec().bCar ? TEXT("W / S  drive and brake     A / D  steer     SPACE  drift     SHIFT  boost     CTRL  slow time     H  horn     R  reset     P  pause") : TEXT("W / S  ride and brake     A / D  steer     SPACE  drift     SHIFT  boost     CTRL  slow time     C  duck     H  horn     R  reset     P  pause"), Cream);
		DrawRect(FLinearColor(0, 0, 0, .5f), 0, 566 * U, Canvas->SizeX, 176 * U);
		Text(G->Bike->Spec().bCar ? TEXT("The car does no tricks and cannot duck. Those bonuses need a bike") : TEXT("In the air:  SPACE  superman     SPACE + A / D  whip     SPACE + S  backflip     finish before you land"), Mid, 578, 27, Cream, .5f);
		// Rev counter for the start
		const float X0 = Mid - 260.f, Wide = 520.f, N = G->Needle();
		const bool bIn = N >= AStormGameMode::NeedleFrom && N <= AStormGameMode::NeedleTo;
		DrawRect(FLinearColor(0, 0, 0, .55f), (X0 - 6) * U, 646 * U, (Wide + 12) * U, 34 * U);
		DrawRect(FLinearColor(1.f, .85f, .68f, .22f), X0 * U, 652 * U, Wide * U, 22 * U);
		DrawRect(Gold, (X0 + Wide * AStormGameMode::NeedleFrom) * U, 652 * U, Wide * (AStormGameMode::NeedleTo - AStormGameMode::NeedleFrom) * U, 22 * U);
		DrawRect(bIn ? FLinearColor::White : Cream, (X0 + Wide * N - 4) * U, 640 * U, 8 * U, 46 * U);
		Text(TEXT("Press W in the gold for a perfect start"), Mid, 696, 28, bIn ? Gold : Cream, .5f);
		if (Job.Twist) Text(FString(Job.Twist).ToUpper(), Mid, 510, 40, Gold, .5f);
	}
	else if (G->State == ERunState::Lost) Banner(G->LossReason, FString(), Red);
	else if (G->State == ERunState::Won) {}
	else if (G->bAtBeacon) Banner(TEXT("LIGHT IT"), TEXT("Press E"), Gold, 700.f);
	else if (G->S > G->World->BeaconS() - 1500.f) Text(TEXT("STOP AT THE BEACON"), Mid, 340, 48, Gold, .5f);
}
