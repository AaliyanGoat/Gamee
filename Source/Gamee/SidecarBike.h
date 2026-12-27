#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "SidecarBike.generated.h"

class UBoxComponent;
class UCameraComponent;
class UStaticMeshComponent;
class AStormWorld;

/** What sets one machine apart from the other. */
struct FBikeSpec
{
	const TCHAR* Name;
	const TCHAR* Note;
	float TopSpeed, Acceleration, Braking, Grip, LowSpeedTurn, HighSpeedTurn;
	/** Degrees of lean in a fast corner. */
	float Lean;
	/** Extra strain on the cargo, and how much less time the target allows. */
	float Shake, TargetScale;
	/** Pitch of the engine sound. */
	float Voice;
	/** Share of the usual slipping in rain and snow. */
	float Weather;
	const TCHAR* Body; const TCHAR* Fork; const TCHAR* Wheel;
	/** The rider lies along the tank in racing leathers; there is a sidecar. */
	bool bLow, bSide;
	/** Four wheels and a roof: it neither leans nor ducks, and nobody does tricks in it. */
	bool bCar = false;
	/** Share of a knock that gets through, of the wind that is felt, and what a delivery pays for the bigger load. */
	float Tough = 1.f, Wind = 1.f, Pay = 1.f;
	/** Half the width and half the length, and the weight. */
	float Half = 62.f, Long = 98.f, Kg = 340.f;
	/** What to call it. */
	const TCHAR* Called() const { return bCar ? TEXT("CAR") : TEXT("BIKE"); }
	/** Where the rider sits, from the middle of the machine at road height. */
	FVector Seat() const { return bCar ? FVector(-22.f, -12.f, 64.f) : FVector(-22.f, bSide ? -30.f : 0.f, 84.f); }
	/** Wheels at rest, from the same place. Front ones first. */
	TArray<FVector> Wheels() const;
	bool Steers(int32 At) const { return At == 0 || (bCar && At == 1); }
	/** Share of a hard landing that gets through the springs, and how readily the back steps out under power. */
	float Land = 1.f, Kick = 0.f;
	static constexpr int32 Count = 5;
	static const FBikeSpec& Get(int32 i);
};

/** Showing off in the air. */
enum class ETrick : uint8 { None, Superman, WhipLeft, WhipRight, Flip };

/** Motorcycle with ray-cast suspension and arcade tyre grip. */
UCLASS()
class GAMEE_API ASidecarBike : public APawn
{
	GENERATED_BODY()
public:
	ASidecarBike();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	/** Place the bike on the road at a distance along the route, standing still. */
	void PlaceAt(const AStormWorld* World, float S, float Lat = 0.f, bool bBack = false);
	void SetControls(float InThrottle, float InBrake, float InSteer, bool bInHandbrake);

	float SpeedKmh() const { return ForwardSpeed * 0.036f; }
	float ForwardCms() const { return ForwardSpeed; }
	int32 Gear() const;
	/** Speed at which gear G (1 to 5) begins, in km/h. */
	float GearStart(int32 G) const;
	/** Swaps the machine: an FBikeSpec by number. */
	void SetBike(int32 i);
	const FBikeSpec& Spec() const { return FBikeSpec::Get(Bike); }
	/** What the tyres can hold sideways, in cm/s2, and how fast that lets the machine turn at this speed. */
	float Holds() const;
	float Bite(float Speed) const;
	bool IsAirborne() const { return AirTime > 0.12f; }
	bool IsTipped() const { return GetActorUpVector().Z < 0.35f; }
	/** Sideways slip of the tyres, for the skid sound. */
	float SlideCms() const { return FMath::Abs(Slide); }
	/** 0 while the tyres hold, 1 when they have let go altogether. */
	float Skid = 0.f;
	/** How uneven the ground is here: 0 smooth floor, 1 broken pavement. */
	float Rough = 0.25f;
	/** Where the back wheel meets the road. */
	FVector TailAt() const { return GetActorTransform().TransformPosition(FVector(Spec().bCar ? -106.f : -68.f, Spec().Seat().Y, -36.f)); }
	bool IsPushing() const { return Throttle > 0.5f; }

	UPROPERTY(EditAnywhere, Category = "Handling") float TopSpeed = 2750.f;
	UPROPERTY(EditAnywhere, Category = "Handling") float Acceleration = 950.f;
	UPROPERTY(EditAnywhere, Category = "Handling") float Braking = 1500.f;
	UPROPERTY(EditAnywhere, Category = "Handling") float Grip = 8.f;
	UPROPERTY(EditAnywhere, Category = "Handling") float DriftGrip = 2.2f;
	UPROPERTY(EditAnywhere, Category = "Handling") float LowSpeedTurn = 1.9f;
	UPROPERTY(EditAnywhere, Category = "Handling") float HighSpeedTurn = 0.72f;

	/** Extra shove from the boost, 0 or 1; how well the road holds, 1 being dry; and a push from the wind in cm/s2. */
	float Boost = 0.f, GripScale = 1.f;
	/** Still air behind something big, and standing water under the wheels, both 0 to 1. */
	float Draft = 0.f, Puddle = 0.f;
	FVector WindPush = FVector::ZeroVector;

