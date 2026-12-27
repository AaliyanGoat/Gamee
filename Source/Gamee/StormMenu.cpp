// Title, delivery picker, settings, pause and result screens.
#include "StormGame.h"
#include "StormPhone.h"
#include "StormWorld.h"
#include "StormDelivery.h"
#include "StormAudio.h"
#include "SidecarBike.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Engine/World.h"
#include "GlobalRenderResources.h"
#include "Engine/Canvas.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	const TCHAR* Qualities[] = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC"), TEXT("CINEMATIC") };
	FString Clock(float T) { return FString::Printf(TEXT("%d:%04.1f"), (int32)T / 60, FMath::Fmod(T, 60.f)); }
}

void AStormGameMode::SetDrawScale()
{
	if (StormPhone::Light() || StormPhone::Auto()) return;
	static const float Part[] = { 60.f, 67.f, 75.f, 80.f };
	const UGameUserSettings* U = UGameUserSettings::GetGameUserSettings();
	const int32 Q = U ? U->GetOverallScalabilityLevel() : 3;
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))) V->Set(Part[Q < 0 ? 3 : FMath::Min(Q, 3)], ECVF_SetByCode);
}

TArray<FString> AStormGameMode::MenuLines() const
{
	switch (Screen)
	{
	case EScreen::Title: return { TEXT("RIDE"), TEXT("FREE RIDE"), TEXT("GARAGE"), TEXT("SETTINGS"), TEXT("ELI'S NOTEBOOK"), TEXT("QUIT") };
	case EScreen::Notebook:
	{
		TArray<FString> L;
		for (int32 i = 0; i < 10; ++i) L.Add(FString::Printf(TEXT("PAGE %d"), i + 1));
		L.Add(bSure ? TEXT("SURE?  ENTER AGAIN") : TEXT("HEAR THE STORY AGAIN"));
		L.Add(TEXT("BACK"));
		return L;
	}
	case EScreen::Garage:
	{
		TArray<FString> L;
		ELook K; EPart P;
		for (int32 i = 0; LookAt(i, K) || PartAt(i, P); ++i) L.Add(LookAt(i, K) ? FGarage::LookName(K) : FGarage::PartName(P));
		L.Add(TEXT("BACK"));
		return L;
	}
	case EScreen::Pause: if (World && World->IsFree()) return { TEXT("RESUME"), TEXT("BACK TO COPPER ROW"), TEXT("SETTINGS"), TEXT("LEAVE FREE RIDE") };
		return { TEXT("RESUME"), TEXT("START AGAIN"), TEXT("SETTINGS"), TEXT("LEAVE DELIVERY") };
	case EScreen::Deliveries:
	{
		TArray<FString> L;
		for (const FDelivery& D : FDelivery::All()) L.Add(FString::Printf(TEXT("%d   %s"), L.Num() + 1, D.Name));
		L.Add(TEXT("BACK"));
		return L;
	}
	case EScreen::Settings:
	{
		UGameUserSettings* U = UGameUserSettings::GetGameUserSettings();
		const int32 Q = U ? U->GetOverallScalabilityLevel() : -1;
		TArray<FString> L = { FString::Printf(TEXT("SOUND     %d"), Save->Volume), StormPhone::On() ? FString(TEXT("GRAPHICS     AUTO")) :
			StormPhone::Auto() && !bMenuTest ? FString::Printf(TEXT("GRAPHICS     AUTO, %s"), StormPhone::Light() ? TEXT("LIGHT") : Qualities[StormPhone::Level()]) :
			StormPhone::Choice() > 0 ? FString(StormPhone::Light() ? TEXT("GRAPHICS     LIGHT") : TEXT("GRAPHICS     LIGHT, FROM THE NEXT RIDE")) :
			StormPhone::Light() ? FString::Printf(TEXT("GRAPHICS     %s, FROM THE NEXT RIDE"), Q >= 0 && Q < 5 ? Qualities[Q] : TEXT("EPIC")) : FString::Printf(TEXT("GRAPHICS     %s"), Q >= 0 && Q < 5 ? Qualities[Q] : TEXT("CUSTOM")),
			FString::Printf(TEXT("SCREEN     %s"), U && U->GetFullscreenMode() == EWindowMode::Windowed ? TEXT("WINDOW") : TEXT("FULL")),
			FString::Printf(TEXT("BEST RIDE GHOST     %s"), Save->bGhost ? TEXT("ON") : TEXT("OFF")), FString::Printf(TEXT("MUSIC     %d"), Save->Music) };
		// Only from the title: a ride should never be one key away from being thrown out.
		if (SettingsFrom == EScreen::Title) L.Add(bSure ? TEXT("SURE?  ENTER AGAIN") : TEXT("NEW GAME"));
		L.Add(TEXT("BACK"));
		return L;
	}
	case EScreen::Result:
		if (State == ERunState::Won && Delivery + 1 < FDelivery::All().Num()) return { TEXT("NEXT DELIVERY"), TEXT("RIDE AGAIN"), TEXT("GARAGE"), TEXT("ALL DELIVERIES") };
		return { State == ERunState::Won ? TEXT("RIDE AGAIN") : TEXT("TRY AGAIN"), TEXT("GARAGE"), TEXT("ALL DELIVERIES") };
	default: return {};
	}
}

void AStormGameMode::Open(EScreen To, int32 At)
{
	// Anything tried on but not bought stays in the garage.
	if (Screen == EScreen::Garage && To != EScreen::Garage) FitBike();
	Screen = To;
	Cursor = At;
	Refused = 0.f;
	bSure = false;
	Lines.Reset();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	PC->bShowMouseCursor = IsMenu();
	if (IsMenu()) PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	else PC->SetInputMode(FInputModeGameOnly());
}

void AStormGameMode::SetPaused(bool bOn)
{
	UGameplayStatics::SetGamePaused(this, bOn);
	if (bOn) LeaveFree();
	Open(bOn ? EScreen::Pause : EScreen::None);
}

void AStormGameMode::StartDelivery(int32 Which)
{
	if (LoadNext != INDEX_NONE) return;
	LeaveFree();
	// Before the eighth, Kestrel tells what happened the night the light went out.
	if (Which == 7 && !(Save->Told & (1 << 21)) && (!bAuto || bScenes)) { RollFilm(true); return; }
	UGameplayStatics::SetGamePaused(this, false);
	LoadNext = Which;
	bNextIsTitle = false;
}

void AStormGameMode::GoToTitle()
{
	LeaveFree();
	UGameplayStatics::SetGamePaused(this, false);
	// Pick up at the first delivery still to be done.
	Delivery = 0;
	for (int32 i = 0; i < FDelivery::All().Num(); ++i) if (Save->IsOpen(i)) { Delivery = i; if (Save->Best[i].Stars == 0) break; }
	LoadNext = Delivery;
	bNextIsTitle = true;
	Fade = FMath::Max(Fade, 0.f);
}

void AStormGameMode::ApplyVolume()
{
	if (Audio) Audio->Master = 1.2f * FMath::Square(Save->Volume / 8.f);
}

/** Back to the first delivery with an empty purse. The old game is kept beside the new one, in case. */
void AStormGameMode::NewGame()
{
	Save->Store(SaveSlot + TEXT("Before"));
	const int32 Volume = Save->Volume, Music = Save->Music;
	const bool bGhost = Save->bGhost;
	UGameplayStatics::DeleteGameInSlot(SaveSlot, 0);
	Save = UStormSave::LoadFrom(SaveSlot);
	Save->Volume = Volume; Save->Music = Music; Save->bGhost = bGhost;
	Save->Store(SaveSlot);
	FitBike();
	WakeStreets();
	GoToTitle();
}

