#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StormAudio.generated.h"

class UAudioComponent;
class USoundWave;
class AStormWorld;
class ASidecarBike;

/** Everything you hear: engine, wind, storm, street, trucks and one-off effects. */
UCLASS()
class GAMEE_API AStormAudio : public AActor
{
	GENERATED_BODY()
public:
	AStormAudio();
	virtual void BeginPlay() override;

	/** Overall loudness of the game. */
	UPROPERTY(EditAnywhere, Category = "Storm Run") float Master = 1.2f;

	void UpdateMix(float Dt, const AStormWorld* World, const ASidecarBike* Bike, float S, float Storm, bool bRiding);
	void Play(const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);
	void PlayAt(const TCHAR* Name, const FVector& Where, float Volume = 1.f, float Pitch = 1.f);

	/** The riding music, 0 to 1 each: how loud, how much the ride drives it, and how close the storm is. */
	float MusicLevel = 0.f, Drive = 0.f, Tense = 0.f;
	/** The engine is off, for a scene. */
	bool Quiet = false;
	/** A piece of music that can be faded out. */
	UAudioComponent* Music(const TCHAR* Name);

private:
	UPROPERTY() TMap<FName, TObjectPtr<USoundWave>> Waves;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Loops;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> TruckLoops;
	UPROPERTY() TObjectPtr<class USoundAttenuation> Near;
	/** The engine at low and at high revs, blended so that neither is stretched far. Which sounds they hold now. */
	UPROPERTY() TObjectPtr<UAudioComponent> Motor[2];
	int32 MotorKind = -1, MotorGear = 1;
	float Load = 0.f, ShiftDip = 0.f, MotorVolume = 0.f;
	float Revs = 0.5f, Volumes[10] = {};

	USoundWave* Wave(const TCHAR* Name);
	UAudioComponent* Loop(const TCHAR* Name, bool bInWorld);
};
