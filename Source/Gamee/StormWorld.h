#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StormDelivery.h"
#include "StormWorld.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UBoxComponent;

/** A run of road with one kind of scenery. */
struct FRoadStretch { EZone Zone; float From, To; };

struct FRoutePoint { FVector P, T, R; float S; };

/** One street of the free ride district. Start is where its written-down metres begin; First and Last are route points. */
struct FStreet { const TCHAR* Name; float From, To, Start; int32 First, Last; /** Width of its own, half the road and one pavement, or 0 for what its kind of district has. */ float Half = 0.f, Walk = 0.f; };
/** Where another street crosses or joins this one, how far the opening reaches either way, and whether it is open left and right. */
struct FGap { float S, Half; int32 Street, Other; float OtherS; int32 Cross; bool bSide[2] = { false, false }; };
/** A spot in the district: metres along a street, cm to the right of its middle, and cm up. */
struct FPlace { int32 Street; float Along, Lat = 0.f, Z = 0.f; };
/** Carry a parcel somewhere, ride through a line of marks against the clock, or score from stunts against the clock. */
enum class EErrand : uint8 { Carry, Round, Show, Race };
/** A small job. Need is how easily a parcel breaks, a factor on the time allowed, or the points wanted. */
struct FErrand { const TCHAR* Name; const TCHAR* Say; EErrand Kind; FPlace From; TArray<FPlace> To; float Need; int32 Pay; /** Only after dark. */ bool bNight = false; /** Deliveries to be won first. */ int32 Wins = 0; };
/** The bike as seen from one street. Dir is the way it is heading, +1 or -1. */
struct FOn { float S = 0.f, Lat = 0.f, Speed = 0.f, Dir = 1.f; bool bIn = false; };
/** One street's worth of a way through the district. */
struct FHop { float From, To; };
struct FFind { enum EKind { Stash, Can, Tools, Giver, Cover, Goal } Kind; FVector At; int32 First, Parts; bool bShown = true; /** Seconds until it comes back. */ float Back = 0.f; };
/** Four streets a truck goes round for ever. */
struct FLap { struct FLeg { float Dir = 1.f, In = 0.f, Out = 0.f, Start = 0.f; } Legs[4]; float Long = 0.f; };

