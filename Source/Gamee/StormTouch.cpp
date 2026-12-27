// Phones: buttons on the glass that press the same keys a keyboard would, and a picture that keeps itself at sixty a second.
#include "StormPhone.h"
#include "StormGame.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GlobalRenderResources.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "StormGarage.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "RHI.h"
#include "Scalability.h"

namespace
{
	int32 PhoneTier = 0;
	float PhoneScale = 70.f;
	constexpr float LeastScale = 50.f, MostScale = 85.f;

	void SetVar(const TCHAR* Name, float V)
	{
		if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(V, ECVF_SetByCode);
	}
}

bool StormPhone::On()
{
#if PLATFORM_ANDROID || PLATFORM_IOS
	return true;
#else
	static const bool bTry = FParse::Param(FCommandLine::Get(), TEXT("StormPhone"));
	return bTry;
#endif
}

int32 StormPhone::Tier() { return PhoneTier; }
float StormPhone::DrawScale() { return PhoneScale; }

void StormPhone::Start()
{
	if (!On()) return;
	// Unreal has a word to say about the sky in test builds. The clouds cover it.
	GAreScreenMessagesEnabled = false;
	Scalability::FQualityLevels Q;
	Q.SetFromSingleQualityLevel(1);
	Scalability::SetQualityLevels(Q);
	const TPair<const TCHAR*, float> Light[] = {
		{ TEXT("t.MaxFPS"), 60.f }, { TEXT("r.ScreenPercentage"), PhoneScale }, { TEXT("r.VolumetricFog"), 0.f }, { TEXT("r.MotionBlurQuality"), 0.f }, { TEXT("r.DepthOfFieldQuality"), 0.f },
		{ TEXT("r.LensFlareQuality"), 0.f }, { TEXT("r.BloomQuality"), 2.f }, { TEXT("r.AmbientOcclusionLevels"), 0.f }, { TEXT("r.ContactShadows"), 0.f }, { TEXT("r.DistanceFieldAO"), 0.f },
		{ TEXT("r.ViewDistanceScale"), 1.f }, { TEXT("r.Shadow.CSM.MaxCascades"), 1.f }, { TEXT("r.Shadow.CSM.MaxMobileCascades"), 1.f }, { TEXT("r.Shadow.MaxCSMResolution"), 1024.f }, { TEXT("r.Shadow.RadiusThreshold"), 0.06f },
		{ TEXT("r.MaxAnisotropy"), 2.f }, { TEXT("r.SkyAtmosphere.FastSkyLUT"), 1.f }, { TEXT("r.Streaming.PoolSize"), 600.f } };
	for (const auto& X : Light) SetVar(X.Key, X.Value);
}

void StormPhone::Pace(float RealDt)
{
	if (!On()) return;
	static float Clock = 0.f, Sum = 0.f, SumGpu = 0.f, SumCpu = 0.f, Rest = 0.f, Slow = 0.f;
	static int32 Count = 0;
	// The hiccup of a city being built says nothing about the picture.
	if (RealDt > 0.12f) return;
	const float Ms = RealDt * 1000.f;
	float Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	// Tests on a fast PC can pretend to have a slow phone.
	static const float Pretend = [] { float V = 0.f; FParse::Value(FCommandLine::Get(), TEXT("StormSlowGpu="), V); return V; }();
	if (Pretend > 0.f) Gpu = Pretend * FMath::Square(PhoneScale / 70.f) * (1.f - 0.2f * PhoneTier);
	Clock += RealDt; Sum += Ms; SumGpu += Gpu; ++Count;
	SumCpu += FPlatformTime::ToMilliseconds(FMath::Max(GGameThreadTime, GRenderThreadTime));
	Rest = FMath::Max(0.f, Rest - RealDt);
	if (Clock < 0.5f) return;
	const float Took = FMath::Max(Sum, Pretend > 0.f ? SumGpu : 0.f) / Count, Drew = SumGpu / Count, Thought = SumCpu / Count, Was = PhoneScale;
	Clock = Sum = SumGpu = SumCpu = 0.f; Count = 0;

	const bool bLate = Took > 17.6f, bPixels = Drew < 0.5f || Drew > 14.f;
	if (bLate && bPixels && PhoneScale > LeastScale) { PhoneScale = FMath::Max(LeastScale, PhoneScale - (Took > 22.f ? 10.f : 5.f)); Rest = 6.f; Slow = 0.f; }
	else if (bLate && (Thought > 14.f || PhoneScale <= LeastScale)) Slow += 0.5f;
	else
	{
		Slow = FMath::Max(0.f, Slow - 0.25f);
		// Sharper again only with plenty in hand, so it does not go up and down all the time.
		if (Drew > 0.5f && Drew < 10.5f && Rest <= 0.f && PhoneScale < MostScale) { PhoneScale += 5.f; Rest = 4.f; }
	}
	if (Slow >= 2.f && PhoneTier < 2) { ++PhoneTier; Slow = 0.f; UE_LOG(LogTemp, Display, TEXT("STORM phone tier %d, frame %.1f ms, gpu %.1f, cpu %.1f"), PhoneTier, Took, Drew, Thought); }
	if (PhoneScale != Was) { SetVar(TEXT("r.ScreenPercentage"), PhoneScale); UE_LOG(LogTemp, Display, TEXT("STORM phone draws %.0f%%, frame %.1f ms, gpu %.1f"), PhoneScale, Took, Drew); }
}

