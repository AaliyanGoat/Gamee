#include "StormAudio.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

namespace { enum ELoop { Wind, Storm, Crowd, Foundry, Skid, Rain, Calm, Riding, Danger, LoopCount }; }

AStormAudio::AStormAudio()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Near = CreateDefaultSubobject<USoundAttenuation>(TEXT("Near"));
	Near->Attenuation.AttenuationShapeExtents = FVector(450.f);
	Near->Attenuation.FalloffDistance = 6500.f;
	Near->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
}

USoundWave* AStormAudio::Wave(const TCHAR* Name)
{
	TObjectPtr<USoundWave>& W = Waves.FindOrAdd(Name);
	if (!W) W = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/StormRun/Sounds/%s.%s"), Name, Name));
	if (!W) UE_LOG(LogTemp, Error, TEXT("STORM missing sound %s"), Name);
	return W;
}

UAudioComponent* AStormAudio::Loop(const TCHAR* Name, bool bInWorld)
{
	UAudioComponent* C = NewObject<UAudioComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetUsingAbsoluteLocation(true);
	C->bAutoDestroy = false;
	C->bAllowSpatialization = bInWorld;
	if (bInWorld) C->AttenuationSettings = Near;
	C->SetSound(Wave(Name));
	C->RegisterComponent();
	C->SetVolumeMultiplier(0.f);
	C->Play();
	return C;
}

void AStormAudio::BeginPlay()
{
	Super::BeginPlay();
	for (const TCHAR* N : { TEXT("S_Wind"), TEXT("S_Storm"), TEXT("S_Crowd"), TEXT("S_Foundry"), TEXT("S_Skid"), TEXT("S_Rain"), TEXT("S_RideCalm"), TEXT("S_RideDrive"), TEXT("S_RideStorm") }) Loops.Add(Loop(N, false));
	for (int32 i = 0; i < 2; ++i)
	{
		Motor[i] = Loop(i ? TEXT("S_TwinHigh") : TEXT("S_TwinLow"), false);
		Motor[i]->SetLowPassFilterEnabled(true);
	}
	for (int32 i = 0; i < 3; ++i) TruckLoops.Add(Loop(TEXT("S_Truck"), true));
	// Load the effects now so the first crash does not hitch.
	for (const TCHAR* N : { TEXT("S_Crash"), TEXT("S_Land"), TEXT("S_Glass"), TEXT("S_Rattle"), TEXT("S_Whoosh"), TEXT("S_Horn"), TEXT("S_Beacon"), TEXT("S_Lost"), TEXT("S_Boost"), TEXT("S_Thunder"), TEXT("S_Siren") }) Wave(N);
}

void AStormAudio::Play(const TCHAR* Name, float Volume, float Pitch)
{
	if (USoundWave* W = Wave(Name)) UGameplayStatics::PlaySound2D(this, W, Volume * Master, Pitch);
}

UAudioComponent* AStormAudio::Music(const TCHAR* Name)
{
	USoundWave* W = Wave(Name);
	return W ? UGameplayStatics::SpawnSound2D(this, W, Master) : nullptr;
}

void AStormAudio::PlayAt(const TCHAR* Name, const FVector& Where, float Volume, float Pitch)
{
	if (USoundWave* W = Wave(Name)) UGameplayStatics::PlaySoundAtLocation(this, W, Where, Volume * Master, Pitch, 0.f, Near);
}

