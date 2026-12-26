// The story: short scenes at the start line and at the beacon, played live by people of the city, and the film that ends it.
#include "StormGame.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "StormAudio.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace
{
	enum EWho { Nell, Tomas, Kestrel, You };
	const TCHAR* Names[] = { TEXT("NELL"), TEXT("TOMAS"), TEXT("KESTREL"), TEXT("YOU") };
	const FLinearColor Colors[] = { FLinearColor(1.f, .67f, .22f), FLinearColor(.62f, .80f, 1.f), FLinearColor(.45f, .92f, .58f), FLinearColor(1.f, .92f, .8f) };
	/** Which of the six bodies of the crowd each of them has. */
	const int32 Bodies[] = { 5, 2, 3 };

	struct FLine { EWho Who; const TCHAR* Say; };
	/** Ten scenes before the deliveries, then ten at the beacon after them. The special jobs can be done in any order, so none of them leans on another. */
	const TArray<TArray<FLine>>& Script()
	{
		static const TArray<TArray<FLine>> All = {
			{ { Nell, TEXT("You came. Nobody else would.") }, { Nell, TEXT("The beacon has been dark for nine nights. Every ship and every road is blind.") }, { You, TEXT("What does it need?") }, { Nell, TEXT("Glass, first. Old Tomas is waiting at the dam. Get there before that storm does.") } },
			{ { Nell, TEXT("Tomas lit it for one night, and the lamps on Copper Row came back on.") }, { You, TEXT("So it works.") }, { Nell, TEXT("Until the oil runs out. It has run out.") } },
			{ { Nell, TEXT("Mirrors, this time. They throw the light out past the harbour.") }, { Kestrel, TEXT("Mirrors? In your hands? I give them two streets.") }, { You, TEXT("Friend of yours?") }, { Nell, TEXT("Kestrel. The fastest courier in the city. Just ask her.") } },
			{ { Kestrel, TEXT("I turned this job down. Quicksilver eats the crate, and then it eats you.") }, { You, TEXT("Why tell me?") }, { Kestrel, TEXT("Because the good ones never last.") } },
			{ { Nell, TEXT("It took eleven years to grind this lens. There is no other.") }, { Nell, TEXT("Break it, and there is no beacon. Not this year. Not ever.") }, { You, TEXT("No pressure, then.") } },
			{ { Nell, TEXT("No lamp parts today. Six sickbeds, and the doctors have nothing left.") }, { Nell, TEXT("Ride through the green gates. They will take it from your hand.") }, { You, TEXT("They won't have to wait.") } },
			{ { Kestrel, TEXT("The city pays one courier. One. First to the dam gets the work.") }, { You, TEXT("And the other?") }, { Kestrel, TEXT("Goes home. Try to keep up.") } },
			{ { Nell, TEXT("The harbour is gone. The storm just walked in and took it.") }, { Nell, TEXT("Tomas needs these charts to see where it goes next. It will be right behind you.") }, { You, TEXT("Then I won't look back.") } },
			{ { Nell, TEXT("This lamp travels lit. Your back wheel works the pump.") }, { Nell, TEXT("Slow down, and it dies. Crash, and it dies faster.") }, { You, TEXT("So, don't stop.") }, { Nell, TEXT("Now you sound like a courier.") } },
			{ { Nell, TEXT("Every lamp in the city went out an hour ago. This is the last flame.") }, { Kestrel, TEXT("I'll take the low road and draw the raiders off.") }, { You, TEXT("Why would you do that?") }, { Kestrel, TEXT("Because you never once turned back.") }, { Nell, TEXT("Light the posts, then the beacon. Go!") } },

			{ { Tomas, TEXT("Is it whole? It is! Nine nights, and you ride in with glass.") }, { Tomas, TEXT("It will burn tonight. By morning the wind will have it. The big lamp needs much more.") }, { You, TEXT("Then I'll bring more.") } },
			{ { Tomas, TEXT("Good oil. I can smell it from here.") }, { Tomas, TEXT("Forty years I have kept this light, and I never once asked who carried the oil.") }, { You, TEXT("Somebody has to.") } },
			{ { Tomas, TEXT("Look at that. I can see the harbour wall.") }, { Tomas, TEXT("The whole city used to set its clocks by this light. It will again.") } },
			{ { Tomas, TEXT("Slowly. Slowly. There. The lamp floats on it, you see.") }, { Tomas, TEXT("Three tons, and one finger can turn it.") }, { You, TEXT("One finger. And one long ride.") } },
			{ { Tomas, TEXT("My wife ground this glass. She never saw it lit.") }, { You, TEXT("Everyone saw it tonight.") }, { Tomas, TEXT("Ride home safe. Please.") } },
			{ { Tomas, TEXT("They told me about the boy on Low Steps. He is sitting up and asking for soup.") }, { You, TEXT("Good.") }, { Tomas, TEXT("A light is not only a lamp, you know.") } },
			{ { Kestrel, TEXT("Nobody beats me on that road.") }, { You, TEXT("Somebody did.") }, { Kestrel, TEXT("Same time tomorrow?") } },
			{ { Tomas, TEXT("I have read charts all my life. This storm does not wander.") }, { Tomas, TEXT("It is coming for the light.") }, { You, TEXT("Then we make the light bigger.") } },
			{ { Tomas, TEXT("Still burning! You carried fire through the rain!") }, { Tomas, TEXT("One more ride like that, and we finish this.") } },
			{ { Tomas, TEXT("It's holding. It's holding! Look at the storm!") }, { Kestrel, TEXT("You made it.") }, { You, TEXT("We made it.") }, { Nell, TEXT("Listen. The whole city is outside.") } } };
		return All;
	}
	float Reads(const TCHAR* Say) { return 1.5f + 0.058f * FCString::Strlen(Say); }

	// ---- the ending: five shots, cut to S_End (Tools/make_music.py)
	enum EEnd { Harbour, Morning, Friends, Road, Finish, EndCount };
	constexpr float Lasts[EndCount] = { 7.f, 7.f, 6.f, 6.f, 10.f };
	const TCHAR* Says[EndCount] = { TEXT("That night, the beacon held."), TEXT("In the morning, the storm was gone."), TEXT("Doors opened. Lamps were mended."), TEXT("And the road belonged to the riders again."), TEXT("") };
	/** Delivery to the street it brings back to life. */
	const int32 Wakes[] = { 4, 5, 6, 3, 0, 2, 1 };
}

