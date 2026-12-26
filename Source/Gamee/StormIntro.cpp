// The film that opens the game: seven shots of the real city, played live and cut to the music. Any key skips it.
#include "StormGame.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "StormAudio.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Canvas.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	enum EShot { Street, Wheel, Works, Snow, Leap, Chase, Light, ShotCount };
	/** Seconds each shot lasts. The music (Tools/make_music.py) has a beat every half second and changes with them. */
	constexpr float Lasts[ShotCount] = { 6.f, 4.f, 4.f, 4.f, 4.f, 5.f, 7.f };
	const TCHAR* Says[ShotCount] = { TEXT("The beacon has gone dark."), TEXT(""), TEXT("One rider."), TEXT("One crate of glass."), TEXT(""), TEXT("And the storm is right behind."), TEXT("") };
	constexpr float Dark = 0.22f;
}

void AStormGameMode::StartIntro()
{
	World->Load(0);
	Restart();
	Open(EScreen::None);
	bIntro = true;
	IntroShot = -1;
	IntroClock = 0.f;
	Fade = 1.f;
	if (Audio) IntroMusic = Audio->Music(TEXT("S_Intro"));
	UE_LOG(LogTemp, Display, TEXT("STORM intro starts"));
	CutTo(0);
}

void AStormGameMode::EndIntro()
{
	if (!bIntro || LoadNext != INDEX_NONE) return;
	UE_LOG(LogTemp, Display, TEXT("STORM intro over in shot %d"), IntroShot + 1);
	if (IntroMusic) IntroMusic->FadeOut(IntroShot >= Light ? 2.5f : 0.6f, 0.f);
	IntroMusic = nullptr;
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	GoToTitle();
}

