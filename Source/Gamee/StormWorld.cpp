#include "StormWorld.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"

static const FName GenTag(TEXT("Generated"));

AStormWorld::AStormWorld()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetRelativeRotation(FRotator(-17.f, 128.f, 0.f));
	Sun->Intensity = 9.f;
	Sun->LightColor = FColor(255, 206, 150);
	Sun->DynamicShadowDistanceMovableLight = 16000.f;
	Sun->bAtmosphereSunLight = true;

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);

	// Soft bounce light opposite the sun, so shaded sides keep their detail.
	UDirectionalLightComponent* Fill = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Fill"));
	Fill->SetupAttachment(RootComponent);
	Fill->SetMobility(EComponentMobility::Movable);
	Fill->SetRelativeRotation(FRotator(-22.f, -35.f, 0.f));
	Fill->Intensity = 0.9f;
	Fill->LightColor = FColor(255, 214, 180);
	Fill->CastShadows = false;
	Fill->SpecularScale = 0.2f;
	Fill->bAtmosphereSunLight = false;
	Fill->ForwardShadingPriority = -1;

	Sky = CreateDefaultSubobject<USkyLightComponent>(TEXT("Sky"));
	Sky->SetupAttachment(RootComponent);
	Sky->SetMobility(EComponentMobility::Movable);
	Sky->bRealTimeCapture = true;
	Sky->Intensity = 1.6f;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);

	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
	Post->SetupAttachment(RootComponent);
	Post->bUnbound = true;
	FPostProcessSettings& PP = Post->Settings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = 0.55f;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.55f;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.45f;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = 0.7f;
}

void AStormWorld::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// Editor preview. In game the route is built in BeginPlay instead.
	if (GetWorld() && !GetWorld()->IsGameWorld() && !IsRunningCommandlet()) Build();
}

void AStormWorld::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void AStormWorld::Clear()
{
	TArray<UActorComponent*> Old = GetComponentsByTag(UActorComponent::StaticClass(), GenTag);
	for (UActorComponent* C : Old) C->DestroyComponent();
	Groups.Reset();
	Obstacles.Reset();
	Walkers.Reset();
	Trucks.Reset();
	Stalls.Reset();
	SlotOwner.Reset();
	LampDelay.Reset();
	LitTime = -1.f;
	BeamPivot = nullptr;
	TruckBoxes.Reset();
	Specks.Reset();
	for (auto& P : Pending) P.Reset();
	bBuilt = false;
}

void AStormWorld::Build()
{
	Clear();
	Rng.Initialize(Seed);
	BuildRoute();
	BuildRoad();
	BuildGuards();
	BuildCity();
	BuildHall();
	BuildPipe();
	BuildDam();
	BuildObstacles();
	BuildCrowd();
	Flush();
	UpdateBeacon(0.f);
	UpdateCrowd(0.f, 1200.f, 0.f, 0.f);
	UpdateTrucks(0.f, 0.f, 0.f, 0.f);
	SetStorm(0.f, 0.f);
	bBuilt = true;
	int32 Total = 0;
	for (UInstancedStaticMeshComponent* G : Groups) Total += G ? G->GetInstanceCount() : 0;
	UE_LOG(LogTemp, Display, TEXT("STORM built: %.0f m, %d objects, %d walkers, %d trucks, %d obstacles"), Length() / 100.f, Total, Walkers.Num(), Trucks.Num(), Obstacles.Num());
}

// ---------------------------------------------------------------- route

void AStormWorld::BuildRoute()
{
	// Metres. The first and last points only shape the ends of the curve.
	static const FVector C[] = {
		{-100,0,0}, {0,0,0}, {120,0,0}, {240,30,2}, {360,70,2}, {480,60,0}, {600,20,-4},
		{700,0,-6}, {800,0,-6}, {900,20,-6},
		{1000,50,0}, {1100,60,6}, {1200,30,8},
		{1300,-20,4}, {1400,-60,-4}, {1500,-60,-6}, {1600,-20,-2},
		{1700,20,0}, {1800,40,0}, {1950,40,0}, {2060,40,0}, {2160,40,0} };
	const int32 N = UE_ARRAY_COUNT(C);
	Route.Reset();
	for (int32 i = 1; i < N - 2; ++i)
	{
		for (int32 k = 0; k < 60; ++k)
		{
			const float t = k / 60.f, t2 = t * t, t3 = t2 * t;
			FRoutePoint Q;
			Q.P = 50.f * ((2.f * C[i]) + (C[i + 1] - C[i - 1]) * t + (2.f * C[i - 1] - 5.f * C[i] + 4.f * C[i + 1] - C[i + 2]) * t2
				+ (3.f * C[i] - C[i - 1] - 3.f * C[i + 1] + C[i + 2]) * t3);
			Route.Add(Q);
		}
		// Control points where the scenery changes.
		if (i == 6) ZoneEnd[0] = Route.Num();
		if (i == 9) ZoneEnd[1] = Route.Num();
		if (i == 12) ZoneEnd[2] = Route.Num();
		if (i == 16) ZoneEnd[3] = Route.Num();
	}
	float S = 0.f;
	for (int32 i = 0; i < Route.Num(); ++i)
	{
		if (i) S += FVector::Dist(Route[i].P, Route[i - 1].P);
		Route[i].S = S;
		const FVector A = Route[FMath::Max(i - 1, 0)].P, B = Route[FMath::Min(i + 1, Route.Num() - 1)].P;
		Route[i].T = (B - A).GetSafeNormal();
		Route[i].R = FVector::CrossProduct(FVector::UpVector, Route[i].T).GetSafeNormal();
	}
	for (int32 z = 0; z < 4; ++z) ZoneEnd[z] = Route[(int32)ZoneEnd[z] - 60].S;
	ZoneEnd[4] = S;
}

void AStormWorld::Sample(float S, FVector& P, FVector& T, FVector& R) const
{
	S = FMath::Clamp(S, 0.f, Length() - 1.f);
	int32 Lo = 0, Hi = Route.Num() - 1;
	while (Hi - Lo > 1) { const int32 M = (Lo + Hi) / 2; (Route[M].S <= S ? Lo : Hi) = M; }
	const float A = (S - Route[Lo].S) / FMath::Max(Route[Hi].S - Route[Lo].S, 0.01f);
	P = FMath::Lerp(Route[Lo].P, Route[Hi].P, A);
	T = FMath::Lerp(Route[Lo].T, Route[Hi].T, A).GetSafeNormal();
	R = FMath::Lerp(Route[Lo].R, Route[Hi].R, A).GetSafeNormal();
}

float AStormWorld::Project(const FVector& Pos, float Hint, float& OutLat) const
{
	float Best = TNumericLimits<float>::Max(), BestS = Hint;
	OutLat = 0.f;
	for (const FRoutePoint& Q : Route)
	{
		if (FMath::Abs(Q.S - Hint) > 6000.f) continue;
		const float D = FVector::DistSquared2D(Q.P, Pos);
		if (D < Best)
		{
			Best = D;
			BestS = Q.S + FVector::DotProduct(Pos - Q.P, Q.T);
			OutLat = FVector::DotProduct(Pos - Q.P, Q.R);
		}
	}
	return FMath::Clamp(BestS, 0.f, Length());
}

EZone AStormWorld::ZoneAt(float S) const
{
	for (int32 z = 0; z < 4; ++z) if (S < ZoneEnd[z]) return (EZone)z;
	return EZone::Dam;
}

const TCHAR* AStormWorld::ZoneName(EZone Z)
{
	static const TCHAR* Names[] = { TEXT("COPPER ROW"), TEXT("FOUNDRY NINE"), TEXT("THE CONDUIT"), TEXT("LOW STEPS"), TEXT("DAMHEAD") };
	return Names[(int32)Z];
}

float AStormWorld::HalfWidth(float S) const
{
	static const float W[] = { 700.f, 620.f, 400.f, 620.f, 750.f };
	const int32 Z = (int32)ZoneAt(S);
	float H = W[Z];
	// Ease between widths over 20 m so the road has no steps in its edges.
	if (Z > 0) H = FMath::Lerp(W[Z - 1], H, FMath::Clamp((S - ZoneEnd[Z - 1]) / 2000.f, 0.f, 1.f));
	return H;
}

float AStormWorld::Shoulder(float S) const
{
	static const float W[] = { 420.f, 60.f, 0.f, 330.f, 60.f };
	const int32 Z = (int32)ZoneAt(S);
	return Z ? FMath::Lerp(W[Z - 1], W[Z], FMath::Clamp((S - ZoneEnd[Z - 1]) / 2000.f, 0.f, 1.f)) : W[0];
}

// ---------------------------------------------------------------- building blocks

UMaterialInstanceDynamic* AStormWorld::Tint(FLinearColor C, float Rough, float Emissive)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Flat.M_Flat"));
	if (!Base) Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
	M->SetVectorParameterValue(TEXT("Color"), C);
	M->SetScalarParameterValue(TEXT("Rough"), Rough);
	M->SetScalarParameterValue(TEXT("Emissive"), Emissive);
	return M;
}

static UTexture* ArtTexture(const FString& Name)
{
	return LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/StormRun/Textures/%s.%s"), *Name, *Name));
}

static UMaterialInstanceDynamic* Textured(UObject* Outer, const TCHAR* Parent, const TCHAR* Texture, FLinearColor C, float Rough, float Tile, float Dust, float Metallic, float Emissive)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Parent);
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
	if (UTexture* D = ArtTexture(FString::Printf(TEXT("T_%s_D"), Texture))) M->SetTextureParameterValue(TEXT("TexD"), D);
	if (UTexture* N = ArtTexture(FString::Printf(TEXT("T_%s_N"), Texture))) M->SetTextureParameterValue(TEXT("TexN"), N);
	M->SetVectorParameterValue(TEXT("Color"), C);
	M->SetScalarParameterValue(TEXT("Rough"), Rough);
	M->SetScalarParameterValue(TEXT("Tile"), Tile);
	M->SetScalarParameterValue(TEXT("Dust"), Dust);
	M->SetScalarParameterValue(TEXT("Metallic"), Metallic);
	M->SetScalarParameterValue(TEXT("Emissive"), Emissive);
	return M;
}