	/** Recolours the bottles in the sidecar to suit the delivery. */
	void SetCargo(const FLinearColor& Color, float Metallic);
	float NightNow = -1.f;
	/** Turns the headlight up for the dark, 0 to 1. */
	void SetNight(float Dark);
	/** Fits an engine: factors on what this machine comes with. */
	void Tune(float Speed, float Pull);
	/** Colours the machine and the rider's helmet. On the sport bike the leathers match the helmet. */
	void SetLook(const FLinearColor& Paint, float PaintMetal, const FLinearColor& Helmet, float HelmetMetal);

	/** Seconds of air (sent on landing), and landing speed in cm/s. */
	TFunction<void(float, float)> OnLanded;
	/** Change of speed caused by hitting something, in cm/s, and where. */
	TFunction<void(float, const FVector&)> OnImpact;
	/** Sliding along a wall. */
	TFunction<void(const FVector&)> OnScrape;

	/** State of the machine: 100 as new, 0 a wreck. A battered bike is slower, pulls to one side and coughs. */
	float Condition = 100.f;
	void Hurt(float Amount);
	void Repair(float Amount);
	/** The end of the machine for now: throws it over and cuts the engine. */
	void Wreck();
	/** Flat on the tank: faster, steadier in the wind and low enough for a beam, but slow to turn. */
	bool bTuck = false;
	float Tucked = 0.f;
	/** What the rider is doing in the air, and how far into it, 0 to 1. A flip runs from 0 to 1 once and is done. */
	ETrick Trick = ETrick::None;
	float TrickPose = 0.f;
	/** Shoves the bike along, in cm/s. */
	void Shove(float Speed);
	/** Knocks the rider silly for a moment, keeping this share of the speed. */
	void Knock(float Seconds, float Keep);
	/** The way the road runs here: after a crash the bike comes round to it instead of shooting across into the other wall. */
	FVector RoadDir = FVector::ZeroVector;
	/** Which bike this is: an index into FBikeSpec. */
	int32 GetKind() const { return Bike; }
	bool IsStunned() const { return Stun > 0.f; }
	/** 0 when sound, 1 when it can hardly go on. */
	float Ruin() const { return FMath::Clamp(1.f - Condition / 80.f, 0.f, 1.f); }
	FVector EngineAt() const { return GetActorTransform().TransformPosition(Spec().bCar ? FVector(105.f, 0.f, 50.f) : FVector(6.f, Spec().bSide ? -30.f : 0.f, 12.f)); }
	/** Tilts the camera up to show the beacon. */
	bool bLookUp = false;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Chassis;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<USceneComponent> Wheels[4];
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY() TObjectPtr<USceneComponent> Forks;
	UPROPERTY() TObjectPtr<USceneComponent> Rider;
	/** Everything you see hangs from here, at road height, so the bike can lean without disturbing the physics. */
	UPROPERTY() TObjectPtr<USceneComponent> Frame;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Visuals;
	int32 Bike = 0;
	/** Seconds the rider has no control after a hard knock; which way things got bent; how hard the view shakes. */
	float Settle = 0.f, Stun = 0.f, Bent = 1.f, Jolt = 0.f, CrashWait = 0.f;
	float LeanNow = 0.f, BoostSmooth = 0.f, Dive = 0.f;
	/** Which way the weight is thrown, in g: forwards is negative. Nose up or down in degrees and body sunk on its springs, each with its own speed. */
	float Press = 1.f; // how hard the tyres are pressed on the road, 1 being the machine at rest
	float Weight = 0.f, Nose = 0.f, NoseSpeed = 0.f, Sunk = 0.f, SunkSpeed = 0.f;
	int32 LastGear = 1;
	float ShiftWait = 0.f;
	/** The rider, once thrown off. */
	bool bThrown = false;
	FVector ThrowVel = FVector::ZeroVector, ThrowSpin = FVector::ZeroVector;
	void ThrowRider(const FVector& Vel);
	void UpdateThrown(float Dt);
	void SeatRider();
	/** Height of the bumps in the road, in cm. */
	float Bump(const FVector& At) const;
	UPROPERTY() TObjectPtr<class UPointLightComponent> TailLight;
	UPROPERTY() TObjectPtr<class USpotLightComponent> HeadLight;

	float Throttle = 0, Brake = 0, Steer = 0, SteerSmooth = 0;
	bool bHandbrake = false;
	float Tilt = 0, ForwardSpeed = 0, AirTime = 0, FallSpeed = 0, WheelSpin = 0, Clock = 0, Slide = 0;
	FVector CamPos = FVector::ZeroVector, CamDir = FVector::ForwardVector;
	bool bCamReady = false;

	UFUNCTION() void HandleHit(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);
	UStaticMeshComponent* Part(USceneComponent* Parent, const TCHAR* Model, FVector Loc);
	void BuildVisuals();
	/** Gives the solid part the size and weight of this machine. */
	void Shape();
	void Drive(float Dt);
	void Animate(float Dt);
	void MoveCamera(float Dt);
};
