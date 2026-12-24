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

/** Something solid on the road. Used for near-miss scoring and by the test autopilot. */
struct FObstacle { float S, Lat, Radius; bool bBig; bool bScored = false; /** Speed along the route. */ float V = 0.f; /** Swings or rolls across the road. */ bool bMoves = false; };

/** A cargo truck driving its lane. Dir is +1 along the route, -1 against it. */
struct FTruck { float S, Dir, Cruise, From, To; int32 Skin, FirstObstacle; float Speed = 0.f, Lat = 0.f, Spin = 0.f, HornWait = 0.f, Yield = 0.f; FVector Pos = FVector::ZeroVector; bool bHonk = false; };

/** What a person is doing when nothing is bearing down on them. */
enum class EHabit : uint8 { Walk, Hang, Talk, Fold };

struct FWalker
{
	float S, Lat, HomeS, HomeLat;
	/** Wanted speed along the route; 0 for people standing about. */
	float Speed;
	/** Way they face when standing, in degrees from the road direction. */
	float Stand;
	EHabit Habit;
	float Look = 0.f, Gait = 0.f, Pace = 0.f, Facing = 0.f, Dodge = 0.f, Clock = 0.f;
	bool bScored = false;
};

/** Something that wakes up as the rider comes near. T is the time since it did, or below 0. */
struct FHazard { EPiece Kind = EPiece::Swing; float S = 0.f, Side = 1.f, T = -1.f; int32 FirstObstacle = 0, Obstacles = 0, FirstBody = 0, FirstPart = 0; bool bPlaced = false, bLanded = false; };

/** Something to ride through: a crate of repairs, a can of boost, or a gate where a parcel is handed over. */
enum class EPickup : uint8 { Repair, Boost, Drop };
struct FPickup { float S, Lat; EPickup Kind; int32 FirstPart, Parts; bool bDone = false; };

/** Builds the whole route from code: road, city, props, crowd, lighting and storm. */
UCLASS()
class GAMEE_API AStormWorld : public AActor
{
	GENERATED_BODY()
public:
	AStormWorld();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	/** Which delivery's city is standing. */
	UPROPERTY(EditAnywhere, Category = "Storm Run", meta = (ClampMin = 0, ClampMax = 9)) int32 Delivery = 0;
	const FDelivery& Job() const { return FDelivery::All()[FMath::Clamp(Delivery, 0, FDelivery::All().Num() - 1)]; }

	bool IsBuilt() const { return bBuilt; }
	float Length() const { return Route.Num() ? Route.Last().S : 0.f; }
	float BeaconS() const { return Length() - 9000.f; }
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
	/** People drawn right now, and the most ever wanted at once. */
	int32 CrowdShown = 0, CrowdPeak = 0;
	/** Material for a named slot on one of the Blender models, e.g. Chrome or Leather. Main overrides the "Main" slot's colour. */
	/** Materials for the crowd, which bend at the joints in the vertex shader. */
	UMaterialInterface* PersonMaterial(FName Slot, float ShoulderY, bool bClose);
	static UMaterialInterface* PartMaterial(UObject* Outer, FName Slot, const FLinearColor* Main = nullptr, bool bLit = false);
	/** Material for scenery: a tinted surface texture laid on in world space, so it never stretches. */
	static UMaterialInstanceDynamic* Surface(UObject* Outer, const TCHAR* Texture, FLinearColor C, float Rough, float Tile, float Dust, float Metallic = 0.f);
	/** Tears the city down and builds the one for this delivery, everything back at its start. */
	void Load(int32 InDelivery);
	/** A spot near S with nothing in the road, for the bike on the title screen. */
	float ClearSpot(float S) const;
	const TArray<FRoadStretch>& GetStretches() const { return Stretches; }

	TArray<FObstacle> Obstacles;
	TArray<FWalker> Walkers;
	TArray<FTruck> Trucks;
	TArray<FPickup> Pickups;
	/** Clears it off the road; a gate stays standing, gold if the parcel was handed over and dark if not. */
	void Take(FPickup& X, bool bGot);
	void UpdatePickups(float Dt, float BikeS);
	/** Moves the rival rider. */
	void ShowRival(float S, float Lat, float Speed, float Lean, float Dt);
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

private:
	enum EGroup { Wall0, Wall1, Wall2, Wall3, Window, WindowLit, Shop, ShopLit, Glow, Trim, Metal, Awning0, Awning1, Awning2, Canopy0, Canopy1, Canopy2,
		Cloth0, Cloth1, Cloth2, Crate, Barrel, Pipe, Cable, Guard, Ramp, Person0, Person1, Person2, Person3, Person4, Person5, PersonFar0, PersonFar1, PersonFar2, PersonFar3, PersonFar4, PersonFar5, PersonTiny0, PersonTiny1, PersonTiny2, PersonTiny3, PersonTiny4, PersonTiny5, Dust, Lamp, Ground, Water,
		Balcony, AirCon, Stall, Tank, Sign, Truck0, Truck1, TruckWheel, LampPost, Far0, Far1, Beacon, Lens, DamTower, Trash, Rubble, Papers, Junk, Flag, Jersey, Trestle, Wagon0, Wagon1, Container0, Container1, Container2, Rock, Arch, Ship, Spark, Chip, Puff, GroupCount };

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
	/** Parts of the pickups and gates, the rival, and the rival's wheels. */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PickupParts;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Rival;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> RivalWheels;
	float PickupClock = 0.f, RivalSpin = 0.f;
	/** Built and not yet ridden in, so there is no need to build the same city again. */
	bool bFresh = false;
	bool bWeatherReady = false;

	/** Drawn people share this many sets of body parts. Must divide by 6: three kinds of body, each with two heads. */
	static constexpr int32 CrowdPool = 540;
	/** Colours, then the pose: see POSE in Tools/import_art.py. */
	static constexpr int32 PoseFloats = 36;
	TArray<float> Poses[18];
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
	void BuildGuards();
	void BuildCity();
	void BuildHall(const FRoadStretch& Z);
	void BuildPipe(const FRoadStretch& Z);
	void BuildDam(const FRoadStretch& Z);
	void BuildObstacles();
	void BuildMess();
	void BuildPickups();
	void BuildRival();
	void BuildAir();
	void BuildCrowd();
	void Flush();
	float Shoulder(float S) const;
	UMaterialInstanceDynamic* Tint(FLinearColor C, float Rough, float Emissive);
	/** Queue a mesh at route coordinates. Z is the height of its underside above the road. */
	void Put(EGroup G, float S, float Lat, float Z, FVector Size, float Yaw = 0.f, float Pitch = 0.f, float Roll = 0.f);
	void Building(float S, float Side, float Lat, float Width, float Height, float Base);
	void AddLight(float S, float Lat, float Z, FLinearColor C, float Intensity, float Radius);
	void Block(EGroup G, float S, float Lat, FVector Size, float Radius, bool bBig, float Yaw = 0.f);
	float LaneLat(float S) const { return FMath::Min(HalfWidth(S) - 170.f, 530.f); }
	void AddTrucks(float From, float To, float Gap);
};