void AStormGameMode::ChangeSetting(int32 Line, int32 By)
{
	if (Line == 5 || (StormPhone::On() && (Line == 1 || Line == 2))) return;
	UGameUserSettings* U = UGameUserSettings::GetGameUserSettings();
	if (Line == 0)
	{
		Save->Volume = FMath::Clamp(Save->Volume + By, 0, 10);
		ApplyVolume();
		Save->Store(SaveSlot);
	}
	else if (Line == 1 && U)
	{
		// In order: whatever suits the machine, the light picture, then the four full ones.
		const int32 Level = U->GetOverallScalabilityLevel(), Now = bMenuTest ? Level : StormPhone::Choice() < 0 ? -2 : StormPhone::Choice() > 0 ? -1 : Level < 0 ? 3 : Level;
		const int32 Next = FMath::Clamp(Now + By, bMenuTest ? 0 : -2, 3);
		if (Next == Now) return;
		StormPhone::Choose(Next == -2 ? -1 : Next == -1 ? 1 : 0);
		if (Next >= 0)
		{
			U->SetOverallScalabilityLevel(Next);
			// A city built for the light picture keeps it until the next one is built.
			if (!StormPhone::Light()) { U->ApplyNonResolutionSettings(); SetDrawScale(); }
		}
	}
	else if (Line == 2 && U && !GIsEditor)
	{
		const bool bWindow = U->GetFullscreenMode() == EWindowMode::Windowed;
		U->SetFullscreenMode(bWindow ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		U->SetScreenResolution(bWindow ? U->GetDesktopResolution() : U->GetDesktopResolution() * 3 / 4);
		U->ApplyResolutionSettings(false);
	}
	else if (Line == 4) { Save->Music = FMath::Clamp(Save->Music + By, 0, 10); Save->Store(SaveSlot); return; }
	else if (Line == 3) { Save->bGhost = !Save->bGhost; Save->Store(SaveSlot); return; }
	// Play In Editor and tests leave the saved settings alone.
	if (Line > 0 && U && !GIsEditor && !bMenuTest) U->SaveSettings();
}

// ---------------------------------------------------------------- garage

bool AStormGameMode::LookAt(int32 Line, ELook& Out)
{
	if (Line == 0) { Out = ELook::Bike; return true; }
	const int32 K = Line - FGarage::Parts;
	if (K < 1 || K >= FGarage::Looks) return false;
	Out = (ELook)K;
	return true;
}

bool AStormGameMode::PartAt(int32 Line, EPart& Out)
{
	if (Line < 1 || Line > FGarage::Parts) return false;
	Out = (EPart)(Line - 1);
	return true;
}

void AStormGameMode::FitBike(bool bAsLooked)
{
	if (!bAsLooked) for (int32 k = 0; k < FGarage::Looks; ++k) OnShow[k] = Save->Worn((ELook)k);
	Bike->SetBike(OnShow[(int32)ELook::Bike]);
	const int32 Engine = Save->Level(EPart::Engine), Hat = OnShow[(int32)ELook::Helmet];
	Bike->Tune(FGarage::TopSpeed(Engine), FGarage::Acceleration(Engine));
	const FLookItem& P = FGarage::Items(ELook::Paint)[OnShow[(int32)ELook::Paint]];
	const FLookItem& H = Hat == 0 && FBikeSpec::Get(OnShow[(int32)ELook::Bike]).bLow ? P : FGarage::Items(ELook::Helmet)[Hat];
	Bike->SetLook(P.Color, P.Metallic, H.Color, H.Metallic);
	Bike->SetCargo(World->Job().CargoColor, World->Job().CargoMetal);
}

void AStormGameMode::OpenGarage()
{
	FitBike();
	Open(EScreen::Garage);
}

void AStormGameMode::Browse(ELook Which, int32 By)
{
	int32& At = OnShow[(int32)Which];
	const int32 Count = FGarage::Items(Which).Num();
	At = (At + By + Count) % Count;
	Refused = 0.f;
	// Something already owned is put on at once.
	if (Save->Owns(Which, At)) { Save->Worn(Which) = At; Save->Store(SaveSlot); }
	FitBike(true);
	Sound(TEXT("S_Rattle"), 0.5f, 1.3f);
}

void AStormGameMode::Buy(int32 Line)
{
	ELook K; EPart P;
	if (LookAt(Line, K) && Save->Owns(K, OnShow[(int32)K])) { Browse(K, 1); return; }
	const bool bBought = LookAt(Line, K) ? Save->BuyLook(K, OnShow[(int32)K]) : PartAt(Line, P) && Save->BuyPart(P);
	Refused = bBought ? 0.f : 2.f;
	if (!bBought) { Sound(TEXT("S_Rattle"), 0.5f, 0.7f); return; }
	Save->Store(SaveSlot);
	FitBike(true);
	Sound(TEXT("S_Boost"), 0.5f, 1.5f);
}

void AStormGameMode::PayOut(const FPay& P)
{
	Pay = P;
	Save->Coins += P.Total();
	Save->Store(SaveSlot);
}

void AStormGameMode::Press(EMenuKey Key)
{
	if (!IsMenu() || LoadNext != INDEX_NONE) return;
	const int32 Count = MenuLines().Num();
	if (Key == EMenuKey::Up || Key == EMenuKey::Down)
	{
		bSure = false;
		Cursor = (Cursor + (Key == EMenuKey::Up ? Count - 1 : 1)) % Count;
		Sound(TEXT("S_Rattle"), 0.25f, 1.7f);
		return;
	}
	if (Key == EMenuKey::Left || Key == EMenuKey::Right)
	{
		ELook K;
		if (Screen == EScreen::Garage && LookAt(Cursor, K)) { Browse(K, Key == EMenuKey::Left ? -1 : 1); return; }
		if (Screen != EScreen::Settings || Cursor >= Count - 1) return;
		ChangeSetting(Cursor, Key == EMenuKey::Left ? -1 : 1);
		Sound(TEXT("S_Rattle"), 0.25f, 1.7f);
		return;
	}
	const bool bBack = Key == EMenuKey::Back;
	Sound(TEXT("S_Rattle"), 0.45f, bBack ? 1.1f : 1.4f);
	switch (Screen)
	{
	case EScreen::Title:
		if (bBack) return;
		if (Cursor == 0) Open(EScreen::Deliveries, Delivery);
		else if (Cursor == 1) StartDelivery(FDelivery::Free);
		else if (Cursor == 2) OpenGarage();
		else if (Cursor == 3) { SettingsFrom = EScreen::Title; Open(EScreen::Settings); }
		else if (Cursor == 4) Open(EScreen::Notebook);
		else UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
		break;
	case EScreen::Garage:
		if (bBack || Cursor == Count - 1) Open(EScreen::Title, 2);
		else Buy(Cursor);
		break;
	case EScreen::Deliveries:
		if (bBack || Cursor == Count - 1) Open(EScreen::Title);
		else if (Save->IsOpen(Cursor)) StartDelivery(Cursor);
		break;
	case EScreen::Notebook:
		if (bBack || Cursor == Count - 1) Open(EScreen::Title, 4);
		else if (Cursor == Count - 2) { if (bSure) { HearAgain(); Open(EScreen::Title); } else bSure = true; }
		break;
	case EScreen::Settings:
		if (bBack || Cursor == Count - 1) Open(SettingsFrom, SettingsFrom == EScreen::Title ? 3 : 2);
		else if (Cursor == 5) { if (bSure) NewGame(); else bSure = true; }
		else ChangeSetting(Cursor, 1);
		break;
	case EScreen::Pause:
		if (bBack || Cursor == 0) SetPaused(false);
		else if (Cursor == 1) StartDelivery(World->IsFree() ? FDelivery::Free : Delivery);
		else if (Cursor == 2) { SettingsFrom = EScreen::Pause; Open(EScreen::Settings); }
		else GoToTitle();
		break;
	case EScreen::Result:
	{
		const bool bNext = Count == 4;
		// The last delivery ends the story, once.
		if (State == ERunState::Won && Delivery == FDelivery::All().Num() - 1 && !(Save->Told & (1 << 22))) { RollFilm(false); break; }
		if (bBack || Cursor == Count - 1) GoToTitle();
		else if (Cursor == Count - 2) { GoToTitle(); bNextIsGarage = true; }
		else StartDelivery(bNext && Cursor == 0 ? Delivery + 1 : Delivery);
		break;
	}
	default: break;
	}
}

void AStormGameMode::ReadMenu()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || bAuto || bIntro || bScene) return;
	auto Hit = [PC](std::initializer_list<FKey> Keys) { for (const FKey& K : Keys) if (PC->WasInputKeyJustPressed(K)) return true; return false; };
	if (!IsMenu())
	{
		// Escape also ends Play In Editor, so P does the same job.
		if (LoadNext == INDEX_NONE && (State == ERunState::Ready || State == ERunState::Riding) && Hit({ EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right })) SetPaused(true);
		return;
	}
	if (Screen == EScreen::Pause && Hit({ EKeys::P, EKeys::Gamepad_Special_Right })) { SetPaused(false); return; }
	if (Hit({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up })) Press(EMenuKey::Up);
	else if (Hit({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down })) Press(EMenuKey::Down);
	else if (Hit({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left })) Press(EMenuKey::Left);
	else if (Hit({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right })) Press(EMenuKey::Right);
	else if (Hit({ EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom })) Press(EMenuKey::Accept);
	else if (Hit({ EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right })) Press(EMenuKey::Back);
	else if (StormPhone::On()) TapMenu();
	else
	{
		float X = 0.f, Y = 0.f;
		if (!PC->GetMousePosition(X, Y)) return;
		const FVector2D At(X, Y);
		const bool bClick = Hit({ EKeys::LeftMouseButton }), bMoved = !At.Equals(LastMouse, 0.5f);
		LastMouse = At;
		if (!bClick && !bMoved) return;
		for (int32 i = 0; i < Lines.Num(); ++i)
			if (Lines[i].IsInside(At))
			{
				Cursor = i;
				if (!bClick) return;
				// The arrows either side of a choice in the garage can be clicked.
				ELook K;
				const float Along = At.X / FMath::Max(Lines[i].Min.X, 1.f) * 92.f;
				const bool bArrows = Screen == EScreen::Garage && LookAt(i, K);
				Press(bArrows && Along > 270.f && Along < 330.f ? EMenuKey::Left : bArrows && Along > 530.f && Along < 590.f ? EMenuKey::Right : EMenuKey::Accept);
				return;
			}
	}
}