FString StormPhone::Words(const FString& Say)
{
	static const TPair<const TCHAR*, const TCHAR*> Whole[] = {
		{ TEXT("W / S "), TEXT("Drag on the left side to steer. The buttons on the right do the rest.") },
		{ TEXT("In the air: "), TEXT("In the air:  TRICK  superman     TRICK and steer  whip     TRICK and BRAKE  backflip     finish before you land") },
		{ TEXT("Press W in"), TEXT("Press GAS in the gold for a perfect start") }, { TEXT("Press E"), TEXT("Tap LIGHT") },
		{ TEXT("Press any key"), TEXT("Tap to skip") }, { TEXT("SPACE  next"), TEXT("Tap for the next line") }, { TEXT("LEFT  RIGHT  choose"), TEXT("Tap what you want to say") },
		{ TEXT("ESC  skip"), TEXT("") }, { TEXT("ARROWS  choose"), TEXT("Tap to choose") }, { TEXT("Left and right to change"), TEXT("Tap the left or right half of a line to change it") },
		{ TEXT("Q  give up"), TEXT("") }, { TEXT("E  take the job"), TEXT("Tap TAKE") }, { TEXT("M  city map"), TEXT("") } };
	for (const auto& X : Whole) if (Say.StartsWith(X.Key, ESearchCase::CaseSensitive)) return X.Value;
	return Say.Replace(TEXT("ENTER AGAIN"), TEXT("TAP AGAIN"), ESearchCase::CaseSensitive).Replace(TEXT("ENTER to buy"), TEXT("Tap again to buy"), ESearchCase::CaseSensitive);
}

// ---------------------------------------------------------------- fingers

/** What is on the glass now. Places count from the top left in the display's own units, 1080 to the height of the screen. */
TArray<FTouchButton> AStormGameMode::TouchButtons(float W) const
{
	const float Mid = W * 0.5f;
	if (bIntro || bEnding || bScene || IsMenu())
	{
		if (bScene || bEnding) return { { EKeys::Escape, TEXT("SKIP"), FVector2D(W - 130.f, 62.f), 52.f } };
		return {};
	}
	if (LoadNext != INDEX_NONE || State == ERunState::Won || State == ERunState::Lost) return {};
	TArray<FTouchButton> B = {
		{ EKeys::W, TEXT("GAS"), FVector2D(W - 190.f, 850.f), 130.f }, { EKeys::S, TEXT("BRAKE"), FVector2D(W - 470.f, 920.f), 95.f },
		{ EKeys::SpaceBar, Bike && Bike->IsAirborne() && !Bike->Spec().bCar ? TEXT("TRICK") : TEXT("DRIFT"), FVector2D(W - 400.f, 690.f), 85.f }, { EKeys::LeftShift, TEXT("BOOST"), FVector2D(W - 190.f, 590.f), 85.f },
		{ EKeys::LeftControl, TEXT("SLOW"), FVector2D(W - 600.f, 730.f), 68.f }, { EKeys::H, TEXT("HORN"), FVector2D(W - 380.f, 520.f), 60.f },
		{ EKeys::P, TEXT("PAUSE"), FVector2D(Mid + 330.f, 74.f), 54.f }, { EKeys::R, TEXT("RESET"), FVector2D(Mid + 460.f, 74.f), 54.f } };
	if (Bike && !Bike->Spec().bCar) B.Add({ EKeys::C, TEXT("DUCK"), FVector2D(W - 650.f, 950.f), 65.f });
	if (World && World->IsFree())
	{
		B.Add({ EKeys::M, TEXT("MAP"), FVector2D(Mid - 330.f, 74.f), 54.f });
		if (Errand != INDEX_NONE) B.Add({ EKeys::Q, TEXT("GIVE UP"), FVector2D(Mid - 460.f, 74.f), 54.f });
		else if (NearErrand != INDEX_NONE) B.Add({ EKeys::E, TEXT("TAKE"), FVector2D(Mid, 966.f), 84.f });
	}
	if (bAtBeacon) B.Add({ EKeys::E, TEXT("LIGHT"), FVector2D(Mid, 984.f), 84.f });
	return B;
}

