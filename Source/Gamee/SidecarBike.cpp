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
	constexpr float MassKg = 340.f, RayUp = 20.f, RayLen = 78.f, WheelR = 32.f;
	// Four symmetric contact points keep the three-wheeler stable; the visible wheels ride on top.
	const FVector Corners[4] = { {78, -52, 0}, {78, 52, 0}, {-72, -52, 0}, {-72, 52, 0} };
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
		return P;
	};
	const float Y = -30.f; // the bike sits left of centre, the sidecar right

	Forks = Pivot(Chassis, FVector(72, Y, 0));
	const FVector WheelLoc[3] = { {80, Y, -10}, {-68, Y, -10}, {-8, 72, -10} };
	for (int32 i = 0; i < 3; ++i)
	{
		Wheels[i] = Pivot(Chassis, WheelLoc[i]);
		Part(Wheels[i], TEXT("SM_Wheel"), FVector::ZeroVector);
	}
	Part(Chassis, TEXT("SM_BikeBody"), FVector::ZeroVector);
	Part(Forks, TEXT("SM_BikeFork"), FVector::ZeroVector);
	Rider = Pivot(Chassis, FVector(-22, Y, 42));
	Part(Rider, TEXT("SM_Rider"), FVector::ZeroVector);
	Coat = Part(Rider, TEXT("SM_RiderCoat"), FVector(-12, 0, 6));

	HeadLight = NewObject<USpotLightComponent>(this);
	HeadLight->SetupAttachment(Forks);
	HeadLight->SetRelativeLocationAndRotation(FVector(22, 0, 48), FRotator(-6, 0, 0));
	HeadLight->bUseInverseSquaredFalloff = false;
	HeadLight->LightFalloffExponent = 2.f;
	HeadLight->SetIntensity(5.f);
	HeadLight->SetLightColor(FLinearColor(1, .82f, .6f));
	HeadLight->SetAttenuationRadius(3500.f);
	HeadLight->SetOuterConeAngle(30.f);
	HeadLight->SetCastShadows(false);
	HeadLight->RegisterComponent();

	TailLight = NewObject<UPointLightComponent>(this);
	TailLight->SetupAttachment(Chassis);
	TailLight->SetRelativeLocation(FVector(-112, Y, 30));
	TailLight->bUseInverseSquaredFalloff = false;
	TailLight->SetIntensity(1.f);
	TailLight->SetLightColor(FLinearColor(1, .05f, .02f));
	TailLight->SetAttenuationRadius(320.f);
	TailLight->SetCastShadows(false);
	TailLight->RegisterComponent();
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
	Chassis->SetMassOverrideInKg(NAME_None, MassKg, true);
	Chassis->SetCenterOfMass(FVector(0, 0, -22));
	Chassis->OnComponentHit.AddDynamic(this, &ASidecarBike::HandleHit);
	BuildVisuals();
}

void ASidecarBike::PlaceAt(const AStormWorld* World, float S, float Lat)
{
	FVector P, T, R;
	World->Sample(S, P, T, R);
	SetActorLocationAndRotation(P + R * Lat + FVector(0, 0, 50.f), T.Rotation(), false, nullptr, ETeleportType::ResetPhysics);
	Chassis->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Chassis->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	ForwardSpeed = AirTime = FallSpeed = SteerSmooth = 0.f;
	bCamReady = false;
}

void ASidecarBike::SetControls(float InThrottle, float InBrake, float InSteer, bool bInHandbrake)
{
	Throttle = FMath::Clamp(InThrottle, 0.f, 1.f);
	Brake = FMath::Clamp(InBrake, 0.f, 1.f);
	Steer = FMath::Clamp(InSteer, -1.f, 1.f);
	bHandbrake = bInHandbrake;
}

int32 ASidecarBike::Gear() const
{
	const float K = FMath::Abs(SpeedKmh());
	return K < 22.f ? 1 : K < 45.f ? 2 : K < 74.f ? 3 : 4;
}

void ASidecarBike::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	Drive(FMath::Min(Dt, 0.05f));
	Animate(Dt);
	MoveCamera(Dt);
}