void AStormGameMode::UpdateMenu(float Dt)
{
	ReadMenu();
	Refused = FMath::Max(0.f, Refused - Dt);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (LoadNext != INDEX_NONE)
	{
		// Black before the city is swapped, because building it holds up the game for a moment.
		Fade += Dt * 4.f;
		if (Fade < 1.25f) return;
		// Free ride keeps its place in the list of deliveries for later.
		const int32 Next = LoadNext;
		if (Next != FDelivery::Free) Delivery = Next;
		LoadNext = INDEX_NONE;
		Fade = 1.2f;
		const double Start = FPlatformTime::Seconds();
		bIntro = bEnding = bScene = false;
		Bike->SetActorHiddenInGame(false);
		if (Next == FDelivery::Free) WakeStreets();
		World->ClearStage();
		World->Load(Next);
		Restart();
		UE_LOG(LogTemp, Display, TEXT("STORM loaded delivery %d in %.2f s"), Next + 1, FPlatformTime::Seconds() - Start);
		if (bNextIsTitle)
		{
			S = World->ClearSpot(14000.f);
			Bike->PlaceAt(World, S);
			if (bNextIsGarage) OpenGarage();
			else Open(EScreen::Title);
			bNextIsGarage = false;
		}
		else Open(EScreen::None);
		if (PC && !bNextIsTitle) PC->SetViewTarget(Bike);
		if (bNextIsEnding || bNextIsNight) { const bool bNight = bNextIsNight; bNextIsEnding = bNextIsNight = false; StartFilm(bNight); }
		else if (!bNextIsTitle && Next != FDelivery::Free && !bScenes) TryScene(Delivery);
		return;
	}
	Fade = FMath::Max(0.f, Fade - FMath::Min(Dt, 0.05f) * 1.8f);

	// First Tomas has something to say, then the figures.
	if (Screen == EScreen::None && !bScene && !bIntro && State == ERunState::Won && StateTime > 3.4f) TryScene(10 + Delivery);
	if (Screen == EScreen::None && !bAuto && !bScene && ((State == ERunState::Won && StateTime > 5.f) || (State == ERunState::Lost && StateTime > 1.6f))) Open(EScreen::Result);

	// A slow look at the bike in the street behind the title.
	if (bNextIsTitle && PC)
	{
		if (!MenuCam)
		{
			MenuCam = GetWorld()->SpawnActor<ACameraActor>();
			MenuCam->GetCameraComponent()->SetFieldOfView(58.f);
			MenuCam->GetCameraComponent()->bConstrainAspectRatio = false;
		}
		MenuClock += Dt;
		FVector P, T, R;
		World->Sample(S, P, T, R);
		const float A = FMath::DegreesToRadians(Screen == EScreen::Garage ? 48.f + 20.f * FMath::Sin(MenuClock * 0.35f) : 24.f + 15.f * FMath::Sin(MenuClock * 0.13f));
		const bool bCar = Bike->Spec().bCar;
		const FVector At = P + FVector(0, 0, 95.f), From = At + (T * FMath::Cos(A) + R * FMath::Sin(A)) * (bCar ? 700.f : 470.f) + FVector(0, 0, bCar ? 90.f : 45.f);
		// Aim to one side, leaving the left of the picture for the menu.
		const FVector Aim = (At - From).GetSafeNormal(), Side = FVector::CrossProduct(FVector::UpVector, Aim);
		MenuCam->SetActorLocationAndRotation(From, (At - Side * (bCar ? 150.f : OnShow[0] == 3 ? 100.f : 125.f) - From).Rotation());
		if (PC->GetViewTarget() != MenuCam) PC->SetViewTarget(MenuCam);
	}
}

// ---------------------------------------------------------------- drawing