void AStormGameMode::ReadTouch()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !StormPhone::On()) return;
	int32 X = 0, Y = 0;
	PC->GetViewportSize(X, Y);
	if (Y <= 0) return;
	const float Unit = Y / 1080.f, W = X / Unit;
	auto Send = [PC](const FKey& K, bool bDown) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); };
	for (const FKey& K : Tapped) Send(K, false);
	Tapped.Reset();
	auto Tap = [&](const FKey& K) { Send(K, true); Tapped.Add(K); };
	if (PC->WasInputKeyJustPressed(EKeys::Android_Back)) Tap(EKeys::Escape);

	// Where every finger is now. On a PC the mouse is one, and a test can have as many as it likes.
	constexpr int32 Most = 10;
	bool bDown[Most] = {};
	FVector2D At[Most];
	for (int32 i = 0; i < Most; ++i)
	{
		float Px = 0.f, Py = 0.f;
		PC->GetInputTouchState((ETouchIndex::Type)i, Px, Py, bDown[i]);
		At[i] = FVector2D(Px, Py) / Unit;
	}
#if !PLATFORM_ANDROID && !PLATFORM_IOS
	PC->bShowMouseCursor = true;
	if (float Px = 0.f, Py = 0.f; !bDown[0] && PC->IsInputKeyDown(EKeys::LeftMouseButton) && PC->GetMousePosition(Px, Py)) { bDown[0] = true; At[0] = FVector2D(Px, Py) / Unit; }
#endif
	for (int32 i = 0; i < TestFingers.Num() && i < 3; ++i) { bDown[Most - 1 - i] = true; At[Most - 1 - i] = TestFingers[i]; }

	const TArray<FTouchButton> Buttons = TouchButtons(W);
	const bool bRide = !IsMenu() && !bIntro && !bScene && !bEnding;
	TSet<FKey> Now;
	bTap = false;
	bool bThumb = false;
	for (int32 i = 0; i < Most; ++i)
	{
		const bool bNew = bDown[i] && !bFinger[i];
		bFinger[i] = bDown[i];
		if (!bDown[i]) { if (Thumb == i) Thumb = INDEX_NONE; Grip[i] = EKeys::Invalid; continue; }
		const FTouchButton* Hit = nullptr;
		for (const FTouchButton& B : Buttons) if (FVector2D::Distance(B.At, At[i]) < B.R * 1.18f && (!Hit || FVector2D::Distance(B.At, At[i]) < FVector2D::Distance(Hit->At, At[i]))) Hit = &B;
		if (Hit && Thumb != i)
		{
			// Buttons that do something once need a fresh touch; the others may be slid onto.
			const bool bOnce = Hit->Key == EKeys::Escape || Hit->Key == EKeys::P || Hit->Key == EKeys::R || Hit->Key == EKeys::M || Hit->Key == EKeys::Q || Hit->Key == EKeys::E || Hit->Key == EKeys::H;
			if (bNew && bOnce) Tap(Hit->Key);
			if (!bOnce) { Now.Add(Hit->Key); if (Hit->Key == EKeys::W) Grip[i] = EKeys::W; }
		}
		else if (bNew && bRide && At[i].X < W * 0.45f) { Thumb = i; ThumbFrom = At[i]; }
		else if (bNew && !bRide) { bTap = true; TapAt = At[i] * Unit; }
		if (Thumb == i)
		{
			bThumb = true;
			ThumbNow = At[i];
			// The ring follows a thumb that has gone past its edge, so turning back answers at once.
			constexpr float Reach = 130.f;
			if (FMath::Abs(ThumbNow.X - ThumbFrom.X) > Reach) ThumbFrom.X = ThumbNow.X - FMath::Sign(ThumbNow.X - ThumbFrom.X) * Reach;
			const float K = (ThumbNow.X - ThumbFrom.X) / Reach;
			TouchSteer = FMath::Abs(K) < 0.08f ? 0.f : FMath::Sign(K) * FMath::Pow(FMath::Abs(K), 1.35f);
		}
		// One thumb does it all on the right: whoever was on the gas keeps it while reaching for something else.
		if (Grip[i] == EKeys::W && !Now.Contains(EKeys::S)) Now.Add(EKeys::W);
	}
	if (!bThumb || !bRide) TouchSteer = 0.f;
	if (!bRide) { Thumb = INDEX_NONE; Now.Reset(); }
	if ((Now.Contains(EKeys::LeftShift) || Now.Contains(EKeys::LeftControl) || Now.Contains(EKeys::C)) && !Now.Contains(EKeys::S)) Now.Add(EKeys::W);
	for (const FKey& K : HeldKeys) if (!Now.Contains(K)) Send(K, false);
	for (const FKey& K : Now) if (!HeldKeys.Contains(K)) Send(K, true);
	HeldKeys = Now;

	// Anywhere on the glass turns the page of a story.
	if (!bTap) return;
	if (bScene)
	{
		if (IsAsked()) { if (TapAt.Y > 820.f * Unit) Tap(TapAt.X < X * 0.5f ? EKeys::One : EKeys::Two); }
		else Tap(EKeys::SpaceBar);
		bTap = false;
	}
	else if (bIntro && !bEnding) { Tap(EKeys::SpaceBar); bTap = false; }
}