UMaterialInstanceDynamic* AStormWorld::Surface(UObject* Outer, const TCHAR* Texture, FLinearColor C, float Rough, float Tile, float Dust, float Metallic)
{
	return Textured(Outer, TEXT("/Game/StormRun/Materials/M_Surface.M_Surface"), Texture, C, Rough, Tile, Dust, Metallic, 0.f);
}

UMaterialInterface* AStormWorld::PartMaterial(UObject* Outer, FName Slot, const FLinearColor* Main, bool bLit)
{
	struct FSlot { const TCHAR* Name; FLinearColor C; const TCHAR* Tex; float Rough, Metallic, Emissive, Dust; };
	static const FSlot Slots[] = {
		{ TEXT("Main"), {.30f,.18f,.10f}, TEXT("Metal"), 1.f, 0, 0, .35f }, { TEXT("Paint"), {.30f,.018f,.012f}, TEXT("Clean"), .55f, .1f, 0, .22f },
		{ TEXT("Chrome"), {.52f,.49f,.45f}, TEXT("Clean"), .42f, 1, 0, .1f }, { TEXT("Steel"), {.30f,.285f,.265f}, TEXT("Metal"), .85f, .85f, 0, .25f },
		{ TEXT("Dark"), {.020f,.019f,.018f}, TEXT("Metal"), 1.f, .2f, 0, .25f }, { TEXT("Leather"), {.075f,.032f,.016f}, TEXT("Cloth"), .62f, 0, 0, .2f },
		{ TEXT("Rubber"), {.016f,.015f,.014f}, TEXT("Cloth"), 1.f, 0, 0, .3f }, { TEXT("Brass"), {.62f,.36f,.10f}, TEXT("Clean"), .55f, 1, 0, .1f },
		{ TEXT("Canvas"), {.22f,.165f,.095f}, TEXT("Cloth"), 1.f, 0, 0, .3f }, { TEXT("Wood"), {.25f,.145f,.070f}, TEXT("Wood"), 1.f, 0, 0, .25f },
		{ TEXT("Straw"), {.42f,.29f,.10f}, TEXT("Cloth"), 1.f, 0, 0, 0 }, { TEXT("Glass"), {.05f,.07f,.075f}, TEXT("Cloth"), .07f, .3f, 0, 0 },
		{ TEXT("LampGlass"), {.55f,.68f,.64f}, TEXT("Cloth"), .06f, .15f, .10f, 0 }, { TEXT("Tail"), {1.f,.03f,.02f}, TEXT("Cloth"), .3f, 0, 7.f, 0 },
		{ TEXT("Head"), {1.f,.78f,.48f}, TEXT("Cloth"), .3f, 0, 4.f, 0 }, { TEXT("Lamp"), {.8f,.62f,.4f}, TEXT("Cloth"), .2f, 0, .5f, 0 }, { TEXT("Bulb"), {1.f,.62f,.28f}, TEXT("Cloth"), .3f, 0, 9.f, 0 },
		{ TEXT("Jacket"), {.115f,.068f,.040f}, TEXT("Cloth"), .72f, 0, 0, .28f }, { TEXT("Trousers"), {.055f,.052f,.052f}, TEXT("Cloth"), 1.f, 0, 0, .3f },
		{ TEXT("Scarf"), {.34f,.035f,.022f}, TEXT("Cloth"), 1.f, 0, 0, .15f }, { TEXT("Skin"), {.34f,.175f,.105f}, TEXT("Cloth"), .62f, 0, 0, 0 },
		{ TEXT("HairDark"), {.012f,.009f,.007f}, TEXT("Cloth"), .7f, 0, 0, 0 }, { TEXT("HairBrown"), {.055f,.026f,.012f}, TEXT("Cloth"), .7f, 0, 0, 0 }, { TEXT("HairGrey"), {.25f,.22f,.19f}, TEXT("Cloth"), .85f, 0, 0, 0 },
		{ TEXT("EyeWhite"), {.36f,.33f,.30f}, TEXT("Clean"), .35f, 0, 0, 0 }, { TEXT("Iris"), {.022f,.011f,.006f}, TEXT("Clean"), .2f, 0, 0, 0 },
		{ TEXT("Helmet"), {.030f,.027f,.025f}, TEXT("Clean"), .6f, .1f, 0, .2f }, { TEXT("Hat"), {.13f,.085f,.05f}, TEXT("Cloth"), 1.f, 0, 0, .3f },
		{ TEXT("Stone"), {.25f,.175f,.12f}, TEXT("Concrete"), 1.f, 0, 0, .3f }, { TEXT("Trim"), {.30f,.225f,.16f}, TEXT("Concrete"), 1.f, 0, 0, .3f }, { TEXT("Frame"), {.13f,.075f,.04f}, TEXT("Wood"), 1.f, 0, 0, .1f },
		{ TEXT("Shutter"), {.065f,.145f,.135f}, TEXT("Wood"), 1.f, 0, 0, .25f }, { TEXT("Pane"), {.018f,.021f,.026f}, TEXT("Cloth"), .12f, .2f, 0, 0 },
		{ TEXT("Metal"), {.13f,.105f,.085f}, TEXT("Metal"), 1.f, .5f, 0, .3f }, { TEXT("Clay"), {.36f,.13f,.06f}, TEXT("Concrete"), 1.f, 0, 0, .2f },
		{ TEXT("Leaf"), {.075f,.15f,.035f}, TEXT("Cloth"), .8f, 0, 0, .15f }, { TEXT("Fruit"), {.62f,.16f,.025f}, TEXT("Cloth"), .55f, 0, 0, 0 } };
	const FSlot* F = &Slots[0];
	for (const FSlot& S : Slots) if (Slot == S.Name) F = &S;
	const bool bMain = F == &Slots[0];
	FLinearColor C = bMain && Main ? *Main : F->C;
	float Glow = F->Emissive;
	if (bLit && Slot == TEXT("Pane")) { C = FLinearColor(1.f, .50f, .17f); Glow = 3.2f; }
	return Textured(Outer, TEXT("/Game/StormRun/Materials/M_Part.M_Part"), F->Tex, C, F->Rough, 1.f, F->Dust, F->Metallic, Glow);
}

void AStormWorld::Put(EGroup G, float S, float Lat, float Z, FVector Size, float Yaw, float Pitch, float Roll)
{
	FVector P, T, R;
	Sample(S, P, T, R);
	const FQuat Q = FRotator(0.f, T.Rotation().Yaw + Yaw, 0.f).Quaternion() * FRotator(Pitch, 0.f, Roll).Quaternion();
	Pending[G].Add(FTransform(Q, P + R * Lat + FVector(0, 0, Z + Size.Z * 0.5f), Size / 100.f));
}

void AStormWorld::AddLight(float S, float Lat, float Z, FLinearColor C, float Intensity, float Radius)
{
	FVector P, T, R;
	Sample(S, P, T, R);
	UPointLightComponent* L = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	L->ComponentTags.Add(GenTag);
	L->SetMobility(EComponentMobility::Movable);
	L->SetupAttachment(RootComponent);
	L->SetRelativeLocation(P + R * Lat + FVector(0, 0, Z));
	L->bUseInverseSquaredFalloff = false;
	L->LightFalloffExponent = 3.f;
	L->SetCastShadows(false);
	L->SetIntensity(Intensity);
	L->SetLightColor(C);
	L->SetAttenuationRadius(Radius);
	L->RegisterComponent();
}

void AStormWorld::Block(EGroup G, float S, float Lat, FVector Size, float Radius, bool bBig, float Yaw)
{
	Put(G, S, Lat, 0.f, Size, Yaw);
	Put(Guard, S, Lat, 0.f, Size, Yaw);
	Obstacles.Add({ S, Lat, Radius, bBig });
}

void AStormWorld::AddTrucks(float From, float To, float Gap)
{
	for (float Dir : { 1.f, -1.f })
		for (float S = From + Rng.FRandRange(500.f, Gap); S < To - 500.f; S += Rng.FRandRange(Gap * 0.7f, Gap * 1.4f))
		{
			FTruck T{ S, Dir, Rng.FRandRange(560.f, 820.f), From, To, Rng.FRand() < 0.5f ? (int32)Truck0 : (int32)Truck1, Obstacles.Num() };
			T.Speed = T.Cruise;
			Trucks.Add(T);
			// Three circles along the body; only the first one scores.
			for (float Off : { 0.f, 240.f, -240.f }) Obstacles.Add({ S + Off, 0.f, 130.f, true, Off != 0.f });
			Pending[T.Skin].Add(FTransform::Identity);
			for (int32 k = 0; k < 6; ++k) Pending[TruckWheel].Add(FTransform::Identity);

			UBoxComponent* Box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
			Box->ComponentTags.Add(GenTag);
			Box->SetupAttachment(RootComponent);
			Box->SetMobility(EComponentMobility::Movable);
			Box->SetBoxExtent(FVector(318.f, 108.f, 125.f));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Box->RegisterComponent();
			TruckBoxes.Add(Box);
		}
}