void AStormHUD::Star(float X, float Y, float R, bool bWon)
{
	const FLinearColor C = bWon ? FLinearColor(1.f, .67f, .22f) : FLinearColor(1.f, .85f, .68f, .20f);
	TArray<FCanvasUVTri> Tris;
	auto Point = [&](int32 i) { const float A = PI * i / 5.f, L = i % 2 ? R * 0.42f : R; return FVector2D((X + FMath::Sin(A) * L) * U, (Y - FMath::Cos(A) * L) * U); };
	for (int32 i = 0; i < 10; ++i)
	{
		FCanvasUVTri T;
		T.V0_Pos = FVector2D(X * U, Y * U); T.V1_Pos = Point(i); T.V2_Pos = Point(i + 1);
		T.V0_Color = T.V1_Color = T.V2_Color = C;
		Tris.Add(T);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AStormHUD::DrawMenu(AStormGameMode* G)
{
	const float W = Canvas->SizeX / U;
	const FLinearColor Cream(1.f, .92f, .8f), Dim(1.f, .85f, .68f, .75f), Gold(1.f, .67f, .22f), Red(1.f, .16f, .08f), Off(1.f, .85f, .68f, .32f);
	const TArray<FString> L = G->MenuLines();
	const bool bList = G->Screen == EScreen::Deliveries, bGarage = G->Screen == EScreen::Garage, bBook = G->Screen == EScreen::Notebook;

	// Darker behind the words, fading out towards the picture.
	const float Wide = bList || bBook ? W : 900.f;
	if (G->GetWorld()->IsPaused() || G->Screen == EScreen::Result) DrawRect(FLinearColor(0, 0, 0, .35f), 0, 0, Canvas->SizeX, Canvas->SizeY);
	for (int32 i = 0; i < 48; ++i) DrawRect(FLinearColor(.012f, .007f, .004f, (bList || bBook ? .62f : .72f) * (bList || bBook ? 1.f : 1.f - FMath::SmoothStep(0.35f, 1.f, i / 48.f))), FMath::FloorToFloat(Wide * U * i / 48.f), 0, FMath::FloorToFloat(Wide * U * (i + 1) / 48.f) - FMath::FloorToFloat(Wide * U * i / 48.f), Canvas->SizeY);

	const FDelivery& Now = G->World->Job();
	const bool bWon = G->State == ERunState::Won;
	FString Head = TEXT("STORM RUN"), Under = TEXT("Get the light through before the storm does.");
	FLinearColor HeadColor = Cream;
	switch (G->Screen)
	{
	case EScreen::Deliveries: Head = TEXT("DELIVERIES"); Under.Empty(); break;
	case EScreen::Notebook: Head = TEXT("ELI'S NOTEBOOK"); Under = G->bSure ? TEXT("Everything you have won and bought stays yours") : TEXT("Found in the pocket of the sidecar"); break;
	case EScreen::Garage: Head = TEXT("GARAGE"); Under = TEXT("Upgrades fit everything you own"); break;
	case EScreen::Settings: Head = TEXT("SETTINGS"); Under = G->Cursor == 5 && G->MenuLines().Num() == 7 ? TEXT("Starts again at the first delivery, with no coins") : TEXT("Left and right to change"); break;
	case EScreen::Pause: Head = TEXT("PAUSED"); Under = Now.Name; break;
	case EScreen::Result: Head = bWon ? FString(TEXT("THE BEACON IS LIT")) : G->LossReason; HeadColor = bWon ? Gold : Red; Under = Now.Name; break;
	default: break;
	}
	const bool bTitle = G->Screen == EScreen::Title;
	Text(Head, 110, bTitle ? 250 : 120, bTitle ? 118 : 72, HeadColor);
	Text(Under, 116, bTitle ? 400 : 212, 28, Dim);

	float Y = bTitle ? 476.f : G->Screen == EScreen::Result && bWon ? 700.f : bList || bBook ? 260.f : bGarage ? 284.f : 340.f;
	const float Row = bList ? 66.f : bBook ? 58.f : bGarage || bTitle ? 62.f : 72.f, High = bBook ? 48.f : bList || bGarage || bTitle ? 54.f : 62.f;
	G->Lines.Reset();
	for (int32 i = 0; i < L.Num(); ++i, Y += Row)
	{
		const bool bHere = i == G->Cursor, bJob = bList && i < L.Num() - 1, bShut = (bJob && !G->Save->IsOpen(i)) || (bBook && i < 10 && !(G->Save->Pages & (1 << i)));
		if (bHere) { DrawRect(FLinearColor(1.f, .67f, .22f, .13f), 92 * U, (Y - 9) * U, 640 * U, High * U); DrawRect(Gold, 92 * U, (Y - 9) * U, 5 * U, High * U); }
		Text(L[i], 120, Y, bBook ? 30 : bList || bGarage ? 34 : bTitle ? 37 : 40, bShut ? Off : bHere ? Gold : Cream);
		ELook K; EPart P;
		if (bGarage && AStormGameMode::LookAt(i, K))
		{
			const int32 At = G->OnShow[(int32)K];
			const FLookItem& It = FGarage::Items(K)[At];
			Text(TEXT("<"), 300, Y, 34, bHere ? Gold : Off, .5f); Text(TEXT(">"), 560, Y, 34, bHere ? Gold : Off, .5f);
			Text(It.Name, 430, Y + 3, 28, Cream, .5f);
			if (!G->Save->Owns(K, At)) Text(!G->Save->Allowed(It) ? FString(TEXT("LOCKED")) : It.Cost ? FString::FormatAsNumber(It.Cost) : FString(TEXT("FREE")), 712, Y + 3, 28, G->Save->Allowed(It) && G->Save->Coins >= It.Cost ? Gold : Off, 1.f);
		}
		else if (bGarage && AStormGameMode::PartAt(i, P))
		{
			const int32 Has = G->Save->Level(P);
			for (int32 k = 0; k < FGarage::MaxLevel; ++k) DrawRect(k < Has ? Gold : FLinearColor(1.f, .85f, .68f, .18f), (372 + k * 42) * U, (Y + 15) * U, 34 * U, 12 * U);
			const int32 Cost = FGarage::PartCost(Has);
			Text(Has >= FGarage::MaxLevel ? FString(TEXT("FULL")) : FString::FormatAsNumber(Cost), 712, Y + 3, 28, Has < FGarage::MaxLevel && G->Save->Coins >= Cost ? Gold : Off, 1.f);
		}
		if (bJob && !bShut) for (int32 s = 0; s < 3; ++s) Star(630.f + s * 34.f, Y + 19.f, 13.f, s < G->Save->Best[i].Stars);
		if (bShut) Text(bBook ? TEXT("NOT FOUND") : TEXT("LOCKED"), 712, Y + (bBook ? 3 : 5), bBook ? 21 : 24, Off, 1.f);
		G->Lines.Add(FBox2D(FVector2D(92 * U, (Y - 9) * U), FVector2D(732 * U, (Y - 9 + High) * U)));
	}

	const FBikeSpec& Ride = FBikeSpec::Get(G->Save->Bike);
	if (bTitle)
	{
		Text(FString::Printf(TEXT("%s COINS"), *FString::FormatAsNumber(G->Save->Coins)), 120, 856, 30, Gold);
		Text(FString::Printf(TEXT("%s.  %s"), Ride.Name, Ride.Note), 120, 900, 24, Dim);
	}
	if (bGarage)
	{
		Text(FString::Printf(TEXT("%s COINS"), *FString::FormatAsNumber(G->Save->Coins)), 732, 150, 34, Gold, 1.f);
		ELook K; EPart P;
		FString Say;
		bool bUp = false;
		if (AStormGameMode::PartAt(G->Cursor, P))
		{
			const int32 Has = G->Save->Level(P);
			bUp = Has < FGarage::MaxLevel;
			Say = bUp ? FString::Printf(TEXT("Next:  %s"), *FGarage::Effect(P, Has + 1)) : FString::Printf(TEXT("Fully fitted:  %s"), *FGarage::Effect(P, Has));
		}
		else if (AStormGameMode::LookAt(G->Cursor, K))
		{
			const int32 At = G->OnShow[(int32)K];
			const FLookItem& It = FGarage::Items(K)[At];
			Say = G->Save->Owns(K, At) ? K == ELook::Bike ? FString(FBikeSpec::Get(At).Note) : FString(TEXT("Yours")) : !G->Save->Allowed(It) ? FString::Printf(TEXT("Win %s to have this"), FDelivery::All()[It.Needs].Name)
				: K == ELook::Bike ? FString::Printf(TEXT("%s.  ENTER to buy"), FBikeSpec::Get(At).Note) : FString(TEXT("ENTER to buy"));
		}
		if (G->Refused > 0.f && !(AStormGameMode::LookAt(G->Cursor, K) && !G->Save->Allowed(FGarage::Items(K)[G->OnShow[(int32)K]])) && (bUp || !AStormGameMode::PartAt(G->Cursor, P))) Text(TEXT("Not enough coins"), 120, 790, 26, Red);
		else Text(Say, 120, 790, 26, Cream);

		// How the bike on show rides now, and in green what the upgrade under the cursor would add.
		const FBikeSpec& Shown = FBikeSpec::Get(G->OnShow[(int32)ELook::Bike]);
		const FBikeSpec& Fast = FBikeSpec::Get(1);
		const int32 Top = FGarage::MaxLevel;
		auto Value = [&](int32 Bar, bool bNext)
		{
			auto Lv = [&](EPart Q) { return FMath::Min(G->Save->Level(Q) + (bNext && AStormGameMode::PartAt(G->Cursor, P) && P == Q ? 1 : 0), Top); };
			switch (Bar)
			{
			case 0: return Shown.TopSpeed * FGarage::TopSpeed(Lv(EPart::Engine)) / (FBikeSpec::Get(3).TopSpeed * FGarage::TopSpeed(Top));
			case 1: return Shown.HighSpeedTurn / Fast.HighSpeedTurn;
			case 2: return Shown.Grip * (1.f - .45f * Shown.Weather * FGarage::WetLoss(Lv(EPart::Tyres))) / (Fast.Grip * (1.f - .45f * .35f * FGarage::WetLoss(Top)));
			case 3: return .6f * FGarage::Breakage(Top) / (Shown.Shake * FGarage::Breakage(Lv(EPart::Padding)));
			default: return FGarage::BoostDrain(Top) / FGarage::BoostDrain(Lv(EPart::Tank));
			}
		};
		static const TCHAR* Bars[] = { TEXT("SPEED"), TEXT("HANDLING"), TEXT("GRIP IN SNOW"), TEXT("CARGO CARE"), TEXT("BOOST TIME") };
		for (int32 i = 0; i < 5; ++i)
		{
			const float At = 838.f + i * 31.f;
			Text(Bars[i], 120, At, 21, Dim);
			DrawRect(FLinearColor(0, 0, 0, .45f), 330 * U, (At + 10) * U, 382 * U, 9 * U);
			DrawRect(FLinearColor(.25f, .85f, .40f), 330 * U, (At + 10) * U, 382 * Value(i, true) * U, 9 * U);
			DrawRect(Gold, 330 * U, (At + 10) * U, 382 * Value(i, false) * U, 9 * U);
		}
	}

	if (bBook && G->Cursor < 10)
	{
		const float X = 860.f;
		DrawRect(FLinearColor(1.f, .67f, .22f, .35f), (X - 40) * U, 251 * U, 2 * U, 640 * U);
		if (G->Save->Pages & (1 << G->Cursor))
		{
			// A leaf of old paper.
			DrawRect(FLinearColor(.60f, .47f, .31f, .94f), X * U, 300 * U, 960 * U, 380 * U);
			DrawRect(FLinearColor(.42f, .10f, .06f, .55f), (X + 74) * U, 300 * U, 2 * U, 380 * U);
			for (int32 i = 0; i < 5; ++i) DrawRect(FLinearColor(.16f, .20f, .26f, .28f), X * U, (396 + i * 62) * U, 960 * U, 2 * U);
			TArray<FString> Out;
			for (int32 k = 0; k < 2; ++k)
			{
				TArray<FString> Words;
				FString(AStormGameMode::PageLine(G->Cursor, k)).ParseIntoArray(Words, TEXT(" "));
				FString Line;
				for (const FString& Q : Words) { if (Line.Len() + Q.Len() > 46) { Out.Add(Line); Line.Empty(); } Line += (Line.IsEmpty() ? TEXT("") : TEXT(" ")) + Q; }
				Out.Add(Line);
			}
			for (int32 i = 0; i < Out.Num(); ++i) Text(Out[i], X + 100, 352 + i * 62, 34, FLinearColor(.045f, .025f, .018f));
			Text(FDelivery::All()[G->Cursor].Name, X, 706, 24, Dim);
		}
		else Text(FString::Printf(TEXT("Ride %s to find this page"), FDelivery::All()[G->Cursor].Name), X, 300, 30, Dim);
	}
	if (bBook && G->Cursor == 10) Text(TEXT("The scenes and the pages start again from the first delivery"), 860, 300, 30, Dim);
	if (bList && G->Cursor < FDelivery::All().Num())
	{
		const FDelivery& D = FDelivery::All()[G->Cursor];
		const FBestRide& B = G->Save->Best[G->Cursor];
		const float X = 860.f;
		DrawRect(FLinearColor(1.f, .67f, .22f, .35f), (X - 40) * U, 251 * U, 2 * U, 640 * U);
		Text(D.Name, X, 244, 50, Cream);
		TArray<FString> Brief;
		FString(D.Brief).ParseIntoArray(Brief, TEXT("|"));
		for (int32 i = 0; i < Brief.Num(); ++i) Text(Brief[i], X, 318 + i * 38, 27, Dim);
		if (D.Twist) Text(FString(D.Twist).ToUpper(), X, 392, 26, Gold);
		// How far up the ladder this one is.
		static const TCHAR* Hard[] = { TEXT("EASY"), TEXT("EASY"), TEXT("STEADY"), TEXT("STEADY"), TEXT("TRICKY"), TEXT("TRICKY"), TEXT("HARD"), TEXT("HARD"), TEXT("VERY HARD"), TEXT("THE HARDEST") };
		Text(FString::Printf(TEXT("LEVEL %d     %s     %.1f KM     %d %s"), G->Cursor + 1, Hard[FMath::Min(G->Cursor, 9)], D.Long / 1000.f, D.Pieces.Num(), D.Pieces.Num() == 1 ? TEXT("BARRIER") : TEXT("BARRIERS")), X, 210, 25, Gold);
		// Long routes take two lines.
		FString Way[2];
		const int32 Names = D.Stretches.Num(), First = Names > 5 ? (Names + 1) / 2 : Names;
		for (int32 i = 0; i < Names; ++i) Way[i >= First] += FString(AStormWorld::ZoneName(D.Stretches[i].Key)) + (i + 1 < Names ? TEXT("  >  ") : TEXT(""));
		Text(TEXT("ROUTE"), X, 432, 22, Off);
		Text(Way[0], X, 457, Names > 5 ? 21 : 24, Cream);
		if (Names > 5) Text(Way[1], X, 482, 21, Cream);
		Text(TEXT("STORM ARRIVES"), X, 512, 22, Off); Text(D.Wall > 0.f ? FString(TEXT("Already here")) : FString::Printf(TEXT("%.0f seconds"), D.Front), X, 538, 30, Cream);
		Text(TEXT("CARGO"), X + 300, 512, 22, Off); Text(D.Fragile < 1.05f ? TEXT("Fragile") : D.Fragile < 1.5f ? TEXT("Very fragile") : TEXT("Extremely fragile"), X + 300, 538, 30, Cream);
		const FString Goals[] = { TEXT("Light the beacon"), FString::Printf(TEXT("Arrive with %.0f cargo or more"), FDelivery::CarefulCargo), FString::Printf(TEXT("Arrive within %s"), *Clock(D.Target * Ride.TargetScale)) };
		for (int32 i = 0; i < 3; ++i) { Star(X + 14, 640 + i * 46, 13, true); Text(Goals[i], X + 44, 624 + i * 46, 28, Cream); }
		Text(FString::Printf(TEXT("BONUSES     %d coins each"), FPay::PerGoal), X + 500, 588, 22, Off);
		for (int32 i = 0; i < D.Goals.Num(); ++i)
		{
			const bool bDone = (B.Goals & (1 << i)) != 0;
			DrawRect(bDone ? Gold : FLinearColor(1.f, .85f, .68f, .25f), (X + 500) * U, (634 + i * 46) * U, 16 * U, 16 * U);
			Text(D.Goals[i].Say(), X + 532, 624 + i * 46, 26, bDone ? Gold : Cream);
		}
		if (!G->Save->IsOpen(G->Cursor)) Text(FString::Printf(TEXT("Finish %s first"), FDelivery::All()[UStormSave::Needs(G->Cursor)].Name), X, 800, 30, Gold);
		else if (B.Stars && B.Time <= 0.f) Text(TEXT("New road: set a new time"), X, 800, 30, Gold);
		else if (B.Stars) Text(FString::Printf(TEXT("BEST     %s     cargo %.0f     %d points"), *Clock(B.Time), B.Cargo, B.Score), X, 800, 30, Gold);
		else Text(TEXT("Not delivered yet"), X, 800, 30, Dim);
	}
	if (G->Screen == EScreen::Result && bWon)
	{
		for (int32 i = 0; i < 3; ++i) Star(160.f + i * 110.f, 330.f, 48.f, i < G->Stars);
		const bool bCareful = G->Glass >= FDelivery::CarefulCargo, bQuick = G->RunTime <= Now.Target * Ride.TargetScale;
		Text(FString::Printf(TEXT("Time   %s"), *Clock(G->RunTime)), 120, 420, 34, bQuick ? Gold : Cream);
		Text(FString::Printf(TEXT("target %s"), *Clock(Now.Target * Ride.TargetScale)), 420, 424, 28, Dim);
		Text(FString::Printf(TEXT("Cargo   %.0f"), G->Glass), 120, 472, 34, bCareful ? Gold : Cream);
		Text(FString::Printf(TEXT("target %.0f"), FDelivery::CarefulCargo), 420, 476, 28, Dim);
		Text(FString::Printf(TEXT("Score   %d"), G->Score), 120, 524, 34, Cream);
		if (G->bNewBest) Text(TEXT("NEW BEST"), 120, 590, 34, Gold);
		if (const FString Woke = G->WokeUp(); !Woke.IsEmpty()) Text(Woke, 120, 645, 25, FLinearColor(.55f, .95f, .65f));

		const TPair<const TCHAR*, int32> Paid[] = { { TEXT("Delivery"), G->Pay.Fee }, { TEXT("Cargo"), G->Pay.Cargo }, { TEXT("Stunts"), G->Pay.Stunts }, { TEXT("Stars"), G->Pay.Stars }, { TEXT("New stars"), G->Pay.NewStars }, { TEXT("Bonuses"), G->Pay.Bonus } };
		Text(TEXT("EARNED"), 900, 300, 26, Dim);
		float At = 346.f;
		for (const auto& X : Paid) if (X.Value > 0) { Text(X.Key, 900, At, 30, Cream); Text(FString::FromInt(X.Value), 1300, At, 30, Cream, 1.f); At += 44.f; }
		DrawRect(FLinearColor(1.f, .67f, .22f, .5f), 900 * U, (At + 6) * U, 400 * U, 2 * U);
		Text(TEXT("COINS"), 900, At + 18, 36, Gold); Text(FString::Printf(TEXT("+%d"), G->Pay.Total()), 1300, At + 18, 36, Gold, 1.f);
		Text(FString::Printf(TEXT("%s in all"), *FString::FormatAsNumber(G->Save->Coins)), 1300, At + 70, 26, Dim, 1.f);
		At += 130.f;
		Text(TEXT("BONUSES"), 900, At, 26, Dim);
		for (int32 i = 0; i < Now.Goals.Num(); ++i)
		{
			const bool bMet = (G->GoalsMet & (1 << i)) != 0, bOld = (G->Save->Best[G->Delivery].Goals & (1 << i)) != 0;
			DrawRect(bMet ? Gold : FLinearColor(1.f, .85f, .68f, .22f), 900 * U, (At + 52 + i * 40) * U, 14 * U, 14 * U);
			Text(Now.Goals[i].Say() + (!bMet && bOld ? TEXT("   done before") : TEXT("")), 928, At + 42 + i * 40, 26, bMet ? Gold : Dim);
		}
	}
	if (G->Screen == EScreen::Result && !bWon && G->Pay.Total() > 0) Text(FString::Printf(TEXT("+%d coins for the distance.   %s in all"), G->Pay.Total(), *FString::FormatAsNumber(G->Save->Coins)), 120, 268, 28, Gold);
	Text(TEXT("ARROWS  choose     ENTER  accept     BACKSPACE  back"), 116, 1012, 22, Off);
	if (G->Fade > 0.f) DrawRect(FLinearColor(0, 0, 0, FMath::Min(G->Fade, 1.f)), 0, 0, Canvas->SizeX, Canvas->SizeY);
}

// ---------------------------------------------------------------- automated check

bool AStormGameMode::TestGarage()
{
	const double Now = FPlatformTime::Seconds();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	auto Key = [&](const FKey& K) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Pressed, 1.f)); PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Released, 0.f)); };
	auto Shot = [&](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/menu_%s.png"), Name), true, false); TestNext = Now + 0.8; };
	auto Check = [&](const TCHAR* What, bool bOk) { if (!bOk) ++TestFails; UE_LOG(LogTemp, Display, TEXT("STORM menu %s: %s"), bOk ? TEXT("ok") : TEXT("FAILED"), What); };
	auto Disk = [&] { return UStormSave::LoadFrom(SaveSlot); };
	auto Near = [](float A, float B) { return FMath::Abs(A - B) < 1.f; };
	const float Slow = FBikeSpec::Get(0).TopSpeed, Fast = FBikeSpec::Get(1).TopSpeed;
	switch (GarageStep++)
	{
	case 0:
		// The opening film first, for a few seconds, then a key to skip it.
		if (bIntro && IntroClock < 7.f) { --GarageStep; TestNext = Now + 0.2; break; }
		if (bIntro) { Check(TEXT("film plays"), IntroShot == 1 && Screen == EScreen::None); Key(EKeys::SpaceBar); --GarageStep; TestNext = Now + 0.5; break; }
		Check(TEXT("starts on the title"), Screen == EScreen::Title); TestNext = Now + 2.0; break;
	case 1: Shot(TEXT("1title")); break;
	case 2: Press(EMenuKey::Down); Key(EKeys::Down); break;
	case 3: Key(EKeys::Enter); break;
	case 4: Check(TEXT("garage opens, no money"), Screen == EScreen::Garage && Save->Coins == 0); Key(EKeys::Right); break;
	case 5: Check(TEXT("sport bike on show, not owned"), Bike->TopSpeed > 3000.f && Save->Bike == 0 && !Save->Owns(ELook::Bike, 1)); Key(EKeys::Enter); break;
	case 6: Check(TEXT("cannot buy without money"), Save->Bike == 0 && Save->Coins == 0 && Refused > 0.f); Shot(TEXT("g1poor")); break;
	case 7: Key(EKeys::BackSpace); break;
	case 8: Check(TEXT("leaving puts the sidecar back"), Screen == EScreen::Title && Near(Bike->TopSpeed, Slow)); Save->Coins = 5000; Key(EKeys::Enter); break;
	case 9: Key(EKeys::Right); break;
	case 10: Key(EKeys::Enter); break;
	case 11: { const UStormSave* D = Disk(); Check(TEXT("sport bike bought and saved"), Save->Coins == 2500 && D->Bike == 1 && D->Coins == 2500 && D->Owns(ELook::Bike, 1)); Key(EKeys::Down); break; }
	case 12: Shot(TEXT("g2sport")); break;
	case 13: Key(EKeys::Enter); break;
	case 14: Check(TEXT("engine fitted"), Save->Coins == 2100 && Disk()->Level(EPart::Engine) == 1 && Near(Bike->TopSpeed, Fast * FGarage::TopSpeed(1))); Key(EKeys::Enter); break;
	case 15: Check(TEXT("engine level 2"), Save->Coins == 1200 && Save->Level(EPart::Engine) == 2); Key(EKeys::Enter); break;
	case 16: Check(TEXT("engine level 3 is too dear"), Save->Coins == 1200 && Save->Level(EPart::Engine) == 2); Key(EKeys::Down); break;
	case 17: Key(EKeys::Down); break;
	case 18: Key(EKeys::Down); break;
	case 19: Key(EKeys::Down); break;
	case 20: Key(EKeys::Right); break;
	case 21: Key(EKeys::Right); break;
	case 22: Check(TEXT("trying blue paint"), OnShow[(int32)ELook::Paint] == 2 && Save->Paint == 0); Key(EKeys::Enter); break;
	case 23: Check(TEXT("blue paint bought"), Disk()->Paint == 2 && Save->Coins == 1050); Shot(TEXT("g3blue")); break;
	case 24: Key(EKeys::Right); break;
	case 25: Key(EKeys::Right); break;
	case 26: Key(EKeys::Right); break;
	case 27: Key(EKeys::Enter); break;
	case 28: Check(TEXT("rival green stays locked"), OnShow[(int32)ELook::Paint] == 5 && !Save->Owns(ELook::Paint, 5) && Save->Paint == 2); Shot(TEXT("g4green")); break;
	case 29: Key(EKeys::Down); break;
	case 30: Key(EKeys::Left); break;
	case 31: Key(EKeys::Enter); break;
	case 32: Check(TEXT("brass helmet bought"), Save->Helmet == 5 && Save->Coins == 450); Key(EKeys::Up); break;
	case 33: Key(EKeys::Left); break;
	case 34: Key(EKeys::Left); break;
	case 35: Key(EKeys::Left); break;
	case 36: for (int32 i = 0; i < 5; ++i) Press(EMenuKey::Up); Key(EKeys::Left); break;
	case 37: Check(TEXT("sidecar chosen again"), Cursor == 0 && Disk()->Bike == 0 && Near(Bike->TopSpeed, Slow * FGarage::TopSpeed(2)) && Save->Paint == 2); TestNext = Now + 1.0; break;
	case 38: Shot(TEXT("g5sidecar")); break;
	case 39:
	{
		// The two dearer bikes on show, with a moment to turn into view.
		static int32 Looked = 0;
		if (Looked < 6)
		{
			--GarageStep;
			if (Looked % 2 == 0) { for (int32 i = Looked ? 1 : 0; i < 2; ++i) Press(EMenuKey::Right); TestNext = Now + 0.8; }
			else { Check(Looked == 1 ? TEXT("scrambler on show") : Looked == 3 ? TEXT("streamliner on show") : TEXT("car on show"), OnShow[(int32)ELook::Bike] == 2 + Looked / 2 && Save->Bike == 1); Shot(Looked == 1 ? TEXT("g6scram") : Looked == 3 ? TEXT("g7stream") : TEXT("g8car")); }
			++Looked;
			break;
		}
		Key(EKeys::BackSpace);
		break;
	}
	case 40: Check(TEXT("back at the title"), Screen == EScreen::Title && Cursor == 2); Press(EMenuKey::Up); Key(EKeys::Up); break;
	default: return false;
	}
	return true;
}

