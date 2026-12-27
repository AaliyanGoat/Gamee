#include "SidecarBike.h"
#include "StormWorld.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace
{
	/** Road height below the middle of the chassis. */
	constexpr float Ground = 42.f;
	constexpr float RayUp = 20.f, RayLen = 78.f, WheelR = 32.f;
	// Four symmetric contact points keep the three-wheeler stable; the visible wheels ride on top.
	const FVector Corners[4] = { {78, -52, 0}, {78, 52, 0}, {-72, -52, 0}, {-72, 52, 0} };
	/** Damping of K per second as a push that comes out the same at any frame rate, and the matching way to ease a number. */
	float Even(float K, float Dt) { return (1.f - FMath::Exp(-K * Dt)) / FMath::Max(Dt, 0.0001f); }
	float Ease(float Now, float Want, float Dt, float K) { return Want + (Now - Want) * FMath::Exp(-K * Dt); }
	const FVector CarCorners[4] = { {106, -60, 0}, {106, 60, 0}, {-106, -60, 0}, {-106, 60, 0} };
}

const FBikeSpec& FBikeSpec::Get(int32 i)
{
	static const TArray<FBikeSpec> All = [] { TArray<FBikeSpec> A = {
		{ TEXT("SIDECAR"), TEXT("Steady and kind to the cargo"), 2750.f, 950.f, 1500.f, 8.f, 1.9f, 0.72f, 0.f, 1.f, 1.f, 1.f, 1.f, TEXT("SM_BikeBody"), TEXT("SM_BikeFork"), TEXT("SM_Wheel"), false, true },
		{ TEXT("SPORT BIKE"), TEXT("Faster, sharper, less time allowed"), 3700.f, 1450.f, 2100.f, 11.f, 2.3f, 1.05f, 30.f, 1.15f, 0.82f, 1.f, 1.f, TEXT("SM_SportBody"), TEXT("SM_SportFork"), TEXT("SM_SportWheel"), true, false },
		{ TEXT("SCRAMBLER"), TEXT("Holds on in rain and snow, easy on the cargo"), 3150.f, 1250.f, 1800.f, 10.f, 2.35f, 0.95f, 25.f, 0.85f, 0.90f, 1.12f, 0.35f, TEXT("SM_ScramBody"), TEXT("SM_ScramFork"), TEXT("SM_ScramWheel"), false, false },
		{ TEXT("STREAMLINER"), TEXT("The fastest thing in the city, slow to turn"), 4050.f, 1350.f, 1950.f, 10.f, 1.95f, 0.86f, 27.f, 1.2f, 0.75f, 1.10f, 1.1f, TEXT("SM_StreamBody"), TEXT("SM_SportFork"), TEXT("SM_StreamWheel"), true, false },
		{ TEXT("DELIVERY CAR"), TEXT("Strong and steady, 30% more pay, no tricks"), 2950.f, 950.f, 1600.f, 9.f, 1.75f, 0.68f, -2.6f, 0.6f, 1.f, 1.f, 0.55f, TEXT("SM_CarBody"), nullptr, TEXT("SM_CarWheel"), false, false,
			true, 0.6f, 0.4f, 1.3f, 75.f, 150.f, 900.f } };
		const float Land[Count] = { 1.f, 1.15f, 0.6f, 1.2f, 0.8f }, Kick[Count] = { 0.10f, 0.22f, 0.26f, 0.16f, 0.05f };
		for (int32 k = 0; k < Count; ++k) { A[k].Land = Land[k]; A[k].Kick = Kick[k]; }
		return A; }();
	return All[FMath::Clamp(i, 0, Count - 1)];
}

TArray<FVector> FBikeSpec::Wheels() const
{
	if (bCar) return { {106, 60, 32}, {106, -60, 32}, {-106, 60, 32}, {-106, -60, 32} };
	const float Y = Seat().Y;
	TArray<FVector> W = { {80, Y, 32}, {-68, Y, 32} };
	if (bSide) W.Add({ -8, 72, 32 });
	return W;
}

ASidecarBike::ASidecarBike()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	Chassis = CreateDefaultSubobject<UBoxComponent>(TEXT("Chassis"));
	RootComponent = Chassis;
	Chassis->SetBoxExtent(FVector(98, 62, 25));
	Chassis->SetCollisionProfileName(TEXT("PhysicsActor"));
	Chassis->SetSimulatePhysics(true);
	Chassis->SetNotifyRigidBodyCollision(true);
	Chassis->SetLinearDamping(0.02f);
	Chassis->SetAngularDamping(1.2f);
	Chassis->BodyInstance.bUseCCD = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->SetFieldOfView(86.f);
	Camera->bConstrainAspectRatio = false;
}

UStaticMeshComponent* ASidecarBike::Part(USceneComponent* Parent, const TCHAR* Model, FVector Loc)
{
	UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this);
	M->SetupAttachment(Parent);
	M->SetRelativeLocation(Loc);
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/StormRun/Meshes/%s.%s"), Model, Model)))
	{
		M->SetStaticMesh(Mesh);
		const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		for (int32 i = 0; i < Slots.Num(); ++i) M->SetMaterial(i, AStormWorld::PartMaterial(this, Slots[i].MaterialSlotName));
	}
	M->RegisterComponent();
	Visuals.Add(M);
	return M;
}