// ---------------------------------------------------------------- the city wakes up

int32 AStormGameMode::Wins() const
{
	static const int32 Forced = [] { int32 V = -1; FParse::Value(FCommandLine::Get(), TEXT("StormWins="), V); return V; }();
	if (Forced >= 0) return Forced;
	if (bAuto && !bScenes) return FDelivery::All().Num();
	int32 N = 0;
	for (int32 i = 0; i < FDelivery::All().Num(); ++i) N += Save->Best[i].Stars > 0;
	return N;
}

void AStormGameMode::WakeStreets()
{
	const int32 N = Wins(), Total = FDelivery::All().Num();
	for (int32 i = 0; i < UE_ARRAY_COUNT(Wakes); ++i) World->Awake[Wakes[i]] = N >= Total || bNextIsEnding || (Save->Told & (1 << 20)) || (bAuto ? i < N : Save->Best[i].Stars > 0);
}

int32 AStormGameMode::StreetsAwake() const
{
	int32 N = 0;
	for (bool b : World->Awake) N += b;
	return N;
}

/** What the win just made has changed in free ride. */
FString AStormGameMode::WokeUp() const
{
	if (!bFirstWin) return FString();
	FString Out;
	static const TCHAR* Streets[] = { TEXT("SALT QUAY"), TEXT("THE SIDINGS"), TEXT("LOW STEPS"), TEXT("FOUNDRY ROAD"), TEXT("COPPER ROW"), TEXT("LANTERN ALLEY"), TEXT("GLASS LANE") };
	if (Delivery < UE_ARRAY_COUNT(Wakes)) Out = FString::Printf(TEXT("%s comes back to life"), Streets[Wakes[Delivery]]);
	for (const FErrand& E : AStormWorld::Errands()) if (E.Wins > 0 && E.Wins == Wins()) Out += FString(Out.IsEmpty() ? TEXT("") : TEXT(".  ")) + TEXT("New race: ") + E.Name;
	return Out;
}

