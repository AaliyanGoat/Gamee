#include "StormGame.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "StormAudio.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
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
	DefaultPawnClass = ASidecarBike::StaticClass();
	HUDClass = AStormHUD::StaticClass();
	PlayerControllerClass = APlayerController::StaticClass();
}

void AStormGameMode::StartPlay()
{
	Super::StartPlay();
	bAuto = FParse::Param(FCommandLine::Get(), TEXT("StormAuto"));
	bShots = FParse::Param(FCommandLine::Get(), TEXT("StormShots"));
	bCrash = FParse::Param(FCommandLine::Get(), TEXT("StormCrash"));
	FParse::Value(FCommandLine::Get(), TEXT("StormSecs="), AutoLimit);
	bWatch = FParse::Param(FCommandLine::Get(), TEXT("StormWatch"));
	bRecord = FParse::Param(FCommandLine::Get(), TEXT("StormRecord"));
	if (bRecord) FApp::SetUnfocusedVolumeMultiplier(1.f); // test runs have no focused window
	Audio = GetWorld()->SpawnActor<AStormAudio>();
}

void AStormGameMode::Sound(const TCHAR* Name, float Volume, float Pitch)
{
	if (Audio) Audio->Play(Name, Volume, Pitch);
	if (bRecord) UE_LOG(LogTemp, Display, TEXT("STORM sound %s at %.2f"), Name, AutoTime);
}

void AStormGameMode::Restart()
{
	State = ERunState::Ready;
	Front = FrontSeconds;
	SecondWall = SecondWallSeconds;
	Glass = 100.f;
	RunTime = S = Lat = StormAlpha = HitCooldown = StuckTime = StateTime = 0.f;
	Score = 0;
	SafeS = 1200.f;
	if (bAuto) { float From = 0.f; if (FParse::Value(FCommandLine::Get(), TEXT("StormFrom="), From)) SafeS = From * 100.f; }
	PipeStart = -1.f;
	bSecondWall = bAtBeacon = bBoomDone = false;
	Popup.Empty();
	Bike->PlaceAt(World, SafeS);
	S = SafeS;
	World->SetStorm(0.f, 0.f);
}

void AStormGameMode::Award(const FString& Name, int32 Points)
{
	Score += Points;
	Popup = FString::Printf(TEXT("%s  +%d"), *Name, Points);
	PopupAge = 0.f;
	Sound(TEXT("S_Whoosh"), 1.0f, FMath::FRandRange(0.9f, 1.15f));
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM stunt: %s"), *Popup);
}

void AStormGameMode::Damage(float Amount)
{
	if (State != ERunState::Riding || Amount < 0.5f) return;
	Glass = FMath::Max(0.f, Glass - Amount);
	Popup = FString::Printf(TEXT("GLASS  -%d"), FMath::RoundToInt(Amount));
	PopupAge = 0.f;
	Sound(TEXT("S_Glass"), FMath::GetMappedRangeValueClamped(FVector2f(1.f, 18.f), FVector2f(0.35f, 1.f), Amount), FMath::FRandRange(0.92f, 1.08f));
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM damage: -%.1f at %.0f m, glass %.0f"), Amount, S / 100.f, Glass);
	if (Glass <= 0.f) Finish(ERunState::Lost, TEXT("THE LAMP GLASS IS GONE"));
}

void AStormGameMode::Finish(ERunState Result, const FString& Why)
{
	if (State == ERunState::Won || State == ERunState::Lost) return;
	State = Result;
	StateTime = 0.f;
	LossReason = Why;
	if (Result == ERunState::Won)
	{
		World->LightBeacon();
		Sound(TEXT("S_Beacon"));
		Score += FMath::RoundToInt(Glass) * 10;
	}
	else Sound(TEXT("S_Lost"));
}

void AStormGameMode::Recover(bool bPenalty)
{
	++Recoveries;
	StuckTime = 0.f;
	PipeStart = -1.f;
	Bike->PlaceAt(World, SafeS);
	S = SafeS;
	HitCooldown = 1.f;
	if (bAuto) UE_LOG(LogTemp, Display, TEXT("STORM recover at %.0f m"), SafeS / 100.f);
	if (bPenalty) Damage(10.f);
}