void ASidecarBike::BuildVisuals()
{
	auto Pivot = [&](USceneComponent* Parent, FVector L)
	{
		USceneComponent* P = NewObject<USceneComponent>(this);
		P->SetupAttachment(Parent);
		P->SetRelativeLocation(L);
		P->RegisterComponent();
		Visuals.Add(P);
		return P;
	};
	const FBikeSpec& Me = Spec();
	const bool bSport = Me.bLow;
	const float Y = Me.bSide ? -30.f : 0.f; // with a sidecar the bike sits left of centre
	const FVector Up(0, 0, Ground), Low = Me.bCar ? FVector::ZeroVector : Up; // the car is modelled standing on the ground

	Frame = Pivot(Chassis, -Up);
	Forks = Pivot(Frame, FVector(72, Y, 0) + Up);
	const TArray<FVector> WheelLoc = Me.Wheels();
	for (int32 i = 0; i < 4; ++i)
	{
		Wheels[i] = nullptr;
		if (!WheelLoc.IsValidIndex(i)) continue;
		Wheels[i] = Pivot(Frame, WheelLoc[i]);
		Part(Wheels[i], Me.Wheel, FVector::ZeroVector);
	}
	Body = Part(Frame, Me.Body, Low);
	if (Me.Fork) Part(Forks, Me.Fork, FVector::ZeroVector);
	// The driver goes with the car as it rolls and dips.
	Rider = Pivot(Me.bCar ? static_cast<USceneComponent*>(Body.Get()) : Frame.Get(), Me.Seat());
	Part(Rider, bSport ? TEXT("SM_SportRider") : TEXT("SM_Rider"), FVector::ZeroVector);
	UStaticMeshComponent* Suit = Part(Rider, bSport ? TEXT("SM_SportRiderBody") : TEXT("SM_RiderBody"), FVector::ZeroVector);
	if (bSport)  // black riding gear on the fast bike
		for (int32 i = 0; i < Suit->GetNumMaterials(); ++i)
			if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(Suit->GetMaterial(i))) M->SetVectorParameterValue(TEXT("Color"), i == 0 ? FLinearColor(.035f, .034f, .038f) : i == 1 ? FLinearColor(.045f, .05f, .062f) : FLinearColor(.5f, .5f, .5f));
	if (!bSport)
	{
		Part(Rider, TEXT("SM_RiderHead"), FVector::ZeroVector);
	}

	HeadLight = NewObject<USpotLightComponent>(this);
	HeadLight->SetupAttachment(Forks);
	Visuals.Add(HeadLight);
	HeadLight->SetRelativeLocationAndRotation(Me.bCar ? FVector(84, 0, 44) : FVector(22, 0, 48), FRotator(-6, 0, 0));
	HeadLight->bUseInverseSquaredFalloff = false;
	HeadLight->LightFalloffExponent = 2.f;
	HeadLight->SetIntensity(5.f);
	HeadLight->SetLightColor(FLinearColor(1, .82f, .6f));
	HeadLight->SetAttenuationRadius(3500.f);
	HeadLight->SetOuterConeAngle(Me.bCar ? 38.f : 30.f);
	HeadLight->SetCastShadows(false);
	HeadLight->RegisterComponent();

	TailLight = NewObject<UPointLightComponent>(this);
	TailLight->SetupAttachment(Frame);
	Visuals.Add(TailLight);
	TailLight->SetRelativeLocation(FVector(Me.bCar ? -182.f : -112.f, Y, bSport ? 50.f : 30.f) + Up);
	TailLight->bUseInverseSquaredFalloff = false;
	TailLight->SetIntensity(1.f);
	TailLight->SetLightColor(FLinearColor(1, .05f, .02f));
	TailLight->SetAttenuationRadius(135.f); // short of the rider, whom it would shine through
	TailLight->SetCastShadows(false);
	TailLight->RegisterComponent();
}

void ASidecarBike::SetCargo(const FLinearColor& Color, float Metallic)
{
	if (UMaterialInstanceDynamic* M = Body ? Cast<UMaterialInstanceDynamic>(Body->GetMaterial(Body->GetMaterialIndex(TEXT("LampGlass")))) : nullptr)
	{
		M->SetVectorParameterValue(TEXT("Color"), Color);
		M->SetScalarParameterValue(TEXT("Metallic"), Metallic);
	}
}

void ASidecarBike::SetNight(float Dark)
{
	if (!HeadLight || FMath::Abs(Dark - NightNow) < 0.03f) return;
	NightNow = Dark;
	HeadLight->SetIntensity(5.f * (1.f + 1.6f * Dark));
	HeadLight->SetAttenuationRadius(FMath::Lerp(3500.f, 5600.f, Dark));
}

void ASidecarBike::Tune(float Speed, float Pull)
{
	TopSpeed = Spec().TopSpeed * Speed;
	Acceleration = Spec().Acceleration * Pull;
}

void ASidecarBike::SetLook(const FLinearColor& Paint, float PaintMetal, const FLinearColor& Helmet, float HelmetMetal)
{
	for (USceneComponent* V : Visuals)
	{
		UStaticMeshComponent* C = Cast<UStaticMeshComponent>(V);
		if (!C) continue;
		const bool bWorn = C->GetAttachParent() == Rider;
		const TArray<FName> Slots = C->GetMaterialSlotNames();
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			const bool bHelmet = Slots[i] == TEXT("Helmet") || (bWorn && Slots[i] == TEXT("Paint"));
			if (!bHelmet && Slots[i] != TEXT("Paint")) continue;
			if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(i)))
			{
				M->SetVectorParameterValue(TEXT("Color"), bHelmet ? Helmet : Paint);
				M->SetScalarParameterValue(TEXT("Metallic"), bHelmet ? HelmetMetal : PaintMetal);
			}
		}
	}
}