// ---------------------------------------------------------------- the cast

int32 AStormWorld::PutOnStage(int32 Part, int32 Body, float S, float Lat, float Stand)
{
	// Borrow whoever has the right body and lives nearest.
	int32 Best = INDEX_NONE;
	float Least = TNumericLimits<float>::Max();
	for (int32 i = Body; i < Walkers.Num(); i += 6)
		if (const float D = FMath::Abs(Walkers[i].HomeS - S); Walkers[i].Role < 0 && D < Least && (!IsFree() || Walkers[i].Slot != INDEX_NONE || D > 0.f)) { Least = D; Best = i; }
	if (Best == INDEX_NONE) return Best;
	FWalker& W = Walkers[Best];
	Stage.Emplace(Best, W);
	W.S = W.HomeS = S; W.Lat = W.HomeLat = Lat; W.Speed = W.Pace = W.Dodge = W.In = 0.f;
	W.Stand = W.Facing = Stand;
	W.Habit = EHabit::Hang;
	W.Role = Part;
	StageS = S;
	if (IsFree())
	{
		W.Street = StreetAt(S);
		FVector P, T, R;
		Sample(S, P, T, R);
		W.At = P + R * Lat;
	}
	return Best;
}

void AStormWorld::ClearStage()
{
	for (const auto& X : Stage) if (Walkers.IsValidIndex(X.Key)) { const int32 Slot = Walkers[X.Key].Slot; Walkers[X.Key] = X.Value; Walkers[X.Key].Slot = Slot; }
	Stage.Reset();
	HideBike(Guest);
	HideBike(Double);
}

/** Middle of the face. */
FVector AStormWorld::FaceOf(int32 Walker) const { return Walkers.IsValidIndex(Walker) ? Walkers[Walker].At + FVector(0, 0, 160.f * SizeOf(Walker)) : FVector::ZeroVector; }

void AStormWorld::LeaveBike(FRoadBike& B, float S, float Lat, float Turn)
{
	ShowBike(B, S, Lat, 0.f, -6.f, 0.f, 0.f, Turn);
	for (UStaticMeshComponent* C : B.Person) C->SetVisibility(false);
}

// ---------------------------------------------------------------- scenes

void AStormGameMode::StartScene(int32 Which)
{
	const TArray<FLine>& L = Script()[Which];
	bScene = true;
	Scene = Which;
	SceneLine = -1;
	SetFocus(false);
	Bike->SetControls(0.f, 1.f, 0.f, true);
	for (int32& X : OnSet) X = INDEX_NONE;
	const float Edge = World->HalfWidth(S) - 45.f;
	auto Facing = [&](float AtS, float AtLat) { return FMath::RadiansToDegrees(FMath::Atan2(Lat - 20.f - AtLat, S - AtS)); };
	int32 N = 0;
	for (const FLine& X : L)
	{
		if (X.Who == You || OnSet[X.Who] != INDEX_NONE) continue;
		// The first stands to the left of the bike, the next beyond the sidecar, the third ahead between them.
		const FVector2f Spots[] = { { 95.f, -185.f }, { 150.f, 235.f }, { 330.f, -70.f } };
		const FVector2f At = Spots[FMath::Min(N++, 2)];
		const float AtS = S + At.X, AtLat = FMath::Clamp(Lat + At.Y, -Edge, Edge);
		OnSet[X.Who] = World->PutOnStage(X.Who, Bodies[X.Who], AtS, AtLat, Facing(AtS, AtLat));
		if (X.Who == Kestrel)
		{
			if (!World->Guest.Root) World->Guest = World->MakeBike(1, FLinearColor(.02f, .16f, .10f), FLinearColor(.035f, .034f, .038f));
			const float Side = FMath::Sign(AtLat - Lat);
			World->LeaveBike(World->Guest, AtS + 150.f, FMath::Clamp(AtLat + 60.f * Side, -Edge, Edge), 150.f * Side);
		}
	}
	AStormWorld::HideBike(World->Rival);
	AStormWorld::HideBike(World->Ghost);
	UE_LOG(LogTemp, Display, TEXT("STORM scene %d starts, %d on stage"), Which, N);
	NextLine();
}