void AStormGameMode::TestMenu()
{
	const double Now = FPlatformTime::Seconds();
	if (Now < TestNext || LoadNext != INDEX_NONE || (Fade > 0.f && !GetWorld()->IsPaused())) return;
	TestNext = Now + 0.35;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	auto Key = [&](const FKey& K) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Pressed, 1.f)); PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Released, 0.f)); };
	auto Shot = [&](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/menu_%s.png"), Name), true, false); TestNext = Now + 0.8; };
	auto Check = [&](const TCHAR* What, bool bOk) { if (!bOk) ++TestFails; UE_LOG(LogTemp, Display, TEXT("STORM menu %s: %s"), bOk ? TEXT("ok") : TEXT("FAILED"), What); };
	if (bScene)
	{
		// The first scene line by line, the others straight past.
		static int32 Part = 0;
		TestNext = Now + 0.6;
		if (Scene != 0) { Check(TEXT("scene belongs here"), Scene == Delivery + (State == ERunState::Won ? 10 : 0)); Key(EKeys::Escape); return; }
		switch (Part++)
		{
		case 0: Check(TEXT("first scene plays"), SceneLine == 0 && OnSet[0] >= 0 && State == ERunState::Ready); Shot(TEXT("3scene")); break;
		case 1: Key(EKeys::SpaceBar); break;
		case 2: Check(TEXT("space brings the next line"), SceneLine == 1); Key(EKeys::Escape); break;
		default: Check(TEXT("escape ends the scene"), false); break;
		}
		return;
	}
	if (TestStep == 0) { if (TestGarage()) return; TestStep = 8; TestS = Save->Coins; }
	switch (TestStep++)
	{
	case 8: Key(EKeys::Enter); break;
	case 9: Check(TEXT("ride opens deliveries"), Screen == EScreen::Deliveries && Cursor == 0); Shot(TEXT("2deliveries")); break;
	case 10: Key(EKeys::Down); break;
	case 11: Key(EKeys::Enter); break;
	case 12: Check(TEXT("locked delivery stays shut"), Screen == EScreen::Deliveries && Cursor == 1 && LoadNext == INDEX_NONE); Shot(TEXT("3locked")); break;
	case 13: Key(EKeys::Up); break;
	case 14: Key(EKeys::Enter); break;
	case 15: Check(TEXT("scene is remembered, and does not play twice"), (UStormSave::LoadFrom(SaveSlot)->Told & 1) && !TryScene(0) && World->Stage.IsEmpty()); Check(TEXT("delivery 1 starts"), Screen == EScreen::None && Delivery == 0 && State == ERunState::Ready); Shot(TEXT("4ready")); break;
	case 16: PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W, IE_Pressed, 1.f)); TestNext = Now + 2.5; break;
	case 17: Check(TEXT("bike rides on W"), State == ERunState::Riding && Bike->SpeedKmh() > 20.f); Key(EKeys::P); break;
	case 18: Check(TEXT("P pauses"), GetWorld()->IsPaused() && Screen == EScreen::Pause); TestS = RunTime; Shot(TEXT("5pause")); break;
	case 19: Check(TEXT("clock stands still"), RunTime == TestS); Key(EKeys::Down); break;
	case 20: Key(EKeys::Down); break;
	case 21: Key(EKeys::Enter); break;
	case 22: Check(TEXT("settings open from pause"), Screen == EScreen::Settings); TestS = Save->Volume; Key(EKeys::Left); break;
	case 23: Check(TEXT("sound turns down"), Save->Volume == TestS - 1 && Audio->Master < 1.2f); Key(EKeys::Down); break;
	case 24: TestQuality = UGameUserSettings::GetGameUserSettings()->GetOverallScalabilityLevel(); Key(EKeys::Left); break;
	case 25: Check(TEXT("graphics change"), UGameUserSettings::GetGameUserSettings()->GetOverallScalabilityLevel() == (TestQuality < 0 ? 3 : FMath::Max(TestQuality - 1, 0))); Shot(TEXT("6settings")); break;
	case 26: ChangeSetting(3, 1); Check(TEXT("ghost turns off"), !Save->bGhost && !UStormSave::LoadFrom(SaveSlot)->bGhost); ChangeSetting(3, 1); Key(EKeys::BackSpace); break;
	case 27: Check(TEXT("back to pause"), Screen == EScreen::Pause && GetWorld()->IsPaused()); Key(EKeys::Escape); break;
	case 28: Check(TEXT("escape resumes"), !GetWorld()->IsPaused() && Screen == EScreen::None); TestS = RunTime; TestNext = Now + 1.0; break;
	case 29: Check(TEXT("clock runs again"), RunTime > TestS); PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W, IE_Released, 0.f)); RunTime = 50.f; Glass = 60.f; Finish(ERunState::Won); TestNext = Now + 6.5; break;
	case 30: Check(TEXT("result: 2 stars, new best"), Screen == EScreen::Result && Stars == 2 && bNewBest && Pay.NewStars == 300 && UGameplayStatics::DoesSaveGameExist(GhostSlot(), 0) && Save->Coins == 450 + Pay.Total()); Shot(TEXT("7won")); break;
	case 31: { const UStormSave* Disk = UStormSave::LoadFrom(SaveSlot); Check(TEXT("progress is on disk"), Disk->Best[0].Stars == 2 && Disk->Volume == Save->Volume && Disk->IsOpen(1) && !Disk->IsOpen(2)); Key(EKeys::Enter); break; }
	case 32: Check(TEXT("scenes 1, 2 and 11 seen, one street awake"), Save->Told == (1 | 2 | 1 << 10) && Wins() == 1); Check(TEXT("next delivery is 2"), Delivery == 1 && World->Delivery == 1 && State == ERunState::Ready); State = ERunState::Riding; Damage(200.f); TestNext = Now + 2.5; break;
	case 33: Check(TEXT("lost screen"), Screen == EScreen::Result && State == ERunState::Lost && !Save->IsOpen(2)); Shot(TEXT("8lost")); break;
	case 34: Key(EKeys::Down); break;
	case 35: Key(EKeys::Enter); break;
	case 36: Check(TEXT("garage from the result, delivery 2 waiting"), Screen == EScreen::Garage && Delivery == 1); Key(EKeys::BackSpace); break;
	case 37: Check(TEXT("back at the title"), Screen == EScreen::Title && Cursor == 2); Press(EMenuKey::Up); Key(EKeys::Up); break;
	case 38: Key(EKeys::Enter); break;
	case 39: Check(TEXT("only the next delivery is open"), Save->IsOpen(0) && Save->IsOpen(1) && !Save->IsOpen(2) && !Save->IsOpen(5) && !Save->IsOpen(9)); Check(TEXT("cursor on delivery 2"), Screen == EScreen::Deliveries && Cursor == 1); Key(EKeys::Up); break;
	case 40: Shot(TEXT("a_best")); break;
	case 41: Key(EKeys::BackSpace); break;
	case 42: Key(EKeys::Down); break;
	case 43: Key(EKeys::Enter); TestS = Save->Coins; break;
	case 44: Check(TEXT("free ride starts at once"), Screen == EScreen::None && World->IsFree() && State == ERunState::Riding && Delivery == 1); Shot(TEXT("b1free")); break;
	case 45: { FVector P = World->PlaceAt(World->Errands()[0].From); float L; const float At = World->Nearest(P, L); Bike->PlaceAt(World, At, L * 0.75f); S = At; TestNext = Now + 1.0; break; }
	case 46: Check(TEXT("somebody has a job"), NearErrand == 0 && Errand == INDEX_NONE); Shot(TEXT("b2job")); break;
	case 47: Key(EKeys::E); break;
	case 48: Check(TEXT("E takes the job"), Errand == 0 && Lead.Num() > 0); Damage(20.f); Check(TEXT("parcel can be hurt"), Glass < 100.f); Shot(TEXT("b3carry")); break;
	case 49: Key(EKeys::Q); break;
	case 50: Check(TEXT("Q gives it up"), Errand == INDEX_NONE && Save->JobsDone == 0); Damage(200.f); Check(TEXT("nothing to break without a job"), State == ERunState::Riding); StartErrand(0); break;
	case 51: { float L; const float At = World->Nearest(World->PlaceAt(World->Errands()[0].To[0]), L); Bike->PlaceAt(World, At, L * 0.7f); S = At; TestNext = Now + 1.2; break; }
	case 52: Check(TEXT("job done, paid and saved"), Errand == INDEX_NONE && Save->JobsDone == 1 && Save->Coins >= TestS + 100 && UStormSave::LoadFrom(SaveSlot)->JobsDone == 1); Shot(TEXT("b4done")); break;
	case 53: { TestS = Save->Coins; for (const FFind& X : World->Finds) if (X.Kind == FFind::Stash && X.At.Z < 100.f) { float L; const float At = World->Nearest(X.At, L); Bike->PlaceAt(World, At, L); S = At; break; } TestNext = Now + 1.0; break; }
	case 54: Check(TEXT("parcel found and saved"), Save->Coins == TestS + 60 && FMath::CountBits((uint32)UStormSave::LoadFrom(SaveSlot)->Found) == 1); Shot(TEXT("b5parcel")); bBigMap = true; break;
	case 55: Shot(TEXT("b7map")); TestNext = Now + 0.6; break;
	case 56: bBigMap = false; Key(EKeys::P); break;
	case 57: Check(TEXT("free ride pauses"), Screen == EScreen::Pause && GetWorld()->IsPaused()); Shot(TEXT("b6pause")); break;
	case 58: Press(EMenuKey::Down); Key(EKeys::Enter); break;
	case 59: Check(TEXT("back to Copper Row, parcel stays found"), Screen == EScreen::None && World->IsFree() && World->StreetAt(S) == 4 && !World->Finds[5].bShown); Key(EKeys::P); break;
	case 60: Press(EMenuKey::Up); Key(EKeys::Enter); break;
	case 61: Check(TEXT("leaving goes to the title in a delivery city"), Screen == EScreen::Title && !World->IsFree() && Delivery == 1); SettingsFrom = EScreen::Title; Open(EScreen::Settings, 5); break;
	case 62: Key(EKeys::Enter); break;
	case 63: Check(TEXT("new game asks first"), bSure && Save->Best[0].Stars == 2); Shot(TEXT("c1sure")); Key(EKeys::Enter); TestNext = Now + 2.5; break;
	case 65: Save->Pages = 1 | 8; Save->Told = 1 << 20 | 5; Choose(1, 2); Choose(3, 1); Check(TEXT("choices are kept"), UStormSave::LoadFrom(SaveSlot)->Choices == Save->Choices && Holds(-1) && !Holds(1) && Holds(2) && Holds(3) && !Holds(-3)); Open(EScreen::Title, 4); Key(EKeys::Enter); break;
	case 66: Check(TEXT("notebook opens"), Screen == EScreen::Notebook && Cursor == 0); Shot(TEXT("d1page")); break;
	case 67: Key(EKeys::Down); break;
	case 68: Shot(TEXT("d2missing")); break;
	case 69: Cursor = 10; Key(EKeys::Enter); break;
	case 70: Check(TEXT("hearing the story again asks first"), bSure && Save->Pages == 9); Key(EKeys::Enter); break;
	case 71: Check(TEXT("the story starts again, the streets stay awake"), Screen == EScreen::Title && UStormSave::LoadFrom(SaveSlot)->Pages == 0 && Save->Choices == 0 && Save->Told == 1 << 20); break;
	case 64: Check(TEXT("new game starts from nothing, the old one is kept"), Screen == EScreen::Title && Delivery == 0 && Save->Coins == 0 && !Save->IsOpen(1) && Save->Best[0].Stars == 0 && UStormSave::LoadFrom(SaveSlot + TEXT("Before"))->Best[0].Stars == 2); break;
	default:
		// Unreal saves the graphics level on the way out, so put back the one the test found.
		if (TestQuality > 0) ChangeSetting(1, 1);
		UE_LOG(LogTemp, Display, TEXT("STORM MENU RESULT %d failed"), TestFails);
		UGameplayStatics::DeleteGameInSlot(SaveSlot, 0);
		UGameplayStatics::DeleteGameInSlot(SaveSlot + TEXT("Before"), 0);
		DropTestGhosts();
		FPlatformMisc::RequestExit(false);
		bMenuTest = false;
	}
}