void ASidecarBike::SetBike(int32 i)
{
	i = FMath::Clamp(i, 0, FBikeSpec::Count - 1);
	if (i == Bike) return;
	Bike = i;
	bThrown = false;
	const FBikeSpec& B = Spec();
	TopSpeed = B.TopSpeed; Acceleration = B.Acceleration; Braking = B.Braking; Grip = B.Grip; LowSpeedTurn = B.LowSpeedTurn; HighSpeedTurn = B.HighSpeedTurn;
	for (int32 k = Visuals.Num() - 1; k >= 0; --k) if (Visuals[k]) Visuals[k]->DestroyComponent();
	Visuals.Reset();
	LeanNow = 0.f;
	NightNow = -1.f;
	Shape();
	BuildVisuals();
}

void ASidecarBike::Shape()
{
	const FBikeSpec& Me = Spec();
	// The long car is a little higher off the ground, or its nose would catch at the foot of a ramp.
	Chassis->SetBoxExtent(FVector(Me.Long, Me.bCar ? Me.Half - 3.f : Me.Half, Me.bCar ? 20.f : 25.f));
	Chassis->SetMassOverrideInKg(NAME_None, Me.Kg, true);
	Chassis->SetCenterOfMass(FVector(0, 0, -22));
}

void ASidecarBike::BeginPlay()
{
	Super::BeginPlay();
	UPhysicalMaterial* Slick = NewObject<UPhysicalMaterial>(this);
	Slick->Friction = 0.08f;
	Slick->bOverrideFrictionCombineMode = true;
	Slick->FrictionCombineMode = EFrictionCombineMode::Min;
	Slick->Restitution = 0.05f;
	Chassis->SetPhysMaterialOverride(Slick);
	Shape();
	Chassis->OnComponentHit.AddDynamic(this, &ASidecarBike::HandleHit);
	BuildVisuals();
}

void ASidecarBike::PlaceAt(const AStormWorld* World, float S, float Lat, bool bBack)
{
	FVector P, T, R;
	World->Sample(S, P, T, R);
	SetActorLocationAndRotation(P + R * Lat + FVector(0, 0, 50.f), (bBack ? -T : T).Rotation(), false, nullptr, ETeleportType::ResetPhysics);
	Chassis->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Chassis->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	ForwardSpeed = AirTime = FallSpeed = SteerSmooth = 0.f;
	Stun = Settle = Jolt = CrashWait = Tucked = TrickPose = 0.f;
	Trick = ETrick::None;
	Skid = Weight = Nose = NoseSpeed = Sunk = SunkSpeed = ShiftWait = 0.f;
	LastGear = 1;
	SeatRider();
	bCamReady = false;
}

void ASidecarBike::SetControls(float InThrottle, float InBrake, float InSteer, bool bInHandbrake)
{
	Throttle = FMath::Clamp(InThrottle, 0.f, 1.f);
	Brake = FMath::Clamp(InBrake, 0.f, 1.f);
	Steer = FMath::Clamp(InSteer, -1.f, 1.f);
	bHandbrake = bInHandbrake;
}

float ASidecarBike::GearStart(int32 G) const
{
	static const float Part[] = { 0.f, 0.22f, 0.455f, 0.75f, 1.13f };
	return Part[FMath::Clamp(G - 1, 0, 4)] * TopSpeed * 0.036f;
}

int32 ASidecarBike::Gear() const
{
	const float K = FMath::Abs(SpeedKmh());
	return K < GearStart(2) ? 1 : K < GearStart(3) ? 2 : K < GearStart(4) ? 3 : 4;
}

void ASidecarBike::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	Drive(FMath::Min(Dt, 0.05f));
	Animate(Dt);
	MoveCamera(Dt);
}

float ASidecarBike::Bump(const FVector& At) const
{
	// Worn dips a few metres long with cobbles on top. The dips are felt at any speed, the cobbles blur when fast.
	const float X = At.X, Y = At.Y, Slow = 1.f - 0.6f * FMath::Clamp(FMath::Abs(ForwardSpeed) / 2200.f, 0.f, 1.f);
	return Rough * (1.7f * FMath::Sin(X * 0.0113f + 1.7f * FMath::Sin(Y * 0.0071f)) * FMath::Sin(Y * 0.0127f + 1.3f * FMath::Sin(X * 0.0059f)) + 0.55f * Slow * FMath::Sin(X * 0.093f) * FMath::Sin(Y * 0.107f));
}

float ASidecarBike::Holds() const { return 1650.f * FMath::Clamp(Grip / 8.5f, 1.02f, 1.3f) * FMath::Lerp(0.6f, 1.f, GripScale); }
float ASidecarBike::Bite(float Speed) const { return 1.08f * Holds() / FMath::Max(FMath::Abs(Speed), 500.f); }