void AStormGameMode::NextLine()
{
	const TArray<FLine>& L = Script()[Scene];
	if (++SceneLine >= L.Num()) { EndScene(); return; }
	SceneClock = 0.f;
	for (int32 i = 0; i < 3; ++i) if (OnSet[i] != INDEX_NONE) World->Walkers[OnSet[i]].Habit = L[SceneLine].Who == i ? EHabit::Talk : i == Kestrel ? EHabit::Fold : EHabit::Hang;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
	Sound(TEXT("S_Rattle"), 0.12f, 0.8f);
}

void AStormGameMode::EndScene()
{
	if (!bScene) return;
	bScene = false;
	World->ClearStage();
	Save->Told |= 1 << Scene;
	Save->Store(SaveSlot);
	StateTime = Scene < 10 ? 0.f : 99.f;
	if (Scene < 10 && World->Rival.Root) World->ShowBike(World->Rival, RivalS, RivalLat, 0.f, 0.f, 0.f);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetViewTarget(Bike);
		if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	UE_LOG(LogTemp, Display, TEXT("STORM scene %d over"), Scene);
}

/** Plays the scene that belongs here, if it has not been seen. */
bool AStormGameMode::TryScene(int32 Which)
{
	if (bScene || (bAuto && !bScenes) || World->IsFree() || !Script().IsValidIndex(Which) || (Save->Told & (1 << Which))) return false;
	StartScene(Which);
	return bScene;
}

void AStormGameMode::UpdateScene(float Real)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !bScene) return;
	Bike->SetControls(0.f, 1.f, 0.f, true);
	Real = FMath::Min(Real, 0.1f);
	SceneClock += Real;
	const TArray<FLine>& L = Script()[Scene];
	const bool bLate = SceneClock > 0.25f;
	auto Hit = [&](std::initializer_list<FKey> Keys) { for (const FKey& K : Keys) if (PC->WasInputKeyJustPressed(K)) return true; return false; };
	if (!bAuto && bLate && Hit({ EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right })) { EndScene(); return; }
	if (bLate && ((!bAuto && Hit({ EKeys::SpaceBar, EKeys::Enter, EKeys::E, EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Bottom })) || SceneClock > (bScenes ? 2.f : Reads(L[SceneLine].Say)))) NextLine();
	if (!bScene) return;

	const FLine& Now = L[SceneLine];
	const FTransform B = Bike->GetActorTransform();
	const FBikeSpec& Mine = Bike->Spec();
	const FVector Rider = B.TransformPosition(FVector(-8.f, Mine.Seat().Y, Mine.bLow ? 88.f : Mine.bCar ? 96.f : 98.f));
	// Whoever is being spoken to, or is speaking, is the other end of the picture.
	int32 Other = INDEX_NONE;
	for (int32 i = SceneLine; i >= 0 && Other == INDEX_NONE; --i) if (L[i].Who != You) Other = OnSet[L[i].Who];
	for (int32 i = SceneLine; i < L.Num() && Other == INDEX_NONE; ++i) if (L[i].Who != You) Other = OnSet[L[i].Who];
	const FVector Head = World->FaceOf(Now.Who == You || OnSet[Now.Who] == INDEX_NONE ? Other : OnSet[Now.Who]);
	const FVector Toward = (Rider - Head).GetSafeNormal2D(), Side = FVector::CrossProduct(FVector::UpVector, Toward);
	const float Push = 1.f - 0.018f * FMath::Min(SceneClock, 5.f);
	FVector From, To;
	float Wide = 40.f;
	if (SceneLine == 0)
	{
		// The first picture shows where everybody is.
		const FVector Mid = (Rider + Head) * 0.5f, Out = Scene < 10 ? B.GetUnitAxis(EAxis::X) : -B.GetUnitAxis(EAxis::X);
		From = Mid + Out * 430.f * Push + B.GetUnitAxis(EAxis::Y) * (Scene < 10 ? -120.f : 60.f) + FVector(0, 0, Scene < 10 ? 25.f : -30.f);
		To = Mid + FVector(0, 0, Scene < 10 ? -12.f : 55.f);
		Wide = Scene < 10 ? 46.f : 58.f;
	}
	else if (Now.Who == You)
	{
		To = Rider + FVector(0, 0, Mine.bCar ? -3.f : 7.f);
		From = To - Toward.RotateAngleAxis(-24.f, FVector::UpVector) * 185.f * Push + FVector(0, 0, 4.f);
		// Into the car it looks straight in between the windscreen posts.
		if (Mine.bCar) From = To + B.GetUnitAxis(EAxis::X).RotateAngleAxis(FVector::DotProduct(Toward, B.GetUnitAxis(EAxis::Y)) > 0.f ? -13.f : 9.f, FVector::UpVector) * 175.f * Push + FVector(0, 0, 6.f);
	}
	else
	{
		// Close, a little to one side, and to the other side the next time.
		const float Turn = SceneLine % 2 ? 26.f : -20.f;
		To = Head + FVector(0, 0, 3.f);
		From = To + Toward.RotateAngleAxis(Turn, FVector::UpVector) * (SceneLine % 2 ? 135.f : 170.f) * Push + FVector(0, 0, 3.f);
	}
	{ FVector P, T, R; float Q; const float At = World->Project(From, S, Q); World->Sample(At, P, T, R); From.Z = FMath::Max(From.Z, P.Z + 40.f); }
	Film(From, To, Wide, SceneLine == 0 ? 0.f : FVector::Dist(From, To));

	if (bScenes && bShots && SceneClock > 1.2f && ScenePic != Scene * 10 + SceneLine)
	{
		ScenePic = Scene * 10 + SceneLine;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/scene%02d_%d.png"), Scene, SceneLine), true, false);
	}
}