void ASidecarBike::Drive(float Dt)
{
	if (!Chassis->IsSimulatingPhysics()) return;
	const FTransform X = Chassis->GetComponentTransform();
	const FVector Up = X.GetUnitAxis(EAxis::Z), Vel = Chassis->GetPhysicsLinearVelocity();
	const float Spring = MassKg * 980.f / 4.f / 11.f, Damper = 2.f * FMath::Sqrt(Spring * MassKg / 4.f) * 0.55f;

	FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeWheel), false, this);
	FVector Normal = FVector::ZeroVector;
	int32 Grounded = 0;
	for (const FVector& C : Corners)
	{
		const FVector A = X.TransformPosition(C + FVector(0, 0, RayUp));
		FHitResult H;
		if (!GetWorld()->LineTraceSingleByChannel(H, A, A - Up * RayLen, ECC_WorldDynamic, Q) || H.ImpactNormal.Z < 0.4f) continue;
		++Grounded;
		Normal += H.ImpactNormal;
		const float PointVel = FVector::DotProduct(Chassis->GetPhysicsLinearVelocityAtPoint(A), H.ImpactNormal);
		const float F = FMath::Clamp(Spring * (RayLen - H.Distance) - Damper * PointVel, 0.f, Spring * 60.f);
		Chassis->AddForceAtLocation(H.ImpactNormal * F, A);
	}

	const FVector AngVel = Chassis->GetPhysicsAngularVelocityInRadians();
	SteerSmooth = FMath::FInterpTo(SteerSmooth, Steer, Dt, 7.f);
	ForwardSpeed = FVector::DotProduct(Vel, X.GetUnitAxis(EAxis::X));

	if (Grounded >= 2)
	{
		if (AirTime > 0.12f && OnLanded) OnLanded(AirTime, FMath::Max(0.f, -FallSpeed));
		AirTime = 0.f;
		Normal.Normalize();
		const FVector Fwd = FVector::VectorPlaneProject(X.GetUnitAxis(EAxis::X), Normal).GetSafeNormal();
		const FVector Side = FVector::CrossProduct(Normal, Fwd);
		ForwardSpeed = FVector::DotProduct(Vel, Fwd);
		const float SideSpeed = FVector::DotProduct(Vel, Side), Frac = FMath::Clamp(FMath::Abs(ForwardSpeed) / TopSpeed, 0.f, 1.f);

		Slide = SideSpeed;
		float Push = Throttle * Acceleration * (1.f - FMath::Pow(Frac, 2.5f));
		if (Brake > 0.f) Push -= Brake * (ForwardSpeed > 40.f ? Braking : ForwardSpeed > -600.f ? 550.f : 0.f);
		if (bHandbrake) Push -= FMath::Clamp(ForwardSpeed * 4.f, -700.f, 700.f);
		Push -= ForwardSpeed * (Throttle > 0.f ? 0.02f : 0.25f);
		// Hold still on slopes when nobody is on the throttle.
		if (Throttle + Brake == 0.f && FMath::Abs(ForwardSpeed) < 60.f) Push -= ForwardSpeed * 6.f;

		const float Lateral = FMath::Clamp(-SideSpeed * (bHandbrake ? DriftGrip : Grip), -1650.f, 1650.f);
		Chassis->AddForce((Fwd * Push + Side * Lateral) * MassKg);

		const float Turn = SteerSmooth * FMath::Clamp(ForwardSpeed / 500.f, -1.f, 1.f) * FMath::Lerp(LowSpeedTurn, HighSpeedTurn, FMath::Sqrt(Frac)) * (bHandbrake ? 1.45f : 1.f);
		const FVector Tumble = AngVel - Normal * FVector::DotProduct(AngVel, Normal);
		Chassis->AddTorqueInRadians(FVector::CrossProduct(Up, Normal) * 26.f - Tumble * 5.f, NAME_None, true);
		Chassis->AddTorqueInRadians(Normal * (Turn - FVector::DotProduct(AngVel, Normal)) * 9.f, NAME_None, true);
	}
	else
	{
		AirTime += Dt;
		FallSpeed = Vel.Z;
		// Level out gently in the air so landings are survivable.
		const FVector Fix = FVector::CrossProduct(Up, FVector::UpVector);
		Chassis->AddTorqueInRadians(Fix * 14.f - AngVel * 3.5f + FVector::UpVector * SteerSmooth * 1.2f, NAME_None, true);
	}
}