void ASidecarBike::Drive(float Dt)
{
	STORM_COST("Drive");
	if (!Chassis->IsSimulatingPhysics()) return;
	const FTransform X = Chassis->GetComponentTransform();
	const FVector Up = X.GetUnitAxis(EAxis::Z), Vel = Chassis->GetPhysicsLinearVelocity();
	const FBikeSpec& Me = Spec();
	// Each corner carries a quarter of the weight and settles 11 cm. Stiffness and damping are per kilogram.
	const float MassKg = Me.Kg, Stiff = 980.f / 11.f, Damp = 2.f * FMath::Sqrt(Stiff) * 0.55f;
	float Held = 0.f;

	FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeWheel), false, this);
	FVector Normal = FVector::ZeroVector;
	int32 Grounded = 0;
	for (const FVector& C : Spec().bCar ? CarCorners : Corners)
	{
		const FVector A = X.TransformPosition(C + FVector(0, 0, RayUp));
		FHitResult H;
		if (!GetWorld()->LineTraceSingleByChannel(H, A, A - Up * RayLen, ECC_WorldDynamic, Q) || H.ImpactNormal.Z < 0.4f) continue;
		++Grounded;
		Normal += H.ImpactNormal;
		const float PointVel = FVector::DotProduct(Chassis->GetPhysicsLinearVelocityAtPoint(A), H.ImpactNormal), Deep = RayLen - H.Distance + Bump(H.ImpactPoint);
		// Gives easily going down, stiffens near the end of its travel, and comes back up slowly instead of bouncing.
		const float Stop = FMath::Max(Deep - 24.f, 0.f);
		// Worked out for the end of this step instead of its start, so the springs feel the same at 30 frames a second as at 120.
		const float After = (PointVel + Dt * (Stiff * (Deep + Stop * Stop * 0.05f) - 980.f)) / (1.f + Dt * Damp * (PointVel < 0.f ? 0.85f : 1.35f) + Dt * Dt * Stiff * (1.f + Stop * 0.1f));
		const float Lift = FMath::Clamp((After - PointVel) / Dt + 980.f, 0.f, Stiff * 60.f);
		Held += Lift / (4.f * 980.f);
		Chassis->AddForceAtLocation(H.ImpactNormal * Lift * MassKg * 0.25f, A);
	}

	const FVector AngVel = Chassis->GetPhysicsAngularVelocityInRadians();
	CrashWait = FMath::Max(0.f, CrashWait - Dt);
	Stun = FMath::Max(0.f, Stun - Dt);
	Settle = FMath::Max(0.f, Settle - Dt);
	Jolt = Ease(Jolt, 0.f, Dt, 4.f);
	Press = Ease(Press, FMath::Clamp(Held, 0.35f, 1.2f), Dt, 14.f);
	// Bent forks drag to one side and shimmy; a sick engine drops out for a moment now and then.
	const float Bad = Ruin(), Hold = Stun > 0.f ? 0.12f : 1.f;
	const float Fault = Bad * (Bent * 0.16f + 0.07f * FMath::Sin(Clock * 9.f)) * FMath::Clamp(ForwardSpeed / 1200.f, 0.f, 1.f);
	float Gas = Stun > 0.f || (Bad > 0.6f && FMath::Fmod(Clock, 2.3f) < 0.28f) ? 0.f : 1.f;
	if (Settle > 0.f && !RoadDir.IsNearlyZero()) Gas *= FMath::Clamp((float)FVector::DotProduct(X.GetUnitAxis(EAxis::X), RoadDir) * 1.6f - 0.6f, 0.f, 1.f);
	// The bars go over a little slower at speed, and come back, or across to the other side, quicker than they went.
	const float Bars = FMath::Clamp(Steer * Hold + Fault, -1.f, 1.f);
	SteerSmooth = Ease(SteerSmooth, Bars, Dt, Bars * SteerSmooth < 0.f || FMath::Abs(Bars) < FMath::Abs(SteerSmooth) ? 10.f : FMath::Lerp(8.5f, 6.5f, FMath::Clamp(ForwardSpeed / 2600.f, 0.f, 1.f)));
	ForwardSpeed = FVector::DotProduct(Vel, X.GetUnitAxis(EAxis::X));

	if (Grounded >= 2)
	{
		if (AirTime > 0.12f)
		{
			// Down on the springs, and a hard landing scrubs off a little speed.
			const float Fall = FMath::Max(0.f, -FallSpeed) * Me.Land;
			SunkSpeed -= Fall * 0.16f;
			NoseSpeed -= Fall * 0.03f;
			if (Fall > 500.f) { Jolt = FMath::Max(Jolt, FMath::Min((Fall - 500.f) / 1100.f, 0.55f)); Chassis->AddImpulse(-Vel.GetSafeNormal2D() * FMath::Min((Fall - 500.f) * 0.14f, 160.f), NAME_None, true); }
			if (OnLanded) OnLanded(AirTime, Fall);
		}
		AirTime = 0.f;
		Normal.Normalize();
		const FVector Fwd = FVector::VectorPlaneProject(X.GetUnitAxis(EAxis::X), Normal).GetSafeNormal();
		const FVector Side = FVector::CrossProduct(Normal, Fwd);
		ForwardSpeed = FVector::DotProduct(Vel, Fwd);
		const float SideSpeed = FVector::DotProduct(Vel, Side), Frac = FMath::Clamp(FMath::Abs(ForwardSpeed) / TopSpeed, 0.f, 1.f);

		Slide = SideSpeed;
		const float Top = TopSpeed * (1.f + 0.28f * Boost) * (1.f + 0.07f * Tucked) * (1.f + 0.08f * Draft) * (1.f - 0.26f * Bad);
		float Push = Gas * FMath::Max(Throttle, Boost) * Acceleration * (1.f - 0.22f * Bad) * (1.f + 1.1f * Boost) * (1.f - FMath::Pow(FMath::Clamp(FMath::Abs(ForwardSpeed) / Top, 0.f, 1.f), 2.5f));
		// Low gears pull harder, and there is a breath between one and the next.
		const int32 Now = Gear();
		if (Now > LastGear && Throttle > 0.5f && Boost <= 0.f) ShiftWait = 0.13f;
		LastGear = Now;
		ShiftWait = FMath::Max(0.f, ShiftWait - Dt);
		Push *= (1.16f - 0.05f * Now) * (ShiftWait > 0.f ? 0.3f : 1.f);
		if (Brake > 0.f) Push -= Brake * (ForwardSpeed > 40.f ? Braking : ForwardSpeed > -600.f ? 550.f : 0.f);
		// Straight on, the locked wheel is a brake. Thrown sideways it slides round and keeps most of its speed.
		if (bHandbrake) Push -= FMath::Clamp(ForwardSpeed * 4.f, -700.f, 700.f) * (1.f - 0.5f * FMath::Clamp(FMath::Abs(SideSpeed) / 500.f, 0.f, 1.f));
		// Nothing pushes against the wind behind a lorry, and water drags at the wheels.
		Push += 130.f * Draft - Puddle * 0.09f * ForwardSpeed;
		Push -= ForwardSpeed * (Throttle > 0.f ? 0.02f : 0.25f);
		// Hold still on slopes when nobody is on the throttle.
		if (Throttle + Brake == 0.f && FMath::Abs(ForwardSpeed) < 60.f) Push -= ForwardSpeed * 6.f;

		// A tyre has only so much to give, shared between pulling, stopping and holding sideways. Ask for more and it lets
		// go: it still holds, but less, until the slide has nearly stopped.
		const float Most = Holds() * Press, Spent = FMath::Clamp(Push * 0.55f, -0.8f * Most, 0.8f * Most);
		const float Room = FMath::Sqrt(Most * Most - Spent * Spent), Asked = -SideSpeed * Even((bHandbrake ? DriftGrip : Grip * (1.f - Me.Kick * FMath::Max(Boost, Now <= 2 ? Throttle * 0.6f : 0.f))) * GripScale, Dt), Over = FMath::Abs(Asked) / Room;
		Skid = Ease(Skid, FMath::Clamp(FMath::Max((Over - 1.f) / 0.9f, (FMath::Abs(SideSpeed) - 260.f) / 700.f), 0.f, 1.f), Dt, Over > 1.f ? 14.f : 5.f);
		const float Lateral = FMath::Clamp(Asked, -Room, Room) * (1.f - 0.16f * FMath::Clamp(Over - 1.f, 0.f, 1.f));
		// Weight goes to the front wheel under braking, which bites and turns in, and off it when pulling hard.
		Weight = Ease(Weight, FMath::Clamp(Push / 980.f, -1.6f, 1.6f), Dt, 8.f);
		Chassis->AddForce((Fwd * Push + Side * Lateral + WindPush * (1.f - 0.5f * Tucked)) * MassKg);

		// The front tyre can only pull the nose round as hard as it holds. Past that it runs a little wide instead of spinning the
		// machine: braking presses it down and tightens the line, pulling hard lightens it.
		const float Pull = (bHandbrake ? 1.7f : 1.f) * Bite(ForwardSpeed) * Press * (1.f - 0.14f * Weight)
			// It darts in while the tyres are fresh and settles as they load up.
			* FMath::Lerp(1.42f, 0.95f, FMath::Clamp(FMath::Abs(SideSpeed) / 220.f, 0.f, 1.f));
		const float Wish = SteerSmooth * FMath::Clamp(ForwardSpeed / 500.f, -1.f, 1.f) * FMath::Lerp(LowSpeedTurn, HighSpeedTurn, FMath::Sqrt(Frac)) * (bHandbrake ? 1.45f : 1.f) * (1.f - 0.35f * Tucked) * (1.f - 0.12f * Weight)
			// A long slide hangs at about forty-five degrees instead of going right round. At walking pace it still turns on the spot.
			* (bHandbrake && SteerSmooth * SideSpeed < 0.f ? 1.f - FMath::SmoothStep(0.5f, 0.95f, FMath::Abs(FMath::Atan2(SideSpeed, FMath::Max(ForwardSpeed, 1.f)))) * FMath::Clamp((Vel.Size2D() - 600.f) / 500.f, 0.f, 1.f) : 1.f);
		const float Turn = FMath::Clamp(Wish, -Pull, Pull)
			// The front wheel trails, so a sliding machine swings back into line by itself unless the back is held loose.
			+ (bHandbrake || ForwardSpeed < 500.f ? 0.f : FMath::Clamp(FMath::Atan2(SideSpeed, ForwardSpeed), -0.6f, 0.6f) * 1.3f);
		const FVector Tumble = AngVel - Normal * FVector::DotProduct(AngVel, Normal);
		Chassis->AddTorqueInRadians((FVector::CrossProduct(Up, Normal) * 26.f - Tumble * Even(5.f, Dt)) * (Stun > 0.f ? 0.45f : 1.f), NAME_None, true);
		Chassis->AddTorqueInRadians(Normal * (Turn - FVector::DotProduct(AngVel, Normal)) * Even(Stun > 0.f ? 3.f : 9.f, Dt), NAME_None, true);
		if (Settle > 0.f && !RoadDir.IsNearlyZero())
		{
			// The rider wrestles it straight: swing round to the road, and shed speed that runs across it.
			const FVector Across = FVector::CrossProduct(FVector::UpVector, RoadDir);
			const float Off = FMath::Atan2((float)-FVector::DotProduct(Fwd, Across), (float)FVector::DotProduct(Fwd, RoadDir));
			if (FMath::Abs(Off) > 0.12f) Chassis->AddTorqueInRadians(Normal * Off * (Stun > 0.f ? 7.f : 16.f), NAME_None, true);
			Chassis->AddForce(-Across * FMath::Clamp((float)FVector::DotProduct(Vel, Across) * 3.f, -2200.f, 2200.f) * MassKg);
		}
	}
	else
	{
		AirTime += Dt;
		FallSpeed = Vel.Z;
		Skid = Weight = 0.f;
		// The nose follows the curve of the jump, a little up on the way up and a little down on the way down. Throttle lifts
		// it and the brake drops it, as the turning wheels do on a real one.
		const FVector Ahead = X.GetUnitAxis(EAxis::X).GetSafeNormal2D();
		const float Pitch = FMath::Clamp(FMath::Atan2((float)Vel.Z, FMath::Max((float)Vel.Size2D(), 600.f)) * 0.5f, -0.13f, 0.16f) + 0.07f * (Throttle - Brake);
		const FVector Fix = FVector::CrossProduct(Up, FVector::UpVector * FMath::Cos(Pitch) - Ahead * FMath::Sin(Pitch));
		Chassis->AddTorqueInRadians(Fix * 14.f - AngVel * Even(3.5f, Dt) + FVector::UpVector * SteerSmooth * 1.2f, NAME_None, true);
	}
}