/** Points the film camera. Sharp is the distance in focus, or 0 for everything. */
void AStormGameMode::Film(const FVector& From, const FVector& To, float Wide, float Sharp)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!IntroCam)
	{
		IntroCam = GetWorld()->SpawnActor<ACameraActor>();
		IntroCam->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	UCameraComponent* C = IntroCam->GetCameraComponent();
	C->SetFieldOfView(Wide);
	C->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = C->PostProcessSettings.bOverride_DepthOfFieldFstop = Sharp > 0.f;
	C->PostProcessSettings.DepthOfFieldFocalDistance = Sharp;
	C->PostProcessSettings.DepthOfFieldFstop = 2.8f;
	IntroCam->SetActorLocationAndRotation(From, (To - From).Rotation());
	if (PC && PC->GetViewTarget() != IntroCam) PC->SetViewTarget(IntroCam);
}

void AStormHUD::DrawScene(AStormGameMode* G)
{
	const float W = Canvas->SizeX / U, Mid = W * 0.5f;
	const float Bar = 118.f * U * FMath::Clamp(G->SceneLine ? 1.f : G->SceneClock * 3.f, 0.f, 1.f);
	DrawRect(FLinearColor::Black, 0, 0, Canvas->SizeX, Bar);
	DrawRect(FLinearColor::Black, 0, Canvas->SizeY - Bar, Canvas->SizeX, Bar + 1.f);
	const TArray<FLine>& All = Script()[G->Scene];
	if (!All.IsValidIndex(G->SceneLine)) return;
	const FLine& L = All[G->SceneLine];
	const float A = FMath::Clamp((G->SceneClock - 0.1f) * 5.f, 0.f, 1.f);
	for (int32 i = 0; i < 20; ++i) DrawRect(FLinearColor(0, 0, 0, .55f * A * i / 20.f), 0, FMath::FloorToFloat((800 + i * 8.1f) * U), Canvas->SizeX, FMath::FloorToFloat((800 + (i + 1) * 8.1f) * U) - FMath::FloorToFloat((800 + i * 8.1f) * U));
	Text(Names[L.Who], Mid, 838, 24, Colors[L.Who].CopyWithNewOpacity(A), .5f);
	Text(L.Say, Mid, 872, 36, FLinearColor(1.f, .95f, .88f, A), .5f);
	Text(G->bPad ? TEXT("A  next     B  skip") : TEXT("SPACE  next     ESC  skip"), W - 60, 1010, 22, FLinearColor(1.f, .85f, .68f, .5f), 1.f);
	if (G->Fade > 0.f) DrawRect(FLinearColor(0, 0, 0, FMath::Min(G->Fade, 1.f)), 0, 0, Canvas->SizeX, Canvas->SizeY);
}