/** A bike that is moved along the road instead of being ridden: the rival, the raiders, and the ghost of the best ride. */
USTRUCT()
struct FRoadBike
{
	GENERATED_BODY()
	/** The parts that are the rider, so a bike can be left standing. */
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Person;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	/** Set when the whole bike is drawn with one material. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glass;
	float Spin = 0.f;
	int32 Kind = 0;
};

/** Something solid on the road. Used for near-miss scoring and by the test autopilot. */
struct FObstacle { float S, Lat, Radius; bool bBig; bool bScored = false; /** Speed along the route. */ float V = 0.f; /** Swings or rolls across the road. */ bool bMoves = false; };

/** A cargo truck driving its lane. Dir is +1 along the route, -1 against it. */
struct FTruck { float S, Dir, Cruise, From, To; int32 Skin, FirstObstacle; float Speed = 0.f, Lat = 0.f, Spin = 0.f, HornWait = 0.f, Yield = 0.f; FVector Pos = FVector::ZeroVector; bool bHonk = false; /** In the district: which way round the ring, and how far. */ int32 Lap = 0; float U = 0.f; /** A town car instead of a truck. */ bool bCar = false; float HalfLong() const { return bCar ? 165.f : 318.f; } float Spread() const { return bCar ? 90.f : 240.f; } float Wide() const { return bCar ? 95.f : 130.f; } };

/** What a person is doing when nothing is bearing down on them. */
enum class EHabit : uint8 { Walk, Hang, Talk, Fold, /** Only in scenes: head down with the hands together, arms thrown up, and holding on to somebody. */ Bow, Glad, Hold };

struct FWalker
{
	float S, Lat, HomeS, HomeLat;
	/** Wanted speed along the route; 0 for people standing about. */
	float Speed;
	/** Way they face when standing, in degrees from the road direction. */
	float Stand;
	EHabit Habit;
	float Look = 0.f, Gait = 0.f, Pace = 0.f, Facing = 0.f, Dodge = 0.f, Clock = 0.f;
	/** Only in the district: their street, the body they are using, and where they are. */
	int32 Street = 0, Slot = INDEX_NONE;
	FVector At = FVector::ZeroVector;
	bool bScored = false;
	/** 1 when they have gone in out of the storm. */
	float In = 0.f;
	/** Who they are playing in a scene, or -1. */
	int32 Role = INDEX_NONE;
	/** In a scene: sitting down, how fast they go to their mark, and how far their head has sunk or lifted. */
	bool bSit = false;
	float Hurry = 95.f, Bow = 0.f, Joy = 0.f;
	/** Until when they are speaking, on their own clock, and what their face is doing: blink, mouth, smile, sadness. */
	float Speaks = 0.f;
	float Face[4] = { 0.f, 0.f, 0.f, 0.f };
	FVector3f Rest[2] = { FVector3f::ZeroVector, FVector3f::ZeroVector };
};

/** Something that wakes up as the rider comes near. T is the time since it did, or below 0. */
struct FHazard { EPiece Kind = EPiece::Swing; float S = 0.f, Side = 1.f, T = -1.f; int32 FirstObstacle = 0, Obstacles = 0, FirstBody = 0, FirstPart = 0; bool bPlaced = false, bLanded = false; };

/** Something to ride through: a crate of repairs, a can of boost, or a gate where a parcel is handed over. */
enum class EPickup : uint8 { Repair, Boost, Drop };
struct FPickup { float S, Lat; EPickup Kind; int32 FirstPart, Parts; bool bDone = false; };

/** Builds the whole route from code: road, city, props, crowd, lighting and storm. */
/** Adds up how long a piece of the game takes, for test runs with -StormCost. Costs nothing otherwise. */
struct FStormCost
{
	static bool bOn;
	static TMap<const void*, double> Spent;
	FStormCost(const TCHAR* In) : Name(In), From(bOn ? FPlatformTime::Seconds() : 0.0) {}
	~FStormCost() { if (bOn) Spent.FindOrAdd(Name) += FPlatformTime::Seconds() - From; }
	const TCHAR* Name;
	double From;
};
#define STORM_COST(Name) FStormCost PREPROCESSOR_JOIN(Cost, __LINE__)(TEXT(Name))

UCLASS()
class GAMEE_API AStormWorld : public AActor
{
	GENERATED_BODY()
public:
	AStormWorld();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	/** Which delivery's city is standing. */
	UPROPERTY(EditAnywhere, Category = "Storm Run", meta = (ClampMin = 0, ClampMax = 10)) int32 Delivery = 0;
	const FDelivery& Job() const { return FDelivery::Get(Delivery); }

	bool IsBuilt() const { return bBuilt; }
	float Length() const { return Route.Num() ? Route.Last().S : 0.f; }
	float BeaconS() const { return IsFree() ? 1e8f : Length() - 9000.f; }
	/** Where the beacon itself stands, well past the stopping point so all of it is in view. */
	float GateS() const { return Length() - 700.f; }
	void Sample(float S, FVector& P, FVector& T, FVector& R) const;
	/** Nearest distance along the route, searching around Hint. */
	float Project(const FVector& Pos, float Hint, float& OutLat) const;
	EZone ZoneAt(float S) const;
	static const TCHAR* ZoneName(EZone Z);
	float HalfWidth(float S) const;

