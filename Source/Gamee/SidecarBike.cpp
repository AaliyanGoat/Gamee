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
	constexpr float MassKg = 340.f, RayUp = 20.f, RayLen = 78.f, WheelR = 32.f;
	// Four symmetric contact points keep the three-wheeler stable; the visible wheels ride on top.
	const FVector Corners[4] = { {78, -52, 0}, {78, 52, 0}, {-72, -52, 0}, {-72, 52, 0} };
}

const FBikeSpec& FBikeSpec::Get(int32 i)
{
	static const FBikeSpec All[Count] = {
		{ TEXT("SIDECAR"), TEXT("Steady and kind to the cargo"), 2750.f, 950.f, 1500.f, 8.f, 1.9f, 0.72f, 0.f, 1.f, 1.f, 1.f },
		{ TEXT("SPORT BIKE"), TEXT("Faster, sharper, less time allowed"), 3700.f, 1450.f, 2100.f, 11.f, 2.3f, 1.05f, 30.f, 1.15f, 0.82f, 1.35f } };
	return All[FMath::Clamp(i, 0, Count - 1)];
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
	const bool bSport = Bike == 1;
	const float Y = bSport ? 0.f : -30.f; // with a sidecar the bike sits left of centre
	const FVector Up(0, 0, Ground);

	Frame = Pivot(Chassis, -Up);
	Forks = Pivot(Frame, FVector(72, Y, 0) + Up);
	const FVector WheelLoc[3] = { {80, Y, -10}, {-68, Y, -10}, {-8, 72, -10} };
	for (int32 i = 0; i < 3; ++i)
	{
		Wheels[i] = nullptr;
		if (bSport && i == 2) continue;
		Wheels[i] = Pivot(Frame, WheelLoc[i] + Up);
		Part(Wheels[i], bSport ? TEXT("SM_SportWheel") : TEXT("SM_Wheel"), FVector::ZeroVector);
	}
	Body = Part(Frame, bSport ? TEXT("SM_SportBody") : TEXT("SM_BikeBody"), Up);
	Part(Forks, bSport ? TEXT("SM_SportFork") : TEXT("SM_BikeFork"), FVector::ZeroVector);
	Rider = Pivot(Frame, FVector(-22, Y, 42) + Up);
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
	TailLight->SetupAttachment(Frame);
	Visuals.Add(TailLight);
	TailLight->SetRelativeLocation(FVector(-112, Y, bSport ? 50.f : 30.f) + Up);
	TailLight->bUseInverseSquaredFalloff = false;
	TailLight->SetIntensity(1.f);
	TailLight->SetLightColor(FLinearColor(1, .05f, .02f));
	TailLight->SetAttenuationRadius(320.f);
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
	const FBikeSpec& B = Spec();
	TopSpeed = B.TopSpeed; Acceleration = B.Acceleration; Braking = B.Braking; Grip = B.Grip; LowSpeedTurn = B.LowSpeedTurn; HighSpeedTurn = B.HighSpeedTurn;
	for (int32 k = Visuals.Num() - 1; k >= 0; --k) if (Visuals[k]) Visuals[k]->DestroyComponent();
	Visuals.Reset();
	LeanNow = 0.f;
	BuildVisuals();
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
	CrashWait = FMath::Max(0.f, CrashWait - Dt);
	Stun = FMath::Max(0.f, Stun - Dt);
	Settle = FMath::Max(0.f, Settle - Dt);
	Jolt = FMath::FInterpTo(Jolt, 0.f, Dt, 4.f);
	// Bent forks drag to one side and shimmy; a sick engine drops out for a moment now and then.
	const float Bad = Ruin(), Hold = Stun > 0.f ? 0.12f : 1.f;
	const float Fault = Bad * (Bent * 0.16f + 0.07f * FMath::Sin(Clock * 9.f)) * FMath::Clamp(ForwardSpeed / 1200.f, 0.f, 1.f);
	float Gas = Stun > 0.f || (Bad > 0.6f && FMath::Fmod(Clock, 2.3f) < 0.28f) ? 0.f : 1.f;
	if (Settle > 0.f && !RoadDir.IsNearlyZero()) Gas *= FMath::Clamp((float)FVector::DotProduct(X.GetUnitAxis(EAxis::X), RoadDir) * 1.6f - 0.6f, 0.f, 1.f);
	SteerSmooth = FMath::FInterpTo(SteerSmooth, FMath::Clamp(Steer * Hold + Fault, -1.f, 1.f), Dt, 7.f);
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
		const float Top = TopSpeed * (1.f + 0.28f * Boost) * (1.f + 0.07f * Tucked) * (1.f - 0.26f * Bad);
		float Push = Gas * FMath::Max(Throttle, Boost) * Acceleration * (1.f - 0.22f * Bad) * (1.f + 1.1f * Boost) * (1.f - FMath::Pow(FMath::Clamp(FMath::Abs(ForwardSpeed) / Top, 0.f, 1.f), 2.5f));
		if (Brake > 0.f) Push -= Brake * (ForwardSpeed > 40.f ? Braking : ForwardSpeed > -600.f ? 550.f : 0.f);
		if (bHandbrake) Push -= FMath::Clamp(ForwardSpeed * 4.f, -700.f, 700.f);
		Push -= ForwardSpeed * (Throttle > 0.f ? 0.02f : 0.25f);
		// Hold still on slopes when nobody is on the throttle.
		if (Throttle + Brake == 0.f && FMath::Abs(ForwardSpeed) < 60.f) Push -= ForwardSpeed * 6.f;

		const float Lateral = FMath::Clamp(-SideSpeed * (bHandbrake ? DriftGrip : Grip) * GripScale, -1650.f, 1650.f);
		Chassis->AddForce((Fwd * Push + Side * Lateral + WindPush * (1.f - 0.5f * Tucked)) * MassKg);

		const float Turn = SteerSmooth * FMath::Clamp(ForwardSpeed / 500.f, -1.f, 1.f) * FMath::Lerp(LowSpeedTurn, HighSpeedTurn, FMath::Sqrt(Frac)) * (bHandbrake ? 1.45f : 1.f) * (1.f - 0.35f * Tucked);
		const FVector Tumble = AngVel - Normal * FVector::DotProduct(AngVel, Normal);
		Chassis->AddTorqueInRadians((FVector::CrossProduct(Up, Normal) * 26.f - Tumble * 5.f) * (Stun > 0.f ? 0.45f : 1.f), NAME_None, true);
		Chassis->AddTorqueInRadians(Normal * (Turn - FVector::DotProduct(AngVel, Normal)) * (Stun > 0.f ? 3.f : 9.f), NAME_None, true);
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
		if (!Wheels[i]) continue;
		FVector L = Wheels[i]->GetRelativeLocation() - FVector(0, 0, Ground);
		const FVector A = X.TransformPosition(FVector(L.X, L.Y, RayUp));
		FHitResult H;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(H, A, A - X.GetUnitAxis(EAxis::Z) * RayLen, ECC_WorldDynamic, Q);
		L.Z = FMath::FInterpTo(L.Z, RayUp - (bHit ? H.Distance : RayLen) + WheelR, Dt, 25.f);
		Wheels[i]->SetRelativeLocation(L + FVector(0, 0, Ground));
		Wheels[i]->SetRelativeRotation(FRotator(0, i == 0 ? SteerSmooth * 22.f : 0.f, 0).Quaternion() * FRotator(WheelSpin, 0, 0).Quaternion());
	}
	// The front end takes the knocks: twisted forks, a dropped nose and a dead lamp.
	const float Bad = Ruin();
	Forks->SetRelativeRotation(FRotator(-5.f * Bad, SteerSmooth * 22.f + Bent * 7.f * Bad, Bent * 9.f * Bad));
	Body->SetRelativeRotation(FRotator(-1.6f * Bad, 0.f, Bent * 2.6f * Bad + 1.2f * Bad * FMath::Sin(Clock * 23.f)));
	HeadLight->SetIntensity(Bad > 0.75f ? 0.f : Bad > 0.4f && FMath::Fmod(Clock * 3.1f, 1.f) < 0.3f ? 0.8f : 5.f);
	const float Fast = FMath::Clamp(ForwardSpeed / TopSpeed, 0.f, 1.f);
	// Lean by how hard it is really turning, about the line where the tyres meet the road.
	const float Turning = Chassis->GetPhysicsAngularVelocityInRadians().Z * ForwardSpeed / 1800.f;
	LeanNow = FMath::FInterpTo(LeanNow, IsAirborne() ? 0.f : FMath::Clamp(Turning, -1.f, 1.f) * Spec().Lean, Dt, 7.f);
	Tucked = FMath::FInterpTo(Tucked, bTuck && Trick == ETrick::None ? 1.f : 0.f, Dt, 11.f);
	// Tricks turn everything you see about the middle of the machine. The physics underneath flies on level.
	const float Pose = Trick == ETrick::None ? 0.f : FMath::SmoothStep(0.f, 1.f, TrickPose), Whip = Trick == ETrick::WhipLeft ? -Pose : Trick == ETrick::WhipRight ? Pose : 0.f, Show = Trick == ETrick::Superman ? Pose : 0.f;
	const FQuat Turned = FRotator(Trick == ETrick::Flip ? 360.f * Pose : 6.f * Show, 48.f * Whip, 0.f).Quaternion() * FRotator(0.f, 0.f, LeanNow + 52.f * Whip).Quaternion();
	const FVector Middle(0.f, 0.f, 62.f);
	Frame->SetRelativeLocationAndRotation(FVector(0, 0, -Ground) + Middle * (Trick == ETrick::None ? 0.f : 1.f) - (Trick == ETrick::None ? FVector::ZeroVector : Turned.RotateVector(Middle)), Turned);
	const float Loose = Bike == 1 ? 0.35f : 1.f;
	Rider->SetRelativeRotation(FRotator(-6.f * Fast + (IsAirborne() ? 7.f : 0.f), SteerSmooth * 5.f, SteerSmooth * 11.f) * Loose + FRotator(-(Bike == 1 ? 14.f : 34.f) * Tucked - 58.f * Show, 0.f, 0.f));
	Rider->SetRelativeLocation(FVector(-22.f - 8.f * Tucked - 34.f * Show, Bike == 1 ? 0.f : -30.f, 42.f + Ground - 4.f * Tucked + 44.f * Show));
	TailLight->SetIntensity(Boost > 0.f ? 12.f : Brake > 0.f || bHandbrake ? 5.f : 1.2f);
	TailLight->SetLightColor(Boost > 0.f ? FLinearColor(1.f, .45f, .08f) : FLinearColor(1.f, .04f, .02f));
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
	const FVector Shake = FVector(0, FMath::Sin(Clock * 31.f), FMath::Sin(Clock * 43.f)) * 1.1f * Fast * Fast
		+ FVector(FMath::Sin(Clock * 57.f), FMath::Sin(Clock * 71.f), FMath::Sin(Clock * 63.f)) * 20.f * Jolt * Jolt;
	BoostSmooth = FMath::FInterpTo(BoostSmooth, Boost, Dt, 4.f);
	Tilt = FMath::FInterpTo(Tilt, bLookUp ? 1.f : 0.f, Dt, 1.8f);
	Camera->SetWorldLocationAndRotation(CamPos + Shake - CamDir * 120.f * Tilt, (Look + CamDir * 700.f + FVector(0, 0, 230.f * Tilt - 20.f) - CamPos).Rotation());
	Camera->SetFieldOfView(FMath::Lerp(82.f, 99.f, Fast * Fast) + 9.f * BoostSmooth);
}

void ASidecarBike::HandleHit(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	const float DeltaV = Impulse.Size() / MassKg;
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
	Chassis->AddImpulse(FVector::UpVector * 420.f, NAME_None, true);
	Chassis->AddAngularImpulseInRadians(GetActorForwardVector() * Bent * 5.f + FVector::UpVector * Bent * 2.f, NAME_None, true);
}