void AStormWorld::UpdateTrucks(float Dt, float BikeS, float BikeLat, float BikeSpeed)
{
	if (!Trucks.Num()) return;
	TArray<FTransform> X[2], W;
	W.Reserve(Trucks.Num() * 6);
	for (int32 i = 0; i < Trucks.Num(); ++i)
	{
		FTruck& T = Trucks[i];
		const float Lane = T.Dir * LaneLat(T.S);
		float Want = T.Cruise;
		T.bHonk = false;
		T.HornWait -= Dt;

		// Room to the end of the stretch, the next truck and the bike.
		const float End = T.Dir > 0.f ? T.To : T.From, Start = T.Dir > 0.f ? T.From : T.To;
		Want = FMath::Min(Want, FMath::Sqrt(2.f * 300.f * FMath::Max((End - T.S) * T.Dir, 0.f)));
		bool bStartFree = true;
		for (const FTruck& O : Trucks)
		{
			if (&O == &T || O.Dir != T.Dir || O.From != T.From) continue;
			const float Gap = (O.S - T.S) * T.Dir;
			if (Gap > 0.f && Gap < 1800.f) Want = FMath::Min(Want, FMath::Max(0.f, O.Speed + (Gap - 1000.f) * 0.8f));
			if (FMath::Abs(O.S - Start) < 1500.f) bStartFree = false;
		}
		const float Ahead = (BikeS - T.S) * T.Dir;
		const bool bInLane = FMath::Abs(BikeLat - Lane) < 225.f;
		if (bInLane && Ahead > 0.f)
		{
			const float Along = FMath::Max(BikeSpeed * T.Dir, 0.f), Closing = T.Speed - BikeSpeed * T.Dir;
			if (Ahead < 1500.f) Want = FMath::Min(Want, FMath::Max(0.f, Along + (Ahead - 700.f)));
			if (Closing > 250.f && Ahead < 700.f + Closing * 1.1f && T.HornWait <= 0.f) { T.bHonk = true; T.HornWait = 3.5f; }
		}
		T.Speed = FMath::FInterpConstantTo(T.Speed, Want, Dt, Want < T.Speed ? 900.f : 220.f);
		T.S += T.Speed * T.Dir * Dt;
		T.Spin = FMath::Fmod(T.Spin - FMath::RadiansToDegrees(T.Speed * Dt / 46.f), 360.f);

		// Go round again, but only where the rider cannot see it happen.
		auto Hidden = [BikeS](float At) { return At < BikeS - 3500.f || At > BikeS + 26000.f; };
		bool bJump = Dt <= 0.f;
		if ((End - T.S) * T.Dir < 60.f && bStartFree && Hidden(T.S) && Hidden(Start))
		{
			T.S = Start;
			T.Speed = T.Cruise;
			Obstacles[T.FirstObstacle].bScored = false;
			bJump = true;
		}

		T.Lat = T.Dir * LaneLat(T.S);
		FVector P, Fwd, R;
		Sample(T.S, P, Fwd, R);
		T.Pos = P + R * T.Lat;
		const FQuat Q = (Fwd * T.Dir).Rotation().Quaternion();
		X[T.Skin == Truck1].Add(FTransform(Q, T.Pos));
		for (float Side : { -1.f, 1.f })
			for (float Along : { 250.f, -110.f, -210.f })
			{
				// The wheel model faces +Y, so left-hand wheels are turned round and spin the other way.
				const FQuat Turn = FRotator(0.f, Side > 0.f ? 0.f : 180.f, 0.f).Quaternion() * FRotator(T.Spin * Side, 0.f, 0.f).Quaternion();
				W.Add(FTransform(Q * Turn, T.Pos + Q.RotateVector(FVector(Along, 80.f * Side, 46.f))));
			}
		TruckBoxes[i]->SetWorldLocationAndRotation(T.Pos + Q.RotateVector(FVector(8.f, 0.f, 128.f)), Q, false, nullptr, bJump ? ETeleportType::TeleportPhysics : ETeleportType::None);
		for (int32 k = 0; k < 3; ++k)
		{
			FObstacle& O = Obstacles[T.FirstObstacle + k];
			O.S = T.S + (k == 0 ? 0.f : k == 1 ? 240.f : -240.f);
			O.Lat = T.Lat;
			O.V = T.Speed * T.Dir;
		}
	}
	const bool bStill = Dt <= 0.f;
	for (int32 k = 0; k < 2; ++k) if (X[k].Num()) Groups[Truck0 + k]->BatchUpdateInstancesTransforms(0, X[k], true, true, bStill);
	Groups[TruckWheel]->BatchUpdateInstancesTransforms(0, W, true, true, bStill);
}

void AStormWorld::Building(float S, float Side, float Lat, float Width, float Height, float Base)
{
	const EGroup Skin = (EGroup)(Wall0 + Rng.RandRange(0, 3));
	const float Depth = Rng.FRandRange(800.f, 1300.f);
	const float Face = Lat * Side;
	Put(Skin, S, (Lat + Depth * 0.5f) * Side, Base, FVector(Width, Depth, Height - Base));
	// Set-back upper storey.
	if (Rng.FRand() < 0.5f) Put((EGroup)(Wall0 + Rng.RandRange(0, 3)), S + Rng.FRandRange(-100, 100), (Lat + Depth * 0.6f) * Side, Height, FVector(Width * 0.65f, Depth * 0.6f, 320.f));
	const int32 Floors = FMath::Max(1, (int32)(Height / 330.f)), Cols = FMath::Max(1, (int32)(Width / 260.f));
	for (int32 f = 0; f < Floors; ++f)
	{
		const float Z = 100.f + f * 330.f;
		if (f) Put(Trim, S, Face - 12.f * Side, f * 330.f - 20.f, FVector(Width + 8.f, 30.f, 22.f));
		for (int32 c = 0; c < Cols; ++c)
		{
			const float X = S + (c + 0.5f - Cols * 0.5f) * (Width / Cols);
			if (Z + 170.f > Height) continue;
			// Models face -Y, so the left side of the street is turned round.
			const float Turn = Side > 0.f ? 0.f : 180.f;
			const bool bLit = Rng.FRand() < 0.16f;
			if (!f) { Put(bLit ? ShopLit : Shop, X, Face - 6.f * Side, 6.f, FVector(170, 22, 262), Turn); continue; }
			const bool bBalcony = Rng.FRand() < 0.24f;
			Put(bLit ? WindowLit : Window, X, Face - 7.f * Side, Z - 4.f, FVector(214, 17, 159), Turn);
			if (bBalcony)
			{
				Put(Balcony, X, Face - 54.f * Side, Z - 52.f, FVector(200, 110, 116), Turn);
				if (Rng.FRand() < 0.5f) Put((EGroup)(Cloth0 + Rng.RandRange(0, 2)), X, Face - 112.f * Side, Z - 14.f, FVector(110.f, 3.f, 78.f));
			}
			else if (Rng.FRand() < 0.2f) Put(AirCon, X, Face - 26.f * Side, Z - 74.f, FVector(76.f, 52.f, 60.f), Turn);
		}
	}
	Put(Trim, S, (Lat + 10.f) * Side, Height, FVector(Width, 25.f, 60.f));
	if (Rng.FRand() < 0.55f) Put(Tank, S + Rng.FRandRange(-150, 150), (Lat + 300.f) * Side, Height, FVector(210, 210, 290));
	if (Rng.FRand() < 0.5f) Put(Metal, S + Rng.FRandRange(-200, 200), (Lat + 150.f) * Side, Height, FVector(8, 8, Rng.FRandRange(250, 600)));
}

// ---------------------------------------------------------------- zones

void AStormWorld::BuildRoad()
{
	UProceduralMeshComponent* Road = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
	Road->ComponentTags.Add(GenTag);
	Road->SetupAttachment(RootComponent);
	Road->bUseAsyncCooking = false;
	Road->SetCollisionProfileName(TEXT("BlockAll"));
	Road->RegisterComponent();
	static const FLinearColor Cols[] = { {.155f,.108f,.076f}, {.085f,.074f,.066f}, {.125f,.092f,.068f}, {.145f,.102f,.074f}, {.165f,.128f,.098f} };
	static const TCHAR* Tex[] = { TEXT("Street"), TEXT("WetFloor"), TEXT("Concrete"), TEXT("Street"), TEXT("WetFloor") };

	for (int32 z = 0; z < 5; ++z)
	{
		const float From = z ? ZoneEnd[z - 1] : 0.f, To = ZoneEnd[z];
		TArray<FVector> V, N; TArray<int32> I; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tan;
		const int32 Steps = FMath::CeilToInt((To - From) / 200.f);
		for (int32 k = 0; k <= Steps; ++k)
		{
			const float S = FMath::Lerp(From, To, (float)k / Steps);
			FVector P, T, R;
			Sample(S, P, T, R);
			// Just inside the zone at both ends so neighbouring sections share an edge.
			const float W = HalfWidth(S) + Shoulder(S);
			const FVector Up = FVector::CrossProduct(T, R).GetSafeNormal();
			const FVector D(0, 0, -120.f);
			for (const FVector& X : { P - R * W, P + R * W, P - R * W + D, P + R * W + D }) V.Add(X);
			N.Add(Up); N.Add(Up); N.Add(-R); N.Add(R);
			for (int32 u = 0; u < 4; ++u) UV.Add(FVector2D(S / 400.f, u));
			if (k == Steps) break;
			const int32 a = k * 4, b = a + 4;
			I.Append({ a, b + 1, b, a, a + 1, b + 1 });
			I.Append({ a, a + 2, b, b, a + 2, b + 2, a, b, a + 2, b, b + 2, a + 2 });
			I.Append({ a + 1, b + 1, a + 3, b + 1, b + 3, a + 3, a + 1, a + 3, b + 1, b + 1, a + 3, b + 3 });
		}
		Road->CreateMeshSection_LinearColor(z, V, I, N, UV, C, Tan, true);
		Road->SetMaterial(z, Surface(this, Tex[z], Cols[z], 1.f, z == 0 || z == 3 ? 340.f : 620.f, 0.f));
	}
}

void AStormWorld::BuildGuards()
{
	// Smooth, invisible edges so the bike never snags on scenery. The conduit has none: you can fall off it.
	for (float S = 100.f; S < Length(); S += 380.f)
	{
		if (ZoneAt(S) == EZone::Pipe) continue;
		const float L = HalfWidth(S) + Shoulder(S) + 10.f;
		Put(Guard, S, -L, -50.f, FVector(400, 40, 500));
		Put(Guard, S, L, -50.f, FVector(400, 40, 500));
	}
	Put(Guard, 60.f, 0.f, -50.f, FVector(40, 2600, 500));
	Put(Guard, Length() - 60.f, 0.f, -50.f, FVector(40, 2600, 500));
}

