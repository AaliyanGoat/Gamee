#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "InputCoreTypes.h"
#include "StormGarage.h"
#include "StormDelivery.h"
#include "StormGame.generated.h"

class AStormWorld;
class ASidecarBike;
struct FHop;
struct FErrand;

enum class ERunState : uint8 { Ready, Riding, Won, Lost };
enum class EScreen : uint8 { None, Title, Garage, Deliveries, Settings, Pause, Result, Notebook };
enum class EMenuKey : uint8 { Up, Down, Left, Right, Accept, Back };

/** One button on a phone's glass and the key it stands for. */
struct FTouchButton { FKey Key; const TCHAR* Say; FVector2D At; float R; };

/** Rules of the run: storm clock, cargo, score, resets, winning and losing. */
UCLASS()
class GAMEE_API AStormGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AStormGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float Dt) override;

	UPROPERTY() TObjectPtr<AStormWorld> World;
	UPROPERTY() TObjectPtr<ASidecarBike> Bike;
	float StateTime = 0;
	UPROPERTY() TObjectPtr<class AStormAudio> Audio;

	ERunState State = ERunState::Ready;
	float Front = 0, SecondWall = 0, Glass = 100, RunTime = 0, S = 0, Lat = 0;
	int32 Score = 0;
	/** Charge for the boost, 0 to 1. */
	float Boost = 0.f;
	/** Stunts done in quick succession: each multiplies the next, up to five times. */
	int32 Combo = 0;
	float ComboLeft = 0.f;
	/** Slowed time while the rider concentrates. It is paid for from the boost. */
	bool bFocus = false;
	/** Special jobs: parcels handed over and missed, where the rival and the storm wall are, and the lamp's pressure. */
	int32 Dropped = 0, Missed = 0;
	/** Raiders knocked down, dodged, and hits taken from them (StormRiders.cpp). */
	int32 Downed = 0, Shaken = 0, Rammed = 0;
	struct FRaider
	{
		enum EState { Gone, Leave, Down, Chase, Swing } State = Gone;
		float S = 0.f, Lat = 0.f, Speed = 0.f, Lean = 0.f, Side = 1.f, Clock = 0.f, Age = 0.f, Rest = 0.f;
		int32 Swings = 0;
	};
	FRaider Raiders[2];
	/** The one to worry about, or null. */
	const FRaider* NearRaider() const;
	/** The best ride so far, where it is now, and how far behind it the rider is in seconds. */
	UPROPERTY() TObjectPtr<class UStormGhost> BestWay;
	float GhostS = 0.f, GhostGap = 0.f;
	FString Hint;
	float HintLeft = 0.f;
	/** The last thing touched was a gamepad. */
	bool bPad = false;
	float RivalS = 0.f, WallS = 0.f, Pressure = 100.f;
	bool bGust = false;
	/** Which way the wind pushes: -1 left, 1 right. */
	float GustSide = 1.f;
	bool bSecondWall = false, bAtBeacon = false;
	FString Popup, LossReason;
	float PopupAge = 99.f;
	bool bPopupBad = false;
	/** The barrier coming up, and the district just entered. */
	FString Warning;
	float WarnAge = 99.f, ZoneAge = 99.f;

	/** Where the needle is before the start, 0 to 1. Setting off with it in the gold gives a flying start. */
	float Needle() const { const float K = FMath::Fmod(StateTime * 0.95f, 2.f); return K < 1.f ? K : 2.f - K; }
	static constexpr float NeedleFrom = 0.68f;
	static constexpr float NeedleTo = 0.90f;
	void SetOff();
	/** Bonuses: what has been done so far on this ride. */
	int32 Perfects = 0, Tricks = 0, Ducks = 0, Dodges = 0, Nears = 0, BestCombo = 0;
	float DriftSum = 0.f;
	float GoalNow(const FGoal& X) const;
	bool GoalMet(const FGoal& X) const { return GoalNow(X) >= X.Need; }
	/** Bonuses met so far, and those paid for by the last win, one bit each. */
	int32 GoalsMet = 0, GoalsPaid = 0;
	FString GoalSay;
	float GoalAge = 99.f;

	/** How much of the full picture is really drawn at this graphics level; anti-aliasing rebuilds the rest. */
	static void SetDrawScale();

	// Free ride (StormFree.cpp)
	/** The job in hand and the one that could be taken here, or -1; the next mark of it. */
	int32 Errand = -1, NearErrand = -1, Mark = 0, ErrandScore = 0;
	float ErrandTime = 0.f, ErrandLimit = 0.f, ErrandGlass = 100.f;
	/** The way to the next mark. */
	TArray<FHop> Lead;
	static float HopsLong(const TArray<FHop>& Hops);
	int32 ParcelCount() const;
	FString NoteHead, NoteLine;
	float NoteAge = 99.f, CoinsAge = 99.f;
	bool bNoteBad = false;
	int32 Earned = 0, JobsNow = 0, ParcelsNow = 0;
	/** Which way along the street the rider is going, +1 or -1. Always +1 on a delivery. */
	float Face = 1.f;

	// Street races (StormRace.cpp)
	struct FRacer { float U = 0.f, Lat = 0.f, Want = 0.f, Speed = 0.f, Lean = 0.f, Skill = 1.f, Rethink = 0.f, Rub = 0.f; int32 Spot = 0; };
	FRacer Racing[3];
	TArray<FRaceSpot> RaceWay;
	/** Seconds to the start, and which place the rider is in. */
	float RaceGo = 0.f;
	int32 RacePlace = 0;
	float RaceGaps[3] = {};
	bool IsRace() const { return RaceWay.Num() > 0; }

	// The storm in free ride (StormSquall.cpp)
	enum class ESquall : uint8 { Clear, Coming, Raging, Passing } Squall = ESquall::Clear;
	bool IsSquall() const { return Squall == ESquall::Coming || Squall == ESquall::Raging; }
	/** Seconds in this part of the storm, seconds until it hits, and which light tower is wanted. */
	float SquallClock = 0.f, SquallLimit = 1.f;
	int32 SquallAt = -1;
	bool bCovered = false;
	static constexpr float SquallRage = 36.f;

	// The opening film (StormIntro.cpp)
	bool bIntro = false;
	int32 IntroShot = 0;
	float IntroClock = 0.f, ShotClock = 0.f;

	// The story (StormStory.cpp)
	bool bScene = false, bEnding = false, bFirstWin = false;
	int32 Scene = 0, SceneLine = 0;
	float SceneClock = 0.f;
	/** Lines shown so far in this scene, and which of two answers is under the cursor. */
	int32 SceneShown = 0, AskAt = 0;
	/** The film running is the one about the night the light went out. */
	bool bNightFilm = false;
	int32 Chose(int32 Which) const { return Save->Choices >> (Which * 2) & 3; }
	bool Holds(int32 If) const;
	/** The page of Eli's notebook being read on the road, or -1. */
	int32 PageNow = -1;
	float PageClock = 0.f;
	float PageLong() const;
	static const TCHAR* PageLine(int32 Page, int32 Line);
	int32 Wins() const;
	int32 StreetsAwake() const;
	FString WokeUp() const;

	// Menus (StormMenu.cpp)
	EScreen Screen = EScreen::None;
	int32 Cursor = 0;
	/** The delivery being ridden, or last chosen. */
	int32 Delivery = 0;
	/** What the last win earned. */
	int32 Stars = 0;
	bool bNewBest = false;
	/** What the last ride paid. */
	FPay Pay;
	/** What is being looked at in the garage, one per ELook. It may not be bought yet. */
	int32 OnShow[FGarage::Looks] = {};
	/** Seconds left to say why something could not be bought. */
	float Refused = 0.f;
	/** The whole city on show in free ride. */
	bool bBigMap = false;
	float SkidWait = 0.f;
	/** Asked once whether to throw the old game away. */
	bool bSure = false;
	void NewGame();
	/** The garage's lines: the bike, the upgrades, then paint, helmet and back. */
	static bool LookAt(int32 Line, ELook& Out);
	static bool PartAt(int32 Line, EPart& Out);
	/** 0 = clear, 1 = black, while a city is being built. */
	float Fade = 1.f;
	UPROPERTY() TObjectPtr<class UStormSave> Save;
	/** Where the display drew each menu line, so the mouse can point at it. */
	TArray<FBox2D> Lines;
	TArray<FString> MenuLines() const;
	bool IsMenu() const { return Screen != EScreen::None; }

	// Phones (StormTouch.cpp)
	TArray<FTouchButton> TouchButtons(float W) const;
	/** Keys held down by fingers, and those pressed for one frame. */
	TSet<FKey> HeldKeys;
	TArray<FKey> Tapped;
	/** The finger that steers, where it went down and where it is, and how far it steers, -1 to 1. */
	int32 Thumb = -1;
	FVector2D ThumbFrom = FVector2D::ZeroVector, ThumbNow = FVector2D::ZeroVector;
	float TouchSteer = 0.f;
	/** Fingers put down by a test. */
	TArray<FVector2D> TestFingers;