void AStormGameMode::ReadInput()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || bAuto) return;
	auto Down = [PC](const FKey& A, const FKey& B) { return PC->IsInputKeyDown(A) || PC->IsInputKeyDown(B) ? 1.f : 0.f; };
	const float Throttle = FMath::Max(Down(EKeys::W, EKeys::Up), PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis));
	const float Brake = FMath::Max(Down(EKeys::S, EKeys::Down), PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis));
	float Stick = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
	if (FMath::Abs(Stick) < 0.15f) Stick = 0.f;
	const float Steer = Down(EKeys::D, EKeys::Right) - Down(EKeys::A, EKeys::Left) + Stick;
	const bool bOver = State == ERunState::Won || State == ERunState::Lost;
	if (State == ERunState::Ready && Throttle > 0.1f) State = ERunState::Riding;
	if (bOver) Bike->SetControls(0.f, Bike->ForwardCms() > 60.f ? 1.f : 0.f, 0.f, true);
	else Bike->SetControls(Throttle, Brake, Steer, Down(EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Right) > 0.f);

	if (bAtBeacon && (PC->WasInputKeyJustPressed(EKeys::E) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom))) Finish(ERunState::Won);
	if (PC->WasInputKeyJustPressed(EKeys::R) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Top))
	{
		if (bOver) { World->ResetRun(); Restart(); }
		else if (State == ERunState::Riding) Recover(true);
	}
}