void ASidecarBike::Animate(float Dt)
{
	STORM_COST("Animate");
	WheelSpin = FMath::Fmod(WheelSpin - FMath::RadiansToDegrees(ForwardSpeed * Dt / WheelR), 360.f);
	const FTransform X = GetActorTransform();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeWheelVisual), false, this);
	const bool bCar = Spec().bCar;
	for (int32 i = 0; i < 4; ++i)
	{
		if (!Wheels[i]) continue;
		FVector L = Wheels[i]->GetRelativeLocation() - FVector(0, 0, Ground);
		const FVector A = X.TransformPosition(FVector(L.X, L.Y, RayUp));
		FHitResult H;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(H, A, A - X.GetUnitAxis(EAxis::Z) * RayLen, ECC_WorldDynamic, Q);
		L.Z = FMath::FInterpTo(L.Z, RayUp - (bHit ? H.Distance - Bump(H.ImpactPoint) : RayLen) + WheelR, Dt, 25.f);
		Wheels[i]->SetRelativeLocation(L + FVector(0, 0, Ground));
		// The car's wheels have an outside: those on the left are turned round.
		const bool bFlip = bCar && L.Y < 0.f;
		Wheels[i]->SetRelativeRotation(FRotator(0, (Spec().Steers(i) ? SteerSmooth * 22.f : 0.f) + (bFlip ? 180.f : 0.f), 0).Quaternion() * FRotator(bFlip ? -WheelSpin : WheelSpin, 0, 0).Quaternion());
	}
	// The front end takes the knocks: twisted forks, a dropped nose and a dead lamp.
	const float Bad = Ruin();
	if (!bCar) Forks->SetRelativeRotation(FRotator(-5.f * Bad, SteerSmooth * 22.f + Bent * 7.f * Bad, Bent * 9.f * Bad));
	Dive = FMath::FInterpTo(Dive, !bCar || IsAirborne() ? 0.f : Boost > 0.f ? 1.8f : Brake > 0.f && ForwardSpeed > 300.f ? -1.8f : Throttle > 0.f ? 0.7f : 0.f, Dt, 5.f);
	Body->SetRelativeRotation(FRotator(Dive - 1.6f * Bad, 0.f, (bCar ? LeanNow : 0.f) + Bent * 2.6f * Bad + 1.2f * Bad * FMath::Sin(Clock * 23.f)));
	HeadLight->SetIntensity((Bad > 0.75f ? 0.f : Bad > 0.4f && FMath::Fmod(Clock * 3.1f, 1.f) < 0.3f ? 0.8f : 5.f) * (1.f + 1.6f * FMath::Max(NightNow, 0.f)));
	const float Fast = FMath::Clamp(ForwardSpeed / TopSpeed, 0.f, 1.f);
	// Lean by how hard it is really turning, about the line where the tyres meet the road.
	const float Turning = Chassis->GetPhysicsAngularVelocityInRadians().Z * ForwardSpeed / 1800.f;
	LeanNow = FMath::FInterpTo(LeanNow, IsAirborne() ? 0.f : FMath::Clamp(Turning, -1.f, 1.f) * Spec().Lean, Dt, 7.f);
	Tucked = FMath::FInterpTo(Tucked, bTuck && !bCar && Trick == ETrick::None ? 1.f : 0.f, Dt, 11.f);
	// Rides its springs: down at the front when braking, back on its haunches when pulling, and up on one wheel with the boost.
	const bool bTwo = !bCar && !Spec().bSide;
	const float WantNose = bCar || IsAirborne() || Trick != ETrick::None ? 0.f : Weight * (bTwo ? 2.4f : 1.3f) + (Boost > 0.f && ForwardSpeed < TopSpeed * 0.95f ? (bTwo ? 7.f : 1.6f) : 0.f);
	const float Part = FMath::Min(Dt, 0.033f);
	NoseSpeed += ((WantNose - Nose) * 70.f - NoseSpeed * 11.f) * Part;
	Nose = FMath::Clamp(Nose + NoseSpeed * Part, -5.f, 14.f);
	SunkSpeed += (-Sunk * 190.f - SunkSpeed * 13.f) * Part;
	Sunk = FMath::Clamp(Sunk + SunkSpeed * Part, -11.f, 6.f);
	Body->SetRelativeLocation(FVector(0.f, 0.f, (bCar ? 0.f : Ground) + Sunk));
	// Tricks turn everything you see about the middle of the machine. The physics underneath flies on level.
	const float Pose = Trick == ETrick::None ? 0.f : FMath::SmoothStep(0.f, 1.f, TrickPose), Whip = Trick == ETrick::WhipLeft ? -Pose : Trick == ETrick::WhipRight ? Pose : 0.f, Show = Trick == ETrick::Superman ? Pose : 0.f;
	const FQuat Turned = FRotator(Trick == ETrick::Flip ? 360.f * Pose : 6.f * Show, 48.f * Whip, 0.f).Quaternion() * FRotator(0.f, 0.f, (bCar ? 0.f : LeanNow) + 52.f * Whip).Quaternion();
	const FVector Middle(0.f, 0.f, 62.f);
	if (Trick != ETrick::None || bCar) Frame->SetRelativeLocationAndRotation(FVector(0, 0, -Ground) + Middle * (Trick == ETrick::None ? 0.f : 1.f) - (Trick == ETrick::None ? FVector::ZeroVector : Turned.RotateVector(Middle)), Turned);
	else
	{
		// Up about the back wheel, down about the front one.
		const FVector Foot(Nose > 0.f ? -68.f : 80.f, 0.f, 0.f);
		const FQuat Pitched = FRotator(Nose, 0.f, 0.f).Quaternion() * Turned;
		Frame->SetRelativeLocationAndRotation(FVector(0, 0, -Ground) + Foot - Pitched.RotateVector(Foot), Pitched);
	}
	if (bThrown) { UpdateThrown(Dt); }
	else
	if (bCar) Rider->SetRelativeRotation(FRotator(0.f, SteerSmooth * 6.f, SteerSmooth * 4.f + 0.6f * FMath::Sin(Clock * 21.f) * Fast));
	else
	{
	const float Loose = Spec().bLow ? 0.35f : 1.f;
	Rider->SetRelativeRotation(FRotator(-6.f * Fast + (IsAirborne() ? 7.f : 0.f), SteerSmooth * 5.f, SteerSmooth * 11.f) * Loose + FRotator(-(Spec().bLow ? 14.f : 34.f) * Tucked - 58.f * Show, 0.f, 0.f));
	Rider->SetRelativeLocation(Spec().Seat() + FVector(-8.f * Tucked - 34.f * Show, 0.f, -4.f * Tucked + 44.f * Show + Sunk * 1.35f));
	}
	TailLight->SetIntensity(Boost > 0.f ? 12.f : Brake > 0.f || bHandbrake ? 5.f : 1.2f);
	TailLight->SetLightColor(Boost > 0.f ? FLinearColor(1.f, .45f, .08f) : FLinearColor(1.f, .04f, .02f));
}