private:
	float WedgedTime = 0, StormAlpha = 0, HitCooldown = 0, StuckTime = 0, SafeS = 0, PipeStart = -1;
	int32 BoomsDone = 0, Boosts = 0;
	bool bWantBoost = false, bWantFocus = false, bRivalAhead = true;
	int32 Horns = 0, Focuses = 0, Taken = 0;
	float RivalLat = 0.f, RivalSpeed = 0.f, RivalLean = 0.f, Grace = 0.f, HornWait = 0.f;
	void UpdateMission(float Dt);
	int32 LastAward = 0;
	int32 NextRaid = 0, GhostAt = 0, HintKind = -1;
	float GhostLean = 0.f, RestHeight = 0.f, HintWait = 0.f;
	TArray<FVector4f> Way;
	void ResetRiders();
	void UpdateRaiders(float Dt);
	void DropRaider(FRaider& X, const FString& Name, int32 Points);
	bool RoadOpen(float From, float To) const;
	/** The best line across the road for a rider at this spot who would like to be at Want. */
	float SteerClear(float FromS, float FromLat, float Speed, float Want, float Pull, bool bSeeBike) const;
	FString GhostSlot() const;
	void DropTestGhosts();
	int32 RoadMark() const;
	void UpdateGhost();
	void KeepGhost();
	void UpdateHints(float Dt);
	int32 Banked = 0;
	float LeadWait = 0.f, SaveWait = 0.f, SafeFace = 1.f;
	bool bUnsaved = false;
	void StartFree();
	void UpdateFree(float Dt);
	void LeaveFree();
	void Earn(int32 Coins);
	void Note(const FString& Head, const FString& Line, bool bBad = false);
	void StartErrand(int32 i);
	void EndErrand(bool bDone, const FString& Why = FString());
	void NextMark();
	float RaceLong = 0.f, RaceBase = 0.f;
	int32 RaceMark = 0;
	void StartRace(const FErrand& E);
	void StopRace();
	void UpdateRace(float Dt);
	float RaceDone() const;
	float SquallIn = 100.f, SquallGoal = 0.f, CoverTime = 0.f;
	int32 SquallCount = 0, SquallWrecks = 0, Strikes = 0;
	int32 SquallMode() const;
	void ResetSquall();
	void StartSquall();
	void UpdateSquall(float Dt);
	void EndSquall();
	void LightUp();
	void StrikeLanded();
	void SetMusic();
	/** -StormFree: does every job and finds every parcel. */
	bool bFreeTest = false, bTourOn = false, bTourRun = false;
	int32 TourAt = 0, TourSkips = 0;
	float TourClock = 0.f, TourStuck = 0.f, TourBack = 0.f, TourSpin = 0.f;
	void AutoFree(float Dt);
	void SoundHorn();
	void SetFocus(bool bOn);
	int32 NextSign = 0, Wrecks = 0;
	/** Counts down while a wrecked bike lies in the road. */
	float WreckTime = 0.f, SmokeWait = 0.f, ScrapeWait = 0.f;
	const TCHAR* LastPlace = nullptr;
	void UpdateBike(float Dt);
	/** Air tricks: seconds in the air, points not yet landed, and what was done. */
	bool bWantTrick = false, bWantFlip = false, bTrickWas = false, bTrickFull = false;
	/** How long ago the trick key went down, how long since the last slide, and whose turn it is to be looked at. */
	float TrickAsked = 9.f, DriftRest = 0.f;
	int32 StuntTurn = 0;
	float WantSide = 0.f, AirClock = 0.f, NextStrike = 0.f, LastS = 0.f;
	int32 TrickPoints = 0, TrickCount = 0;
	FString TrickName;
	int32 Resets = 0;
	void UpdateTricks(float Dt);
	/** Called on landing. True if the landing was spoiled by a trick half done. */
	bool LandTrick(float Air);
	void UpdateDangers(float Dt);
	FVector WedgedAt = FVector::ZeroVector;
	float HookedTime = 0.f, LastHook = -99.f, DriftTime = 0.f, Slipstream = 0.f;
	void UpdateRiding(float Dt);

	void Restart();

	EScreen SettingsFrom = EScreen::Title;
	int32 LoadNext = INDEX_NONE;
	bool bNextIsTitle = false, bNextIsGarage = false;
	FVector2D LastMouse = FVector2D(-1.f, -1.f);
	UPROPERTY() TObjectPtr<class ACameraActor> MenuCam;
	float MenuClock = 0.f;
	UPROPERTY() TObjectPtr<class ACameraActor> IntroCam;
	UPROPERTY() TObjectPtr<class UAudioComponent> IntroMusic;
	void StartIntro();
	void CutTo(int32 Shot);
	void UpdateIntro(float Real);
	void EndIntro();
	/** Where Nell, Tomas, Kestrel and Eli are in the crowd during a scene. */
	int32 OnSet[5] = { -1, -1, -1, -1, -1 };
	UPROPERTY() TObjectPtr<class UAudioComponent> SceneMusic;
	UPROPERTY() TObjectPtr<class UAudioComponent> PageMusic;
	void UpdatePage(float Dt);
	void ClosePage();
	void HearAgain();
	void Choose(int32 Which, int32 Pick);
	int32 ScenePic = -1, SceneStep = 0;
	bool bScenes = false, bNextIsEnding = false, bNextIsNight = false;
	void WakeStreets();
	bool TryScene(int32 Which);
	void StartScene(int32 Which);
	void NextLine();
	void EndScene();
	void UpdateScene(float Real);
	void Film(const FVector& From, const FVector& To, float Wide, float Sharp);
	void RollFilm(bool bNight);
	void StartFilm(bool bNight);
	void EndFilm();
	void CutFilm(int32 Shot);
	void UpdateFilm(float Real);
	void TestScenes();
	FString SaveSlot;
	void Open(EScreen To, int32 At = 0);
	void Press(EMenuKey Key);
	void ReadMenu();
	void UpdateMenu(float Dt);
	void StartDelivery(int32 Which);
	void GoToTitle();
	void SetPaused(bool bOn);
	void ChangeSetting(int32 Line, int32 By);
	void ApplyVolume();
	/** Dresses and tunes the bike as saved, or as being looked at in the garage. */
	void FitBike(bool bAsLooked = false);
	void OpenGarage();
	void Browse(ELook Which, int32 By);
	void Buy(int32 Line);
	void PayOut(const FPay& P);

	/** -StormMenu: works the menus with real key presses, checks the outcome and takes pictures. */
	bool bMenuTest = false;
	int32 TestQuality = -1;
	int32 TestStep = 0, TestFails = 0;
	double TestNext = 0.0;
	float TestS = 0.f;
	void TestMenu();
	int32 GarageStep = 0;
	bool TestGarage();
	void Award(const FString& Name, int32 Points);
	void Damage(float Amount);
	void Finish(ERunState Result, const FString& Why = FString());
	void ReadInput();
	bool bFinger[10] = {}, bTap = false;
	FKey Grip[10];
	FVector2D TapAt = FVector2D::ZeroVector;
	void ReadTouch();
	void TapMenu();
	bool IsAsked() const;
	/** -StormTouchTest: rides and pauses with made-up fingers. */
	void TestTouch(float Dt);
	void CheckStunts();
	void Recover(bool bPenalty);

	// Automated playtest: -StormAuto [-StormShots]
	bool bAuto = false, bShots = false, bCrash = false, bRestarted = false, bRecord = false;
	double RecordEnd = 0;
	/** -StormWatch: film one walker from the kerb instead of riding. */
	bool bWatch = false, bShotTaken = false;
	int32 Watched = INDEX_NONE;
	UPROPERTY() TObjectPtr<class ACameraActor> WatchCam;
	void Watch();
	int32 Honks = 0, Hitches = 0;
	double SumGame = 0, SumRender = 0, SumGpu = 0;
	void Sound(const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);
	double WallStart = 0;
	int32 Frames = 0;
	float WorstMs = 0;
	float NextTrace = 0, NextLog = 0, AutoTime = 0, AutoLimit = 240, AutoLat = 0, NextShot = 0, MaxKmh = 0;
	int32 Recoveries = 0, ShotIndex = 0, Jumps = 0;
	void Autopilot(float Dt);
	void AutoReport(float Dt);
	void Bench(float Dt);
};

UCLASS()
class GAMEE_API AStormHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
private:
	void DrawMenu(AStormGameMode* G);
	void DrawFree(AStormGameMode* G);
	void DrawMap(AStormGameMode* G, bool bBig);
	void DrawIntro(AStormGameMode* G);
	void DrawScene(AStormGameMode* G);
	void DrawEnding(AStormGameMode* G);
	void DrawPage(AStormGameMode* G);
	void DrawAll();
	void DrawTouch(AStormGameMode* G);
	/** A filled circle, or a ring if it has a hole. */
	void Disc(FVector2D At, float R, const FLinearColor& C, float Hole = 0.f);
	void Star(float X, float Y, float R, bool bWon);
	void Text(const FString& Say, float X, float Y, float Size, FLinearColor C, float AlignX = 0.f);
	float U = 1.f;
};