	/** Drives the trucks: they keep their distance, brake for the bike and sound the horn (FTruck::bHonk). */
	void UpdateTrucks(float Dt, float BikeS, float BikeLat, float BikeSpeed);
	void UpdateCrowd(float Dt, float BikeS, float BikeLat, float BikeSpeed);
	void UpdateDust(float Dt, const FVector& Cam, float Storm);
	/** Moves rain, snow, scraps and clouds with the camera, and blends the light toward the weather at S. */
	void UpdateWeather(float Dt, const FVector& Cam, float S);
	/** How much of this weather there is at S, 0 to 1, easing in and out between stretches. */
	float WeatherAt(float S, EWeather W) const;
	/** Weather around the bike, and the strength of the wind from 0 to 1. */
	float RainNow = 0.f, SnowNow = 0.f, WindNow = 0.4f;
	static FVector WindDir() { return FVector(-.82f, .57f, 0.f).GetSafeNormal(); }
	/** 0 = clear evening, 1 = inside the storm. */
	void SetStorm(float Alpha, float Time);
	float VisibilityMetres() const { return 40.f / FMath::Max(FogNow, 0.02f); }
	void LightBeacon();
	void UpdateBeacon(float Dt);
	/** Weather changes at once at the next update, as after a cut in the opening film. */
	void SnapWeather() { bWeatherReady = false; }
	/** People drawn right now, and the most ever wanted at once. */
	int32 CrowdShown = 0, CrowdPeak = 0;
	/** Material for a named slot on one of the Blender models, e.g. Chrome or Leather. Main overrides the "Main" slot's colour. */
	/** Materials for the crowd, which bend at the joints in the vertex shader. */
	UMaterialInterface* PersonMaterial(FName Slot, float ShoulderY, bool bClose);
	static UMaterialInterface* PartMaterial(UObject* Outer, FName Slot, const FLinearColor* Main = nullptr, bool bLit = false);
	/** A window with a room to look into, lit or dark. */
	static UMaterialInterface* PaneMaterial(UObject* Outer, bool bLit);
	/** Material for scenery: a tinted surface texture laid on in world space, so it never stretches. */
	static UMaterialInstanceDynamic* Surface(UObject* Outer, const TCHAR* Texture, FLinearColor C, float Rough, float Tile, float Dust, float Metallic = 0.f);
	/** Tears the city down and builds the one for this delivery, everything back at its start. */
	void Load(int32 InDelivery);
	/** A spot near S with nothing in the road, for the bike on the title screen. */
	float ClearSpot(float S) const;
	const TArray<FRoadStretch>& GetStretches() const { return Stretches; }

	// ---- free ride (StormDistrict.cpp)
	bool IsFree() const { return Job().bFree; }
	TArray<FStreet> Streets;
	TArray<FGap> Gaps;
	/** The bike as seen from each street. */
	TArray<FOn> Seen;
	TArray<FFind> Finds;
	const TArray<FRoutePoint>& GetRoute() const { return Route; }
	static const TArray<FErrand>& Errands();
	int32 StreetAt(float S) const;
	/** The place on whichever street runs closest to this point. */
	float Nearest(const FVector& Pos, float& OutLat) const;
	float PlaceS(const FPlace& X) const;
	FVector PlaceAt(const FPlace& X) const;
	/** The street, or the kind of district on a delivery. */
	const TCHAR* PlaceName(float S) const;
	bool NearCrossing(float S, float Room) const;
	/** Is there a ramp in the middle of the street here? */
	bool HasRamp(float S, float Room) const;
	/** Call once a frame, before traffic and people move. */
	void TrackBike(const FVector& Pos, const FVector& Vel, const FVector& Fwd);
	/** The shortest way through the streets. */
	TArray<FHop> WayTo(float From, float To) const;
	void UpdateFinds(float Dt);
	void ShowFind(FFind& X, bool bShow);
	// The story (StormStory.cpp)
	/** Streets of the district that have come back to life. The others are darker and emptier. */
	bool Awake[7] = { true, true, true, true, true, true, true };
	bool IsAwake(float S) const { return !IsFree() || Awake[WakesWith(StreetAt(S))]; }
	/** The seven old streets come back one by one, each with a few of the lanes and new streets. */
	static int32 WakesWith(int32 Street);
	/** People borrowed from the crowd for a scene, as they were before. */
	TArray<TPair<int32, FWalker>> Stage;
	float StageS = 0.f;
	int32 PutOnStage(int32 Role, int32 Body, float S, float Lat, float Stand);
	void ClearStage();
	FVector FaceOf(int32 Walker) const;
	/** Everybody's height as a share of the model's. Nell, Tomas and Kestrel have their own. */
	float SizeOf(int32 Walker) const { const int32 Part = Walkers[Walker].Role; return Part == 0 ? 0.98f : Part == 1 ? 1.0f : Part == 2 ? 1.02f : Part == 4 ? 1.05f : 0.92f + 0.15f * FMath::Frac(Walker * 0.61803f); }
	/** The rival's bike in a scene, and one that stands in for the rider's in the last film. */
	UPROPERTY(Transient) FRoadBike Guest;
	UPROPERTY(Transient) FRoadBike Double;
	void LeaveBike(FRoadBike& B, float S, float Lat, float Turn);
	/** Things set down for a scene. High makes it that tall, 0 leaves it its own size. ClearStage takes them away. */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> StageProps;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> StageLight;
	UStaticMeshComponent* PutProp(const TCHAR* Model, const FVector& At, float Yaw, float High = 0.f, const FLinearColor* Paint = nullptr);
	void ClearGround(const FVector& Mid, float Around);
	void Glimmer(const FVector& At, float Bright);
	FVector LanternOf(int32 Tower) const { return LanternAt.IsValidIndex(Tower) ? LanternAt[Tower] : FVector::ZeroVector; }