void AStormGameMode::CutTo(int32 Shot)
{
	IntroShot = Shot;
	ShotClock = 0.f;
	UGameplayStatics::SetGlobalTimeDilation(this, Shot == Leap ? 0.8f : 1.f);
	// Where the rider starts, in metres from the start of a stretch of the road.
	auto At = [this](EZone Z, float Metres) { for (const auto& X : World->GetStretches()) if (X.Zone == Z) return X.From + Metres * 100.f; return 12000.f; };
	float From = 0.f, Speed = 2300.f;
	switch (Shot)
	{
	case Street: From = At(EZone::Market, 128.f); Speed = 1500.f; break;
	case Wheel: From = At(EZone::Market, 290.f); break;
	case Works: From = At(EZone::Hall, 20.f); break;
	case Snow: From = At(EZone::Steps, 38.f); break;
	case Leap: From = At(EZone::Dam, 99.f); break;
	case Chase: From = At(EZone::Dam, 195.f); Speed = 2500.f; break;
	default: From = World->BeaconS() - 900.f; Speed = 0.f; break;
	}
	State = ERunState::Riding;
	Bike->Repair(100.f);
	Bike->PlaceAt(World, From);
	S = LastS = SafeS = From;
	AutoLat = Lat = 0.f;
	TrickCount = 0;
	bWantTrick = false;
	FVector P, T, R;
	World->Sample(From, P, T, R);
	Cast<UPrimitiveComponent>(Bike->GetRootComponent())->SetPhysicsLinearVelocity(T * Speed);
	StormAlpha = Shot == Chase ? 0.50f : Shot == Light ? 0.42f : 0.f;
	World->SnapWeather();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

/** Drives the rider and the camera. Real is the time that has passed for the player, whatever the speed of the shot. */
void AStormGameMode::UpdateIntro(float Real)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	if (!bAuto && LoadNext == INDEX_NONE && IntroClock > 0.5f && PC->WasInputKeyJustPressed(EKeys::AnyKey)) { EndIntro(); return; }
	Real = FMath::Min(Real, 0.1f);
	const float Was = ShotClock;
	IntroClock += Real;
	ShotClock += Real;
	if (ShotClock >= Lasts[IntroShot])
	{
		if (IntroShot + 1 >= ShotCount) { ShotClock = Lasts[IntroShot]; EndIntro(); }
		else { const float Over = ShotClock - Lasts[IntroShot]; CutTo(IntroShot + 1); ShotClock = Over; }
	}
	const float X = ShotClock, K = X / Lasts[IntroShot];
	auto Now = [&](float When) { return Was < When && X >= When; };

	// The rider looks after himself, but does not slow time or hold back.
	if (IntroShot == Light) Bike->SetControls(0.f, Bike->ForwardCms() > 40.f ? 1.f : 0.f, 0.f, true);
	else Autopilot(Real);
	bWantFocus = false;
	bWantBoost = IntroShot == Chase || (IntroShot == Leap && !Bike->IsAirborne());
	if (IntroShot == Chase || IntroShot == Leap) Boost = 1.f;
	StormAlpha = IntroShot == Chase ? 0.50f + 0.26f * K : IntroShot == Light ? FMath::Lerp(0.42f, 0.22f, K) : 0.f;
	// Lands at once: the ring that warns a player has no place in a film.
	auto Bolt = [&](float Behind, float Aside) { World->CallStrike(S - Behind, Aside); World->StrikeIn = 0.001f; };
	if (IntroShot == Chase && Now(0.7f)) Bolt(1500.f, 520.f);
	if (IntroShot == Chase && Now(2.1f)) Bolt(2400.f, -620.f);
	if (IntroShot == Chase && Now(3.6f)) Bolt(900.f, 480.f);
	if (IntroShot == Light && Now(0.7f)) { World->LightBeacon(); Sound(TEXT("S_Beacon"), 0.8f); }

	if (!IntroCam)
	{
		IntroCam = GetWorld()->SpawnActor<ACameraActor>();
		IntroCam->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	// Aim at where the bike will be when this frame is drawn.
	const FVector Me = Bike->GetActorLocation() + Bike->GetVelocity() * GetWorld()->GetDeltaSeconds();
	FVector P, T, R, From, To;
	float Wide = 60.f;
	const float Ease = FMath::SmoothStep(0.f, 1.f, K);
	switch (IntroShot)
	{
	case Street: // down from the rooftops into the market
		World->Sample(World->GetStretches()[0].From + 10200.f, P, T, R);
		From = P + T * (1500.f * Ease) + R * FMath::Lerp(-420.f, -150.f, Ease) + FVector(0, 0, FMath::Lerp(2500.f, 330.f, Ease));
		World->Sample(S + 1500.f, P, T, R);
		To = P + FVector(0, 0, FMath::Lerp(500.f, 130.f, Ease));
		Wide = 66.f;
		break;
	case Wheel: // beside the front wheel
		World->Sample(S, P, T, R);
		From = Me + T * FMath::Lerp(330.f, 120.f, K) - R * 330.f + FVector(0, 0, 15.f);
		To = Me + T * 40.f + FVector(0, 0, 45.f);
		Wide = 62.f;
		break;
	case Works: // ahead of the bike, looking back
		World->Sample(S, P, T, R);
		From = Me + T * FMath::Lerp(620.f, 400.f, K) + R * FMath::Lerp(260.f, -160.f, Ease) + FVector(0, 0, FMath::Lerp(170.f, 70.f, K));
		To = Me + FVector(0, 0, 75.f);
		Wide = 50.f;
		break;
	case Snow: // from the kerb, as it goes by
		World->Sample(SafeS + 6200.f, P, T, R);
		From = P - R * (World->HalfWidth(SafeS + 6200.f) - 60.f) + FVector(0, 0, 75.f);
		To = Me + FVector(0, 0, 50.f);
		Wide = FMath::Lerp(34.f, 58.f, FMath::Clamp(1.f - (FVector::Dist(From, Me) - 500.f) / 2600.f, 0.f, 1.f));
		break;
	case Leap: // past the ramp, as he comes over
		World->Sample(SafeS + 5000.f, P, T, R);
		From = P + R * 430.f + FVector(0, 0, 55.f);
		To = Me + FVector(0, 0, 40.f);
		Wide = FMath::Lerp(38.f, 72.f, FMath::Clamp(1.f - (FVector::Dist(From, Me) - 600.f) / 2400.f, 0.f, 1.f));
		break;
	case Chase: // ahead again, with the storm filling the sky behind
		World->Sample(S, P, T, R);
		From = Me + T * FMath::Lerp(480.f, 760.f, Ease) - R * 210.f + FVector(0, 0, FMath::Lerp(45.f, 190.f, Ease));
		From += FVector(0, 0, FMath::Sin(X * 37.f) + FMath::Sin(X * 23.f)) * 1.6f + R * FMath::Sin(X * 29.f) * 1.6f;
		To = Me + FVector(0, 0, 95.f);
		Wide = 64.f;
		break;
	default: // behind the rider, then up to the light
		World->Sample(S, P, T, R);
		From = P - T * FMath::Lerp(520.f, 900.f, Ease) - R * 230.f + FVector(0, 0, FMath::Lerp(120.f, 260.f, Ease));
		To = P + T * 6000.f + FVector(0, 0, FMath::Lerp(350.f, 2500.f, FMath::SmoothStep(0.05f, 0.6f, K)));
		Wide = 74.f;
		break;
	}
	// Never under the road.
	{ float L; const float At = World->Project(From, S, L); World->Sample(At, P, T, R); From.Z = FMath::Max(From.Z, P.Z + 30.f); }
	IntroCam->GetCameraComponent()->SetFieldOfView(Wide);
	IntroCam->SetActorLocationAndRotation(From, (To - From).Rotation());
	if (PC->GetViewTarget() != IntroCam) PC->SetViewTarget(IntroCam);
}

void AStormHUD::DrawIntro(AStormGameMode* G)
{
	const float W = Canvas->SizeX / U, Mid = W * 0.5f, X = G->ShotClock, Left = Lasts[G->IntroShot] - X;
	// Wide-screen bars
	const float Bar = 118.f * U;
	DrawRect(FLinearColor::Black, 0, 0, Canvas->SizeX, Bar);
	DrawRect(FLinearColor::Black, 0, Canvas->SizeY - Bar, Canvas->SizeX, Bar + 1.f);
	auto InOut = [&](float From, float Out) { return FMath::Clamp((X - From) * 2.2f, 0.f, 1.f) * FMath::Clamp((Left - Out) * 3.f, 0.f, 1.f); };
	if (Says[G->IntroShot][0]) Text(Says[G->IntroShot], Mid, 842, 46, FLinearColor(1.f, .92f, .8f, InOut(G->IntroShot == 0 ? 1.6f : 0.5f, 0.25f)), .5f);
	if (G->IntroShot == Light)
	{
		const float A = FMath::Clamp((X - 2.5f) * 1.6f, 0.f, 1.f);
		// Darker behind the words, fading above and below.
		for (int32 i = 0; i < 40; ++i) DrawRect(FLinearColor(.02f, .008f, .003f, .62f * A * FMath::Sin(PI * (i + 0.5f) / 40.f)), 0, FMath::FloorToFloat((560 + i * 9.5f) * U), Canvas->SizeX, FMath::FloorToFloat((560 + (i + 1) * 9.5f) * U) - FMath::FloorToFloat((560 + i * 9.5f) * U));
		Text(TEXT("STORM RUN"), Mid, 640 - 12.f * A, 150, FLinearColor(1.f, .92f, .8f, A), .5f);
		Text(TEXT("Get the light through before the storm does."), Mid, 822, 34, FLinearColor(1.f, .92f, .8f, FMath::Clamp((X - 3.4f) * 1.6f, 0.f, 1.f)), .5f);
	}
	if (G->IntroClock < 4.f) Text(TEXT("Press any key to skip"), W - 60, 1010, 22, FLinearColor(1.f, .85f, .68f, .55f * FMath::Clamp(4.f - G->IntroClock, 0.f, 1.f)), 1.f);
	// A blink of black hides each cut while the next street settles; the film opens slowly.
	float Black = G->IntroShot == 0 ? FMath::Clamp(1.f - (X - 0.4f) / 1.4f, 0.f, 1.f) : FMath::Clamp((Dark - X) / 0.10f, 0.f, 1.f);
	Black = FMath::Max3(Black, G->IntroShot + 1 < ShotCount ? FMath::Clamp(1.f - Left / 0.08f, 0.f, 1.f) : 0.f, G->Fade);
	if (Black > 0.f) DrawRect(FLinearColor(0, 0, 0, FMath::Min(Black, 1.f)), 0, 0, Canvas->SizeX, Canvas->SizeY);
}