void AStormWorld::BuildCity()
{
	Put(Ground, Length() * 0.5f, 0.f, -4300.f, FVector(600000, 600000, 100));

	auto Street = [&](float From, float To)
	{
		for (float Side : { -1.f, 1.f })
		{
			for (float S = From; S < To - 500.f;)
			{
				const float W = Rng.FRandRange(620.f, 1050.f), Mid = S + W * 0.5f;
				const float L = HalfWidth(Mid) + Shoulder(Mid) + 40.f;
				// The left side opens up now and then, looking over the lower city.
				if (Side < 0.f && Rng.FRand() < 0.3f)
				{
					Put(Trim, Mid, -L, 0.f, FVector(W, 40.f, 95.f));
				}
				else
				{
					Building(Mid, Side, L, W - 20.f, Rng.FRandRange(700.f, Side > 0 ? 2500.f : 1500.f), -4200.f);
				}
				// Stalls with cloth awnings on the pavement.
				if (Rng.FRand() < 0.6f)
				{
					const float X = Mid + Rng.FRandRange(-120, 120), Y = (L - 150.f) * Side;
					const float Turn = Side > 0.f ? 0.f : 180.f;
					Stalls.Add(FVector2f(X, Y));
					Put(Stall, X, Y, 0.f, FVector(260, 90, 104), Turn);
					Put((EGroup)(Awning0 + Rng.RandRange(0, 2)), X, Y - 30.f * Side, 222.f, FVector(330, 240, 44), Turn, 0.f, -8.f);
					for (float O : { -150.f, 150.f }) Put(Metal, X + O, Y - 130.f * Side, 0.f, FVector(7, 7, 235));
				}
				// Hanging signs.
				if (Rng.FRand() < 0.45f)
				{
					const float Z = Rng.FRandRange(420, 640), At = Mid + W * 0.3f, Y = (L - 130.f) * Side;
					Put(Sign, At, Y, Z, FVector(16, 217, 99));
					if (Rng.FRand() < 0.35f) Put(Glow, At - 7.f, Y, Z + 10.f, FVector(3, 190, 58));
				}
				S += W;
			}
		}
		for (float S = From + 400.f; S < To; S += Rng.FRandRange(900.f, 1500.f))
		{
			const float W = 2.f * (HalfWidth(S) + Shoulder(S));
			for (int32 k = 0; k < 3; ++k) Put(Cable, S + k * 60.f, 0.f, 700.f + k * 55.f, FVector(4, W + 200, 4), Rng.FRandRange(-9, 9));
			if (Rng.FRand() < 0.55f) Put((EGroup)(Canopy0 + Rng.RandRange(0, 2)), S, Rng.FRandRange(-250, 250), 640.f, FVector(420, W * 0.55f, 75), 0.f, 0.f, Rng.FRandRange(-5, 5));
		}
	};
	Street(300.f, ZoneEnd[0] - 200.f);
	Street(ZoneEnd[2] + 900.f, ZoneEnd[3] - 500.f);

	// The lower city, stacked up out of the haze on both sides.
	for (int32 i = 0; i < 520; ++i)
	{
		const float S = Rng.FRandRange(0.f, Length()), Side = Rng.FRand() < 0.6f ? -1.f : 1.f;
		const float Lat = Side * Rng.FRandRange(5500.f, 26000.f);
		const EZone Z = ZoneAt(S);
		if (Z == EZone::Dam && Side > 0) continue;
		const FVector Size(Rng.FRandRange(900, 2400), Rng.FRandRange(900, 2400), Rng.FRandRange(1500, 4700));
		// Squared up to the world so the painted-on windows line up with the walls.
		FVector At, Along, Right;
		Sample(S, At, Along, Right);
		Rng.FRandRange(-25, 25);
		Put((EGroup)(Far0 + Rng.RandRange(0, 1)), S, Lat, -4200.f, Size, -Along.Rotation().Yaw);
		if (i % 2) Put(Trim, S, Lat, -4200.f + Size.Z, FVector(Size.X * 0.4f, Size.Y * 0.4f, 350.f));
	}
	// Cranes on the skyline.
	for (int32 i = 0; i < 9; ++i)
	{
		const float S = 9000.f + i * 21000.f, Lat = -9000.f - (i % 3) * 4000.f;
		Put(Metal, S, Lat, -4200.f, FVector(150, 150, 9500));
		Put(Metal, S, Lat + 1100.f, 5200.f, FVector(110, 5200, 130), i * 23.f);
	}
}

void AStormWorld::BuildHall()
{
	const float From = ZoneEnd[0], To = ZoneEnd[1];
	// Entrance portal.
	Put(Wall3, From + 100.f, 0.f, 900.f, FVector(300, 2600, 700));
	Put(Glow, From - 60.f, 0.f, 1080.f, FVector(12, 900, 130));
	int32 k = 0;
	for (float S = From + 200.f; S < To - 100.f; S += 400.f, ++k)
	{
		const float L = HalfWidth(S) + Shoulder(S) + 60.f;
		for (float Side : { -1.f, 1.f })
		{
			Put(Wall3, S, (L + 60.f) * Side, -100.f, FVector(410, 120, 760));
			Put(Wall3, S, L * 0.80f * Side, 700.f, FVector(410, 60, 420), 0.f, 0.f, 48.f * -Side);
			Put(Pipe, S, (L - 30.f) * Side, 330.f, FVector(70, 70, 410), 0.f, 90.f);
			Put(Cloth0, S, (L - 4.f) * Side, 120.f, FVector(410, 8, 26));
			Put(Metal, S, (L - 8.f) * Side, 0.f, FVector(40, 40, 700));
			if (Rng.FRand() < 0.3f) Put(Pipe, S, (L - 10.f) * Side, 420.f, FVector(190, 190, 90), 0.f, 0.f, 90.f);
		}
		Put(Wall3, S, 0.f, 1040.f, FVector(410, L * 1.25f, 60));
		Put(Metal, S, 0.f, 1000.f, FVector(35, L * 1.4f, 40));
		if (k % 2 == 0)
		{
			for (float Side : { -1.f, 1.f }) Put(Glow, S, 330.f * Side, 930.f, FVector(170, 26, 14));
		}
		if (k % 5 == 2) AddLight(S, 0.f, 820.f, FLinearColor(1.f, .72f, .42f), 9.f, 2600.f);
	}
	// Rails set into the floor.
	for (float S = From; S < To; S += 390.f) for (float Y : { -210.f, -65.f }) Put(Metal, S, Y, -9.f, FVector(400, 9, 11));
}

void AStormWorld::BuildPipe()
{
	const float From = ZoneEnd[1], To = ZoneEnd[2];
	int32 k = 0;
	for (float S = From + 200.f; S < To; S += 380.f, ++k)
	{
		const float H = HalfWidth(S);
		Put(Pipe, S, 0.f, -610.f, FVector(520, 520, 400), 0.f, 90.f);
		Put(Pipe, S, H + 480.f, 180.f, FVector(260, 260, 400), 0.f, 90.f);
		if (k % 2 == 0) for (float Side : { -1.f, 1.f }) Put(Glow, S, (H - 12.f) * Side, 0.f, FVector(60, 10, 12));
		if (k % 3 == 0)
		{
			Put(Metal, S, 0.f, -4200.f, FVector(160, 700, 3900));
			for (float Side : { -1.f, 1.f }) Put(Metal, S, (H + 140.f) * Side, -400.f, FVector(45, 45, 1250));
			Put(Metal, S, 0.f, 830.f, FVector(45, 2.f * H + 330.f, 45));
			Put(Metal, S, 0.f, -100.f, FVector(45, 2.f * H + 330.f, 40));
			Put(Glow, S, 0.f, 800.f, FVector(30, 160, 20));
		}
		// Ore buckets on an overhead line.
		if (k % 4 == 1) { Put(Barrel, S, -H - 700.f, 500.f, FVector(300, 200, 170)); Put(Cable, S, -H - 700.f, 670.f, FVector(8, 8, 330)); }
	}
	for (float S = From; S < To; S += 400.f) Put(Cable, S, -HalfWidth(S) - 700.f, 1000.f, FVector(405, 10, 10));
}

void AStormWorld::BuildDam()
{
	const float From = ZoneEnd[3];
	const float End = Length();
	FVector P, T, R;
	Put(Water, From + 26000.f, 41200.f, -1500.f, FVector(90000, 80000, 60));
	for (float S = From + 100.f; S < End; S += 380.f)
	{
		const float L = HalfWidth(S) + Shoulder(S);
		Put(Wall1, S, 0.f, -4200.f, FVector(400, 2.f * L - 20.f, 4070));
		for (float Side : { -1.f, 1.f }) Put(Trim, S, (L + 20.f) * Side, -200.f, FVector(400, 60, 300));
	}
	auto Spot = [this](float S) { FVector A, B, C; Sample(S, A, B, C); return FTransform(FRotator(0.f, B.Rotation().Yaw, 0.f), A); };
	int32 k = 0;
	for (float S = From + 900.f; S < BeaconS() - 600.f; S += 2400.f, ++k)
	{
		const float Side = k % 2 ? 1.f : -1.f, L = HalfWidth(S) + 30.f;
		Put(LampPost, S, (L - 78.f) * Side, 0.f, FVector(68, 191, 627), Side > 0.f ? 180.f : 0.f);
		AddLight(S, (L - 150.f) * Side, 560.f, FLinearColor(1.f, .62f, .3f), 5.f, 1500.f);
		if (k % 2) { Put(Wall3, S + 900.f, 1450.f, -4200.f, FVector(660, 660, 3700)); Pending[DamTower].Add(FTransform(Spot(S + 900.f).GetRotation(), Spot(S + 900.f).TransformPosition(FVector(0, 1450.f, 0)))); }
	}
	// The beacon: an arched gate at the end of the dam, crowned with a bowed wall of lamps.
	const FTransform Gate = Spot(GateS());
	Pending[Beacon].Add(Gate);
	for (float Side : { -1.f, 1.f })
	{
		Put(Wall3, GateS(), 1640.f * Side, -4200.f, FVector(1100, 1000, 3800));
		Put(Guard, GateS(), 1640.f * Side, 0.f, FVector(1130, 1030, 1500));
	}
	for (int32 y = 0; y < 24; ++y) for (int32 z = 0; z < 5; ++z)
	{
		const float Y = -2250.f + 187.5f * (y + 0.5f), Bow = -330.f - 150.f * (1.f - FMath::Square(Y / 2250.f));
		Pending[Lamp].Add(FTransform(FQuat::Identity, FVector(Bow + 20.f, Y, 1941.f + z * 182.f)) * Gate);
		// Lamps catch in a ripple from the middle outwards.
		LampDelay.Add(0.15f + FMath::Abs(Y) / 2250.f * 1.5f + FMath::Abs(z - 2) * 0.09f + Rng.FRandRange(0.f, 0.22f));
	}
	Pending[Lens].Add(FTransform(FVector(0, 0, 3930.f)) * Gate);

	// Two beams turning in the lantern once it is lit.
	BeamPivot = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
	BeamPivot->ComponentTags.Add(GenTag);
	BeamPivot->SetMobility(EComponentMobility::Movable);
	BeamPivot->SetupAttachment(RootComponent);
	BeamPivot->SetRelativeTransform(FTransform(FVector(0, 0, 3930.f)) * Gate);
	BeamPivot->RegisterComponent();
	BeamMat = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Beam.M_Beam")), this);
	for (float Yaw : { 0.f, 180.f })
	{
		UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		M->ComponentTags.Add(GenTag);
		M->SetMobility(EComponentMobility::Movable);
		M->SetupAttachment(BeamPivot);
		M->SetRelativeRotation(FRotator(-2.5f, Yaw, 0.f));
		M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/StormRun/Meshes/SM_Beam.SM_Beam")));
		M->SetMaterial(0, BeamMat);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(false);
		M->RegisterComponent();
	}

	Sample(GateS() - 2300.f, P, T, R);
	BeaconLight = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	BeaconLight->ComponentTags.Add(GenTag);
	BeaconLight->SetMobility(EComponentMobility::Movable);
	BeaconLight->SetupAttachment(RootComponent);
	BeaconLight->SetRelativeLocation(P + FVector(0, 0, 1900.f));
	BeaconLight->bUseInverseSquaredFalloff = false;
	BeaconLight->SetCastShadows(false);
	BeaconLight->SetLightColor(FLinearColor(1.f, .7f, .35f));
	BeaconLight->SetAttenuationRadius(11000.f);
	BeaconLight->SetIntensity(0.f);
	BeaconLight->RegisterComponent();
}