	// The time of day in the district (StormDay.cpp)
	float Hour = 16.f, Dark = 0.f;
	bool IsNight() const { return Hour < 5.2f || Hour > 20.2f; }
	void SetHour(float H);
	void UpdateDay(float Dt);
	// Street races (StormRace.cpp)
	UPROPERTY(Transient) FRoadBike Racers[3];
	TArray<FRaceSpot> RaceWay(float From, const TArray<FPlace>& Marks) const;
	void ShowRacer(int32 i, const FRaceSpot& A, const FRaceSpot& B, float K, float Lat, float Speed, float Lean, float Slide, float Dt);

	// The storm in the district (StormSquall.cpp)
	/** 0 = people go about their day, 1 = everybody has run indoors. It also raises the wind. */
	float Alarm = 0.f;
	static int32 TowerCount();
	static const TCHAR* TowerName(int32 i);
	/** Where a light tower is switched on, and where the roofs to hide under stand. */
	FPlace SwitchPlace(int32 i) const;
	FPlace CoverPlace(int32 i) const;
	static int32 CoverCount();
	bool IsUnderCover(const FVector& At, float S) const;
	float NearestCover(float S) const;
	void LightTower(int32 i);
	void PutOut();
	void ShowCovers(bool bShow) { for (FFind& X : Finds) if (X.Kind == FFind::Cover) ShowFind(X, bShow); }
	float Shoulder(float S) const;
	/** Stands the green mark somewhere, or puts it away. */
	void MoveGoal(const FVector* At);

