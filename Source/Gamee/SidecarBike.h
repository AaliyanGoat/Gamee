#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "SidecarBike.generated.h"

class UBoxComponent;
class UCameraComponent;
class UStaticMeshComponent;
class AStormWorld;

/** Sidecar motorcycle with ray-cast suspension and arcade tyre grip. */
UCLASS()
class GAMEE_API ASidecarBike : public APawn
{
	GENERATED_BODY()
public:
	ASidecarBike();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	/** Place the bike on the road at a distance along the route, standing still. */
	void PlaceAt(const AStormWorld* World, float S, float Lat = 0.f);
	void SetControls(float InThrottle, float InBrake, float InSteer, bool bInHandbrake);

	float SpeedKmh() const { return ForwardSpeed * 0.036f; }
	float ForwardCms() const { return ForwardSpeed; }
	int32 Gear() const;
	bool IsAirborne() const { return AirTime > 0.12f; }
	bool IsTipped() const { return GetActorUpVector().Z < 0.35f; }
	/** Sideways slip of the tyres, for the skid sound. */
	float SlideCms() const { return FMath::Abs(Slide); }
	bool IsPushing() const { return Throttle > 0.5f; }

	UPROPERTY(EditAnywhere, Category = "Handling") float TopSpeed = 2750.f;
	UPROPERTY(EditAnywhere, Category = "Handling") float Acceleration = 950.f;
	UPROPERTY(EditAnywhere, Category = "Handling") float Braking = 1500.f;
	UPROPERTY(EditAnywhere, Category = "Handling") float Grip = 8.f;
	UPROPERTY(EditAnywhere, Category = "Handling") float DriftGrip = 2.2f;
	UPROPERTY(EditAnywhere, Category = "Handling") float LowSpeedTurn = 1.9f;
	UPROPERTY(EditAnywhere, Category = "Handling") float HighSpeedTurn = 0.72f;

	/** Seconds of air (sent on landing), and landing speed in cm/s. */
	TFunction<void(float, float)> OnLanded;
	/** Change of speed caused by hitting something, in cm/s. */
	TFunction<void(float)> OnImpact;
	/** Tilts the camera up to show the beacon. */
	bool bLookUp = false;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Chassis;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<USceneComponent> Wheels[3];
	UPROPERTY() TObjectPtr<USceneComponent> Forks;
	UPROPERTY() TObjectPtr<USceneComponent> Rider;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Coat;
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
	void Drive(float Dt);
	void Animate(float Dt);
	void MoveCamera(float Dt);
};