void ASidecarBike::ThrowRider(const FVector& Vel)
{
	if (bThrown || !Rider || Spec().bCar) return;
	bThrown = true;
	Rider->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	// Over the bars and on for a while the way they were going.
	ThrowVel = (Vel.GetSafeNormal2D() * FMath::Clamp(Vel.Size2D() * 0.95f + 200.f, 500.f, 1700.f)) + FVector::UpVector * 430.f + GetActorRightVector() * Bent * 130.f;
	ThrowSpin = GetActorRightVector() * 210.f + FVector::UpVector * Bent * 160.f;
}

void ASidecarBike::UpdateThrown(float Dt)
{
	Dt = FMath::Min(Dt, 0.05f);
	ThrowVel.Z -= 980.f * Dt;
	const FVector Was = Rider->GetComponentLocation();
	FVector To = Was + ThrowVel * Dt;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeThrown), false, this);
	FHitResult H;
	if (GetWorld()->SweepSingleByChannel(H, Was, To, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(26.f), Q) && !H.bStartPenetrating)
	{
		To = H.Location + H.ImpactNormal * 1.f;
		const float In = FVector::DotProduct(ThrowVel, H.ImpactNormal);
		// A thump and a small bounce, then a slide that the road soon stops.
		ThrowVel -= H.ImpactNormal * In * (In < -260.f ? 1.28f : 1.f);
		ThrowVel *= FMath::Max(0.f, 1.f - (In < -120.f ? 0.22f : 0.f) - 2.6f * Dt);
		ThrowSpin *= FMath::Max(0.f, 1.f - (In < -120.f ? 0.35f : 0.f) - 5.f * Dt);
	}
	const FVector Axis = ThrowSpin.GetSafeNormal();
	Rider->SetWorldLocationAndRotation(To, FQuat(Axis.IsNearlyZero() ? FVector::UpVector : Axis, FMath::DegreesToRadians(ThrowSpin.Size() * Dt)) * Rider->GetComponentQuat());
}