	TArray<FObstacle> Obstacles;
	TArray<FWalker> Walkers;
	TArray<FTruck> Trucks;
	TArray<FPickup> Pickups;
	/** Clears it off the road; a gate stays standing, gold if the parcel was handed over and dark if not. */
	void Take(FPickup& X, bool bGot);
	void UpdatePickups(float Dt, float BikeS);
	/** The rival, two raiders and the ghost. Those a delivery does not need are empty. */
	UPROPERTY(Transient) FRoadBike Rival;
	UPROPERTY(Transient) FRoadBike Raiders[2];
	UPROPERTY(Transient) FRoadBike Ghost;
	/** Kind is 0 for the sidecar and 1 for the sport bike. With Glass it is all one see-through colour. */
	FRoadBike MakeBike(int32 Kind, const FLinearColor& Paint, const FLinearColor& Suit, bool bGlass = false);
	/** Up is height above the road and Turn is degrees off its line. */
	void ShowBike(FRoadBike& B, float S, float Lat, float Speed, float Lean, float Dt, float Up = 0.f, float Turn = 0.f);
	static void HideBike(FRoadBike& B);
	static void DropBike(FRoadBike& B);
	/** Seconds the rider's horn still has people and trucks giving way. */
	float HornTime = 0.f;
	/** Moves whatever swings, rolls, crosses or falls. TopSpeed is the bike's, so faster machines get no more time. */
	void UpdateHazards(float Dt, float BikeS, float BikeLat, float BikeSpeed, float TopSpeed);
	/** Will this be in the way at Lat, this many seconds from now? */
	bool WillBlock(const FHazard& Z, float Lat, float In) const;
	TArray<FHazard> Hazards;
	/** Sounds asked for this frame: where, and by what. */
	TArray<TPair<FVector, EPiece>> Noise;
	/** What stands across the road, in order, for the warnings. */
	TArray<TPair<float, EPiece>> Signs;
	static const TCHAR* PieceWarning(EPiece K);
	/** Is any part of a barrier between these two points? */
	bool BarrierBetween(float From, float To) const { return PieceRanges().ContainsByPredicate([=](const FVector2f& X) { return X.X < To && X.Y > From; }); }
	/** Sparks, splinters and dust where something was hit. Hard is 0 to 1. */
	void Crash(FVector At, FVector Along, float Hard);
	void Smoke(FVector At, FVector Vel, float Dark);
	void Splash(FVector At, FVector Vel, float Deep);
	/** How deep the standing water is here, 0 to 1, the same as the road material draws it. */
	float PuddleAt(const FVector& At, float S) const;
	/** Beams across the road at head height: S of each, in order. */
	TArray<float> Lows;
	/** Lightning about to strike: where, and seconds left. It shows as a closing ring on the road. */
	float StrikeS = 0.f, StrikeLat = 0.f, StrikeIn = -1.f;
	static constexpr float StrikeWarn = 1.7f;
	static constexpr float StrikeReach = 240.f;
	void CallStrike(float S, float Lat);
	/** True in the frame it lands. */
	bool UpdateStrike(float Dt);
	/** Low crane booms over the road. */
	TArray<float> Booms;

	/** For tests: how many triangles each kind of thing puts in front of the camera. */
	void CountTriangles(const FVector& Eye, const FVector& Way) const;

private:
	enum EGroup { Wall0, Wall1, Wall2, Wall3, Window, WindowLit, Shop, ShopLit, WindowDusk, ShopDusk, Glow, Trim, Metal, Awning0, Awning1, Awning2, Canopy0, Canopy1, Canopy2,
		Cloth0, Cloth1, Cloth2, Crate, Barrel, Pipe, Cable, Guard, Ramp, Person0, Person1, Person2, Person3, Person4, Person5, PersonFar0, PersonFar1, PersonFar2, PersonFar3, PersonFar4, PersonFar5, PersonTiny0, PersonTiny1, PersonTiny2, PersonTiny3, PersonTiny4, PersonTiny5, PersonNell, PersonTomas, PersonKestrel, PersonEli, Dust, Lamp, Ground, Water,
		Balcony, AirCon, Stall, Tank, Sign, Truck0, Truck1, TruckWheel, Car0, Car1, CarWheel, LampPost, Far0, Far1, Beacon, Lens, DamTower, Trash, Rubble, Papers, Junk, Flag, Jersey, Trestle, Wagon0, Wagon1, Container0, Container1, Container2, Rock, Arch, Ship, Spark, Chip, Puff, Kerb, Mark, Stone, Tree0, Tree1, Ivy, Planter, GroupCount };

	UPROPERTY() TObjectPtr<class UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<class USkyAtmosphereComponent> Atmosphere;
	UPROPERTY() TObjectPtr<class USkyLightComponent> Sky;
	UPROPERTY() TObjectPtr<class UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<class UPostProcessComponent> Post;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Groups;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> BeaconLight;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> BeamPivot;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamMat;

