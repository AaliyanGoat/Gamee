#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "StormGarage.h"
#include "StormDelivery.generated.h"

enum class EZone : uint8 { Market, Hall, Pipe, Steps, Dam, Yard, Quay, Alley, Quarry };
/** Things across the road. Everything from Train on moves. */
enum class EPiece : uint8 { Chicane, Works, Wreck, Pipes, Stacks, Barricade, Low, Train, Swing, Roll, Cross, PullOut, Topple };
/** Extra things to do on a ride. Those from Cargo on are only settled at the beacon. */
enum class EGoal : uint8 { Perfect, Tricks, Ducks, Dodges, Near, Drift, Combo, Score, Cargo, Clean };
struct FGoal { EGoal Kind; float Need; FString Say() const; };
enum class EWeather : uint8 { Dry, Rain, Snow };

/** A point on the way round a race: where, which way, how far round, and the same in street terms. */
struct FRaceSpot { FVector P, F; float U = 0.f, S = 0.f, Dir = 1.f, Half = 200.f; bool bTurn = false; };

/** The light a delivery is ridden in, before the storm arrives and once inside it. */
struct FMood
{
	float SunPitch = -17.f, SunYaw = 128.f, Sun = 9.f, Sky = 2.3f, StormSun = 2.2f, StormSky = 1.1f, LitWindows = 0.16f;
	FLinearColor SunColor{ 1.f, .70f, .42f }, Haze{ .50f, .27f, .13f }, StormHaze{ .62f, .23f, .07f }, Tint{ 1.f, .95f, .88f };
};

/** Where along the road, 0 to 1, raiders come after the rider, and how many. */
struct FRaid { float At; int32 Count; };
struct FJump { int32 Stretch; float At, Lat, Width; };
/** Metres into a stretch, and the side it blocks or comes from: -1 left, 1 right. */
struct FPiece { int32 Leg; float At; EPiece Kind; float Side = 1.f; };
/** A length of road in metres, how far it turns (degrees, right is positive) and climbs (metres). */
struct FBend { float Length, Turn = 0.f, Climb = 0.f; };
struct FLeg { EZone Zone; EWeather Weather; TArray<FBend> Road; };

/** One job: the road it takes, what it carries and how hard the storm pushes. */
struct FDelivery
{
	const TCHAR* Name;
	const TCHAR* Brief;
	/** Name of the cargo on the ride display, and what is said when it is lost. */
	const TCHAR* Cargo;
	const TCHAR* Broken;
	FLinearColor CargoColor;
	float CargoMetal;

	int32 Seed;
	/** The road as it is written down. Lay() turns it into the three lists below. */
	TArray<FLeg> Legs;
	void Lay();
	/** Metres of road. */
	float Long = 0.f;
	TArray<FPiece> Pieces;
	/** Three bonuses, each paid for once. */
	TArray<FGoal> Goals;
	/** Road centre line in metres. The first and last points only shape the ends of the curve. */
	TArray<FVector> Road;
	/** Scenery from a control point onwards. Always ends with the dam. */
	TArray<TPair<EZone, int32>> Stretches;
	/** What falls on each stretch, in the same order. */
	TArray<EWeather> Weather;
	TArray<FJump> Jumps;
	TArray<FRaid> Raids;

	/** Seconds until the front arrives, and allowed on the dam before the second wall. */
	float Front, SecondWall;
	/** How easily the cargo breaks. */
	float Fragile;
	/** Average distance between trucks in one lane (cm), and a factor on the distance between loose cargo. */
	float TruckGap, ClutterGap;
	/** Time to beat for a star, in seconds. */
	float Target;
	FMood Mood;

	/** What makes this job different, in one line. Null for a plain delivery. Any of the rules below can be combined. */
	const TCHAR* Twist = nullptr;
	/** Parcels to hand over at gates along the way, and how many may be missed. */
	int32 Drops = 0, DropsSpare = 0;
	/** Average speed (cm/s) of a rival racing to the beacon, against the sidecar. 0 for none. */
	float Rival = 0.f;
	/** Speed (cm/s) of a storm wall chasing the rider, and its head start in cm. 0 for none. */
	float Wall = 0.f, WallBack = 0.f;
	/** Slowest speed (km/h) that keeps the pressure lamp alight. 0 for none. */
	float KeepKmh = 0.f;
	/** The open district instead of a road to the beacon (StormDistrict.cpp). */
	bool bFree = false;