void AStormWorld::BuildObstacles()
{
	auto RampAt = [&](float S, float Lat, float Width)
	{
		// A plank wedge: its low edge starts under the road surface.
		const float Len = 1000.f, Deg = 9.f;
		Put(Ramp, S, Lat, FMath::Sin(FMath::DegreesToRadians(Deg)) * Len * 0.5f - 45.f, FVector(Len, Width, 40), 0.f, Deg);
	};
	RampAt(24000.f, 80.f, 620.f);
	RampAt(ZoneEnd[3] + 12500.f, 0.f, 1500.f);

	auto Clutter = [&](float From, float To, float Gap)
	{
		for (float S = From; S < To; S += Rng.FRandRange(Gap * 0.7f, Gap * 1.3f))
		{
			// Keep the run-up and landing of each jump clear.
			if (FMath::IsWithin(S, 21000.f, 28500.f) || FMath::IsWithin(S, ZoneEnd[3] + 9500.f, ZoneEnd[3] + 17500.f)) continue;
			// Loose cargo stays in the middle, clear of the truck lanes.
			const float H = LaneLat(S) - 122.f - 95.f;
			if (Rng.FRand() < 0.5f)
			{
				const float Lat = Rng.FRandRange(-H, H - 50.f);
				Block(Barrel, S, Lat, FVector(70, 70, 100), 45.f, false);
				if (Rng.FRand() < 0.6f) Block(Barrel, S + 80.f, Lat + 50.f, FVector(70, 70, 100), 45.f, false);
			}
			else
			{
				const float Lat = Rng.FRandRange(-H, H);
				Block(Crate, S, Lat, FVector(130, 130, 110), 85.f, false, Rng.FRandRange(0, 45));
				Put(Crate, S, Lat, 110.f, FVector(80, 80, 70), 20.f);
			}
		}
	};
	Clutter(6000.f, ZoneEnd[0] - 1500.f, 2900.f);
	Clutter(ZoneEnd[0] + 2500.f, ZoneEnd[1] - 7000.f, 2900.f); // leave a clear run-up to the conduit
	Clutter(ZoneEnd[2] + 3000.f, ZoneEnd[3] - 2000.f, 3100.f);
	Clutter(ZoneEnd[3] + 2500.f, BeaconS() - 4000.f, 4800.f);

	// Two lanes of traffic. The gap in the dam stretch leaves the big jump clear.
	AddTrucks(3000.f, ZoneEnd[1] - 2500.f, 8500.f);
	AddTrucks(ZoneEnd[2] + 3000.f, ZoneEnd[3] + 7000.f, 8500.f);
	AddTrucks(ZoneEnd[3] + 19000.f, BeaconS() - 4500.f, 8500.f);

	// A crane boom hanging low over the steps.
	BoomS = ZoneEnd[3] - 9000.f;
	Put(Cloth0, BoomS, 0.f, 330.f, FVector(110, 2600, 90));
	Put(Metal, BoomS, 0.f, 430.f, FVector(60, 2600, 30));
	Put(Cloth0, BoomS, HalfWidth(BoomS) + 420.f, 0.f, FVector(300, 260, 700));

	for (int32 i = 0; i < 170; ++i)
	{
		Specks.Add(FVector(Rng.FRandRange(-3000, 3000), Rng.FRandRange(-3000, 3000), Rng.FRandRange(-300, 900)));
		Pending[Dust].Add(FTransform(FQuat::Identity, FVector(0, 0, -100000.f), FVector(0.001f)));
	}
}