void AStormGameMode::CheckStunts()
{
	const float Kmh = Bike->SpeedKmh();
	if (Kmh > 38.f && !Bike->IsAirborne())
	{
		for (FObstacle& O : World->Obstacles)
		{
			if (O.bScored || FMath::Abs(O.S - S) > 160.f) continue;
			const float Gap = FMath::Abs(O.Lat - Lat) - O.Radius - 62.f;
			O.bScored = true;
			if (Gap < 130.f && HitCooldown <= 0.f) Award(O.bBig ? TEXT("CLOSE PASS") : TEXT("NEAR MISS"), O.bBig ? 150 : 120);
		}
		for (FWalker& W : World->Walkers)
		{
			if (W.bScored || FMath::Abs(W.S - S) > 90.f || FMath::Abs(W.Lat - Lat) > 190.f) continue;
			W.bScored = true;
			// The streets are full: a knot of people counts once.
			if (PopupAge > 1.2f) Award(TEXT("NEAR MISS"), 120);
		}
	}
	if (!bBoomDone && S > World->BoomS)
	{
		bBoomDone = true;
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
			if (Air > 0.7f) Award(FString::Printf(TEXT("AIR %.1f S"), Air), FMath::RoundToInt(Air * 20.f) * 10);
			if (Fall > 650.f) Damage((Fall - 650.f) * 0.022f);
			HitCooldown = FMath::Max(HitCooldown, 0.25f);
		};
		Bike->OnImpact = [this](float DeltaV)
		{
			if (DeltaV < 260.f || HitCooldown > 0.f) return;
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
		Restart();
	}

	StateTime += Dt;
	PopupAge += Dt;
	HitCooldown = FMath::Max(0.f, HitCooldown - Dt);
	ReadInput();
	Bike->bLookUp = bAtBeacon || State == ERunState::Won;
	if (bAuto) Autopilot(Dt);
	S = World->Project(Bike->GetActorLocation(), S, Lat);

	if (State == ERunState::Riding)
	{
		RunTime += Dt;
		Front = FMath::Max(0.f, Front - Dt);
		CheckStunts();
		if (S > World->BeaconS() - 45000.f && !bSecondWall && World->ZoneAt(S) == EZone::Dam) bSecondWall = true;
		if (bSecondWall && !bAtBeacon)
		{
			SecondWall -= Dt;
			if (SecondWall <= 0.f) Finish(ERunState::Lost, TEXT("THE SECOND WALL CAUGHT YOU"));
		}
		bAtBeacon = S > World->BeaconS() - 1500.f && FMath::Abs(Bike->SpeedKmh()) < 15.f;

		FVector P, T, R;
		World->Sample(S, P, T, R);
		const float Below = P.Z - Bike->GetActorLocation().Z;
		if (Below < 100.f && Below > -150.f && FMath::Abs(Lat) < World->HalfWidth(S) - 60.f && !Bike->IsTipped() && !Bike->IsAirborne() && S > SafeS + 1500.f)
		{
			// Only remember spots with nothing parked on them.
			bool bClear = true;
			for (const FObstacle& O : World->Obstacles) if (O.V == 0.f && O.S > S - 700.f && O.S < S + 2000.f && FMath::Abs(O.Lat) < O.Radius + 130.f) bClear = false;
			if (bClear) SafeS = S;
		}
		StuckTime = Bike->IsTipped() ? StuckTime + Dt : 0.f;
		WedgedTime = Bike->IsPushing() && FMath::Abs(Bike->ForwardCms()) < 80.f ? WedgedTime + Dt : 0.f;
		if (WedgedTime > 2.5f) { WedgedTime = 0.f; Recover(false); }
		if (Below > 700.f || StuckTime > 2.f) Recover(true);
	}

	const float Goal = State == ERunState::Won ? 0.34f : bAtBeacon ? 0.5f
		// The air thins over the last stretch, so the beacon looms out of the dust.
		: Front <= 0.f ? FMath::Lerp(0.6f, 1.f, FMath::Clamp((World->BeaconS() - S) / 14000.f, 0.f, 1.f)) : FMath::Clamp(1.f - Front / 12.f, 0.f, 1.f) * 0.45f;
	StormAlpha = FMath::FInterpConstantTo(StormAlpha, Goal, Dt, 0.28f);
	World->SetStorm(StormAlpha, RunTime);
	static const bool bParked = FParse::Param(FCommandLine::Get(), TEXT("StormParked"));
	if (!bParked) World->UpdateTrucks(Dt, S, Lat, Bike->ForwardCms());
	for (const FTruck& T : World->Trucks) if (T.bHonk)
	{
		++Honks;
		if (Audio) Audio->PlayAt(TEXT("S_Horn"), T.Pos + FVector(0, 0, 150.f), 1.f, 0.88f + 0.05f * (T.Skin % 2) + FMath::FRandRange(0.f, 0.12f));
	}
	if (Audio) Audio->UpdateMix(Dt, World, Bike, S, StormAlpha, State == ERunState::Riding);
	World->UpdateBeacon(Dt);
	World->UpdateCrowd(Dt, S, Lat, Bike->ForwardCms());
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
		World->UpdateDust(Dt, PC->PlayerCameraManager->GetCameraLocation(), FMath::Max(0.12f, StormAlpha));
	if (bAuto) AutoReport(Dt);
}

// ---------------------------------------------------------------- automated playtest