/** A tap in a menu. Lists that say more about a line show it first, and act on a second tap. */
void AStormGameMode::TapMenu()
{
	if (!bTap) return;
	bTap = false;
	// Fingers are wider than words: the nearest line counts.
	int32 Best = INDEX_NONE;
	double Off = 1e9;
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		const FBox2D& L = Lines[i];
		const double D = FMath::Abs(TapAt.Y - (L.Min.Y + L.Max.Y) * 0.5);
		if (TapAt.X > L.Min.X - 40. && TapAt.X < L.Max.X + 40. && D < (L.Max.Y - L.Min.Y) * 0.8 && D < Off) { Best = i; Off = D; }
	}
	if (Best == INDEX_NONE) return;
	const bool bSame = Best == Cursor, bBackLine = Best == Lines.Num() - 1;
	const float Along = (TapAt.X - Lines[Best].Min.X) / FMath::Max(Lines[Best].Max.X - Lines[Best].Min.X, 1.) * 640.f + 92.f;
	Cursor = Best;
	ELook K;
	if (bBackLine) Press(EMenuKey::Accept);
	else if (Screen == EScreen::Settings && Best < 5) Press(Along < 412.f ? EMenuKey::Left : EMenuKey::Right);
	else if (Screen == EScreen::Garage && LookAt(Best, K) && Along > 250.f && Along < 620.f) Press(Along < 430.f ? EMenuKey::Left : EMenuKey::Right);
	else if (bSame || (Screen != EScreen::Garage && Screen != EScreen::Deliveries && Screen != EScreen::Notebook)) Press(EMenuKey::Accept);
	else Sound(TEXT("S_Rattle"), 0.25f, 1.7f);
}