// ---------------------------------------------------------------- the ending

/** Goes to the district first; the film starts when it stands. */
void AStormGameMode::RollEnding()
{
	if (LoadNext != INDEX_NONE) return;
	UGameplayStatics::SetGamePaused(this, false);
	LoadNext = FDelivery::Free;
	bNextIsTitle = false;
	bNextIsEnding = true;
}

void AStormGameMode::StartEnding()
{
	Open(EScreen::None);
	bIntro = bEnding = true;
	IntroShot = -1;
	IntroClock = 0.f;
	Bike->SetActorHiddenInGame(true);
	World->LightTower(0);
	if (Audio) IntroMusic = Audio->Music(TEXT("S_End"));
	UE_LOG(LogTemp, Display, TEXT("STORM ending starts"));
	CutEnding(0);
}

void AStormGameMode::EndEnding()
{
	if (!bEnding || LoadNext != INDEX_NONE) return;
	UE_LOG(LogTemp, Display, TEXT("STORM ending over in shot %d"), IntroShot + 1);
	if (IntroMusic) IntroMusic->FadeOut(1.5f, 0.f);
	IntroMusic = nullptr;
	Save->Told |= 1 << 20;
	Save->Store(SaveSlot);
	Fade = 0.f;
	GoToTitle();
}