void AStormGameMode::Autopilot(float Dt)
{
	if (bWatch) { Bike->SetControls(0, 0, 0, true); return; }
	if (State == ERunState::Ready && StateTime > 0.5f) State = ERunState::Riding;
	if (State != ERunState::Riding) { Bike->SetControls(0, Bike->ForwardCms() > 60.f ? 1 : 0, 0, true); return; }
	if (bCrash) { Bike->SetControls(1.f, 0.f, 0.12f * FMath::Sin(AutoTime * 0.5f), false); return; }
	const float Speed = FMath::Max(Bike->ForwardCms(), 0.f);

	// Try each line across the road: simulate the bike really steering onto it, and keep the one that hits least.
	const float Edge = FMath::Min3(World->HalfWidth(S), World->HalfWidth(S + Speed), World->HalfWidth(S + 4500.f)) - 130.f, V = FMath::Max(Speed, 400.f), Look = 500.f + Speed * 0.3f;
	const float Turn = FMath::Lerp(Bike->LowSpeedTurn, Bike->HighSpeedTurn, FMath::Sqrt(FMath::Clamp(Speed / Bike->TopSpeed, 0.f, 1.f)));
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
		if (D > -350.f && D * Rate < 5000.f) Around.Add({ D * Rate, (O.Radius + 110.f) * Rate, O.Lat, O.Radius + 62.f });
	}
	float BestLat = 0.f, BestCost = TNumericLimits<float>::Max();
	for (float L = -Edge; L <= Edge + 1.f; L += Edge / 14.f)
	{
		float Cost = FMath::Abs(L) * 0.05f + FMath::Abs(L - AutoLat) * 0.15f;
		float Y = Lat, Heading = Heading0, Drift = Drift0, Wheel = 0.f;
		constexpr float Step = 100.f;
		for (float X = 0.f; X < 5000.f; X += Step)
		{
			const float Time = Step / V;
			Wheel += (FMath::Clamp((FMath::Atan2(L - Y, Look) - Heading) * 3.2f - Wheel * Turn * 0.9f, -1.f, 1.f) - Wheel) * FMath::Min(1.f, 7.f * Time);
			Heading += Wheel * Turn * Time;
			Drift += (Heading - Drift) * FMath::Min(1.f, 8.f * Time);
			Y += FMath::Sin(Drift) * Step;
			// Soon matters far more than later: there will be time to change line again.
			const float Weight = FMath::Square(1500.f / FMath::Max(X, 500.f));
			for (const FNear& N : Around)
			{
				if (FMath::Abs(X - N.Meet) > N.Reach) continue;
				const float Gap = FMath::Abs(Y - N.Lat) - N.Radius;
				Cost += Weight * (Gap < 8.f ? 1000.f - Gap * 4.f : Gap < 60.f ? (60.f - Gap) * 2.f : 0.f);
			}
			if (FMath::Abs(Y) > Edge + 60.f) Cost += Weight * (World->ZoneAt(S + X) == EZone::Pipe ? 800.f : 50.f);
		}
		if (Cost < BestCost) { BestCost = Cost; BestLat = L; }
	}
	AutoLat = BestLat;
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
	const float Target = FMath::Min(2350.f, Left > 0.f ? FMath::Sqrt(2.f * 700.f * Left) : 0.f);
	Bike->SetControls(Speed < Target ? 1.f : 0.f, Speed > Target + 150.f || Left < 0.f && Speed > 60.f ? 1.f : 0.f, Angle * 3.2f - Yaw * 0.9f, false);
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
	const FWalker& W = World->Walkers[Watched];
	FVector P, T, R;
	World->Sample(W.S, P, T, R);
	FVector At = P + R * W.Lat + FVector(0, 0, 92.f), From = At - R * 330.f + T * 90.f + FVector(0, 0, 25.f);
	if (bFaces)
	{
		const FVector Ahead = FRotator(0.f, T.Rotation().Yaw + W.Facing + 28.f + (ShotIndex < 6 ? W.Look : 0.f), 0.f).Vector();
		At.Z = P.Z + (ShotIndex < 6 ? 158.f : 100.f);
		From = At + Ahead * (ShotIndex < 6 ? 75.f : 95.f);
	}
	WatchCam->SetActorLocationAndRotation(From, (At - From).Rotation());
	if (AutoTime > 6.f && AutoTime >= NextShot && ShotIndex < (bFaces ? 12 : 8))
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
	AutoTime += Dt;
	if ((Bike->IsAirborne() || Bike->IsTipped()) && AutoTime >= NextTrace)
	{
		NextTrace = AutoTime + 0.2f;
		UE_LOG(LogTemp, Display, TEXT("STORM air s=%.0f lat=%.1f z=%.0f up=%.2f rot=%s"), S / 100.f, Lat / 100.f, Bike->GetActorLocation().Z, Bike->GetActorUpVector().Z, *Bike->GetActorRotation().ToCompactString());
	}
	MaxKmh = FMath::Max(MaxKmh, Bike->SpeedKmh());
	if (AutoTime > 8.f)
	{
		if (Frames++ == 0) WallStart = FPlatformTime::Seconds();
		else
		{
			const float Ms = FApp::GetDeltaTime() * 1000.0;
			WorstMs = FMath::Max(WorstMs, Ms);
			SumGame += FPlatformTime::ToMilliseconds(GGameThreadTime);
			SumRender += FPlatformTime::ToMilliseconds(GRenderThreadTime);
			SumGpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
			if (Ms > 60.f) { ++Hitches; UE_LOG(LogTemp, Display, TEXT("STORM hitch %.0f ms at t=%.2f s=%.0f (shot due %.2f)"), Ms, AutoTime, S / 100.f, NextShot); }
		}
	}
	if (AutoTime >= NextLog)
	{
		NextLog += 5.f;
		UE_LOG(LogTemp, Display, TEXT("STORM t=%.0f s=%.0f lat=%.1f %s kmh=%.0f glass=%.0f score=%d front=%.0f vis=%.0f"), AutoTime, S / 100.f, Lat / 100.f,
			AStormWorld::ZoneName(World->ZoneAt(S)), Bike->SpeedKmh(), Glass, Score, Front, World->VisibilityMetres());
	}
	if (bWatch) Watch();
	else if (bShots && AutoTime >= NextShot)
	{
		NextShot += 6.f;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/shot%02d.png"), ShotIndex++), true, false);
	}
	if (bShots && State == ERunState::Won && NextShot > AutoTime + 1.6f) NextShot = AutoTime + 1.5f;
	const bool bOver = State == ERunState::Won || State == ERunState::Lost;
	if (bCrash && !bRestarted && State == ERunState::Lost && StateTime > 2.f)
	{
		UE_LOG(LogTemp, Display, TEXT("STORM lost (%s) after %d recoveries, restarting"), *LossReason, Recoveries);
		bRestarted = true;
		World->ResetRun();
		Restart();
		return;
	}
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
		UE_LOG(LogTemp, Display, TEXT("STORM RESULT %s time=%.1f glass=%.0f score=%d max=%.0f jumps=%d recoveries=%d honks=%d crowd peak=%d of %d %s"),
			State == ERunState::Won ? TEXT("WON") : State == ERunState::Lost ? TEXT("LOST") : TEXT("TIMEOUT"), RunTime, Glass, Score, MaxKmh, Jumps, Recoveries, Honks, World->CrowdPeak, World->Walkers.Num(), *LossReason);
		UE_LOG(LogTemp, Display, TEXT("STORM frame ms: game %.1f render %.1f gpu %.1f, %d hitches"), SumGame / FMath::Max(Frames, 1), SumRender / FMath::Max(Frames, 1), SumGpu / FMath::Max(Frames, 1), Hitches);
		UE_LOG(LogTemp, Display, TEXT("STORM fps avg=%.0f worst frame=%.0f ms"), Frames / FMath::Max(FPlatformTime::Seconds() - WallStart, 0.001), WorstMs);
		FPlatformMisc::RequestExit(false);
		bAuto = false;
	}
}