	/** Rain, snow and scraps, then the clouds. */
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Air;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> AirMat;
	FVector AirShift[3];
	FVector LastCam = FVector::ZeroVector;
	float WindClock = 0.f;
	/** Parts of the pickups and gates. */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PickupParts;
	float PickupClock = 0.f;
	/** Built and not yet ridden in, so there is no need to build the same city again. */
	bool bFresh = false;
	bool bWeatherReady = false;

	/** Drawn people share this many sets of body parts. Must divide by 6: three kinds of body, each with two heads. */
	static int32 Pool();
	/** Colours, then the pose: see POSE in Tools/import_art.py. */
	static constexpr int32 PoseFloats = 40;
	TArray<float> Poses[22];
	/** Where each figure stands and whose it is, kept from frame to frame: those far off are sent less often. */
	TArray<FTransform> Stands[22];
	TArray<int32> Whose[22];
	TArray<uint32> SeenOn[22];
	float SendIn[22] = {};
	uint32 CrowdFrame = 0;
	float TruckView = 0.f;
	TArray<FVector2f> Stalls;
	TArray<float> LampDelay;
	float LitTime = -1.f;

	UPROPERTY(Transient) TArray<TObjectPtr<class UBoxComponent>> TruckBoxes;

	/** Solid bodies that move, and what they are dressed in. */
	UPROPERTY(Transient) TArray<TObjectPtr<UBoxComponent>> Movers;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> MoverParts;
	/** Knocked loose and flying about, oldest first. */
	UPROPERTY(Transient) TArray<TObjectPtr<UBoxComponent>> Flying;
	/** Scenery that becomes a real object when the bike runs into it. */
	struct FLoose { EGroup G; int32 Index, Guard, Obstacle; FVector Extent; float Kg; bool bUnit, bFreed; FVector At = FVector::ZeroVector; };
	TArray<FLoose> Loose;
	TArray<FTransform> Parked;
	TArray<FVector2f> Smokers;
	struct FBit { FVector At = FVector::ZeroVector, Vel = FVector::ZeroVector, Spin = FVector::ZeroVector; float Life = 0.f, Age = 1.f, Size = 1.f; FLinearColor Color = FLinearColor::White; };
	static constexpr int32 BitPool = 90;
	TArray<FBit> Bits;
	int32 NextBit[3] = {};
	bool bBitsShown[3] = {};
	float HazardClock = 0.f;
	/** Marks of the ring, then pieces of the bolt. */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> StrikeParts;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> StrikeLight;
	float StrikeFlash = 0.f;
	void Stand(EGroup G, float S, float Lat, float Z, float Scale, float Yaw);
	/** True where the buildings must leave room for something to come out. */
	bool NeedsGap(float S, float Side, float Room) const;
	UBoxComponent* Mover(FVector Extent);
	UStaticMeshComponent* Dress(USceneComponent* On, const TCHAR* Model, FTransform At, const FLinearColor* Main);
	void Wall(float S, float From, float To, float Radius, bool bBig);
	void Loosen(EGroup G, FVector Extent, float Kg, bool bUnit, bool bSolid);
	void ParkTruck(float S, float Lat, float Yaw);
	float PieceS(const FPiece& X) const;
	/** Road taken up by the barriers. */
	TArray<FVector2f> PieceRanges() const;
	float CrossLat(const FHazard& Z, int32 k, float T) const;
	void Free(UBoxComponent* Box, float Kg, FVector Velocity);
	void UpdateLoose(float BikeS, float BikeLat, float BikeSpeed);
	void UpdateBits(float Dt, float BikeS);
	void Emit(EGroup G, FVector At, FVector Vel, float Life, float Size, FLinearColor Color);
	void BuildPieces();
	void BuildYard(const FRoadStretch& Z);
	void BuildQuay(const FRoadStretch& Z);
	void BuildQuarry(const FRoadStretch& Z);
	void BuildAlley(const FRoadStretch& Z);