void AStormAudio::UpdateMix(float Dt, const AStormWorld* World, const ASidecarBike* Bike, float S, float StormA, bool bRiding)
{
	STORM_COST("UpdateMix");
	if (Loops.Num() < LoopCount) return;
	const float Kmh = FMath::Abs(Bike->SpeedKmh()), Fast = FMath::Clamp(Kmh / 85.f, 0.f, 1.2f), Gas = Bike->IsPushing() ? 1.f : 0.f;

	// Each kind of machine has its own engine.
	const FBikeSpec& Kit = Bike->Spec();
	const int32 Kind = Kit.bCar ? 2 : Kit.bLow ? 1 : 0;
	if (Kind != MotorKind)
	{
		static const TCHAR* Names[3][2] = { { TEXT("S_TwinLow"), TEXT("S_TwinHigh") }, { TEXT("S_FourLow"), TEXT("S_FourHigh") }, { TEXT("S_CarLow"), TEXT("S_CarHigh") } };
		for (int32 i = 0; i < 2; ++i) { Motor[i]->SetSound(Wave(Names[Kind][i])); Motor[i]->Play(); }
		MotorKind = Kind;
		MotorVolume = 0.f;
	}
	// Revs climb through each gear and drop on the change; with the wheels off the ground they rise.
	// The gear only changes back once well below where it changed up, so it never flutters between two.
	if (Kmh > Bike->GearStart(MotorGear + 1) && MotorGear < 4) { ++MotorGear; if (Gas > 0.f) ShiftDip = 1.f; }
	else if (MotorGear > 1 && Kmh < Bike->GearStart(MotorGear) * 0.90f) --MotorGear;
	const float InGear = FMath::Clamp((Kmh - Bike->GearStart(MotorGear)) / (Bike->GearStart(MotorGear + 1) - Bike->GearStart(MotorGear)), 0.f, 1.f);
	Load = FMath::FInterpTo(Load, FMath::Max(Gas, Bike->Boost > 0.f ? 1.f : 0.f), Dt, Gas > Load ? 6.f : 4.f);
	ShiftDip = FMath::Max(0.f, ShiftDip - Dt * 4.5f);
	float Want = FMath::Lerp(MotorGear == 1 ? 0.48f : 0.86f, 1.28f, InGear) + 0.05f * Load;
	if (Bike->IsAirborne() && Gas > 0.f) Want = FMath::Max(Want, 1.35f);
	Revs = FMath::FInterpTo(Revs, Want, Dt, Want < Revs ? 9.f : 5.f);

	const EZone Z = World->ZoneAt(S);
	const float Target[LoopCount] = {
		0.50f * Fast * Fast * (Z == EZone::Pipe ? 1.4f : 1.f) + 0.42f * World->WindNow,
		1.05f * StormA + (Z == EZone::Pipe ? 0.18f : 0.03f),
		(Z == EZone::Market ? 0.50f : Z == EZone::Steps || Z == EZone::Alley ? 0.30f : Z == EZone::Quay || Z == EZone::Yard ? 0.10f : 0.f) * (1.f - 0.75f * StormA),
		Z == EZone::Hall ? 0.60f : Z == EZone::Yard || Z == EZone::Quarry ? 0.16f : 0.f,
		Bike->IsAirborne() ? 0.f : FMath::Max(FMath::Clamp((Bike->SlideCms() - 260.f) / 700.f, 0.f, 1.f), 0.7f * FMath::SmoothStep(0.25f, 0.9f, Bike->Skid)) * 0.55f,
		0.75f * World->RainNow,
		// Three parts of one piece, always playing in step.
		MusicLevel * 0.60f * (1.f - 0.35f * Tense), MusicLevel * 0.62f * Drive, MusicLevel * 0.72f * FMath::SmoothStep(0.05f, 0.9f, Tense) };
	for (int32 i = 0; i < LoopCount; ++i)
	{
		Volumes[i] = FMath::FInterpTo(Volumes[i], Target[i], Dt, i == Skid ? 7.f : i >= Calm ? 1.1f : 1.6f);
		Loops[i]->SetVolumeMultiplier(Volumes[i] * Master);
	}
	MotorVolume = FMath::FInterpTo(MotorVolume, (Quiet ? 0.f : 1.f) * (0.30f + 0.24f * Load + 0.08f * Fast) * (1.f - 0.35f * ShiftDip), Dt, 8.f);
	const float High = FMath::SmoothStep(0.70f, 1.08f, Revs), Turned = Revs * Kit.Voice;
	for (int32 i = 0; i < 2; ++i)
	{
		Motor[i]->SetPitchMultiplier(Turned / (i ? 1.3f : 0.6f));
		Motor[i]->SetVolumeMultiplier(MotorVolume * Master * FMath::Sqrt(i ? High : 1.f - High));
		// Off the throttle it goes soft and dull; under load it opens up.
		Motor[i]->SetLowPassFilterFrequency(FMath::Lerp(650.f, 3600.f, Load) * (0.75f + 0.35f * Revs));
	}
	Loops[Wind]->SetPitchMultiplier(0.8f + 0.35f * Fast);

	// The nearest few trucks get an engine; pitch follows how fast they close on you.
	TArray<const FTruck*> Order;
	const bool bFree = World->IsFree();
	const FVector Me = Bike->GetActorLocation();
	// In the district a truck round the corner is close by, however far it is along the road.
	auto Away = [&](const FTruck& T) { return bFree ? (float)FVector::Dist2D(T.Pos, Me) : FMath::Abs(T.S - S); };
	for (const FTruck& T : World->Trucks) if (Away(T) < 9000.f) Order.Add(&T);
	Order.Sort([&](const FTruck& A, const FTruck& B) { return Away(A) < Away(B); });
	for (int32 i = 0; i < TruckLoops.Num(); ++i)
	{
		if (!Order.IsValidIndex(i)) { TruckLoops[i]->SetVolumeMultiplier(0.f); continue; }
		const FTruck& T = *Order[i];
		const float Closing = bFree ? 0.f : (Bike->ForwardCms() - T.Speed * T.Dir) * FMath::Clamp((T.S - S) / 600.f, -1.f, 1.f);
		TruckLoops[i]->SetWorldLocation(T.Pos + FVector(0, 0, 120.f));
		TruckLoops[i]->SetVolumeMultiplier(0.85f * Master);
		TruckLoops[i]->SetPitchMultiplier((0.80f + 0.28f * T.Speed / 800.f) * (1.f + Closing / 34000.f * 1.6f));
	}
}