void ASidecarBike::SeatRider()
{
	if (!bThrown || !Rider) return;
	bThrown = false;
	Rider->AttachToComponent(Frame, FAttachmentTransformRules::KeepRelativeTransform);
	Rider->SetRelativeLocationAndRotation(Spec().Seat(), FRotator::ZeroRotator);
	Rider->SetRelativeScale3D(FVector::OneVector);
}

void ASidecarBike::MoveCamera(float Dt)
{
	STORM_COST("MoveCamera");
	const FVector Pos = GetActorLocation(), Vel = GetVelocity();
	FVector Want = GetActorForwardVector();
	if (Vel.Size2D() > 400.f && ForwardSpeed > 0.f) Want = FMath::Lerp(Want, Vel.GetSafeNormal(), 0.45f);
	Want = Want.GetSafeNormal2D();
	CamDir = bCamReady ? FMath::VInterpTo(CamDir, Want, Dt, 4.5f).GetSafeNormal() : Want;
	const float Fast = FMath::Clamp(FMath::Abs(ForwardSpeed) / TopSpeed, 0.f, 1.f);
	// The car is longer and has a roof to see over.
	const bool bCar = Spec().bCar;
	const FVector Look = Pos + FVector(0, 0, bCar ? 125.f : 105.f);
	FVector Goal = Look - CamDir * (bCar ? FMath::Lerp(530.f, 600.f, Fast) : FMath::Lerp(400.f, 455.f, Fast)) + FVector(0, 0, bCar ? 165.f : 85.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeCamera), false, this);
	FHitResult H;
	if (GetWorld()->SweepSingleByChannel(H, Look, Goal, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(16.f), Q)) Goal = H.Location;
	// Follow tightly along the ground, softly in height, so bumps do not shake the view.
	CamPos = bCamReady ? FVector(Goal.X, Goal.Y, FMath::FInterpTo(CamPos.Z, Goal.Z, Dt, 9.f)) : Goal;
	bCamReady = true;
	const FVector Shake = FVector(0, FMath::Sin(Clock * 31.f), FMath::Sin(Clock * 43.f)) * 1.1f * Fast * Fast
		+ FVector(FMath::Sin(Clock * 57.f), FMath::Sin(Clock * 71.f), FMath::Sin(Clock * 63.f)) * 20.f * Jolt * Jolt;
	BoostSmooth = FMath::FInterpTo(BoostSmooth, Boost, Dt, 4.f);
	Tilt = FMath::FInterpTo(Tilt, bLookUp ? 1.f : 0.f, Dt, 1.8f);
	Camera->SetWorldLocationAndRotation(CamPos + Shake - CamDir * 120.f * Tilt, (Look + CamDir * 700.f + FVector(0, 0, 230.f * Tilt - (bCar ? 75.f : 20.f)) - CamPos).Rotation());
	Camera->SetFieldOfView(FMath::Lerp(82.f, 99.f, Fast * Fast) + 9.f * BoostSmooth);
}