	static constexpr float TurnRoom = 1300.f;
	static constexpr float TurnLong = 1500.f;
	static constexpr int32 LapCount = 4;
	FLap Laps[LapCount];
	FVector RiderAt = FVector(0, 0, -1e6f), RiderFwd = FVector::ForwardVector;
	/** Bodies nobody is using, by model. */
	TArray<int32> Bodies[6];
	void BuildStreets();
	void BuildDistrict();
	void BuildRow(const FRoadStretch& Z, float Side, bool bOuter);
	void EndWall(float S, float Dir, float Side, float Lat, float Depth, float Height);
	bool NearPlace(float S, float Room) const;
	void BuildLaps();
	void OnLap(const FLap& Lap, float U, FVector& P, FVector& Fwd, float& S, float& Dir, bool& bTurning) const;
	void UpdateLaps(float Dt);
	void BuildFreeCrowd();
	float Dressed(FWalker& W, int32 i, float Far);
	void BuildFinds();
	void BuildStormPlaces();
	void BuildRacers();
	FMood Mood;
	FRotator SunNow = FRotator::ZeroRotator;
	float LampsNow = -1.f;
	bool bShopsLit = false, bRoomsLit = false;
	TArray<TPair<TWeakObjectPtr<class UPointLightComponent>, float>> Lamps;
	bool NearStormPlace(float S, float Room) const;
	/** The lantern of each light tower, and which of them is lit. */
	TArray<FVector> LanternAt;
	int32 LensAt = 0;
	void MakeBeam(const FTransform& Lantern, const FVector& Light);
	int32 Thing(const TCHAR* Model, FVector At, FVector Size, FRotator Turn, UMaterialInterface* M, float Cull);
	float ProjectOn(int32 Street, const FVector& Pos, float& OutLat) const;
	bool Inside(int32 Street, float S, float Lat, float Margin) const;
	float ProjectFree(const FVector& Pos, float Hint, float& OutLat) const;
	float DistrictWeather(float S, EWeather W) const;
	void AddTruck(float S, float Dir, float From, float To);
	void PlaceTruck(int32 i, const FVector& Fwd, TArray<FTransform>* X, TArray<FTransform>* W, bool bJump);
	void FinishTrucks(const TArray<FTransform>* X, const TArray<FTransform>* W, bool bStill);

	TArray<FRoutePoint> Route;
	TArray<FRoadStretch> Stretches;
	int32 StretchAt(float S) const;
	/** Height above the ground plane is the same everywhere, but a bend can swing the road into far scenery. */
	bool ClearOfRoad(float S, float Lat, float Radius) const;
	TArray<FTransform> Pending[GroupCount];
	TArray<FVector> Specks;
	FRandomStream Rng;
	bool bBuilt = false;
	float FogNow = 0.02f;

	void Clear();
	void Build();
	void BuildRoute();
	void BuildRoad();
	/** Is there a pavement on this side here? Not across the mouth of another street. */
	bool HasWalk(float S, float Side) const;
	/** Kerb stones, road paint, street trees. */
	void BuildPavement();
	void BuildGuards();
	void BuildCity();
	void BuildHall(const FRoadStretch& Z);
	void BuildPipe(const FRoadStretch& Z);
	void BuildDam(const FRoadStretch& Z);
	void BuildObstacles();
	void BuildMess();
	void BuildPickups();
	void BuildRiders();
	void BuildAir();
	void BuildCrowd();
	void Flush();
	UMaterialInstanceDynamic* Tint(FLinearColor C, float Rough, float Emissive);
	/** Queue a mesh at route coordinates. Z is the height of its underside above the road. */
	void Put(EGroup G, float S, float Lat, float Z, FVector Size, float Yaw = 0.f, float Pitch = 0.f, float Roll = 0.f);
	void Building(float S, float Side, float Lat, float Width, float Height, float Base, float Depth = 0.f);
	void AddLight(float S, float Lat, float Z, FLinearColor C, float Intensity, float Radius);
	void Block(EGroup G, float S, float Lat, FVector Size, float Radius, bool bBig, float Yaw = 0.f);
	float LaneLat(float S) const { return FMath::Min(HalfWidth(S) - 170.f, 530.f); }
	void AddTrucks(float From, float To, float Gap);
};