void AStormWorld::Flush()
{
	const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* Ball = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	// Tex set: textured scenery block. Tex null and Mesh starting with SM_: a Blender model, C colours its Main slot. Otherwise flat colour.
	struct FLook { EGroup G; const TCHAR* Mesh; FLinearColor C; const TCHAR* Tex; float Rough, Tile, Dust, Emissive; bool bSolid, bShadow; float Cull; };
	const FLook Looks[] = {
		{ Wall0, Cube, {.36f,.205f,.125f}, TEXT("Plaster"), 1, 520, .3f, 0, false, true, 0 }, { Wall1, Cube, {.44f,.315f,.205f}, TEXT("Plaster"), 1, 610, .3f, 0, false, true, 0 },
		{ Wall2, Cube, {.185f,.235f,.205f}, TEXT("Plaster"), 1, 560, .3f, 0, false, true, 0 }, { Wall3, Cube, {.225f,.175f,.14f}, TEXT("Concrete"), 1, 700, .25f, 0, false, true, 0 },
		{ Far0, Cube, {.36f,.23f,.15f}, TEXT("Facade"), 1, 1300, 1, 0, false, true, 0 }, { Far1, Cube, {.27f,.235f,.19f}, TEXT("Facade"), 1, 1440, 1, 0, false, true, 0 },
		{ Window, TEXT("SM_Window"), {}, nullptr, 0, 0, 0, 0, false, false, 26000 }, { WindowLit, TEXT("SM_Window"), {}, nullptr, 0, 0, 0, 1, false, false, 0 },
		{ Shop, TEXT("SM_Shop"), {}, nullptr, 0, 0, 0, 0, false, false, 26000 }, { ShopLit, TEXT("SM_Shop"), {}, nullptr, 0, 0, 0, 1, false, false, 0 },
		{ Glow, Cube, {1.f,.55f,.2f}, nullptr, .5f, 0, 0, 5, false, false, 0 }, { Trim, Cube, {.28f,.205f,.15f}, TEXT("Concrete"), 1, 420, .35f, 0, false, false, 0 },
		{ Metal, Cube, {.12f,.085f,.065f}, TEXT("Metal"), 1, 260, .2f, 0, false, true, 0 },
		{ Awning0, TEXT("SM_Awning"), {.36f,.045f,.03f}, nullptr, 0, 0, 0, 0, false, true, 20000 }, { Awning1, TEXT("SM_Awning"), {.42f,.25f,.075f}, nullptr, 0, 0, 0, 0, false, true, 20000 }, { Awning2, TEXT("SM_Awning"), {.085f,.18f,.185f}, nullptr, 0, 0, 0, 0, false, true, 20000 },
		{ Canopy0, TEXT("SM_Canopy"), {.36f,.045f,.03f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Canopy1, TEXT("SM_Canopy"), {.42f,.25f,.075f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Canopy2, TEXT("SM_Canopy"), {.085f,.18f,.185f}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Cloth0, Cube, {.38f,.045f,.03f}, TEXT("Cloth"), 1, 120, 0, 0, false, true, 0 }, { Cloth1, Cube, {.44f,.27f,.08f}, TEXT("Cloth"), 1, 120, 0, 0, false, true, 0 }, { Cloth2, Cube, {.09f,.19f,.20f}, TEXT("Cloth"), 1, 120, 0, 0, false, true, 0 },
		{ Crate, TEXT("SM_Crate"), {.27f,.155f,.075f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Barrel, TEXT("SM_Barrel"), {.27f,.055f,.03f}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Pipe, Cyl, {.20f,.115f,.075f}, TEXT("Metal"), .9f, 380, .25f, 0, false, true, 0 }, { Cable, Cube, {.02f,.02f,.02f}, nullptr, .9f, 0, 0, 0, false, false, 22000 },
		{ Guard, Cube, {}, nullptr, 1, 0, 0, 0, true, false, 0 }, { Ramp, Cube, {.30f,.18f,.09f}, TEXT("Wood"), 1, 260, .15f, 0, true, true, 0 },
		{ Jacket, TEXT("SM_PersonJacket"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Robe, TEXT("SM_PersonRobe"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Porter, TEXT("SM_PersonPorter"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ ArmUpper, TEXT("SM_ArmUpper"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { ArmLower, TEXT("SM_ArmLower"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ LegUpper, TEXT("SM_LegUpper"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { LegLower, TEXT("SM_LegLower"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Foot, TEXT("SM_Foot"), {}, nullptr, 0, 0, 0, 0, false, false, 0 },
		{ Head0, TEXT("SM_HeadJacketA"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Head1, TEXT("SM_HeadRobeA"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Head2, TEXT("SM_HeadPorterA"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Head3, TEXT("SM_HeadJacketB"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Head4, TEXT("SM_HeadRobeB"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Head5, TEXT("SM_HeadPorterB"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ HeadFar0, TEXT("SM_HeadJacketAFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { HeadFar1, TEXT("SM_HeadRobeAFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { HeadFar2, TEXT("SM_HeadPorterAFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { HeadFar3, TEXT("SM_HeadJacketBFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { HeadFar4, TEXT("SM_HeadRobeBFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { HeadFar5, TEXT("SM_HeadPorterBFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ HandL, TEXT("SM_HandL"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { HandR, TEXT("SM_HandR"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { HandLFar, TEXT("SM_HandLFar"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { HandRFar, TEXT("SM_HandRFar"), {}, nullptr, 0, 0, 0, 0, false, false, 0 },
		{ Beacon, TEXT("SM_Beacon"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Lens, TEXT("SM_BeaconLens"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { DamTower, TEXT("SM_DamTower"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Dust, Cube, {.85f,.42f,.17f}, nullptr, 1, 0, 0, .35f, false, false, 0 }, { Lamp, TEXT("SM_BeaconLamp"), {}, nullptr, 0, 0, 0, 0, false, false, 0 },
		{ Ground, Cube, {.30f,.195f,.125f}, TEXT("Street"), 1, 2600, 0, 0, false, false, 0 }, { Water, Cube, {.05f,.07f,.075f}, nullptr, .08f, 0, 0, 0, false, false, 0 },
		{ Balcony, TEXT("SM_Balcony"), {}, nullptr, 0, 0, 0, 0, false, true, 22000 }, { AirCon, TEXT("SM_AirCon"), {.42f,.36f,.28f}, nullptr, 0, 0, 0, 0, false, false, 15000 },
		{ Stall, TEXT("SM_Stall"), {.33f,.06f,.035f}, nullptr, 0, 0, 0, 0, false, true, 18000 }, { Tank, TEXT("SM_WaterTank"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Sign, TEXT("SM_Sign"), {.10f,.16f,.15f}, nullptr, 0, 0, 0, 0, false, true, 24000 },
		{ Truck0, TEXT("SM_Truck"), {.105f,.15f,.125f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Truck1, TEXT("SM_Truck"), {.36f,.20f,.07f}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ TruckWheel, TEXT("SM_TruckWheel"), {}, nullptr, 0, 0, 0, 0, false, true, 14000 },
		{ LampPost, TEXT("SM_LampPost"), {.055f,.05f,.045f}, nullptr, 0, 0, 0, 0, false, true, 0 } };
	check(UE_ARRAY_COUNT(Looks) == GroupCount);

	Groups.SetNum(GroupCount);
	for (const FLook& L : Looks)
	{
		const int32 g = L.G;
		const bool bModel = FCString::Strncmp(L.Mesh, TEXT("SM_"), 3) == 0;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->ComponentTags.Add(GenTag);
		C->SetupAttachment(RootComponent);
		C->SetMobility(EComponentMobility::Movable);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, bModel ? *FString::Printf(TEXT("/Game/StormRun/Meshes/%s.%s"), L.Mesh, L.Mesh) : L.Mesh);
		if (!Mesh) { UE_LOG(LogTemp, Error, TEXT("STORM missing model %s"), L.Mesh); continue; }
		C->SetStaticMesh(Mesh);
		if (bModel)
		{
			const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
			for (int32 m = 0; m < Slots.Num(); ++m)
			{
				const FName Slot = Slots[m].MaterialSlotName;
				const int32 Which = g < Jacket || g > HandRFar ? -1 : Slot == TEXT("Main") ? 0 : Slot == TEXT("Trousers") || (Slot == TEXT("Scarf") && g != Jacket) ? 1 : Slot == TEXT("Skin") || Slot == TEXT("Lips") ? 2 : -1;
				if (Which >= 0)
				{
					UMaterialInstanceDynamic* P = Textured(this, TEXT("/Game/StormRun/Materials/M_Person.M_Person"), Which == 2 ? TEXT("Clean") : TEXT("Cloth"), Slot == TEXT("Lips") ? FLinearColor(.92f, .60f, .56f) : FLinearColor::White, Which == 2 ? 1.7f : 1.f, Which == 2 ? .22f : 1.f, Which == 2 ? 0.f : .15f, 0.f, 0.f);
					P->SetScalarParameterValue(TEXT("Which"), Which);
					C->SetMaterial(m, P);
				}
				else if (Slot == TEXT("Core")) C->SetMaterial(m, Textured(this, TEXT("/Game/StormRun/Materials/M_Lamp.M_Lamp"), TEXT("Clean"), FLinearColor(1.f, .60f, .24f), .35f, 1.f, 0.f, 0.f, g == Lens ? 26.f : 16.f));
				else C->SetMaterial(m, PartMaterial(this, Slot, &L.C, L.Emissive > 0.f));
			}
		}
		else
		{
			UMaterialInstanceDynamic* M = L.Tex ? Surface(this, L.Tex, L.C, L.Rough, L.Tile, L.Dust, g == Metal || g == Pipe ? .45f : 0.f) : Tint(L.C, L.Rough, L.Emissive);
			C->SetMaterial(0, M);
		}
		C->SetCastShadow(L.bShadow);
		C->SetCollisionProfileName(L.bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
		if (g == Guard) C->SetVisibility(false);
		if (L.Cull > 0.f) C->SetCullDistances(L.Cull * 0.85f, L.Cull);
		// Thin hollow models make poor distance fields and black out their own sky light.
		if (g >= Jacket && g <= HandRFar) C->NumCustomDataFloats = 9;
		if (g == Lamp || g == Lens) C->NumCustomDataFloats = 1;
		if (bModel || g == Dust) C->bAffectDistanceFieldLighting = false;
		C->RegisterComponent();
		C->AddInstances(Pending[g], false, true);
		Groups[g] = C;
		Pending[g].Reset();
	}
}

// ---------------------------------------------------------------- per-frame

void AStormWorld::BuildCrowd()
{
	auto Add = [this](float S, float Lat, float Speed, float Stand, EHabit Habit)
	{
		FWalker W{ S, Lat, S, Lat, Speed, Stand, Habit };
		W.Gait = Rng.FRand();
		W.Clock = Rng.FRandRange(0.f, 60.f);
		W.Facing = Speed ? (Speed > 0.f ? 0.f : 180.f) : Stand;
		Walkers.Add(W);
	};
	auto Fill = [&](float From, float To, int32 Count)
	{
		while (Count > 0)
		{
			const float S = Rng.FRandRange(From, To), Side = Rng.FRand() < 0.5f ? -1.f : 1.f, H = HalfWidth(S);
			// The free strip of pavement between the kerb and the fronts of the stalls.
			const float Kerb = H + 25.f, Inner = H + FMath::Max(Shoulder(S) - 190.f, 60.f), Dice = Rng.FRand();
			if (Dice < 0.62f)
			{
				Add(S, FMath::Lerp(Kerb, Inner, Rng.FRand()) * Side, Rng.FRandRange(75.f, 150.f) * (Rng.FRand() < 0.5f ? -1.f : 1.f), 0.f, EHabit::Walk);
				--Count;
			}
			else
			{
				// Two to four people stopped for a chat, facing each other.
				const int32 N = Rng.RandRange(2, 4);
				const float Turn = Rng.FRandRange(0.f, 360.f), Lat = FMath::Lerp(Kerb + 40.f, Inner - 20.f, Rng.FRand()) * Side;
				for (int32 k = 0; k < N; ++k)
				{
					const float A = Turn + 360.f * k / N + Rng.FRandRange(-14.f, 14.f), Rad = FMath::DegreesToRadians(A), Reach = N == 2 ? 46.f : 62.f;
					Add(S + FMath::Cos(Rad) * Reach, Lat + FMath::Sin(Rad) * Reach, 0.f, A + 180.f, k == 0 ? EHabit::Talk : (EHabit)Rng.RandRange(1, 3));
				}
				Count -= N;
			}
		}
	};
	// A keeper behind every stall and a customer or two in front.
	for (const FVector2f& T : Stalls)
	{
		const float Side = FMath::Sign(T.Y);
		Add(T.X + Rng.FRandRange(-60.f, 60.f), T.Y + 80.f * Side, 0.f, -90.f * Side, Rng.FRand() < 0.6f ? EHabit::Talk : EHabit::Fold);
		for (int32 k = Rng.RandRange(0, 2); k > 0; --k) Add(T.X + (k == 1 ? -55.f : 50.f) + Rng.FRandRange(-20.f, 20.f), T.Y - 82.f * Side, 0.f, 90.f * Side + Rng.FRandRange(-20.f, 20.f), (EHabit)Rng.RandRange(1, 2));
	}
	Fill(2200.f, ZoneEnd[0] - 600.f, 800);
	Fill(ZoneEnd[2] + 2500.f, ZoneEnd[3] - 500.f, 340);
	// People out in the roadway, who scatter when something comes.
	auto Road = [&](float From, float To, int32 Count)
	{
		while (Count-- > 0)
		{
			const float S = Rng.FRandRange(From, To), Side = Rng.FRand() < 0.5f ? -1.f : 1.f, H = HalfWidth(S);
			Add(S, Side * Rng.FRandRange(H * 0.35f, H), Rng.FRandRange(80.f, 150.f) * (Rng.FRand() < 0.5f ? -1.f : 1.f), 0.f, EHabit::Walk);
		}
	};
	Road(3500.f, ZoneEnd[0] - 600.f, 130);
	Road(ZoneEnd[2] + 2500.f, ZoneEnd[3] - 500.f, 50);
	// Dam hands along the parapet, and a small crowd waiting for the light.
	for (int32 i = 0; i < 34; ++i)
	{
		const float S = Rng.FRandRange(ZoneEnd[3] + 500.f, BeaconS() - 1500.f), Side = Rng.FRand() < 0.5f ? -1.f : 1.f, Lat = (HalfWidth(S) - Rng.FRandRange(15.f, 60.f)) * Side;
		if (i % 2) Add(S, Lat, 0.f, Rng.FRandRange(0.f, 360.f), (EHabit)Rng.RandRange(1, 3)); else Add(S, Lat, Rng.FRandRange(70.f, 120.f), 0.f, EHabit::Walk);
	}
	for (int32 i = 0; i < 44; ++i)
	{
		const float Side = i % 2 ? 1.f : -1.f;
		Add(BeaconS() + Rng.FRandRange(300.f, 5200.f), Side * Rng.FRandRange(330.f, 720.f), 0.f, Rng.FRandRange(-25.f, 25.f), (EHabit)Rng.RandRange(1, 3));
	}
	// In order along the route, so neighbours never share a set of body parts.
	Walkers.Sort([](const FWalker& A, const FWalker& B) { return A.HomeS < B.HomeS; });
	SlotOwner.Init(INDEX_NONE, CrowdPool);
	const FTransform Nowhere(FQuat::Identity, FVector(0, 0, -100000.f), FVector(0.001f));
	for (int32 G : { (int32)Jacket, (int32)Robe, (int32)Porter }) Pending[G].Init(Nowhere, CrowdPool / 3);
	for (int32 G : { (int32)ArmUpper, (int32)ArmLower, (int32)LegUpper, (int32)LegLower, (int32)Foot }) Pending[G].Init(Nowhere, CrowdPool * 2);
	for (int32 G = Head0; G <= HeadFar5; ++G) Pending[G].Init(Nowhere, CrowdPool / 6);
	for (int32 G = HandL; G <= HandRFar; ++G) Pending[G].Init(Nowhere, CrowdPool);
}

void AStormWorld::UpdateCrowd(float Dt, float BikeS, float BikeLat, float BikeSpeed)
{
	if (!Groups.Num() || !Walkers.Num()) return;
	constexpr float Behind = 2200.f, Far = 17500.f, Thigh = 41.f, Shin = 38.f, HipZ = 88.f;
	static const FLinearColor Cloth[] = { {.17f,.105f,.065f}, {.075f,.105f,.12f}, {.30f,.22f,.13f}, {.24f,.055f,.035f}, {.10f,.12f,.07f}, {.36f,.29f,.21f}, {.055f,.05f,.055f}, {.33f,.17f,.05f}, {.13f,.19f,.19f}, {.20f,.15f,.12f} };
	static const FLinearColor Legs[] = { {.06f,.05f,.045f}, {.11f,.085f,.06f}, {.05f,.065f,.085f}, {.17f,.13f,.09f}, {.085f,.09f,.065f} };
	static const FLinearColor Skins[] = { {.42f,.26f,.175f}, {.31f,.18f,.115f}, {.15f,.082f,.052f}, {.48f,.32f,.225f}, {.23f,.125f,.078f} };

	const FTransform Nowhere(FQuat::Identity, FVector(0, 0, -100000.f), FVector(0.001f));
	TArray<FTransform> Torso[3], Part[5], Heads[12], Hands[4];
	for (auto& X : Heads) X.Init(Nowhere, CrowdPool / 6);
	for (auto& X : Hands) X.Init(Nowhere, CrowdPool);
	for (auto& X : Torso) X.Init(Nowhere, CrowdPool / 3);
	for (auto& X : Part) X.Init(Nowhere, CrowdPool * 2);
	bool bRecolour = false;
	int32 First = INDEX_NONE, Last = INDEX_NONE;
	CrowdShown = 0;

	for (int32 i = 0; i < Walkers.Num(); ++i)
	{
		FWalker& W = Walkers[i];
		const float Ahead = W.HomeS - BikeS;
		if (Ahead < -Behind || Ahead > Far) continue;
		if (First == INDEX_NONE) First = i;
		Last = i;
		if (i - First >= CrowdPool) continue;
		++CrowdShown;
		W.Clock += Dt;

		// ---- where they are going
		const float Gap = W.S - BikeS;
		bool bRun = false;
		if (BikeSpeed > 300.f && Gap > -250.f && Gap < BikeSpeed * 0.95f && FMath::Abs(W.Lat - BikeLat) < 235.f)
		{
			W.Dodge = W.Lat > BikeLat ? 430.f : -430.f;
			bRun = true;
		}
		for (const FTruck& T : Trucks)
		{
			const float Off = (W.S - T.S) * T.Dir;
			if (Off > -420.f && Off < 1500.f && FMath::Abs(W.Lat - T.Lat) < 185.f) { W.Dodge = 330.f * T.Dir; bRun = true; }
		}
		if (!bRun) W.Dodge = FMath::FInterpTo(W.Dodge, 0.f, Dt, 3.f);
		// Strollers turn back at the end of their beat.
		if (W.Speed != 0.f && FMath::Abs(W.S - W.HomeS) > 1100.f) W.Speed = FMath::Abs(W.Speed) * (W.S > W.HomeS ? -1.f : 1.f);
		const float Home = W.HomeLat - W.Lat, HomeAlong = W.Speed != 0.f ? 0.f : W.HomeS - W.S;
		float Along = W.Speed + (FMath::Abs(HomeAlong) > 12.f ? FMath::Clamp(HomeAlong, -95.f, 95.f) : 0.f), Across = FMath::Abs(Home) > 12.f ? FMath::Clamp(Home * 0.8f, -95.f, 95.f) : 0.f;
		if (FMath::Abs(W.Dodge) > 60.f) { Along *= 0.35f; Across = W.Dodge; }
		const float Wish = FMath::Sqrt(Along * Along + Across * Across);
		W.Pace = FMath::FInterpTo(W.Pace, Wish, Dt, bRun ? 9.f : 4.f);
		if (W.Pace < 3.f) W.Pace = 0.f;

		// ---- turn first, then step off in the direction they face
		const float Aim = Wish > 20.f ? FMath::RadiansToDegrees(FMath::Atan2(Across, Along)) : W.Stand;
		const float Swing = FMath::FindDeltaAngleDegrees(W.Facing, Aim);
		W.Facing += FMath::Clamp(Swing * FMath::Min(1.f, Dt * (bRun ? 14.f : 5.f)), -540.f * Dt, 540.f * Dt);
		const float Step = W.Pace * FMath::Clamp(FMath::Cos(FMath::DegreesToRadians(Swing)), 0.f, 1.f), Rad = FMath::DegreesToRadians(W.Facing);
		W.S += FMath::Cos(Rad) * Step * Dt;
		const float Edge = HalfWidth(W.HomeS) + FMath::Max(Shoulder(W.HomeS) - 45.f, -10.f);
		W.Lat = FMath::Clamp(W.Lat + FMath::Sin(Rad) * Step * Dt, -Edge, Edge);

		// ---- stride: planted feet move back exactly as fast as the body moves forward, so they never slide
		const float Run = FMath::Clamp((Step - 170.f) / 200.f, 0.f, 1.f), Move = FMath::Clamp(Step / 45.f, 0.f, 1.f);
		// Long coats take shorter, quicker steps.
		const bool bRobe = i % 3 == 1;
		const float Stride = FMath::Min(45.f + 0.6f * Step, 235.f) * (bRobe ? 0.72f : 1.f), Planted = FMath::Lerp(0.62f, 0.38f, Run), Reach = Stride * Planted * 0.5f * Move;
		const float Hash = FMath::Frac(i * 0.61803f), Size = 0.92f + 0.15f * Hash;
		W.Gait = FMath::Frac(W.Gait + Step * Dt / (Stride * Size));
		const float Sink = FMath::Min(Thigh + Shin - FMath::Sqrt(FMath::Max(FMath::Square(77.5f) - Reach * Reach, 1.f)), 13.f);
		const float Dip = (Sink * (0.62f + 0.38f * FMath::Cos(W.Gait * 4.f * PI))) * Move + 0.8f * (1.f - Move);
		const float Hip = HipZ - Dip;

		const float Tall = Size * FMath::Clamp((Far - Ahead) / 1200.f, 0.01f, 1.f);
		FVector P, T, R;
		Sample(W.S, P, T, R);
		const FTransform Root(FRotator(0.f, T.Rotation().Yaw + W.Facing, 0.f), P + R * W.Lat, FVector(Tall));
		const int32 Slot = i % CrowdPool;

		// ---- body: leans into a run, sways over the standing foot, shoulders turn against the hips
		const float Beat = W.Gait * 2.f * PI, Idle = 1.f - Move;
		const FQuat Chest = FRotator(-(2.f * Move + 13.f * Run) + Idle * 1.2f * FMath::Sin(W.Clock * 0.9f), Move * 6.f * FMath::Cos(Beat) + Idle * 7.f * FMath::Sin(W.Clock * 0.43f + Hash * 9.f), Move * 1.8f * FMath::Sin(Beat) + Idle * 1.6f * FMath::Sin(W.Clock * 0.6f)).Quaternion();
		const FVector Pelvis(0.f, Move * 1.8f * FMath::Sin(Beat) + Idle * 1.5f * FMath::Sin(W.Clock * 0.6f), Hip);
		Torso[Slot % 3][Slot / 3] = FTransform(Chest, Pelvis) * Root;

		// ---- head: watches the bike go by when it is close, otherwise glances about
		const bool bNear = FMath::Abs(Gap) < 2600.f;
		const float ToBike = FMath::FindDeltaAngleDegrees(W.Facing, FMath::RadiansToDegrees(FMath::Atan2(BikeLat - W.Lat, BikeS - W.S)));
		const bool bNotice = Gap < 2400.f && Gap > -1500.f && FMath::Abs(ToBike) < 115.f && !bRun;
		const float Glance = Idle * 16.f * FMath::Sin(W.Clock * 0.7f + Hash * 20.f) + 7.f * FMath::Sin(W.Clock * 0.37f + Hash * 11.f);
		W.Look = FMath::FInterpTo(W.Look, bNotice ? FMath::Clamp(ToBike, -68.f, 68.f) : Glance, Dt, 5.f);
		const FQuat HeadQ = FQuat::Slerp(Chest, FQuat::Identity, 0.75f) * FRotator(W.Habit == EHabit::Talk ? Idle * 3.f * FMath::Sin(W.Clock * 2.3f) : 0.f, W.Look, 0.f).Quaternion();
		Heads[Slot % 6 + (bNear ? 0 : 6)][Slot / 6] = FTransform(HeadQ, Pelvis + Chest.RotateVector(FVector(0.f, 0.f, 58.f))) * Root;

		for (int32 k = 0; k < 2; ++k)
		{
			const float Side = k ? 1.f : -1.f, Phase = FMath::Frac(W.Gait + 0.5f * k);
			float FootX, Lift, Tip;
			if (Phase < Planted)
			{
				const float U = Phase / Planted, Heel = FMath::SmoothStep(0.62f, 1.f, U);
				FootX = Reach * (1.f - 2.f * U);
				Lift = 7.f * Heel * Move;
				Tip = (-32.f * Heel + 13.f * (1.f - FMath::SmoothStep(0.f, 0.16f, U))) * Move;
			}
			else
			{
				const float U = (Phase - Planted) / (1.f - Planted), E = U * U * (3.f - 2.f * U);
				FootX = Reach * (2.f * E - 1.f);
				Lift = (FMath::Lerp(9.f, 30.f, Run) * FMath::Sin(PI * U) + 7.f * (1.f - E)) * Move;
				Tip = FMath::Lerp(-32.f, 13.f, E) * Move;
			}
			// Two-bone leg from hip to ankle, knee forward.
			const FVector HipAt = Pelvis + FVector(0.f, 8.5f * Side, -1.f);
			const float Dx = FootX - HipAt.X, Dz = HipAt.Z - (9.f + Lift), D = FMath::Clamp(FMath::Sqrt(Dx * Dx + Dz * Dz), 20.f, Thigh + Shin - 0.4f);
			const float Bend = FMath::Acos((Thigh * Thigh + D * D - Shin * Shin) / (2.f * Thigh * D)), Knee = PI - FMath::Acos((Thigh * Thigh + Shin * Shin - D * D) / (2.f * Thigh * Shin));
			const float A1 = FMath::Atan2(Dx, Dz) + Bend, A2 = A1 - Knee;
			const FVector KneeAt = HipAt + FVector(FMath::Sin(A1), 0.f, -FMath::Cos(A1)) * Thigh, Ankle = KneeAt + FVector(FMath::Sin(A2), 0.f, -FMath::Cos(A2)) * Shin;
			const int32 At = Slot * 2 + k;
			// The coat hides the thighs, so leave them out rather than let them poke through.
			if (!bRobe) Part[2][At] = FTransform(FRotator(FMath::RadiansToDegrees(A1), 0.f, 0.f), HipAt) * Root;
			Part[3][At] = FTransform(FRotator(FMath::RadiansToDegrees(A2), 0.f, 0.f), KneeAt) * Root;
			Part[4][At] = FTransform(FRotator(Tip, Side * 6.f, 0.f), Ankle) * Root;

			// Arms swing against the legs; standing people talk with their hands, fold their arms or let them hang.
			float Arm = -FMath::Lerp(20.f, 42.f, Run) * FMath::Cos(Phase * 2.f * PI), Elbow = FMath::Lerp(16.f, 82.f, Run) + 9.f * FMath::Cos(Phase * 2.f * PI + PI), In = 0.f, Out = 5.f;
			float RestArm = 3.f, RestElbow = 12.f, RestIn = 0.f;
			if (W.Habit == EHabit::Talk && (k || Hash > 0.5f)) { const float G = W.Clock * 2.1f + k * 1.7f; RestArm = 22.f + 12.f * FMath::Sin(G); RestElbow = 72.f + 26.f * FMath::Sin(G * 1.37f + 1.f); RestIn = 14.f * FMath::Sin(G * 0.8f); }
			if (W.Habit == EHabit::Fold) { RestArm = 24.f + 5.f * k; RestElbow = 82.f; RestIn = 62.f; }
			Arm = FMath::Lerp(RestArm, Arm, Move); Elbow = FMath::Lerp(RestElbow, Elbow, Move); In = RestIn * Idle;
			const FQuat Upper = Chest * FRotator(Arm, 0.f, -Out * Side).Quaternion();
			const FQuat Lower = Upper * FRotator(0.f, -In * Side, 0.f).Quaternion() * FRotator(Elbow, 0.f, 0.f).Quaternion();
			const FVector Shoulder3 = Pelvis + Chest.RotateVector(FVector(0.f, 20.f * Side, 51.f)), ElbowAt = Shoulder3 + Upper.RotateVector(FVector(0.f, 0.f, -29.f));
			Part[0][At] = FTransform(Upper, Shoulder3) * Root;
			Part[1][At] = FTransform(Lower, ElbowAt) * Root;
			Hands[k + (bNear ? 0 : 2)][Slot] = FTransform(Lower * FRotator(5.f * Move, 0.f, 0.f).Quaternion(), ElbowAt + Lower.RotateVector(FVector(0.f, 0.f, -22.5f))) * Root;
		}

		if (SlotOwner[Slot] != i)
		{
			SlotOwner[Slot] = i;
			bRecolour = true;
			const FLinearColor& A = Cloth[(i * 7 + i / 10) % UE_ARRAY_COUNT(Cloth)];
			const FLinearColor& B = Legs[(i * 3 + i / 7) % UE_ARRAY_COUNT(Legs)];
			const FLinearColor& C = Skins[(i * 2 + i / 5) % UE_ARRAY_COUNT(Skins)];
			const float Data[9] = { A.R, A.G, A.B, B.R, B.G, B.B, C.R, C.G, C.B };
			Groups[Jacket + Slot % 3]->SetCustomData(Slot / 3, Data, false);
			for (int32 G = ArmUpper; G <= Foot; ++G) for (int32 k = 0; k < 2; ++k) Groups[G]->SetCustomData(Slot * 2 + k, Data, false);
			for (int32 k = 0; k < 2; ++k) Groups[Head0 + Slot % 6 + 6 * k]->SetCustomData(Slot / 6, Data, false);
			for (int32 G = HandL; G <= HandRFar; ++G) Groups[G]->SetCustomData(Slot, Data, false);
		}
	}
	if (First != INDEX_NONE) CrowdPeak = FMath::Max(CrowdPeak, Last - First + 1);
	for (int32 k = 0; k < 3; ++k) Groups[Jacket + k]->BatchUpdateInstancesTransforms(0, Torso[k], true, true, true);
	for (int32 k = 0; k < 5; ++k) Groups[ArmUpper + k]->BatchUpdateInstancesTransforms(0, Part[k], true, true, true);
	for (int32 k = 0; k < 12; ++k) Groups[Head0 + k]->BatchUpdateInstancesTransforms(0, Heads[k], true, true, true);
	for (int32 k = 0; k < 4; ++k) Groups[HandL + k]->BatchUpdateInstancesTransforms(0, Hands[k], true, true, true);
}

void AStormWorld::UpdateDust(float Dt, const FVector& Cam, float Storm)
{
	if (!bBuilt) return;
	const FVector Wind(2300.f, 1500.f, -60.f);
	const FQuat Q = Wind.ToOrientationQuat();
	TArray<FTransform> X;
	X.Reserve(Specks.Num());
	for (int32 i = 0; i < Specks.Num(); ++i)
	{
		FVector& D = Specks[i];
		D += Wind * Dt * (0.7f + 0.6f * (i % 7) / 7.f);
		// Wrap the cloud of specks around the camera.
		auto Wrap = [](double V, double C, double H) { return C + FMath::Fmod(FMath::Fmod(V - C + H, 2 * H) + 2 * H, 2 * H) - H; };
		D = FVector(Wrap(D.X, Cam.X, 3000), Wrap(D.Y, Cam.Y, 3000), Wrap(D.Z, Cam.Z + 200, 600));
		const bool bShow = Storm * Specks.Num() > i && FVector::DistSquared(D, Cam) > FMath::Square(350.f);
		X.Add(FTransform(Q, D, bShow ? FVector(.7f, .018f, .018f) : FVector(0.0001f)));
	}
	Groups[Dust]->BatchUpdateInstancesTransforms(0, X, true, true, true);
}

void AStormWorld::SetStorm(float A, float Time)
{
	const float Gust = 0.5f + 0.5f * FMath::Sin(Time * 0.7f) * FMath::Sin(Time * 0.31f + 1.f);
	FogNow = FMath::Lerp(0.022f, FMath::Lerp(0.5f, 0.85f, Gust), A * A);
	Fog->SetFogDensity(FogNow);
	Fog->SetFogHeightFalloff(FMath::Lerp(0.12f, 0.03f, A));
	Fog->SetStartDistance(FMath::Lerp(1500.f, 300.f, A));
	Fog->SetFogInscatteringColor(FMath::Lerp(FLinearColor(.50f, .27f, .13f), FLinearColor(.62f, .23f, .07f), A));
	Sun->SetIntensity(FMath::Lerp(9.f, 2.2f, A));
	Sun->SetLightColor(FMath::Lerp(FLinearColor(1.f, .70f, .42f), FLinearColor(1.f, .42f, .16f), A));
	Sky->SetIntensity(FMath::Lerp(2.3f, 1.1f, A));
	Post->Settings.bOverride_SceneColorTint = true;
	Post->Settings.SceneColorTint = FMath::Lerp(FLinearColor(1.f, .95f, .88f), FLinearColor(1.f, .84f, .68f), A);
}

void AStormWorld::LightBeacon()
{
	LitTime = 0.f;
}

void AStormWorld::UpdateBeacon(float Dt)
{
	if (LitTime < 0.f || !Groups.Num()) return;
	const bool bCatching = LitTime < 3.f;
	LitTime += Dt;
	auto Glow = [this](float Delay)
	{
		// Each lamp spits, flares, then settles.
		const float T = LitTime - Delay;
		if (T <= 0.f) return 0.f;
		return T < 0.12f ? 0.6f : T < 0.2f ? 0.1f : 1.f + 1.6f * FMath::Exp(-(T - 0.2f) * 5.f);
	};
	if (bCatching)
	{
		for (int32 i = 0; i < LampDelay.Num(); ++i) Groups[Lamp]->SetCustomDataValue(i, 0, Glow(LampDelay[i]), i == LampDelay.Num() - 1);
		Groups[Lens]->SetCustomDataValue(0, 0, Glow(1.9f), true);
	}
	const float Up = FMath::Clamp(LitTime / 2.2f, 0.f, 1.f), Beam = FMath::Clamp((LitTime - 1.9f) / 1.2f, 0.f, 1.f);
	if (BeaconLight) BeaconLight->SetIntensity(6.f * Up * (0.94f + 0.06f * FMath::Sin(LitTime * 9.f)));
	if (BeamMat) BeamMat->SetScalarParameterValue(TEXT("Strength"), 0.9f * Beam);
	if (BeamPivot) BeamPivot->AddLocalRotation(FRotator(0.f, 24.f * Dt * Beam, 0.f));
}

void AStormWorld::ResetRun()
{
	// Every other obstacle of a truck is pre-scored so one truck counts once.
	Build();
}
