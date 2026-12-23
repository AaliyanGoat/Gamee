#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "StormGame.generated.h"

class AStormWorld;
class ASidecarBike;

enum class ERunState : uint8 { Ready, Riding, Won, Lost };

/** Rules of the run: storm clock, cargo, score, resets, winning and losing. */
UCLASS()
class GAMEE_API AStormGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AStormGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float Dt) override;

	/** Seconds until the storm reaches the rider. */
	UPROPERTY(EditAnywhere, Category = "Storm Run") float FrontSeconds = 55.f;
	/** Seconds allowed on the dam before the second wall lands. */
	UPROPERTY(EditAnywhere, Category = "Storm Run") float SecondWallSeconds = 50.f;

	UPROPERTY() TObjectPtr<AStormWorld> World;
	UPROPERTY() TObjectPtr<ASidecarBike> Bike;
	float StateTime = 0;
	UPROPERTY() TObjectPtr<class AStormAudio> Audio;

	ERunState State = ERunState::Ready;
	float Front = 0, SecondWall = 0, Glass = 100, RunTime = 0, S = 0, Lat = 0;
	int32 Score = 0;
	bool bSecondWall = false, bAtBeacon = false;
	FString Popup, LossReason;
	float PopupAge = 99.f;

private:
	float WedgedTime = 0, StormAlpha = 0, HitCooldown = 0, StuckTime = 0, SafeS = 0, PipeStart = -1;
	bool bBoomDone = false;

	void Restart();
	void Award(const FString& Name, int32 Points);
	void Damage(float Amount);
	void Finish(ERunState Result, const FString& Why = FString());
	void ReadInput();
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
};

UCLASS()
class GAMEE_API AStormHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
private:
	void Text(const FString& T, float X, float Y, float Size, FLinearColor C, float AlignX = 0.f);
	float U = 1.f;
};