void ASidecarBike::Animate(float Dt)
{
	WheelSpin = FMath::Fmod(WheelSpin - FMath::RadiansToDegrees(ForwardSpeed * Dt / WheelR), 360.f);
	const FTransform X = GetActorTransform();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeWheelVisual), false, this);
	for (int32 i = 0; i < 3; ++i)
	{
		if (!Wheels[i]) return;
		FVector L = Wheels[i]->GetRelativeLocation();
		const FVector A = X.TransformPosition(FVector(L.X, L.Y, RayUp));
		FHitResult H;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(H, A, A - X.GetUnitAxis(EAxis::Z) * RayLen, ECC_WorldDynamic, Q);
		L.Z = FMath::FInterpTo(L.Z, RayUp - (bHit ? H.Distance : RayLen) + WheelR, Dt, 25.f);
		Wheels[i]->SetRelativeLocation(L);
		Wheels[i]->SetRelativeRotation(FRotator(0, i == 0 ? SteerSmooth * 22.f : 0.f, 0).Quaternion() * FRotator(WheelSpin, 0, 0).Quaternion());
	}
	Forks->SetRelativeRotation(FRotator(0, SteerSmooth * 22.f, 0));
	const float Fast = FMath::Clamp(ForwardSpeed / TopSpeed, 0.f, 1.f);
	Rider->SetRelativeRotation(FRotator(-6.f * Fast + (IsAirborne() ? 7.f : 0.f), SteerSmooth * 5.f, SteerSmooth * 11.f));
	Coat->SetRelativeRotation(FRotator(FMath::Lerp(50.f, 4.f, Fast) + FMath::Sin(Clock * 23.f) * 7.f * Fast, FMath::Sin(Clock * 17.f) * 5.f * Fast, 0));
	TailLight->SetIntensity(Brake > 0.f || bHandbrake ? 5.f : 1.2f);
}

void ASidecarBike::MoveCamera(float Dt)
{
	const FVector Pos = GetActorLocation(), Vel = GetVelocity();
	FVector Want = GetActorForwardVector();
	if (Vel.Size2D() > 400.f && ForwardSpeed > 0.f) Want = FMath::Lerp(Want, Vel.GetSafeNormal(), 0.45f);
	Want = Want.GetSafeNormal2D();
	CamDir = bCamReady ? FMath::VInterpTo(CamDir, Want, Dt, 4.5f).GetSafeNormal() : Want;
	const float Fast = FMath::Clamp(FMath::Abs(ForwardSpeed) / TopSpeed, 0.f, 1.f);
	const FVector Look = Pos + FVector(0, 0, 105.f);
	FVector Goal = Look - CamDir * FMath::Lerp(400.f, 455.f, Fast) + FVector(0, 0, 85.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeCamera), false, this);
	FHitResult H;
	if (GetWorld()->SweepSingleByChannel(H, Look, Goal, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(16.f), Q)) Goal = H.Location;
	// Follow tightly along the ground, softly in height, so bumps do not shake the view.
	CamPos = bCamReady ? FVector(Goal.X, Goal.Y, FMath::FInterpTo(CamPos.Z, Goal.Z, Dt, 9.f)) : Goal;
	bCamReady = true;
	const FVector Shake = FVector(0, FMath::Sin(Clock * 31.f), FMath::Sin(Clock * 43.f)) * 1.1f * Fast * Fast;
	Tilt = FMath::FInterpTo(Tilt, bLookUp ? 1.f : 0.f, Dt, 1.8f);
	Camera->SetWorldLocationAndRotation(CamPos + Shake - CamDir * 120.f * Tilt, (Look + CamDir * 700.f + FVector(0, 0, 230.f * Tilt - 20.f) - CamPos).Rotation());
	Camera->SetFieldOfView(FMath::Lerp(82.f, 99.f, Fast * Fast));
}

void ASidecarBike::HandleHit(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	if (OnImpact) OnImpact(Impulse.Size() / MassKg);
}