void ASidecarBike::HandleHit(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	const float DeltaV = Impulse.Size() / Spec().Kg * Spec().Tough;
	FVector Away = Hit.ImpactNormal;
	if (FVector::DotProduct(Away, GetActorLocation() - Hit.ImpactPoint) < 0.f) Away *= -1.f;
	if (FMath::Abs(Away.Z) > 0.7f) return; // the road
	if (DeltaV < 260.f) { if (FMath::Abs(ForwardSpeed) > 700.f && OnScrape) OnScrape(Hit.ImpactPoint); return; }
	if (CrashWait > 0.f) return;
	CrashWait = 0.45f;
	const float Hard = FMath::Clamp((DeltaV - 260.f) / 1900.f, 0.f, 1.f);
	Jolt = FMath::Max(Jolt, 0.25f + 0.75f * Hard);
	const FVector Arm = Hit.ImpactPoint - GetActorLocation();
	const float Twist = FMath::Sign(FVector::CrossProduct(Arm, Away).Z);
	if (Twist != 0.f) Bent = Twist;
	if (Hard > 0.08f)
	{
		// Thrown back and spun round about the corner that hit, light on its wheels.
		Stun = FMath::Max(Stun, 0.25f + 0.75f * Hard);
		Settle = Stun + 1.4f;
		Chassis->AddImpulse((Away.GetSafeNormal2D() * (110.f + 250.f * Hard) + FVector::UpVector * 240.f * Hard), NAME_None, true);
		Chassis->AddAngularImpulseInRadians(FVector::UpVector * Twist * (0.6f + 1.7f * Hard) + FVector::CrossProduct(FVector::UpVector, Away) * 1.1f * Hard, NAME_None, true);
	}
	if (OnImpact) OnImpact(DeltaV, Hit.ImpactPoint);
}

void ASidecarBike::Shove(float Speed) { Chassis->AddImpulse(GetActorForwardVector() * Speed, NAME_None, true); }

void ASidecarBike::Knock(float Seconds, float Keep)
{
	Stun = FMath::Max(Stun, Seconds);
	Settle = Stun + 0.8f;
	Jolt = 1.f;
	const FVector V = GetVelocity();
	Chassis->SetPhysicsLinearVelocity(FVector(V.X * Keep, V.Y * Keep, V.Z));
}

void ASidecarBike::Hurt(float Amount) { Condition = FMath::Max(0.f, Condition - Amount); }
void ASidecarBike::Repair(float Amount) { Condition = FMath::Min(100.f, Condition + Amount); }

void ASidecarBike::Wreck()
{
	Stun = 2.2f;
	Jolt = 1.f;
	ThrowRider(GetVelocity());
	// The machine digs in and slides to a stop behind them.
	{ const FVector V = Chassis->GetPhysicsLinearVelocity(); Chassis->SetPhysicsLinearVelocity(FVector(V.X * 0.5f, V.Y * 0.5f, FMath::Min(V.Z, 260.f))); }
	Chassis->AddImpulse(FVector::UpVector * 420.f, NAME_None, true);
	Chassis->AddAngularImpulseInRadians(GetActorForwardVector() * Bent * 5.f + FVector::UpVector * Bent * 2.f, NAME_None, true);
}