void AStormHUD::Disc(FVector2D At, float R, const FLinearColor& C, float Hole)
{
	// Drawn as one strip of triangles each: rings and full circles alike.
	constexpr int32 Parts = 36;
	TArray<FCanvasUVTri> Tris;
	Tris.Reserve(Parts * 2);
	auto Rim = [&](int32 i, float Far) { const float A = 2.f * PI * i / Parts; return (At + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Far) * U; };
	auto Add = [&](const FVector2D& A, const FVector2D& B, const FVector2D& D) { FCanvasUVTri T; T.V0_Pos = A; T.V1_Pos = B; T.V2_Pos = D; T.V0_Color = T.V1_Color = T.V2_Color = C; Tris.Add(T); };
	for (int32 i = 0; i < Parts; ++i)
	{
		Add(Rim(i, R), Rim(i + 1, R), Rim(i, Hole));
		if (Hole > 0.f) Add(Rim(i + 1, R), Rim(i + 1, Hole), Rim(i, Hole));
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AStormHUD::DrawTouch(AStormGameMode* G)
{
	if (!StormPhone::On() || !Canvas) return;
	U = Canvas->SizeY / 1080.f;
	const float W = Canvas->SizeX / U;
	const FLinearColor Cream(1.f, .92f, .8f, .85f), Gold(1.f, .67f, .22f, .9f);
	const TArray<FTouchButton> All = G->TouchButtons(W);
	for (const FTouchButton& B : All)
	{
		const bool bOn = G->HeldKeys.Contains(B.Key) || G->Tapped.Contains(B.Key), bLive = B.Key != EKeys::LeftShift || G->Boost > 0.2f;
		Disc(B.At, B.R, bOn ? FLinearColor(1.f, .67f, .22f, .38f) : FLinearColor(.01f, .008f, .006f, .34f));
		Disc(B.At, B.R, bOn || (B.Key == EKeys::LeftShift && bLive) ? Gold : FLinearColor(1.f, .92f, .8f, .42f), B.R - 4.f);
		const float Size = FMath::Clamp(B.R * 0.36f, 19.f, 40.f);
		Text(B.Say, B.At.X, B.At.Y - Size * 0.62f, Size, bLive ? Cream : FLinearColor(1.f, .92f, .8f, .4f), .5f);
	}
	if (All.Num() < 4) return;
	const bool bHeld = G->Thumb != INDEX_NONE;
	const FVector2D Ring = bHeld ? G->ThumbFrom : FVector2D(300.f, 830.f);
	Disc(Ring, 150.f, FLinearColor(1.f, .92f, .8f, bHeld ? .45f : .25f), 146.f);
	Disc(bHeld ? FVector2D(FMath::Clamp(G->ThumbNow.X, Ring.X - 130., Ring.X + 130.), Ring.Y) : Ring, 62.f, FLinearColor(1.f, .92f, .8f, bHeld ? .45f : .2f));
	if (!bHeld) Text(TEXT("<   STEER   >"), Ring.X, Ring.Y - 14.f, 24, Cream, .5f);
}

// ---------------------------------------------------------------- -StormTouchTest: everything a thumb should do, done by made-up fingers

void AStormGameMode::TestTouch(float Dt)
{
	static const bool bTest = StormPhone::On() && FParse::Param(FCommandLine::Get(), TEXT("StormTouchTest"));
	if (!bTest) return;
	static int32 Step = 0, Fails = 0;
	static float Wait = 0.f, Was = 0.f, Limit = 0.f;
	Limit += Dt;
	auto Check = [](const TCHAR* What, bool bOk) { Fails += bOk ? 0 : 1; UE_LOG(LogTemp, Display, TEXT("STORM touch %s: %s"), bOk ? TEXT("ok") : TEXT("FAILED"), What); };
	if (Limit > 90.f) { Check(TEXT("finished in time"), false); Step = 99; }
	if ((Wait -= Dt) > 0.f) return;
	Wait = 0.35f;
	int32 X = 1920, Y = 1080;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->GetViewportSize(X, Y);
	const float Unit = Y / 1080.f, W = X / Unit;
	auto On = [&](const FKey& K) { for (const FTouchButton& B : TouchButtons(W)) if (B.Key == K) return B.At; return FVector2D(-999.f, -999.f); };
	auto Line = [&](int32 i, float Along = 0.3f) { return Lines.IsValidIndex(i) ? FVector2D(FMath::Lerp(Lines[i].Min.X, Lines[i].Max.X, Along), (Lines[i].Min.Y + Lines[i].Max.Y) * 0.5) / Unit : FVector2D(-999.f, -999.f); };
	auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/touch_%s.png"), Name), true, false); };
	const bool bUp = TestFingers.Num() > 0;
	switch (Step)
	{
	case 0: if (!bIntro) { if (Screen == EScreen::Title) ++Step; break; } TestFingers = { FVector2D(W * 0.5f, 500.f) }; ++Step; break;
	case 1: TestFingers.Reset(); if (Screen != EScreen::Title || Fade > 0.f || !Lines.Num()) return; Check(TEXT("a tap skips the film"), !bIntro); Shot(TEXT("1title")); Wait = 0.8f; ++Step; break;
	case 2: TestFingers = { Line(3) }; ++Step; break;
	case 3: TestFingers.Reset(); Check(TEXT("a tap opens settings"), Screen == EScreen::Settings); Was = Save->Volume; ++Step; break;
	case 4: TestFingers = { Line(0, 0.2f) }; ++Step; break;
	case 5: TestFingers.Reset(); Check(TEXT("the left half turns it down"), Save->Volume == FMath::Max(Was - 1, 0)); Shot(TEXT("2settings")); Wait = 0.8f; ++Step; break;
	case 6: TestFingers = { Line(0, 0.8f) }; ++Step; break;
	case 7: TestFingers.Reset(); Check(TEXT("the right half turns it up"), Save->Volume == Was); ++Step; break;
	case 8: TestFingers = { Line(Lines.Num() - 1) }; ++Step; break;
	case 9: TestFingers.Reset(); Check(TEXT("back"), Screen == EScreen::Title); ++Step; break;
	case 10: TestFingers = { Line(0) }; ++Step; break;
	case 11: TestFingers.Reset(); Check(TEXT("deliveries open"), Screen == EScreen::Deliveries); ++Step; break;
	case 12: TestFingers = { Line(0) }; ++Step; break;
	case 13: TestFingers.Reset(); if (Screen == EScreen::Deliveries && LoadNext == INDEX_NONE && !bUp) { TestFingers = { Line(0) }; break; } if (!bScene) { if (Screen == EScreen::None && Fade <= 0.f && LoadNext == INDEX_NONE) { Check(TEXT("the story starts"), false); Step = 16; } return; } Wait = 1.2f; Was = SceneLine; ++Step; break;
	case 14: if (!bUp) { Shot(TEXT("3scene")); Wait = 0.6f; TestFingers = { FVector2D(W * 0.5f, 500.f) }; return; } TestFingers.Reset(); Check(TEXT("a tap brings the next line"), SceneLine > Was); ++Step; break;
	case 15: TestFingers = { On(EKeys::Escape) }; ++Step; break;
	case 16: TestFingers.Reset(); Check(TEXT("skip leaves the scene"), !bScene); Wait = 1.f; ++Step; break;
	case 17: TestFingers = { On(EKeys::W) }; Wait = 3.f; ++Step; break;
	case 18: Check(TEXT("gas"), State == ERunState::Riding && Bike->SpeedKmh() > 20.f); Was = Bike->GetActorRotation().Yaw; TestFingers.Add(FVector2D(300.f, 800.f)); ++Step; Wait = 0.1f; break;
	case 19: TestFingers[1] = FVector2D(400.f, 805.f); Wait = 0.7f; ++Step; break;
	case 20: Check(TEXT("a thumb steers right while the gas is held"), TouchSteer > 0.5f && HeldKeys.Contains(EKeys::W) && FMath::FindDeltaAngleDegrees(Was, (float)Bike->GetActorRotation().Yaw) > 1.f); TestFingers[1] = FVector2D(150.f, 800.f); Shot(TEXT("4ride")); Wait = 0.7f; ++Step; break;
	case 21: Check(TEXT("and left"), TouchSteer < -0.5f); TestFingers = { TestFingers[0] }; Wait = 0.3f; ++Step; break;
	case 22: Check(TEXT("letting go straightens"), TouchSteer == 0.f); Boost = 1.f; TestFingers = { On(EKeys::LeftShift) }; Wait = 0.5f; ++Step; break;
	case 23: Check(TEXT("sliding to boost keeps the gas"), bWantBoost && HeldKeys.Contains(EKeys::W)); Was = Bike->SpeedKmh(); TestFingers = { On(EKeys::S) }; Wait = 0.8f; ++Step; break;
	case 24: Check(TEXT("brake"), Bike->SpeedKmh() < Was - 5.f && !HeldKeys.Contains(EKeys::W)); TestFingers.Reset(); ++Step; break;
	case 25: Check(TEXT("lifting lets go of every key"), HeldKeys.Num() == 0); TestFingers = { On(EKeys::P) }; ++Step; break;
	case 26: TestFingers.Reset(); Check(TEXT("pause"), Screen == EScreen::Pause); Wait = 0.8f; Shot(TEXT("5pause")); ++Step; break;
	case 27: TestFingers = { Line(0) }; ++Step; break;
	case 28: TestFingers.Reset(); Check(TEXT("a tap rides on"), Screen == EScreen::None); GoToTitle(); Wait = 1.f; ++Step; break;
	case 29: if (Screen != EScreen::Title || Fade > 0.f || !Lines.Num()) return; TestFingers = { Line(1) }; ++Step; break;
	case 30: TestFingers.Reset(); if (!World->IsFree() || Fade > 0.f) return; Check(TEXT("free ride"), State == ERunState::Riding || State == ERunState::Ready); TestFingers = { On(EKeys::M) }; Wait = 0.8f; ++Step; break;
	case 31: TestFingers.Reset(); Check(TEXT("map"), bBigMap); bBigMap = false; Shot(TEXT("6free")); Wait = 1.f; ++Step; break;
	default: UE_LOG(LogTemp, Display, TEXT("STORM TOUCH RESULT %d failed"), Fails); FPlatformMisc::RequestExit(false); Wait = 1e9f; break;
	}
}