void AStormGameMode::CutEnding(int32 Shot)
{
	IntroShot = Shot;
	ShotClock = 0.f;
	World->ClearStage();
	const float Quay = World->PlaceS(World->SwitchPlace(0)), Copper = World->PlaceS({ 4, 315.f });
	auto Park = [&](float At) { Bike->PlaceAt(World, At); S = LastS = SafeS = At; World->TrackBike(Bike->GetActorLocation(), FVector::ZeroVector, Bike->GetActorForwardVector()); };
	switch (Shot)
	{
	case Harbour: Park(Quay - 2500.f); break;
	case Morning: Park(Copper); break;
	case Friends:
		Park(Copper + 500.f);
		World->PutOnStage(Nell, Bodies[Nell], Copper, 250.f, 172.f);
		World->PutOnStage(Tomas, Bodies[Tomas], Copper + 25.f, 335.f, 186.f);
		if (!World->Guest.Root) World->Guest = World->MakeBike(1, FLinearColor(.02f, .16f, .10f), FLinearColor(.035f, .034f, .038f));
		break;
	case Road:
	{
		Park(Copper - 6000.f);
		const FLinearColor Mine = FGarage::Items(ELook::Paint)[Save->Paint].Color;
		if (!World->Double.Root) World->Double = World->MakeBike(Save->Bike, Mine, FLinearColor(.20f, .09f, .04f));
		if (!World->Guest.Root) World->Guest = World->MakeBike(1, FLinearColor(.02f, .16f, .10f), FLinearColor(.035f, .034f, .038f));
		break;
	}
	default: Park(Quay - 2500.f); break;
	}
	// Those on stage look at the light, not at the bike.
	for (const auto& X : World->Stage) World->Walkers[X.Key].Habit = World->Walkers[X.Key].Role == Nell ? EHabit::Talk : EHabit::Hang;
	World->SnapWeather();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

void AStormGameMode::UpdateEnding(float Real)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	Bike->SetControls(0.f, 1.f, 0.f, true);
	if (!bAuto && LoadNext == INDEX_NONE && IntroClock > 1.5f && PC->WasInputKeyJustPressed(EKeys::AnyKey)) { EndEnding(); return; }
	Real = FMath::Min(Real, 0.1f);
	IntroClock += Real;
	ShotClock += Real;
	if (ShotClock >= Lasts[IntroShot])
	{
		if (IntroShot + 1 >= EndCount) { ShotClock = Lasts[IntroShot]; EndEnding(); }
		else { const float Over = ShotClock - Lasts[IntroShot]; CutEnding(IntroShot + 1); ShotClock = Over; }
	}
	const float K = ShotClock / Lasts[IntroShot], Ease = FMath::SmoothStep(0.f, 1.f, K);
	const float Quay = World->PlaceS(World->SwitchPlace(0)), Copper = World->PlaceS({ 4, 315.f });
	StormAlpha = IntroShot == Harbour ? FMath::Lerp(0.40f, 0.12f, K) : 0.f;
	// The night goes by while the light turns, and the sun comes up over the roofs.
	World->SetHour(IntroShot == Harbour ? 3.4f + 0.8f * K : IntroShot == Morning ? FMath::Lerp(5.0f, 7.6f, K) : IntroShot == Friends ? 8.2f : IntroShot == Road ? 8.6f : FMath::Lerp(17.6f, 20.4f, K));
	FVector P, T, R, From, To;
	float Wide = 60.f, Sharp = 0.f;
	const FVector Tower = World->LanternOf(0);
	// A place in the air beside the light, above the cranes, so many degrees round from straight across the road.
	auto Circle = [&](float Deg, float Away, float Up)
	{
		World->Sample(Quay, P, T, R);
		const FVector Out = (P - Tower).GetSafeNormal2D().RotateAngleAxis(Deg, FVector::UpVector);
		From = Tower + Out * Away + FVector(0, 0, Up);
		To = Tower - FVector(0, 0, 260.f);
	};
	switch (IntroShot)
	{
	case Harbour: // round the light, high over the wet quay
		Circle(FMath::Lerp(-55.f, -20.f, K), FMath::Lerp(4200.f, 2700.f, Ease), FMath::Lerp(1500.f, 650.f, Ease));
		Wide = 60.f;
		break;
	case Morning: // over the roofs as the day breaks
		World->Sample(Copper - FMath::Lerp(5200.f, 3600.f, K), P, T, R);
		From = P + FVector(0, 0, FMath::Lerp(1500.f, 1150.f, Ease));
		To = P + T * 6000.f + FVector(0, 0, FMath::Lerp(1250.f, 500.f, Ease));
		Wide = 68.f;
		break;
	case Friends:
	{
		int32 A = INDEX_NONE, C = INDEX_NONE;
		for (const auto& X : World->Stage) (A == INDEX_NONE ? A : C) = X.Key;
		const FVector Mid = (World->FaceOf(A) + World->FaceOf(C)) * 0.5f;
		World->Sample(Copper, P, T, R);
		From = Mid - T * FMath::Lerp(330.f, 260.f, Ease) - R * 40.f + FVector(0, 0, 0.f);
		To = Mid + FVector(0, 0, -14.f);
		Wide = 42.f; Sharp = FVector::Dist(From, To);
		break;
	}
	case Road: // two riders side by side
	{
		const float Speed = 1900.f, Now = Copper - 7600.f + Speed * ShotClock;
		World->ShowBike(World->Double, Now, -95.f + 25.f * FMath::Sin(ShotClock * 0.9f), Speed, 4.f * FMath::Cos(ShotClock * 0.9f), Real);
		World->ShowBike(World->Guest, Now + 160.f * FMath::Sin(ShotClock * 0.55f - 0.6f), 130.f + 20.f * FMath::Sin(ShotClock * 1.1f + 1.f), Speed, 3.f * FMath::Cos(ShotClock * 1.1f + 1.f), Real);
		World->Sample(Now + FMath::Lerp(620.f, 460.f, Ease), P, T, R);
		From = P + R * FMath::Lerp(230.f, -140.f, Ease) + FVector(0, 0, FMath::Lerp(60.f, 150.f, Ease));
		World->Sample(Now + 40.f, P, T, R);
		To = P + FVector(0, 0, 95.f);
		Wide = 58.f;
		break;
	}
	default: // evening, and the light coming on over the harbour
		Circle(FMath::Lerp(150.f, 185.f, K), FMath::Lerp(2600.f, 5600.f, Ease), FMath::Lerp(350.f, 1000.f, Ease));
		To -= FVector(0, 0, FMath::Lerp(350.f, 700.f, Ease)); // the light above the title
		Wide = 62.f;
		break;
	}
	Film(From, To, Wide, Sharp);
	if (bShots && ShotClock > Lasts[IntroShot] * 0.5f && ScenePic != 900 + IntroShot * 2 + (ShotClock > Lasts[IntroShot] * 0.9f))
	{
		ScenePic = 900 + IntroShot * 2 + (ShotClock > Lasts[IntroShot] * 0.9f);
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/end%02d.png"), ScenePic - 900), true, false);
	}
}

