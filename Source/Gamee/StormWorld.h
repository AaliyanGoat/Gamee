#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StormWorld.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;

enum class EZone : uint8 { Market, Hall, Pipe, Steps, Dam };

struct FRoutePoint { FVector P, T, R; float S; };

/** Something solid on the road. Used for near-miss scoring and by the test autopilot. */
struct FObstacle { float S, Lat, Radius; bool bBig; bool bScored = false; /** Speed along the route. */ float V = 0.f; };

/** A cargo truck driving its lane. Dir is +1 along the route, -1 against it. */
struct FTruck { float S, Dir, Cruise, From, To; int32 Skin, FirstObstacle; float Speed = 0.f, Lat = 0.f, Spin = 0.f, HornWait = 0.f; FVector Pos = FVector::ZeroVector; bool bHonk = false; };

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

/** Builds the whole route from code: road, city, props, crowd, lighting and storm. */
UCLASS()
class GAMEE_API AStormWorld : public AActor
{
	GENERATED_BODY()
public:
	AStormWorld();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, Category = "Storm Run") int32 Seed = 7;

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
	/** 0 = clear evening, 1 = inside the storm. */
	void SetStorm(float Alpha, float Time);
	float VisibilityMetres() const { return 40.f / FMath::Max(FogNow, 0.02f); }
	void LightBeacon();
	void UpdateBeacon(float Dt);
	/** People drawn right now, and the most ever wanted at once. */
	int32 CrowdShown = 0, CrowdPeak = 0;
	/** Material for a named slot on one of the Blender models, e.g. Chrome or Leather. Main overrides the "Main" slot's colour. */
	static UMaterialInterface* PartMaterial(UObject* Outer, FName Slot, const FLinearColor* Main = nullptr, bool bLit = false);
	/** Material for scenery: a tinted surface texture laid on in world space, so it never stretches. */
	static UMaterialInstanceDynamic* Surface(UObject* Outer, const TCHAR* Texture, FLinearColor C, float Rough, float Tile, float Dust, float Metallic = 0.f);
	void ResetRun();

	TArray<FObstacle> Obstacles;
	TArray<FWalker> Walkers;
	TArray<FTruck> Trucks;
	float BoomS = 0.f;

private:
	enum EGroup { Wall0, Wall1, Wall2, Wall3, Window, WindowLit, Shop, ShopLit, Glow, Trim, Metal, Awning0, Awning1, Awning2, Canopy0, Canopy1, Canopy2,
		Cloth0, Cloth1, Cloth2, Crate, Barrel, Pipe, Cable, Guard, Ramp, Jacket, Robe, Porter, ArmUpper, ArmLower, LegUpper, LegLower, Foot,
		Head0, Head1, Head2, Head3, Head4, Head5, HeadFar0, HeadFar1, HeadFar2, HeadFar3, HeadFar4, HeadFar5, HandL, HandR, HandLFar, HandRFar, Dust, Lamp, Ground, Water,
		Balcony, AirCon, Stall, Tank, Sign, Truck0, Truck1, TruckWheel, LampPost, Far0, Far1, Beacon, Lens, DamTower, GroupCount };

	UPROPERTY() TObjectPtr<class UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<class USkyAtmosphereComponent> Atmosphere;
	UPROPERTY() TObjectPtr<class USkyLightComponent> Sky;
	UPROPERTY() TObjectPtr<class UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<class UPostProcessComponent> Post;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Groups;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> BeaconLight;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> BeamPivot;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamMat;

	/** Drawn people share this many sets of body parts. Must divide by 6: three kinds of body, each with two heads. */
	static constexpr int32 CrowdPool = 540;
	TArray<int32> SlotOwner;
	TArray<FVector2f> Stalls;
	TArray<float> LampDelay;
	float LitTime = -1.f;

	UPROPERTY(Transient) TArray<TObjectPtr<class UBoxComponent>> TruckBoxes;

	TArray<FRoutePoint> Route;
	float ZoneEnd[5] = {};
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
	void BuildHall();
	void BuildPipe();
	void BuildDam();
	void BuildObstacles();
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