// ---------------------------------------------------------------- HUD

void AStormHUD::Text(const FString& T, float X, float Y, float Size, FLinearColor C, float AlignX)
{
	// Slate fonts are rasterised at the size asked for, so they stay sharp at any resolution.
	UFont* Face = GEngine->GetLargeFont();
	const FSlateFontInfo Font(Face, FMath::Max(7, FMath::RoundToInt(Size * U * 0.72f)), TEXT("Bold"));
	FCanvasTextItem Item(FVector2D::ZeroVector, FText::FromString(T), Face, C);
	Item.SlateFontInfo = Font;
	Item.BlendMode = SE_BLEND_Translucent;
	Item.EnableShadow(FLinearColor(0, 0, 0, C.A * 0.75f), FVector2D(2.f * U, 2.f * U));
	const FVector2D Extent = FSlateApplication::IsInitialized()
		? FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T, Font)) : FVector2D::ZeroVector;
	Canvas->DrawItem(Item, X * U - Extent.X * AlignX, Y * U);
}

void AStormHUD::DrawHUD()
{
	Super::DrawHUD();
	const AStormGameMode* G = GetWorld()->GetAuthGameMode<AStormGameMode>();
	if (!G || !G->World || !G->Bike || !Canvas) return;
	U = Canvas->SizeY / 1080.f;
	const float W = Canvas->SizeX / U, Mid = W * 0.5f;
	const FLinearColor Cream(1.f, .92f, .8f), Dim(1.f, .85f, .68f, .75f), Gold(1.f, .67f, .22f), Red(1.f, .16f, .08f);

	// Objective
	const float Left = FMath::Max(0.f, G->World->BeaconS() - G->S) / 100.f;
	Text(TEXT("LAMP GLASS TO THE BEACON"), 60, 44, 26, Dim);
	Text(G->bAtBeacon ? FString((G->State == ERunState::Won ? TEXT("LIT") : TEXT("LIGHT IT"))) : FString::Printf(TEXT("%.0f M"), Left), 60, 78, 30, Gold);
	DrawRect(FLinearColor(0, 0, 0, .4f), 60 * U, 118 * U, 300 * U, 4 * U);
	DrawRect(Gold, 60 * U, 118 * U, 300 * U * FMath::Clamp(G->S / G->World->BeaconS(), 0.f, 1.f), 4 * U);

	// Storm clock, then visibility, then the second wall
	auto Time = [](float T) { return FString::Printf(TEXT("%02d:%04.1f"), (int32)T / 60, FMath::Fmod(T, 60.f)); };
	if (G->bSecondWall)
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

	Text(FString::FromInt(G->Score), W - 60, 48, 44, Cream, 1.f);
	Text(AStormWorld::ZoneName(G->World->ZoneAt(G->S)), 60, 980, 30, Cream);

	Text(FString::Printf(TEXT("%.0f"), FMath::Abs(G->Bike->SpeedKmh())), W - 60, 930, 86, Cream, 1.f);
	Text(TEXT("KM/H"), W - 60, 1012, 24, Dim, 1.f);
	Text(FString::FromInt(G->Bike->Gear()), W - 250, 958, 50, Gold, 1.f);
	Text(TEXT("GEAR"), W - 240, 1012, 24, Dim, 1.f);
	Text(FString::Printf(TEXT("%.0f"), G->Glass), W - 350, 958, 50, G->Glass < 35.f ? Red : Cream, 1.f);
	Text(TEXT("GLASS"), W - 340, 1012, 24, Dim, 1.f);

	if (G->PopupAge < 1.8f && !G->Popup.IsEmpty())
	{
		FLinearColor C = G->Popup.StartsWith(TEXT("GLASS")) ? Red : Gold;
		C.A = FMath::Clamp((1.8f - G->PopupAge) * 2.5f, 0.f, 1.f);
		Text(G->Popup, W * 0.66f, 400 - G->PopupAge * 22.f, 38, C);
	}
	auto Banner = [&](const FString& A, const FString& B, FLinearColor C, float Y = 300.f)
	{
		DrawRect(FLinearColor(0, 0, 0, .45f), 0, Y * U, Canvas->SizeX, 190 * U);
		Text(A, Mid, Y + 18, 84, C, .5f);
		Text(B, Mid, Y + 125, 32, Cream, .5f);
	};
	if (G->State == ERunState::Ready && !FParse::Param(FCommandLine::Get(), TEXT("StormWatch"))) Banner(TEXT("OUTRUN THE STORM"), TEXT("W / S  ride and brake     A / D  steer     SPACE  handbrake     R  reset"), Cream);
	else if (G->State == ERunState::Won) { if (G->StateTime > 4.5f) Banner(TEXT("THE BEACON IS LIT"), FString::Printf(TEXT("Score %d     Glass %.0f     Time %s     R  ride again"), G->Score, G->Glass, *Time(G->RunTime)), Gold, 700.f); }
	else if (G->State == ERunState::Lost) Banner(G->LossReason, TEXT("R  try again"), Red);
	else if (G->bAtBeacon) Banner(TEXT("LIGHT IT"), TEXT("Press E"), Gold, 700.f);
	else if (G->S > G->World->BeaconS() - 1500.f) Text(TEXT("STOP AT THE BEACON"), Mid, 340, 48, Gold, .5f);
}