void AStormHUD::DrawEnding(AStormGameMode* G)
{
	const float W = Canvas->SizeX / U, Mid = W * 0.5f, X = G->ShotClock, Left = Lasts[G->IntroShot] - X, Bar = 118.f * U;
	DrawRect(FLinearColor::Black, 0, 0, Canvas->SizeX, Bar);
	DrawRect(FLinearColor::Black, 0, Canvas->SizeY - Bar, Canvas->SizeX, Bar + 1.f);
	auto In = [&](float From) { return FMath::Clamp((X - From) * 1.6f, 0.f, 1.f); };
	if (Says[G->IntroShot][0]) Text(Says[G->IntroShot], Mid, 842, 46, FLinearColor(1.f, .92f, .8f, In(0.8f) * FMath::Clamp((Left - 0.25f) * 3.f, 0.f, 1.f)), .5f);
	if (G->IntroShot == Finish)
	{
		for (int32 i = 0; i < 40; ++i) DrawRect(FLinearColor(.02f, .008f, .003f, .6f * In(1.8f) * FMath::Sin(PI * (i + 0.5f) / 40.f)), 0, FMath::FloorToFloat((540 + i * 10.f) * U), Canvas->SizeX, FMath::FloorToFloat((540 + (i + 1) * 10.f) * U) - FMath::FloorToFloat((540 + i * 10.f) * U));
		Text(TEXT("STORM RUN"), Mid, 610 - 12.f * In(1.8f), 150, FLinearColor(1.f, .92f, .8f, In(1.8f)), .5f);
		Text(TEXT("The end. The city is yours."), Mid, 792, 34, FLinearColor(1.f, .92f, .8f, In(3.f)), .5f);
		Text(TEXT("Thank you for riding."), Mid, 846, 28, FLinearColor(1.f, .85f, .68f, .8f * In(4.2f)), .5f);
	}
	float Black = G->IntroShot == 0 ? FMath::Clamp(1.f - (X - 0.3f) / 1.4f, 0.f, 1.f) : FMath::Clamp((0.22f - X) / 0.1f, 0.f, 1.f);
	Black = FMath::Max3(Black, G->IntroShot + 1 < EndCount ? FMath::Clamp(1.f - Left / 0.08f, 0.f, 1.f) : FMath::Clamp(1.f - Left / 1.2f, 0.f, 1.f), G->Fade);
	if (Black > 0.f) DrawRect(FLinearColor(0, 0, 0, FMath::Min(Black, 1.f)), 0, 0, Canvas->SizeX, Canvas->SizeY);
}

// ---------------------------------------------------------------- -StormScenes: plays every scene and the ending, then leaves

void AStormGameMode::TestScenes()
{
	if (bScene || bIntro || LoadNext != INDEX_NONE || Fade > 0.f) return;
	const int32 Last = FDelivery::All().Num();
	switch (SceneStep)
	{
	case 0: if (FParse::Param(FCommandLine::Get(), TEXT("StormEnding"))) { SceneStep = 4; RollEnding(); break; }
		Save->Told = 0; if (Delivery >= Last || !TryScene(Delivery)) UE_LOG(LogTemp, Error, TEXT("STORM scene %d would not play"), Delivery); ++SceneStep; break;
	case 1: SafeS = World->BeaconS() - 900.f; Bike->PlaceAt(World, SafeS); S = LastS = SafeS; State = ERunState::Riding; Finish(ERunState::Won); ++SceneStep; break;
	case 2: if (Save->Told & (1 << (10 + Delivery))) ++SceneStep; break;
	case 3:
		if (Delivery + 1 < Last) { SceneStep = 0; StartDelivery(Delivery + 1); }
		else { SceneStep = 4; RollEnding(); }
		break;
	default:
		if (Save->Told & (1 << 20)) { UE_LOG(LogTemp, Display, TEXT("STORM SCENES DONE told=%x"), Save->Told); FPlatformMisc::RequestExit(false); SceneStep = 5; }
		break;
	}
}