	static const TArray<FDelivery>& All();
	/** The number the district goes by, after the last delivery. */
	static constexpr int32 Free = 10;
	static const FDelivery& Get(int32 i);
	/** Cargo needed for the careful-rider star, in percent. */
	static constexpr float CarefulCargo = 75.f;
	/** One star for arriving, one for careful riding, one for beating the target time. */
	int32 StarsFor(float Time, float CargoLeft, float TargetScale) const { return 1 + (CargoLeft >= CarefulCargo) + (Time <= Target * TargetScale); }
};

USTRUCT()
struct FBestRide
{
	GENERATED_BODY()
	UPROPERTY() int32 Stars = 0;
	UPROPERTY() float Time = 0.f;
	UPROPERTY() float Cargo = 0.f;
	UPROPERTY() int32 Score = 0;
	/** Bonuses done, one bit each. */
	UPROPERTY() int32 Goals = 0;
};

/** The way the best ride of one delivery went, kept in a file of its own. */
UCLASS()
class GAMEE_API UStormGhost : public USaveGame
{
	GENERATED_BODY()
public:
	/** Tells one road from another, so a ghost never rides a road that has since been changed. */
	UPROPERTY() int32 Road = 0;
	UPROPERTY() float Time = 0.f;
	UPROPERTY() int32 Bike = 0;
	/** Distance, offset, height above the road and heading against it, every Step seconds. */
	UPROPERTY() TArray<FVector4f> Way;
	static constexpr float Step = 0.1f;
};

/** Best rides and settings, kept between sessions. */
UCLASS()
class GAMEE_API UStormSave : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FBestRide> Best;
	/** 0 to 10. */
	UPROPERTY() int32 Volume = 8;
	UPROPERTY() int32 Music = 8;
	/** Parts of the story already seen: ten scenes before the deliveries, ten after, and the ending at 20. */
	UPROPERTY() int32 Told = 0;
	/** Pages of Eli's notebook read, one bit each, and what was chosen in the story: two bits for each of choices 1 to 3, 1 or 2 for the first or second way.
	    Told also has 21 for the film of the night the light went out, and 22 for the ending with Eli in it. */
	UPROPERTY() int32 Pages = 0;
	UPROPERTY() int32 Choices = 0;
	/** Time of day in free ride. */
	UPROPERTY() float Hour = 15.5f;
	/** Machine last chosen: 0 the sidecar, 1 the sport bike. */
	UPROPERTY() int32 Bike = 0;

	/** Ride against the ghost of the best ride. */
	UPROPERTY() bool bGhost = true;
	/** Free ride: hidden parcels found and jobs done, one bit each. */
	UPROPERTY() int32 Found = 0;
	UPROPERTY() int32 JobsDone = 0;
	/** Light towers lit at least once, one bit each. */
	UPROPERTY() int32 Lights = 0;
	/** How often each hint has been shown, one per EHint. */
	UPROPERTY() TArray<int32> Taught;

	/** Money, upgrade levels (one per EPart), the looks owned (one bit per item, per ELook) and the paint and helmet worn. */
	UPROPERTY() int32 Coins = 0;
	UPROPERTY() TArray<int32> Levels;
	UPROPERTY() TArray<int32> Owned;
	UPROPERTY() int32 Paint = 0;
	UPROPERTY() int32 Helmet = 0;
	/** 0 is a save from before the garage existed. */
	UPROPERTY() int32 Version = 0;
	int32 Level(EPart Part) const { return Levels[(int32)Part]; }
	bool Owns(ELook Look, int32 Item) const { return (Owned[(int32)Look] & (1 << Item)) != 0; }
	/** The item in use, which is always one that is owned. */
	int32& Worn(ELook Look) { return Look == ELook::Bike ? Bike : Look == ELook::Paint ? Paint : Helmet; }
	bool Allowed(const FLookItem& Item) const { return Item.Needs == INDEX_NONE || (Best.IsValidIndex(Item.Needs) && Best[Item.Needs].Stars > 0); }
	/** Buying takes the money and returns true, or changes nothing. */
	bool BuyPart(EPart Part);
	bool BuyLook(ELook Look, int32 Item);

	static UStormSave* LoadFrom(const FString& Slot);
	void Store(const FString& Slot);
	/** Files a finished ride. Returns true if any best was beaten. */
	bool Record(int32 Delivery, int32 Stars, float Time, float Cargo, int32 Score);
	/** A delivery opens once the one before it has been done. One that was already won never shuts again. */
	bool IsOpen(int32 Delivery) const { return Delivery == 0 || (Best.IsValidIndex(Delivery) && Best[Delivery].Stars > 0) || (Best.IsValidIndex(Needs(Delivery)) && Best[Needs(Delivery)].Stars > 0); }
	static int32 Needs(int32 Delivery) { return Delivery - 1; }
};
