#include "StormWorld.h"
#include "StormPhone.h"
#include "SidecarBike.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif
#include "RenderingThread.h"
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

int32 AStormWorld::Pool() { return StormPhone::Light() ? 120 : 540; }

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
	Sun->ContactShadowLength = 0.035f;
	Sun->VolumetricScatteringIntensity = 1.6f;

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
	// Light thrown back up by the dusty ground, instead of blackness from below.
	Sky->bLowerHemisphereIsBlack = true;
	Sky->LowerHemisphereColor = FLinearColor(.20f, .155f, .115f);

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Fog->bEnableVolumetricFog = true;
	Fog->VolumetricFogDistance = 9000.f;
	Fog->VolumetricFogScatteringDistribution = 0.55f;
	Fog->VolumetricFogAlbedo = FColor(255, 236, 214);

	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
	Post->SetupAttachment(RootComponent);
	Post->bUnbound = true;
	FPostProcessSettings& PP = Post->Settings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = 0.62f;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.32f;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.17f;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = 0.75f;
	// Cooler shadows against the warm sun, a little more contrast, and crisper edges.
	PP.bOverride_ColorContrast = PP.bOverride_ColorSaturation = PP.bOverride_ColorGainShadows = PP.bOverride_ColorGainHighlights = PP.bOverride_Sharpen = true;
	PP.ColorContrast = FVector4(1.10, 1.10, 1.10, 1.);
	PP.ColorSaturation = FVector4(1.02, 1.02, 1.02, 1.);
	PP.ColorGainShadows = FVector4(0.90, 0.99, 1.20, 1.);
	PP.ColorGainHighlights = FVector4(1.02, 1.0, 0.98, 1.);
	PP.Sharpen = 0.6f;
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
	// The last frame may still be drawing the old city.
	FlushRenderingCommands();
	TArray<UActorComponent*> Old = GetComponentsByTag(UActorComponent::StaticClass(), GenTag);
	for (UActorComponent* C : Old) C->DestroyComponent();
	// Let it really be gone before anything new goes up.
	if (Old.Num() && GetWorld()) { GetWorld()->SendAllEndOfFrameUpdates(); FlushRenderingCommands(); }
	Groups.Reset();
	Obstacles.Reset();
	Walkers.Reset();
	Trucks.Reset();
	Stalls.Reset();
	LampDelay.Reset();
	LitTime = -1.f;
	Alarm = 0.f;
	Stage.Reset();
	Guest = Double = FRoadBike();
	Lamps.Reset();
	for (FRoadBike& X : Racers) X = FRoadBike();
	LensAt = 0;
	BeamPivot = nullptr;
	TruckBoxes.Reset();
	for (int32 k = 0; k < 22; ++k) Stands[k].Reset();
	Specks.Reset();
	Booms.Reset();
	Hazards.Reset(); Noise.Reset(); Signs.Reset(); Movers.Reset(); MoverParts.Reset(); Flying.Reset(); Loose.Reset(); Parked.Reset(); Smokers.Reset(); Bits.Reset();
	HazardClock = StrikeFlash = 0.f;
	StrikeIn = -1.f; StrikeParts.Reset(); StrikeLight = nullptr; Lows.Reset();
	Pickups.Reset();
	PickupParts.Reset();
	Rival = Ghost = Raiders[0] = Raiders[1] = FRoadBike();
	Streets.Reset(); Gaps.Reset(); Seen.Reset(); Finds.Reset();
	RiderAt = FVector(0, 0, -1e6f);
	HornTime = 0.f;
	Air.Reset();
	AirMat.Reset();
	bWeatherReady = false;
	for (auto& P : Pending) P.Reset();
	bBuilt = false;
}

void AStormWorld::Build()
{
	Clear();
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		// The light picture has one sun with one short shadow, and plain haze. The second light only softened what the sky light already fills.
		const bool bLight = StormPhone::Light();
		const AStormWorld* As = GetDefault<AStormWorld>(GetClass());
		Sun->SetDynamicShadowDistanceMovableLight(bLight ? 4500.f : As->Sun->DynamicShadowDistanceMovableLight);
		Sun->SetDynamicShadowCascades(bLight ? 1 : As->Sun->DynamicShadowCascades);
		Sun->ContactShadowLength = bLight ? 0.f : As->Sun->ContactShadowLength;
		Sun->SetCastShadows(true);
		Sun->MarkRenderStateDirty();
		Fog->SetVolumetricFog(!bLight);
		TInlineComponentArray<UDirectionalLightComponent*> Suns(this);
		for (UDirectionalLightComponent* L : Suns) if (L != Sun) L->SetVisibility(!bLight);
	}
	Rng.Initialize(Job().Seed);
	Sun->SetRelativeRotation(FRotator(Job().Mood.SunPitch, Job().Mood.SunYaw, 0.f));
	const bool bFree = IsFree();
	if (bFree) BuildStreets(); else BuildRoute();
	BuildRoad();
	if (bFree) BuildDistrict();
	else {
	BuildGuards();
	BuildCity();
	for (const FRoadStretch& Z : Stretches) if (Z.Zone == EZone::Hall) BuildHall(Z);
	for (const FRoadStretch& Z : Stretches) if (Z.Zone == EZone::Pipe) BuildPipe(Z);
	for (const FRoadStretch& Z : Stretches)
	{
		if (Z.Zone == EZone::Yard) BuildYard(Z);
		if (Z.Zone == EZone::Quay) BuildQuay(Z);
		if (Z.Zone == EZone::Quarry) BuildQuarry(Z);
		if (Z.Zone == EZone::Alley) BuildAlley(Z);
	}
	BuildDam(Stretches.Last());
	BuildPieces();
	BuildObstacles();
	BuildPickups();
	BuildRiders();
	}
	BuildPavement();
	BuildMess();
	BuildAir();
	if (bFree) BuildFreeCrowd(); else BuildCrowd();
	for (const FTransform& X : Parked)
	{
		Pending[Truck0].Add(X);
		for (float Side : { -1.f, 1.f }) for (float Along : { 250.f, -110.f, -210.f }) Pending[TruckWheel].Add(FTransform(FRotator(0.f, Side > 0.f ? 0.f : 180.f, 0.f), FVector(Along, 80.f * Side, 46.f)) * X);
	}
	Flush();
	UpdateHazards(0.f, 1200.f, 0.f, 0.f, 3000.f);
	UpdateBeacon(0.f);
	UpdateCrowd(0.f, 1200.f, 0.f, 0.f);
	UpdateTrucks(0.f, 0.f, 0.f, 0.f);
	SunNow = FRotator(500.f, 0.f, 0.f);
	LampsNow = -1.f;
	bShopsLit = bRoomsLit = false;
	SetHour(Hour);
	SetStorm(0.f, 0.f);
#if WITH_EDITOR
	// Outside a packaged game, models and shaders may still be getting ready. Drawing them half done has crashed Unreal.
	FAssetCompilingManager::Get().FinishAllCompilation();
#endif
	bBuilt = bFresh = true;
	int32 Total = 0;
	for (UInstancedStaticMeshComponent* G : Groups) Total += G ? G->GetInstanceCount() : 0;
	// Two parts of the road must never run through each other.
	if (!bFree) for (int32 i = 0; i < Route.Num(); i += 20) for (int32 j = i + 20; j < Route.Num(); j += 20)
		if (Route[j].S - Route[i].S > 25000.f && FVector::Dist2D(Route[i].P, Route[j].P) < 13000.f) { UE_LOG(LogTemp, Error, TEXT("STORM route clash %.0f m and %.0f m, %.0f m apart"), Route[i].S / 100.f, Route[j].S / 100.f, FVector::Dist2D(Route[i].P, Route[j].P) / 100.f); j += 200; }
	UE_LOG(LogTemp, Display, TEXT("STORM built %s: %.0f m, %d objects, %d walkers, %d trucks, %d obstacles"), Job().Name, Length() / 100.f, Total, Walkers.Num(), Trucks.Num(), Obstacles.Num());
}

// ---------------------------------------------------------------- route

void AStormWorld::BuildRoute()
{
	const TArray<FVector>& C = Job().Road;
	const int32 N = C.Num();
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
	Stretches.Reset();
	for (const TPair<EZone, int32>& Z : Job().Stretches)
	{
		const float At = Route[(Z.Value - 1) * 60].S;
		if (Stretches.Num()) Stretches.Last().To = At;
		Stretches.Add({ Z.Key, At, S });
	}
}

bool FStormCost::bOn = false;
TMap<const void*, double> FStormCost::Spent;

void AStormWorld::Sample(float S, FVector& P, FVector& T, FVector& R) const
{
	if (Streets.Num()) { const FStreet& X = Streets[StreetAt(S)]; S = FMath::Clamp(S, X.From, X.To - 1.f); }
	else S = FMath::Clamp(S, 0.f, Length() - 1.f);
	int32 Lo = 0, Hi = Route.Num() - 1;
	while (Hi - Lo > 1) { const int32 M = (Lo + Hi) / 2; (Route[M].S <= S ? Lo : Hi) = M; }
	const float A = (S - Route[Lo].S) / FMath::Max(Route[Hi].S - Route[Lo].S, 0.01f);
	P = FMath::Lerp(Route[Lo].P, Route[Hi].P, A);
	T = FMath::Lerp(Route[Lo].T, Route[Hi].T, A).GetSafeNormal();
	R = FMath::Lerp(Route[Lo].R, Route[Hi].R, A).GetSafeNormal();
}

float AStormWorld::Project(const FVector& Pos, float Hint, float& OutLat) const
{
	if (Streets.Num()) return ProjectFree(Pos, Hint, OutLat);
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

int32 AStormWorld::StretchAt(float S) const
{
	for (int32 i = 0; i < Stretches.Num() - 1; ++i) if (S < Stretches[i].To) return i;
	return Stretches.Num() - 1;
}

EZone AStormWorld::ZoneAt(float S) const
{
	return Stretches[StretchAt(S)].Zone;
}

bool AStormWorld::ClearOfRoad(float S, float Lat, float Radius) const
{
	FVector P, T, R;
	Sample(S, P, T, R);
	P += R * Lat;
	for (int32 i = 0; i < Route.Num(); i += 6) if (FVector::DistSquared2D(Route[i].P, P) < FMath::Square(Radius)) return false;
	return true;
}

float AStormWorld::ClearSpot(float S) const
{
	for (; S < Length() * 0.5f; S += 200.f)
	{
		bool bClear = true;
		for (const FObstacle& O : Obstacles) if (O.V == 0.f && O.S > S - 1200.f && O.S < S + 900.f) bClear = false;
		for (const FVector2f& K : PieceRanges()) if (S > K.X - 1500.f && S < K.Y + 1200.f) bClear = false;
		for (const FJump& J : Job().Jumps) if (FMath::Abs(Stretches[J.Stretch].From + J.At - S) < 1500.f) bClear = false;
		if (bClear) return S;
	}
	return 1200.f;
}

const TCHAR* AStormWorld::ZoneName(EZone Z)
{
	static const TCHAR* Names[] = { TEXT("COPPER ROW"), TEXT("FOUNDRY NINE"), TEXT("THE CONDUIT"), TEXT("LOW STEPS"), TEXT("DAMHEAD"), TEXT("THE SIDINGS"), TEXT("SALT QUAY"), TEXT("LANTERN ALLEY"), TEXT("THE CUTTING") };
	return Names[(int32)Z];
}

/** A width per zone, easing over the first 20 m of each stretch so the road has no steps in its edges. */
static float Eased(const TArray<FRoadStretch>& Z, int32 i, float S, const float (&W)[9])
{
	const float H = W[(int32)Z[i].Zone];
	// The next street of the district does not carry on from the last one.
	return i && Z[i].From - Z[i - 1].To < 1.f ? FMath::Lerp(W[(int32)Z[i - 1].Zone], H, FMath::Clamp((S - Z[i].From) / 2000.f, 0.f, 1.f)) : H;
}

float AStormWorld::HalfWidth(float S) const
{
	if (Streets.Num()) if (const float H = Streets[StreetAt(S)].Half; H > 0.f) return H;
	static const float W[] = { 700.f, 620.f, 400.f, 620.f, 750.f, 680.f, 720.f, 430.f, 600.f };
	return Eased(Stretches, StretchAt(S), S, W);
}

float AStormWorld::Shoulder(float S) const
{
	if (Streets.Num()) if (const float H = Streets[StreetAt(S)].Walk; H > 0.f) return H;
	static const float W[] = { 420.f, 60.f, 0.f, 330.f, 60.f, 90.f, 110.f, 190.f, 60.f };
	return Eased(Stretches, StretchAt(S), S, W);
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
	// Brick under plaster and rust under paint keep their own colour.
	if (FCString::Strncmp(Texture, TEXT("Plaster"), 7) == 0) M->SetScalarParameterValue(TEXT("Bare"), 1.f);
	if (FCString::Strcmp(Texture, TEXT("Metal")) == 0) M->SetScalarParameterValue(TEXT("Bare"), .75f);
	return M;
}

/** A window with a room to look into, lit or dark. */
UMaterialInterface* AStormWorld::PaneMaterial(UObject* Outer, bool bLit)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Glass.M_Glass")), Outer);
	M->SetScalarParameterValue(TEXT("Lit"), bLit ? 1.f : 0.f);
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
		{ TEXT("Stripe"), {.42f,.030f,.018f}, TEXT("Clean"), .8f, 0, 0, .25f }, { TEXT("White"), {.52f,.48f,.41f}, TEXT("Clean"), .85f, 0, 0, .3f },
		{ TEXT("Brick"), {.165f,.092f,.062f}, TEXT("Concrete"), 1.f, 0, 0, .3f }, { TEXT("Rock"), {.36f,.24f,.15f}, TEXT("Concrete"), 1.f, 0, 0, .2f },
		{ TEXT("Paper"), {.50f,.44f,.34f}, TEXT("Clean"), 1.6f, 0, 0, 0 }, { TEXT("Card"), {.27f,.165f,.085f}, TEXT("Clean"), 1.7f, 0, 0, .1f },
		{ TEXT("Leaf"), {.075f,.15f,.035f}, TEXT("Cloth"), .8f, 0, 0, .15f }, { TEXT("LeafLight"), {.155f,.235f,.05f}, TEXT("Cloth"), .8f, 0, 0, .1f }, { TEXT("LeafDark"), {.028f,.045f,.016f}, TEXT("Cloth"), 1.f, 0, 0, .1f }, { TEXT("Fruit"), {.62f,.16f,.025f}, TEXT("Cloth"), .55f, 0, 0, 0 } };
	const FString Name = Slot.ToString();
	if (Name.StartsWith(TEXT("Photo_")))
	{
		// A photograph with cut-out edges: hair, brows, lashes and eyes.
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Photo.M_Photo")), Outer);
		if (UTexture* T = ArtTexture(FString::Printf(TEXT("T_%s_P"), *Name.RightChop(6)))) M->SetTextureParameterValue(TEXT("TexD"), T);
		M->SetScalarParameterValue(TEXT("Rough"), Name.StartsWith(TEXT("Photo_Eye")) ? 0.12f : 0.62f);
		return M;
	}
	if (Name.StartsWith(TEXT("Skin_")))
	{
		// Main is a tint on the wearer's own skin colour; the default suits somebody who has none, like the rider.
		UMaterialInstanceDynamic* M = Textured(Outer, TEXT("/Game/StormRun/Materials/M_Skin.M_Skin"), *Name, Main ? *Main : FLinearColor(2.1f, 2.2f, 2.5f), 1.f, 1.f, 0.f, 0.f, 0.f);
		M->SetScalarParameterValue(TEXT("Skinned"), 0.f);
		return M;
	}
	if (Name.StartsWith(TEXT("Rider")))
	{
		// The rider wears the crowd's cloth, already posed, so the material is told not to bend it.
		const FLinearColor C = Name == TEXT("RiderCoat") ? FLinearColor(.19f, .105f, .055f) : Name == TEXT("RiderJeans") ? FLinearColor(.07f, .08f, .10f) : FLinearColor::White;
		UMaterialInstanceDynamic* M = Textured(Outer, TEXT("/Game/StormRun/Materials/M_Person.M_Person"), TEXT("Outfit"), C, 1.f, 1.f, .12f, 0.f, 0.f);
		M->SetScalarParameterValue(TEXT("Skinned"), 0.f);
		return M;
	}
	const FSlot* F = &Slots[0];
	for (const FSlot& S : Slots) if (Slot == S.Name) F = &S;
	const bool bMain = F == &Slots[0];
	if (Name.StartsWith(TEXT("Leaf")))
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Leaf.M_Leaf")), Outer);
		M->SetVectorParameterValue(TEXT("C"), F->C);
		return M;
	}
	FLinearColor C = bMain && Main ? *Main : F->C;
	float Glow = F->Emissive;
	if (bLit && Slot == TEXT("Pane")) { C = FLinearColor(1.f, .50f, .17f); Glow = 3.2f; }
	return Textured(Outer, TEXT("/Game/StormRun/Materials/M_Part.M_Part"), F->Tex, C, F->Rough, bMain ? .4f : 1.f, F->Dust, F->Metallic, Glow);
}

UMaterialInterface* AStormWorld::PersonMaterial(FName Slot, float ShoulderY, bool bClose)
{
	const FString Name = Slot.ToString();
	UMaterialInstanceDynamic* M;
	const bool bFine = bClose && !StormPhone::On();
	if (bFine && (Name.StartsWith(TEXT("Photo_Hair")) || Name.StartsWith(TEXT("Photo_Strand"))))
	{
		// Lit strand by strand. The far crowd keeps the plain picture.
		M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Hair.M_Hair")), this);
		if (UTexture* T = ArtTexture(FString::Printf(TEXT("T_%s_P"), *Name.RightChop(6)))) M->SetTextureParameterValue(TEXT("TexD"), T);
		M->SetScalarParameterValue(TEXT("Shell"), Name.StartsWith(TEXT("Photo_Hair")) ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("Lift"), Name.EndsWith(TEXT("Kestrel")) ? 2.3f : Name.EndsWith(TEXT("Eli")) || Name.EndsWith(TEXT("Nell")) ? 2.f : 1.f);
	}
	else if (Name.StartsWith(TEXT("Photo_")))
	{
		M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_PersonPhoto.M_PersonPhoto")), this);
		if (UTexture* T = ArtTexture(FString::Printf(TEXT("T_%s_P"), *Name.RightChop(6)))) M->SetTextureParameterValue(TEXT("TexD"), T);
		const bool bEye = Name.StartsWith(TEXT("Photo_Eye"));
		M->SetScalarParameterValue(TEXT("Rough"), bEye ? 0.1f : 0.6f);
		M->SetScalarParameterValue(TEXT("Spec"), bEye ? 0.6f : 0.25f);
		M->SetScalarParameterValue(TEXT("Soften"), bEye ? 0.f : 1.f);
		M->SetScalarParameterValue(TEXT("Lift"), bEye ? .95f : Name.StartsWith(TEXT("Photo_Lash")) || Name.StartsWith(TEXT("Photo_Teeth")) ? 1.f : Name.EndsWith(TEXT("Kestrel")) ? 2.1f : Name.EndsWith(TEXT("Eli")) || Name.EndsWith(TEXT("Nell")) ? 1.6f : 1.f);
		M->SetScalarParameterValue(TEXT("Eye"), bEye ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("Hair"), bEye || Name == TEXT("Photo_Lash") || Name == TEXT("Photo_Teeth") ? 0.f : 1.f);
	}
	else if (Name.StartsWith(TEXT("Skin_")))
	{
		// Light only soaks into skin that is close enough to see it.
		M = Textured(this, bFine ? TEXT("/Game/StormRun/Materials/M_Skin.M_Skin") : TEXT("/Game/StormRun/Materials/M_Person.M_Person"), *Name, FLinearColor::White, 1.f, 1.f, 0.f, 0.f, 0.f);
		if (!bFine) { M->SetScalarParameterValue(TEXT("IsSkin"), 1.f); M->SetScalarParameterValue(TEXT("Fine"), 0.f); }
	}
	else if (Name == TEXT("Outfit")) M = Textured(this, TEXT("/Game/StormRun/Materials/M_Person.M_Person"), TEXT("Outfit"), FLinearColor::White, 1.f, 1.f, .12f, 0.f, 0.f);
	else
	{
		// Hats, straps and packs keep their usual colour; coats and head cloths take the wearer's.
		FLinearColor C = FLinearColor::White;
		if (Slot != TEXT("Main") && Slot != TEXT("Scarf")) if (UMaterialInstanceDynamic* Usual = Cast<UMaterialInstanceDynamic>(PartMaterial(this, Slot))) C = Usual->K2_GetVectorParameterValue(TEXT("Color"));
		M = Textured(this, TEXT("/Game/StormRun/Materials/M_Person.M_Person"), TEXT("Cloth"), C, 1.f, 2.6f, .15f, 0.f, 0.f);
		M->SetScalarParameterValue(TEXT("Fine"), 0.f);
	}
	M->SetScalarParameterValue(TEXT("ShoulderY"), ShoulderY);
	M->SetScalarParameterValue(TEXT("Face"), bClose ? 1.f : 0.f);
	return M;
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
	// By day the sun outshines them, and every light costs a phone dearly.
	if (StormPhone::Light() && !IsFree()) return;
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
	// The city has far more lamps than can be seen at once.
	if (IsFree()) { L->MaxDrawDistance = StormPhone::Light() ? 3200.f : 11000.f; L->MaxDistanceFadeRange = StormPhone::Light() ? 900.f : 2500.f; }
	L->RegisterComponent();
	if (IsFree() && !IsAwake(S)) L->SetIntensity(Intensity *= 0.18f);
	if (IsFree()) Lamps.Emplace(L, Intensity);
}

void AStormWorld::Block(EGroup G, float S, float Lat, FVector Size, float Radius, bool bBig, float Yaw)
{
	Put(G, S, Lat, 0.f, Size, Yaw);
	Put(Guard, S, Lat, 0.f, Size, Yaw);
	Obstacles.Add({ S, Lat, Radius, bBig });
	if (G == Crate || G == Barrel) Loosen(G, Size * 0.5f, G == Crate ? 48.f : 62.f, true, true);
}

void AStormWorld::AddTrucks(float From, float To, float Gap)
{
	for (float Dir : { 1.f, -1.f })
		for (float S = From + Rng.FRandRange(500.f, Gap); S < To - 500.f; S += Rng.FRandRange(Gap * 0.7f, Gap * 1.4f))
			AddTruck(S, Dir, From, To);
}

void AStormWorld::AddTruck(float S, float Dir, float From, float To)
{
	FTruck T{ S, Dir, Rng.FRandRange(560.f, 820.f), From, To, Truck0, Obstacles.Num() };
	const float Which = Rng.FRand();
	T.Skin = Which < 0.3f ? Truck0 : Which < 0.6f ? Truck1 : Which < 0.8f ? Car0 : Car1;
	T.bCar = T.Skin >= Car0;
	if (T.bCar) T.Cruise *= 1.15f;
	T.Speed = T.Cruise;
	Trucks.Add(T);
	// Three circles along the body; only the first one scores.
	for (float Off : { 0.f, 1.f, -1.f }) Obstacles.Add({ S + Off * T.Spread(), 0.f, T.Wide(), true, Off != 0.f });
	Pending[T.Skin].Add(FTransform::Identity);
	for (int32 k = 0; k < (T.bCar ? 4 : 6); ++k) Pending[T.bCar ? CarWheel : TruckWheel].Add(FTransform::Identity);

	UBoxComponent* Box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	Box->ComponentTags.Add(GenTag);
	Box->SetupAttachment(RootComponent);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(T.bCar ? FVector(165.f, 74.f, 80.f) : FVector(318.f, 108.f, 125.f));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	TruckBoxes.Add(Box);
}

void AStormWorld::UpdateTrucks(float Dt, float BikeS, float BikeLat, float BikeSpeed)
{
	STORM_COST("UpdateTrucks");
	if (!Trucks.Num()) return;
	if (IsFree()) { UpdateLaps(Dt); return; }
	TruckView = BikeS;
	TArray<FTransform> X[4], W[2];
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
		T.Spin = FMath::Fmod(T.Spin - FMath::RadiansToDegrees(T.Speed * Dt / (T.bCar ? 32.f : 46.f)), 360.f);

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

		// Pulls over for the horn, if it is just ahead of the rider and going the same way.
		T.Yield = FMath::FInterpTo(T.Yield, HornTime > 0.f && T.Dir > 0.f && T.S > BikeS && T.S < BikeS + 4500.f ? 1.f : 0.f, Dt, HornTime > 0.f ? 2.5f : 0.8f);
		T.Lat = T.Dir * (LaneLat(T.S) + 75.f * T.Yield);
		FVector P, Fwd, R;
		Sample(T.S, P, Fwd, R);
		T.Pos = P + R * T.Lat;
		PlaceTruck(i, Fwd * T.Dir, X, W, bJump);
	}
	FinishTrucks(X, W, Dt <= 0.f);
}

/** Moves one truck to T.Pos: what is drawn, what is solid, and what is scored. */
void AStormWorld::PlaceTruck(int32 i, const FVector& Fwd, TArray<FTransform>* X, TArray<FTransform>* W, bool bJump)
{
	const FTruck& T = Trucks[i];
	const FQuat Q = Fwd.Rotation().Quaternion();
	X[T.bCar ? 2 + T.Skin - Car0 : T.Skin - Truck0].Add(FTransform(Q, T.Pos));
	const float Axles[] = { 250.f, -110.f, -210.f }, CarAxles[] = { 106.f, -106.f };
	for (float Side : { -1.f, 1.f })
		for (float Along : T.bCar ? MakeArrayView(CarAxles) : MakeArrayView(Axles))
		{
			// The wheel model faces +Y, so left-hand wheels are turned round and spin the other way.
			const FQuat Turn = FRotator(0.f, Side > 0.f ? 0.f : 180.f, 0.f).Quaternion() * FRotator(T.Spin * Side, 0.f, 0.f).Quaternion();
			W[T.bCar].Add(FTransform(Q * Turn, T.Pos + Q.RotateVector(T.bCar ? FVector(Along, 60.f * Side, 32.f) : FVector(Along, 80.f * Side, 46.f))));
		}
	// The solid part follows every frame near the rider and now and then further off, where there is nobody to run into it.
	const float Away = IsFree() ? FVector::DistSquared2D(T.Pos, RiderAt) : FMath::Square(T.S - TruckView);
	if (!bJump && Away > FMath::Square(9000.f) && (i + GFrameCounter) % 8) bJump = true;
	else TruckBoxes[i]->SetWorldLocationAndRotation(T.Pos + Q.RotateVector(T.bCar ? FVector(-4.f, 0.f, 88.f) : FVector(8.f, 0.f, 128.f)), Q, false, nullptr, bJump ? ETeleportType::TeleportPhysics : ETeleportType::None);
	for (int32 k = 0; k < 3; ++k)
	{
		FObstacle& O = Obstacles[T.FirstObstacle + k];
		O.S = T.S + (k == 0 ? 0.f : k == 1 ? T.Spread() : -T.Spread());
		O.Lat = T.Lat;
		O.V = T.Speed * T.Dir;
	}
}

void AStormWorld::FinishTrucks(const TArray<FTransform>* X, const TArray<FTransform>* W, bool bStill)
{
	static const EGroup Shells[] = { Truck0, Truck1, Car0, Car1 }, Rolling[] = { TruckWheel, CarWheel };
	for (int32 k = 0; k < 4; ++k) if (X[k].Num()) Groups[Shells[k]]->BatchUpdateInstancesTransforms(0, X[k], true, false, bStill);
	for (int32 k = 0; k < 2; ++k) if (W[k].Num()) Groups[Rolling[k]]->BatchUpdateInstancesTransforms(0, W[k], true, false, bStill);
}

void AStormWorld::Building(float S, float Side, float Lat, float Width, float Height, float Base, float Deep)
{
	const EGroup Skin = (EGroup)(Wall0 + Rng.RandRange(0, 3));
	const float Depth = Deep > 0.f ? Deep : Rng.FRandRange(800.f, 1300.f);
	const float Face = Lat * Side;
	Put(Skin, S, (Lat + Depth * 0.5f) * Side, Base, FVector(Width, Depth, Height - Base));
	// Set-back upper storey.
	if (Rng.FRand() < 0.5f) Put((EGroup)(Wall0 + Rng.RandRange(0, 3)), S + Rng.FRandRange(-100, 100), (Lat + Depth * 0.6f) * Side, Height, FVector(Width * 0.65f, Depth * 0.6f, 320.f));
	const float About = Side > 0.f ? 0.f : 180.f;
	{
		// Dice of its own, so the dressing never moves anything that was already here.
		FRandomStream D(FMath::RoundToInt(S) * 13 + (Side > 0.f ? 5 : 0) + Delivery * 7919);
		// Stone corners in long and short courses, a stone foot, and a proper cornice under the roof.
		for (float E : { -1.f, 1.f })
		{
			Put(Stone, S + E * (Width * 0.5f - 21.f), Face - 5.f * Side, 0.f, FVector(42.f, 26.f, Height));
			for (float Z = 60.f; Z < FMath::Min(Height - 80.f, 1000.f); Z += 116.f) Put(Stone, S + E * (Width * 0.5f - 32.f), Face - 5.5f * Side, Z, FVector(64.f, 27.f, 52.f));
		}
		Put(Stone, S, Face - 3.f * Side, 0.f, FVector(Width, 24.f, 38.f));
		Put(Stone, S, Face - 14.f * Side, 293.f, FVector(Width + 4.f, 44.f, 20.f));
		Put(Stone, S, Face - 15.f * Side, Height - 46.f, FVector(Width + 8.f, 50.f, 22.f));
		Put(Stone, S, Face - 27.f * Side, Height - 24.f, FVector(Width + 14.f, 80.f, 26.f));
		if (D.FRand() < 0.7f)
		{
			const float X = S + (D.FRand() < 0.5f ? -1.f : 1.f) * (Width * 0.5f - 74.f);
			Put(Metal, X, Face - 13.f * Side, 12.f, FVector(12.f, 12.f, Height - 40.f));
			for (float Z = 150.f; Z < Height - 60.f; Z += 330.f) Put(Metal, X, Face - 9.f * Side, Z, FVector(22.f, 20.f, 6.f));
		}
		for (int32 k = D.RandRange(0, 2); k > 0; --k)
		{
			const float X = S + D.FRandRange(-0.4f, 0.4f) * Width, Y = (Lat + D.FRandRange(180.f, 420.f)) * Side, Up = D.FRandRange(130.f, 230.f);
			Put(Wall0, X, Y, Height, FVector(74.f, 60.f, Up)); Put(Stone, X, Y, Height + Up, FVector(90.f, 76.f, 14.f));
		}
		if (D.FRand() < 0.16f && Height > 700.f)
		{
			FVector P, T, R;
			const float X = S + D.FRandRange(-0.25f, 0.25f) * Width;
			Sample(X, P, T, R);
			Pending[Ivy].Add(FTransform(FRotator(0.f, T.Rotation().Yaw + About, 0.f), P + R * ((Lat - 2.f) * Side), FVector(D.FRandRange(.8f, 1.25f), 1.f, D.FRandRange(.8f, 1.2f))));
		}
	}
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
			const float Lit = Rng.FRand();
			const bool bLit = Lit < Job().Mood.LitWindows, bDusk = IsFree() && !bLit && Lit < (IsAwake(S) ? 0.58f : 0.24f);
			if (!f) { Put(bLit ? ShopLit : bDusk ? ShopDusk : Shop, X, Face - 6.f * Side, 6.f, FVector(170, 22, 262), Turn); continue; }
			const bool bBalcony = Rng.FRand() < 0.24f;
			Put(bLit ? WindowLit : bDusk ? WindowDusk : Window, X, Face - 7.f * Side, Z - 4.f, FVector(214, 17, 159), Turn);
			if (bBalcony)
			{
				Put(Balcony, X, Face - 54.f * Side, Z - 52.f, FVector(200, 110, 116), Turn);
				if (Rng.FRand() < 0.5f) Put((EGroup)(Cloth0 + Rng.RandRange(0, 2)), X, Face - 112.f * Side, Z - 14.f, FVector(110.f, 3.f, 78.f));
			}
			else if (Rng.FRand() < 0.2f) Put(AirCon, X, Face - 26.f * Side, Z - 74.f, FVector(76.f, 52.f, 60.f), Turn);
			else if ((FMath::RoundToInt(X * 0.37f) + f) % 5 == 0 && f < 4)
			{
				FVector P, T, R;
				Sample(X, P, T, R);
				Pending[Planter].Add(FTransform(FRotator(0.f, T.Rotation().Yaw + Turn, 0.f), P + R * (Face - 6.f * Side) + FVector(0, 0, Z - 14.f), FVector(1.f)));
			}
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
	static const FLinearColor Cols[] = { {.155f,.108f,.076f}, {.085f,.074f,.066f}, {.125f,.092f,.068f}, {.145f,.102f,.074f}, {.165f,.128f,.098f}, {.10f,.080f,.064f}, {.120f,.110f,.100f}, {.130f,.092f,.066f}, {.225f,.155f,.100f} };
	static const TCHAR* Tex[] = { TEXT("Street"), TEXT("WetFloor"), TEXT("Concrete"), TEXT("Street"), TEXT("WetFloor"), TEXT("Concrete"), TEXT("WetFloor"), TEXT("Street"), TEXT("Concrete") };

	struct FRun { EZone Zone; float From, To, Drop; };
	TArray<FRun> Runs;
	for (const FRoadStretch& Z : Stretches)
	{
		// Where streets meet the first one owns the corner. The other stops just inside it, a hair lower so the two never flicker.
		const int32 Me = Streets.Num() ? StreetAt(Z.From) : 0;
		TArray<FGap> Cuts = Gaps.FilterByPredicate([&](const FGap& X) { return X.Street == Me && X.Other < Me; });
		Cuts.Sort([](const FGap& A, const FGap& B) { return A.S < B.S; });
		float At = Z.From;
		for (const FGap& X : Cuts)
		{
			const float A = X.S - X.Half + 150.f, B = X.S + X.Half - 150.f;
			if (A > Z.To || B < Z.From) continue;
			if (A > At + 50.f) Runs.Add({ Z.Zone, At, A, 0.5f * Me });
			At = FMath::Max(At, B);
		}
		if (Z.To > At + 50.f) Runs.Add({ Z.Zone, At, Z.To, 0.5f * Me });
	}
	int32 Section = 0;
	for (int32 n = 0; n < Runs.Num(); ++n)
	{
		const int32 z = (int32)Runs[n].Zone;
		const float From = Runs[n].From, To = Runs[n].To;
		// First the road, then the pavements either side of it, each with its own stone.
		struct FSheet { TArray<FVector> V, N; TArray<int32> I; TArray<FVector2D> UV; TArray<FLinearColor> C; } Sheet[2];
		const int32 Steps = FMath::CeilToInt((To - From) / 200.f);
		for (int32 k = 0; k < Steps; ++k)
		{
			const float S[2] = { FMath::Lerp(From, To, (float)k / Steps), FMath::Lerp(From, To, (float)(k + 1) / Steps) };
			const bool bWalk[2] = { HasWalk((S[0] + S[1]) * 0.5f, -1.f), HasWalk((S[0] + S[1]) * 0.5f, 1.f) };
			FVector P[2], T[2], R[2], Up[2];
			float W[2], H[2];
			for (int32 e = 0; e < 2; ++e)
			{
				Sample(S[e], P[e], T[e], R[e]);
				P[e].Z -= Runs[n].Drop;
				Up[e] = FVector::CrossProduct(T[e], R[e]).GetSafeNormal();
				H[e] = HalfWidth(S[e]); W[e] = H[e] + Shoulder(S[e]);
			}
			auto Quad = [&](FSheet& X, float A0, float B0, float A1, float B1, float Down0, float Down1, float Face)
			{
				const int32 At = X.V.Num();
				for (int32 e = 0; e < 2; ++e) for (int32 s = 0; s < 2; ++s)
				{
					X.V.Add(P[e] + R[e] * (e ? s ? B1 : A1 : s ? B0 : A0) + FVector(0, 0, s ? Down1 : Down0));
					X.N.Add(Face != 0.f ? R[e] * Face : Up[e]);
					X.C.Add(FLinearColor(WeatherAt(S[e], EWeather::Rain), WeatherAt(S[e], EWeather::Snow), 0.f));
					X.UV.Add(FVector2D(S[e] / 400.f, s));
				}
				X.I.Append({ At, At + 3, At + 2, At, At + 1, At + 3 });
			};
			Quad(Sheet[0], bWalk[0] ? -H[0] : -W[0], bWalk[1] ? H[0] : W[0], bWalk[0] ? -H[1] : -W[1], bWalk[1] ? H[1] : W[1], 0.f, 0.f, 0.f);
			if (bWalk[0]) Quad(Sheet[1], -W[0], -H[0], -W[1], -H[1], 0.f, 0.f, 0.f);
			if (bWalk[1]) Quad(Sheet[1], H[0], W[0], H[1], W[1], 0.f, 0.f, 0.f);
			// The sides, for roads up in the air.
			Quad(Sheet[0], -W[0], -W[0], -W[1], -W[1], -120.f, 0.f, -1.f);
			Quad(Sheet[0], W[0], W[0], W[1], W[1], 0.f, -120.f, 1.f);
		}
		for (int32 i = 0; i < 2; ++i)
		{
			if (!Sheet[i].V.Num()) continue;
			Road->CreateMeshSection_LinearColor(Section, Sheet[i].V, Sheet[i].I, Sheet[i].N, Sheet[i].UV, Sheet[i].C, TArray<FProcMeshTangent>(), true);
			UMaterialInstanceDynamic* M = i ? Surface(this, TEXT("Paving"), FLinearColor(.215f, .195f, .17f), 1.f, 430.f, 0.f) : Surface(this, Tex[z], Cols[z], 1.f, z == 0 || z == 3 || z == 7 ? 340.f : 620.f, 0.f);
			M->SetScalarParameterValue(TEXT("VertexWeather"), 1.f);
			Road->SetMaterial(Section++, M);
		}
	}
}

bool AStormWorld::HasWalk(float S, float Side) const
{
	const EZone Z = ZoneAt(S);
	return (Z == EZone::Market || Z == EZone::Steps || Z == EZone::Alley) && Shoulder(S) > 80.f && !NeedsGap(S, Side, 0.f);
}

void AStormWorld::BuildPavement()
{
	FRandomStream D(Job().Seed * 17 + 3);
	const float End = IsFree() ? Length() : BeaconS();
	for (const FRoadStretch& Z : Stretches)
	{
		if (Z.Zone != EZone::Market && Z.Zone != EZone::Steps && Z.Zone != EZone::Alley) continue;
		const float Half = HalfWidth((Z.From + Z.To) * 0.5f);
		// Kerb stones, stopping at every side street.
		for (float S = Z.From + 100.f; S < FMath::Min(Z.To, End) - 50.f; S += 200.f)
			for (float Side : { -1.f, 1.f })
				if (HasWalk(S, Side) && HasWalk(S - 100.f, Side) && HasWalk(S + 100.f, Side))
				{
					FVector A, B, T, R;
					Sample(S - 100.f, A, T, R); A += R * ((HalfWidth(S - 100.f) + 11.f) * Side);
					Sample(S + 100.f, B, T, R); B += R * ((HalfWidth(S + 100.f) + 11.f) * Side);
					Pending[Kerb].Add(FTransform((B - A).ToOrientationQuat(), (A + B) * 0.5f + FVector(0, 0, 1.f), FVector((B - A).Size() / 100.f + 0.01f, .22f, .16f)));
				}
		// A worn line down the middle where there is room for two lanes.
		if (Half > 580.f) for (float S = Z.From + 500.f; S < FMath::Min(Z.To, End) - 500.f; S += 640.f)
			if (!NearCrossing(S, 420.f) && D.FRand() < 0.93f) for (float Y : { 0.f }) Put(Mark, S, Y, -1.4f, FVector(250.f, 13.f, 2.6f));
		// Trees along the kerb of the wider streets, one here and there on the others.
		if (Half > 580.f && Shoulder((Z.From + Z.To) * 0.5f) > 280.f)
			for (float Side : { -1.f, 1.f }) for (float S = Z.From + D.FRandRange(900.f, 2200.f); S < FMath::Min(Z.To, End) - 700.f; S += Half > 800.f ? 1800.f : D.FRandRange(2600.f, 5200.f))
			{
				bool bClear = HasWalk(S, Side) && !NeedsGap(S, Side, 700.f) && !(IsFree() && NearPlace(S, 260.f));
				for (const FTransform& L : Pending[LampPost]) { FVector P, T, R; Sample(S, P, T, R); bClear &= FVector::DistSquared2D(L.GetLocation(), P + R * ((HalfWidth(S) + 85.f) * Side)) > FMath::Square(330.f); }
				if (!bClear) continue;
				FVector P, T, R;
				Sample(S, P, T, R);
				Pending[D.FRand() < 0.5f ? Tree0 : Tree1].Add(FTransform(FRotator(0.f, D.FRandRange(0.f, 360.f), 0.f), P + R * ((HalfWidth(S) + 85.f) * Side), FVector(D.FRandRange(.82f, 1.05f))));
			}
	}
	// Stripes to walk over at every crossing of two streets with pavements.
	for (const FGap& X : Gaps)
		for (float Dir : { -1.f, 1.f })
		{
			const float S = X.S + Dir * (X.Half + 190.f);
			if (!HasWalk(S, 1.f) || !HasWalk(S, -1.f) || HalfWidth(S) < 420.f || StreetAt(S) != X.Street || S < Streets[X.Street].From || S > Streets[X.Street].To) continue;
			for (float Y = -HalfWidth(S) + 75.f; Y < HalfWidth(S) - 40.f; Y += 118.f) if (D.FRand() < 0.96f) Put(Mark, S, Y, -1.4f, FVector(290.f, 56.f, 2.6f));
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
				if (NeedsGap(Mid, Side, W * 0.5f)) { Put(Trim, Mid, (L + 350.f) * Side, -230.f, FVector(W, 720.f, 222.f)); S += W; continue; }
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
	for (const FRoadStretch& Z : Stretches)
		if (Z.Zone == EZone::Market || Z.Zone == EZone::Steps) Street(Z.From > 0.f ? Z.From + 900.f : 300.f, Z.To - (Z.Zone == EZone::Market ? 200.f : 500.f));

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
		if (!ClearOfRoad(S, Lat, 2800.f) || (Z == EZone::Quay && Side > 0.f && Lat < 19500.f) || ((Z == EZone::Yard || Z == EZone::Quay) && NeedsGap(S, 1.f, 1700.f) && FMath::Abs(Lat) < 15000.f)) continue;
		Put((EGroup)(Far0 + Rng.RandRange(0, 1)), S, Lat, -4200.f, Size, -Along.Rotation().Yaw);
		if (i % 2) Put(Trim, S, Lat, -4200.f + Size.Z, FVector(Size.X * 0.4f, Size.Y * 0.4f, 350.f));
	}
	// Cranes on the skyline.
	for (int32 i = 0; i < 9; ++i)
	{
		const float S = 9000.f + i * 21000.f, Lat = -9000.f - (i % 3) * 4000.f;
		if (S > Length() || !ClearOfRoad(S, Lat + 1100.f, 4500.f)) continue;
		Put(Metal, S, Lat, -4200.f, FVector(150, 150, 9500));
		Put(Metal, S, Lat + 1100.f, 5200.f, FVector(110, 5200, 130), i * 23.f);
	}
}

void AStormWorld::BuildHall(const FRoadStretch& Z)
{
	const float From = Z.From, To = Z.To;
	// Entrance portal.
	Put(Wall3, From + 100.f, 0.f, 900.f, FVector(300, 2600, 700));
	Put(Glow, From - 60.f, 0.f, 1080.f, FVector(12, 900, 130));
	int32 k = 0;
	for (float S = From + 200.f; S < To - 100.f; S += 400.f, ++k)
	{
		const float L = HalfWidth(S) + Shoulder(S) + 60.f;
		for (float Side : { -1.f, 1.f })
		{
			Put(Wall3, S, (L + 60.f) * Side, -100.f, FVector(430, 120, 760));
			Put(Wall3, S, L * 0.80f * Side, 700.f, FVector(430, 60, 420), 0.f, 0.f, 48.f * -Side);
			Put(Pipe, S, (L - 30.f) * Side, 330.f, FVector(70, 70, 410), 0.f, 90.f);
			Put(Cloth0, S, (L - 4.f) * Side, 120.f, FVector(410, 8, 26));
			Put(Metal, S, (L - 8.f) * Side, 0.f, FVector(40, 40, 700));
			if (Rng.FRand() < 0.3f) Put(Pipe, S, (L - 10.f) * Side, 420.f, FVector(190, 190, 90), 0.f, 0.f, 90.f);
		}
		Put(Wall3, S, 0.f, 1040.f, FVector(430, L * 1.25f, 60));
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

void AStormWorld::BuildPipe(const FRoadStretch& Z)
{
	const float From = Z.From, To = Z.To;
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

void AStormWorld::BuildDam(const FRoadStretch& Z)
{
	const float From = Z.From;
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

	Sample(GateS() - 2300.f, P, T, R);
	MakeBeam(FTransform(FVector(0, 0, 3930.f)) * Gate, P + FVector(0, 0, 1900.f));
}

void AStormWorld::MakeBeam(const FTransform& Lantern, const FVector& Light)
{
	// Two beams turning in the lantern once it is lit.
	BeamPivot = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
	BeamPivot->ComponentTags.Add(GenTag);
	BeamPivot->SetMobility(EComponentMobility::Movable);
	BeamPivot->SetupAttachment(RootComponent);
	BeamPivot->SetRelativeTransform(Lantern);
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

	BeaconLight = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	BeaconLight->ComponentTags.Add(GenTag);
	BeaconLight->SetMobility(EComponentMobility::Movable);
	BeaconLight->SetupAttachment(RootComponent);
	BeaconLight->SetRelativeLocation(Light);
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
	TArray<FVector2f> Keep;
	for (const FJump& J : Job().Jumps)
	{
		const float S = Stretches[J.Stretch].From + J.At;
		RampAt(S, J.Lat, J.Width);
		// Keep the run-up and landing of each jump clear.
		Keep.Add(FVector2f(S - 3000.f, S + (J.Width > 1000.f ? 5000.f : 4500.f)));
	}
	const TArray<FVector2f> Taken = PieceRanges();
	for (const FVector2f& K : Taken) Keep.Add(FVector2f(K.X - 4000.f, K.Y + 2000.f));

	auto Clutter = [&](float From, float To, float Gap)
	{
		for (float S = From; S < To; S += Rng.FRandRange(Gap * 0.7f, Gap * 1.3f))
		{
			if (Keep.ContainsByPredicate([S](const FVector2f& K) { return FMath::IsWithin(S, K.X, K.Y); })) continue;
			// Loose cargo stays in the middle, clear of the truck lanes.
			const float H = FMath::Max(LaneLat(S) - 122.f - 95.f, 60.f);
			const EZone Here = ZoneAt(S);
			const float What = Rng.FRand();
			if (Here == EZone::Quarry && What < 0.7f)
			{
				// Fallen stone.
				const float Lat = Rng.FRandRange(-H, H), Big = Rng.FRandRange(.55f, .95f);
				Stand(Rock, S, Lat, Big * 25.f, Big, Rng.FRandRange(0.f, 360.f));
				Put(Guard, S, Lat, 0.f, FVector(Big * 135.f, Big * 135.f, Big * 110.f));
				// Snow hides stone, so somebody has marked it with a pole, a rag and a lamp.
				Put(Metal, S - Big * 70.f, Lat, 0.f, FVector(7, 7, 190));
				Put(Cloth0, S - Big * 70.f, Lat + 32.f, 138.f, FVector(3, 58, 42));
				Put(Glow, S - Big * 70.f - 6.f, Lat, 190.f, FVector(18, 18, 22));
				Obstacles.Add({ S, Lat, Big * 115.f, false });
			}
			else if ((Here == EZone::Dam || Here == EZone::Hall || Here == EZone::Yard) && What < 0.4f)
			{
				const float Lat = Rng.FRandRange(-H, H);
				Stand(Trestle, S, Lat, 0.f, 1.f, Rng.FRandRange(-12.f, 12.f));
				Put(Guard, S, Lat, 0.f, FVector(44, 250, 105));
				Obstacles.Add({ S, Lat, 125.f, false });
				Loosen(Trestle, FVector(24, 118, 52), 34.f, false, true);
			}
			else if (Here == EZone::Dam && What < 0.65f)
			{
				const float Lat = Rng.FRandRange(-H, H);
				Stand(Jersey, S, Lat, 0.f, 1.f, 0.f);
				Put(Guard, S, Lat, 0.f, FVector(60, 302, 95));
				Obstacles.Add({ S, Lat, 150.f, false });
			}
			else if (Rng.FRand() < 0.5f)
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
				Loosen(Crate, FVector(40, 40, 35), 20.f, true, false);
			}
		}
	};
	const float Thin = Job().ClutterGap;
	for (int32 i = 0; i < Stretches.Num(); ++i)
	{
		const FRoadStretch& Z = Stretches[i];
		// Leave a clear run-up to a conduit.
		const float Before = Stretches.IsValidIndex(i + 1) && Stretches[i + 1].Zone == EZone::Pipe ? 7000.f : Z.Zone == EZone::Market ? 1500.f : 2000.f;
		if (Z.Zone == EZone::Market) Clutter(i ? Z.From + 3000.f : 6000.f, Z.To - Before, 2900.f * Thin);
		if (Z.Zone == EZone::Hall) Clutter(Z.From + 2500.f, Z.To - Before, 2900.f * Thin);
		if (Z.Zone == EZone::Steps) Clutter(i ? Z.From + 3000.f : 6000.f, Z.To - Before, 3100.f * Thin);
		if (Z.Zone == EZone::Yard || Z.Zone == EZone::Quay || Z.Zone == EZone::Quarry) Clutter(i ? Z.From + 2500.f : 6000.f, Z.To - Before, 2800.f * Thin);
		if (Z.Zone == EZone::Alley) Clutter(i ? Z.From + 2500.f : 6000.f, Z.To - Before, 4200.f * Thin);
		if (Z.Zone == EZone::Dam) Clutter(Z.From + 2500.f, BeaconS() - 4000.f, 4800.f * Thin);
	}

	// Two lanes of traffic wherever the road is wide and nothing stands across it.
	TArray<FVector2f> Shut;
	for (const FVector2f& K : Taken) Shut.Add(FVector2f(K.X - 4500.f, K.Y + 3500.f));
	for (const FRoadStretch& Z : Stretches) if (Z.Zone == EZone::Pipe || Z.Zone == EZone::Alley) Shut.Add(FVector2f(Z.From - 2500.f, Z.To + 3000.f));
	for (const FJump& J : Job().Jumps) if (J.Width > 700.f) { const float S = Stretches[J.Stretch].From + J.At; Shut.Add(FVector2f(S - 5500.f, S + 6500.f)); }
	Shut.Add(FVector2f(BeaconS() - 4500.f, Length()));
	Shut.Sort([](const FVector2f& A, const FVector2f& B) { return A.X < B.X; });
	float Open = 3000.f;
	for (const FVector2f& K : Shut)
	{
		if (K.X - Open > 13000.f) AddTrucks(Open, K.X, Job().TruckGap);
		Open = FMath::Max(Open, K.Y);
	}

	// A crane boom hanging low over the steps.
	for (const FRoadStretch& Z : Stretches)
	{
		if (Z.Zone != EZone::Steps) continue;
		const float At = Z.To - 9000.f;
		if (At < Z.From + 3000.f || NeedsGap(At, 1.f, 800.f)) continue;
		Booms.Add(At);
		Put(Cloth0, At, 0.f, 330.f, FVector(110, 2600, 90));
		Put(Metal, At, 0.f, 430.f, FVector(60, 2600, 30));
		Put(Cloth0, At, HalfWidth(At) + 420.f, 0.f, FVector(300, 260, 700));
	}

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
		{ Wall0, Cube, {.29f,.24f,.21f}, TEXT("Brick"), 1, 190, .12f, 0, false, true, 0 }, { Wall1, Cube, {.43f,.345f,.235f}, TEXT("Plaster"), 1, 400, .12f, 0, false, true, 0 },
		{ Wall2, Cube, {.125f,.215f,.195f}, TEXT("Plaster2"), 1, 430, .12f, 0, false, true, 0 }, { Wall3, Cube, {.36f,.345f,.335f}, TEXT("Concrete"), 1, 700, .25f, 0, false, true, 0 },
		{ Far0, Cube, {.36f,.23f,.15f}, TEXT("Facade"), 1, 1300, 1, 0, false, true, 0 }, { Far1, Cube, {.27f,.235f,.19f}, TEXT("Facade"), 1, 1440, 1, 0, false, true, 0 },
		{ Window, TEXT("SM_Window"), {}, nullptr, 0, 0, 0, 0, false, false, 26000 }, { WindowLit, TEXT("SM_Window"), {}, nullptr, 0, 0, 0, 1, false, false, 0 },
		{ Shop, TEXT("SM_Shop"), {}, nullptr, 0, 0, 0, 0, false, false, 26000 }, { ShopLit, TEXT("SM_Shop"), {}, nullptr, 0, 0, 0, 1, false, false, 0 },
		{ WindowDusk, TEXT("SM_Window"), {}, nullptr, 0, 0, 0, 0, false, false, 34000 }, { ShopDusk, TEXT("SM_Shop"), {}, nullptr, 0, 0, 0, 0, false, false, 34000 },
		{ Glow, Cube, {1.f,.55f,.2f}, nullptr, .5f, 0, 0, 5, false, false, 0 }, { Trim, Cube, {.29f,.245f,.20f}, TEXT("Concrete"), 1, 420, .35f, 0, false, false, 0 },
		{ Metal, Cube, {.12f,.085f,.065f}, TEXT("Metal"), 1, 260, .2f, 0, false, true, 0 },
		{ Awning0, TEXT("SM_Awning"), {.36f,.045f,.03f}, nullptr, 0, 0, 0, 0, false, true, 20000 }, { Awning1, TEXT("SM_Awning"), {.42f,.25f,.075f}, nullptr, 0, 0, 0, 0, false, true, 20000 }, { Awning2, TEXT("SM_Awning"), {.085f,.18f,.185f}, nullptr, 0, 0, 0, 0, false, true, 20000 },
		{ Canopy0, TEXT("SM_Canopy"), {.36f,.045f,.03f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Canopy1, TEXT("SM_Canopy"), {.42f,.25f,.075f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Canopy2, TEXT("SM_Canopy"), {.085f,.18f,.185f}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Cloth0, Cube, {.38f,.045f,.03f}, TEXT("Cloth"), 1, 120, 0, 0, false, true, 0 }, { Cloth1, Cube, {.44f,.27f,.08f}, TEXT("Cloth"), 1, 120, 0, 0, false, true, 0 }, { Cloth2, Cube, {.09f,.19f,.20f}, TEXT("Cloth"), 1, 120, 0, 0, false, true, 0 },
		{ Crate, TEXT("SM_Crate"), {.27f,.155f,.075f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Barrel, TEXT("SM_Barrel"), {.27f,.055f,.03f}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Pipe, Cyl, {.20f,.115f,.075f}, TEXT("Metal"), .9f, 380, .25f, 0, false, true, 0 }, { Cable, Cube, {.02f,.02f,.02f}, nullptr, .9f, 0, 0, 0, false, false, 22000 },
		{ Guard, Cube, {}, nullptr, 1, 0, 0, 0, true, false, 0 }, { Ramp, Cube, {.30f,.18f,.09f}, TEXT("Wood"), 1, 260, .15f, 0, true, true, 0 },
		{ Person0, TEXT("SM_PersonJacketA"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Person1, TEXT("SM_PersonRobeA"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Person2, TEXT("SM_PersonPorterA"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Person3, TEXT("SM_PersonJacketB"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Person4, TEXT("SM_PersonRobeB"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Person5, TEXT("SM_PersonPorterB"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ PersonFar0, TEXT("SM_PersonJacketAFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { PersonFar1, TEXT("SM_PersonRobeAFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { PersonFar2, TEXT("SM_PersonPorterAFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { PersonFar3, TEXT("SM_PersonJacketBFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { PersonFar4, TEXT("SM_PersonRobeBFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { PersonFar5, TEXT("SM_PersonPorterBFar"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ PersonNell, TEXT("SM_PersonNell"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { PersonTomas, TEXT("SM_PersonTomas"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { PersonKestrel, TEXT("SM_PersonKestrel"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { PersonEli, TEXT("SM_PersonEli"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, 
		{ PersonTiny0, TEXT("SM_PersonJacketATiny"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { PersonTiny1, TEXT("SM_PersonRobeATiny"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { PersonTiny2, TEXT("SM_PersonPorterATiny"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { PersonTiny3, TEXT("SM_PersonJacketBTiny"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { PersonTiny4, TEXT("SM_PersonRobeBTiny"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { PersonTiny5, TEXT("SM_PersonPorterBTiny"), {}, nullptr, 0, 0, 0, 0, false, false, 0 },
		{ Beacon, TEXT("SM_Beacon"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Lens, TEXT("SM_BeaconLens"), {}, nullptr, 0, 0, 0, 0, false, false, 0 }, { DamTower, TEXT("SM_DamTower"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Dust, Cube, {.85f,.42f,.17f}, nullptr, 1, 0, 0, .35f, false, false, 0 }, { Lamp, TEXT("SM_BeaconLamp"), {}, nullptr, 0, 0, 0, 0, false, false, 0 },
		{ Ground, Cube, {.30f,.195f,.125f}, TEXT("Street"), 1, 2600, 0, 0, false, false, 0 }, { Water, Cube, {.05f,.07f,.075f}, nullptr, .08f, 0, 0, 0, false, false, 0 },
		{ Balcony, TEXT("SM_Balcony"), {}, nullptr, 0, 0, 0, 0, false, true, 22000 }, { AirCon, TEXT("SM_AirCon"), {.42f,.36f,.28f}, nullptr, 0, 0, 0, 0, false, false, 15000 },
		{ Stall, TEXT("SM_Stall"), {.33f,.06f,.035f}, nullptr, 0, 0, 0, 0, false, true, 18000 }, { Tank, TEXT("SM_WaterTank"), {}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Sign, TEXT("SM_Sign"), {.10f,.16f,.15f}, nullptr, 0, 0, 0, 0, false, true, 24000 },
		{ Truck0, TEXT("SM_Truck"), {.105f,.15f,.125f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Truck1, TEXT("SM_Truck"), {.36f,.20f,.07f}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ TruckWheel, TEXT("SM_TruckWheel"), {}, nullptr, 0, 0, 0, 0, false, true, 14000 },
		{ Car0, TEXT("SM_TownCar"), {.035f,.075f,.095f}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Car1, TEXT("SM_TownCar"), {.17f,.115f,.06f}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ CarWheel, TEXT("SM_CarWheel"), {}, nullptr, 0, 0, 0, 0, false, true, 14000 },
		{ Trash, TEXT("SM_Trash"), {}, nullptr, 0, 0, 0, 0, false, true, 12000 }, { Rubble, TEXT("SM_Rubble"), {}, nullptr, 0, 0, 0, 0, false, true, 14000 },
		{ Papers, TEXT("SM_Papers"), {}, nullptr, 0, 0, 0, 0, false, false, 7000 }, { Junk, TEXT("SM_Junk"), {.27f,.055f,.03f}, nullptr, 0, 0, 0, 0, false, true, 13000 },
		{ Flag, TEXT("SM_Flag"), {}, nullptr, 0, 0, 0, 0, false, true, 22000 },
		{ Jersey, TEXT("SM_Jersey"), {}, nullptr, 0, 0, 0, 0, false, true, 20000 }, { Trestle, TEXT("SM_Trestle"), {}, nullptr, 0, 0, 0, 0, false, true, 18000 },
		{ Wagon0, TEXT("SM_Wagon"), {.24f,.075f,.035f}, nullptr, 0, 0, 0, 0, false, true, 26000 }, { Wagon1, TEXT("SM_Wagon"), {.10f,.13f,.11f}, nullptr, 0, 0, 0, 0, false, true, 26000 },
		{ Container0, TEXT("SM_Container"), {.34f,.05f,.03f}, nullptr, 0, 0, 0, 0, false, true, 30000 }, { Container1, TEXT("SM_Container"), {.055f,.15f,.17f}, nullptr, 0, 0, 0, 0, false, true, 30000 }, { Container2, TEXT("SM_Container"), {.42f,.25f,.075f}, nullptr, 0, 0, 0, 0, false, true, 30000 },
		{ Rock, TEXT("SM_Rock"), {.38f,.25f,.155f}, TEXT("Concrete"), 1, 420, .2f, 0, false, true, 0 }, { Arch, TEXT("SM_Arch"), {}, nullptr, 0, 0, 0, 0, false, true, 0 }, { Ship, TEXT("SM_Ship"), {.045f,.05f,.06f}, nullptr, 0, 0, 0, 0, false, true, 0 },
		{ Spark, Cube, {1.f,.55f,.16f}, nullptr, .5f, 0, 0, 30, false, false, 0 }, { Chip, Cube, {.16f,.11f,.07f}, nullptr, .9f, 0, 0, 0, false, false, 0 }, { Puff, Ball, {}, nullptr, 0, 0, 0, 0, false, false, 0 },
		{ Kerb, Cube, {.43f,.39f,.34f}, TEXT("Concrete"), 1, 190, .15f, 0, false, false, 13000 }, { Mark, Cube, {.62f,.58f,.49f}, TEXT("Concrete"), 1, 150, .3f, 0, false, false, 12000 },
		{ Stone, Cube, {.36f,.31f,.25f}, TEXT("Concrete"), 1, 230, .2f, 0, false, false, 16000 },
		{ Tree0, TEXT("SM_Tree0"), {}, nullptr, 0, 0, 0, 0, false, true, 17000 }, { Tree1, TEXT("SM_Tree1"), {}, nullptr, 0, 0, 0, 0, false, true, 17000 },
		{ Ivy, TEXT("SM_Ivy"), {}, nullptr, 0, 0, 0, 0, false, false, 13000 }, { Planter, TEXT("SM_Planter"), {}, nullptr, 0, 0, 0, 0, false, false, 9000 },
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
		// One model for a whole kind of thing. Letting every window pick its own doubles the number of drawing calls, and those cost more than the triangles.
		C->bUseGpuLodSelection = false;
		C->SetForcedLodModel(StormPhone::Light() && Mesh->GetNumLODs() > 1 ? 2 : 1);
		if (bModel)
		{
			const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
			for (int32 m = 0; m < Slots.Num(); ++m)
			{
				const FName Slot = Slots[m].MaterialSlotName;
				static const float ShoulderY[] = { 19.8f, 17.3f, 17.9f, 16.9f, 19.3f, 17.5f, /* the four in the story */ 16.7f, 18.6f, 17.6f, 19.0f }; // from make_heads.py, which prints them
				if (L.Tex) C->SetMaterial(m, Surface(this, L.Tex, L.C, L.Rough, L.Tile, L.Dust));
				else if (g >= Person0 && g <= PersonEli) C->SetMaterial(m, PersonMaterial(Slot, ShoulderY[g >= PersonNell ? 6 + g - PersonNell : (g - Person0) % 6], g <= Person5 || g >= PersonNell));
				else if (g == Flag)
				{
					UMaterialInstanceDynamic* F = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Flag.M_Flag")), this);
					F->SetVectorParameterValue(TEXT("Side"), FLinearColor(WindDir()));
					C->SetMaterial(m, F);
				}
				else if (Slot == TEXT("Core")) C->SetMaterial(m, Textured(this, TEXT("/Game/StormRun/Materials/M_Lamp.M_Lamp"), TEXT("Clean"), FLinearColor(1.f, .60f, .24f), .35f, 1.f, 0.f, 0.f, g == Lens ? 26.f : 16.f));
				else if (g >= Window && g <= ShopDusk && Slot == TEXT("Pane")) C->SetMaterial(m, PaneMaterial(this, L.Emissive > 0.f));
				else C->SetMaterial(m, PartMaterial(this, Slot, &L.C, L.Emissive > 0.f));
			}
		}
		else
		{
			UMaterialInstanceDynamic* M = L.Tex ? Surface(this, L.Tex, L.C, L.Rough, L.Tile, L.Dust, g == Metal || g == Pipe ? .45f : 0.f) : Tint(L.C, L.Rough, L.Emissive);
			C->SetMaterial(0, M);
			if (L.Tex && L.Mesh == Cube) M->SetScalarParameterValue(TEXT("Flat"), 1.f);
			if (g >= Wall0 && g <= Wall3) M->SetScalarParameterValue(TEXT("Grime"), .8f);
			if (g == Water) C->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Water.M_Water")));
			if (g == Puff) { C->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Puff.M_Puff"))); C->NumCustomDataFloats = 4; }
		}
		C->SetCastShadow(L.bShadow);
		C->SetCollisionProfileName(L.bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
		if (g == Guard) C->SetVisibility(false);
		float Cull = L.Cull;
		if (StormPhone::Light())
		{
			// Street things end where the haze hides them; walls, ground and landmarks stay to the horizon.
			const bool bStays = (g >= Wall0 && g <= Wall3) || g == Far0 || g == Far1 || g == Ground || g == Water || g == Guard || g == Beacon || g == Lens || g == Lamp || g == DamTower || g == Arch || g == Ship || g == Ramp || (g >= Person0 && g <= PersonEli) || g == Spark || g == Chip || g == Puff || g == Dust;
			Cull = Cull > 0.f ? Cull * 0.55f : bStays ? 0.f : 14000.f;
			if (g == Trash || g == Rubble || g == Junk || g == Flag || g == Balcony || g == Sign || g == Stall || g == TruckWheel || g == CarWheel || g == Far0 || g == Far1) C->SetCastShadow(false);
		}
		if (Cull > 0.f) C->SetCullDistances(Cull * 0.85f, Cull);
		// Thin hollow models make poor distance fields and black out their own sky light.
		if (g >= Person0 && g <= PersonEli) { C->NumCustomDataFloats = PoseFloats; C->SetBoundsScale(1.3f); }
		if (g == Lamp || g == Lens) C->NumCustomDataFloats = 1;
		if (bModel || g == Dust || g == Stone || g == Kerb || g == Mark || g == Metal || g == Trim) C->bAffectDistanceFieldLighting = false;
		// Everything that stays put is wet or white according to the stretch it stands in.
		const bool bStill = !(g >= Person0 && g <= PersonEli) && g != Dust && g != Lamp && g != Lens && g != Truck0 && g != Truck1 && g != TruckWheel && g != Car0 && g != Car1 && g != CarWheel && g != Glow && g != Guard && g != Cable && g != Ground && g != Flag && g != Spark && g != Chip && g != Puff;
		if (bStill) C->NumCustomDataFloats = 11;
		C->RegisterComponent();
		C->AddInstances(Pending[g], false, true);
		if (bStill)
		{
			for (int32 i = 0; i < Pending[g].Num(); ++i)
			{
				const FVector At = Pending[g][i].GetLocation();
				float Best = TNumericLimits<float>::Max(), Near = 0.f;
				for (int32 r = 0; r < Route.Num(); r += 6) if (const float D = FVector::DistSquared2D(Route[r].P, At); D < Best) { Best = D; Near = Route[r].S; }
				const float Wet = WeatherAt(Near, EWeather::Rain), White = WeatherAt(Near, EWeather::Snow);
				if (Wet > 0.f) C->SetCustomDataValue(i, 9, Wet, false);
				if (White > 0.f) C->SetCustomDataValue(i, 10, White, false);
			}
			C->MarkRenderStateDirty();
		}
		Groups[g] = C;
		Pending[g].Reset();
	}
}

// ---------------------------------------------------------------- per-frame

void AStormWorld::CountTriangles(const FVector& Eye, const FVector& Way) const
{
	struct FRow { double Tris; int32 Seen, All, Lods, Each; FString Name; bool bShadow; };
	TArray<FRow> Rows;
	for (const TObjectPtr<UInstancedStaticMeshComponent>& C : Groups)
	{
		if (!C || !C->GetStaticMesh() || !C->IsVisible()) continue;
		FRow R{ 0., 0, C->GetInstanceCount(), C->GetStaticMesh()->GetNumLODs(), C->GetStaticMesh()->GetNumTriangles(0), C->GetStaticMesh()->GetName(), (bool)C->CastShadow };
		for (int32 i = 0; i < R.All; ++i)
		{
			FTransform T;
			C->GetInstanceTransform(i, T, true);
			const FVector To = T.GetLocation() - Eye;
			const double Far = To.Size();
			if (T.GetScale3D().X < 0.01 || (C->InstanceEndCullDistance > 0 && Far > C->InstanceEndCullDistance) || (Far > 600. && (To / Far | Way) < 0.6)) continue;
			++R.Seen;
		}
		R.Tris = double(R.Seen) * R.Each;
		Rows.Add(R);
	}
	Rows.Sort([](const FRow& A, const FRow& B) { return A.Tris > B.Tris; });
	double Sum = 0.;
	for (const FRow& R : Rows) Sum += R.Tris;
	UE_LOG(LogTemp, Display, TEXT("STORM triangles %.0f k in view before finer models give way to coarser ones"), Sum / 1000.);
	for (int32 i = 0; i < FMath::Min(Rows.Num(), 32); ++i) UE_LOG(LogTemp, Display, TEXT("STORM triangles %8.1f k  %-16s %6d each, %5d of %5d, %d lods%s"), Rows[i].Tris / 1000., *Rows[i].Name, Rows[i].Each, Rows[i].Seen, Rows[i].All, Rows[i].Lods, Rows[i].bShadow ? TEXT(", shadow") : TEXT(""));
}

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
	// Copper Row is packed, the steps less so. The rider may start in either.
	auto Rows = [this](auto&& Each)
	{
		for (const FRoadStretch& Z : Stretches)
			if (Z.Zone == EZone::Market || Z.Zone == EZone::Steps) Each(Z.Zone == EZone::Market, Z.From, Z.To - (Z.Zone == EZone::Market ? 600.f : 500.f), FMath::Min(1.f, (Z.To - Z.From) / 40000.f));
	};
	Rows([&](bool bRow, float From, float To, float Part) { Fill(From > 0.f ? From + 2500.f : 2200.f, To, bRow ? FMath::RoundToInt(800.f * (To - From > 55000.f ? 1.f : (To - From) / 60000.f)) : FMath::RoundToInt(340.f * Part)); });
	// People out in the roadway, who scatter when something comes.
	auto Road = [&](float From, float To, int32 Count)
	{
		while (Count-- > 0)
		{
			const float S = Rng.FRandRange(From, To), Side = Rng.FRand() < 0.5f ? -1.f : 1.f, H = HalfWidth(S);
			Add(S, Side * Rng.FRandRange(H * 0.35f, H), Rng.FRandRange(80.f, 150.f) * (Rng.FRand() < 0.5f ? -1.f : 1.f), 0.f, EHabit::Walk);
		}
	};
	// A few hands about in the working districts, more in the alleys.
	for (const FRoadStretch& Z : Stretches)
	{
		const float Long = Z.To - Z.From;
		if (Z.Zone == EZone::Alley) { Fill(Z.From + 1500.f, Z.To - 500.f, FMath::RoundToInt(170.f * Long / 40000.f)); }
		if (Z.Zone == EZone::Yard || Z.Zone == EZone::Quay || Z.Zone == EZone::Quarry) Fill(Z.From + 1500.f, Z.To - 500.f, FMath::RoundToInt((Z.Zone == EZone::Quarry ? 24.f : 60.f) * Long / 40000.f));
	}
	Rows([&](bool bRow, float From, float To, float Part) { Road(From > 0.f ? From + 2500.f : 3500.f, To, bRow ? FMath::RoundToInt(130.f * (To - From > 55000.f ? 1.f : (To - From) / 60000.f)) : FMath::RoundToInt(50.f * Part)); });
	// Dam hands along the parapet, and a small crowd waiting for the light.
	for (int32 i = 0; i < 34; ++i)
	{
		const float S = Rng.FRandRange(Stretches.Last().From + 500.f, BeaconS() - 1500.f), Side = Rng.FRand() < 0.5f ? -1.f : 1.f, Lat = (HalfWidth(S) - Rng.FRandRange(15.f, 60.f)) * Side;
		if (i % 2) Add(S, Lat, 0.f, Rng.FRandRange(0.f, 360.f), (EHabit)Rng.RandRange(1, 3)); else Add(S, Lat, Rng.FRandRange(70.f, 120.f), 0.f, EHabit::Walk);
	}
	for (int32 i = 0; i < 44; ++i)
	{
		const float Side = i % 2 ? 1.f : -1.f;
		Add(BeaconS() + Rng.FRandRange(300.f, 5200.f), Side * Rng.FRandRange(330.f, 720.f), 0.f, Rng.FRandRange(-25.f, 25.f), (EHabit)Rng.RandRange(1, 3));
	}
	// In order along the route, so neighbours never share a set of body parts.
	Walkers.Sort([](const FWalker& A, const FWalker& B) { return A.HomeS < B.HomeS; });
	const FTransform Nowhere(FQuat::Identity, FVector(0, 0, -100000.f), FVector(0.001f));
	for (int32 G = Person0; G <= PersonEli; ++G) Pending[G].Init(Nowhere, G >= PersonNell ? 1 : Pool() / 6);
}

void AStormWorld::UpdateCrowd(float Dt, float InS, float InLat, float InSpeed)
{
	STORM_COST("UpdateCrowd");
	if (!Groups.Num() || !Walkers.Num()) return;
	const bool bPhone = StormPhone::Light();
	const float Far = bPhone ? 9000.f - 1500.f * StormPhone::Tier() : 17500.f, FreeFar = bPhone ? 8000.f - 1500.f * StormPhone::Tier() : 15500.f;
	const float Share = 1.f - 0.3f * (bPhone ? StormPhone::Tier() : 0);
	constexpr float Behind = 2200.f, Thigh = 41.f, Shin = 38.f, HipZ = 88.f;
	static const FLinearColor Cloth[] = { {.17f,.105f,.065f}, {.075f,.105f,.12f}, {.30f,.22f,.13f}, {.24f,.055f,.035f}, {.10f,.12f,.07f}, {.36f,.29f,.21f}, {.055f,.05f,.055f}, {.33f,.17f,.05f}, {.13f,.19f,.19f}, {.20f,.15f,.12f} };
	static const FLinearColor Legs[] = { {.06f,.05f,.045f}, {.11f,.085f,.06f}, {.05f,.065f,.085f}, {.17f,.13f,.09f}, {.085f,.09f,.065f} };
	// Three tones for each of the six heads, in the order the heads are listed.
	static const FLinearColor Skins[6][3] = {
		{ {.42f,.26f,.175f}, {.36f,.215f,.14f}, {.47f,.31f,.22f} }, { {.23f,.125f,.078f}, {.15f,.082f,.052f}, {.31f,.18f,.115f} }, { {.40f,.255f,.17f}, {.33f,.20f,.13f}, {.45f,.30f,.21f} },
		{ {.48f,.32f,.225f}, {.42f,.27f,.18f}, {.36f,.215f,.14f} }, { {.15f,.082f,.052f}, {.20f,.11f,.068f}, {.28f,.16f,.10f} }, { {.42f,.27f,.17f}, {.36f,.22f,.135f}, {.31f,.18f,.115f} } };

	const FTransform Nowhere(FQuat::Identity, FVector(0, 0, -100000.f), FVector(0.001f));
	// One figure per person, near or far version; its pose travels as numbers beside it and the material bends it.
	// Those nearest move every frame. Further off, where a step is less than a pixel, fifty and then thirty times a second will do.
	const bool bAll = Dt <= 0.f || Stage.Num() > 0;
	bool bSend[22];
	++CrowdFrame;
	for (int32 k = 0; k < 22; ++k)
	{
		const int32 Many = k < 18 ? Pool() / 6 : 1;
		if (Stands[k].Num() != Many)
		{
			Stands[k].Init(Nowhere, Many); Whose[k].Init(INDEX_NONE, Many); SeenOn[k].Init(0, Many); Poses[k].SetNumZeroed(Many * PoseFloats);
			SendIn[k] = 0.004f * (k % 6);
		}
		SendIn[k] -= Dt;
		bSend[k] = bAll || k < 6 || k >= 18 || SendIn[k] <= 0.f;
		if (bSend[k]) SendIn[k] = k < 12 ? 0.018f : 0.030f;
	}
	const auto bDue = [&bSend] { TStaticArray<bool, 22> D; for (int32 k = 0; k < 22; ++k) D[k] = bSend[k]; return D; }();
	int32 First = INDEX_NONE, Last = INDEX_NONE;
	CrowdShown = 0;
	const bool bFree = IsFree();

	for (int32 i = 0; i < Walkers.Num(); ++i)
	{
		FWalker& W = Walkers[i];
		if (Stage.Num() && W.Role < 0)
		{
			// Nobody walks through a scene, or uses the body of somebody in it.
			if (FMath::Abs(W.S - StageS) < 800.f && FMath::Abs(W.Lat) < HalfWidth(StageS) + 60.f) continue;
			bool bTaken = false;
			for (const auto& X : Stage) bTaken |= !bFree && X.Key % Pool() == i % Pool();
			if (bTaken) continue;
		}
		float BikeS = InS, BikeLat = InLat, BikeSpeed = InSpeed, Way = 1.f, Ahead = W.HomeS - BikeS;
		if (bFree)
		{
			// Distance counts here, in any direction, and the bike as it is seen from their own street.
			Ahead = Dressed(W, i, W.Role >= 0 || FMath::Frac(i * 0.61803f) < Share ? FreeFar : 0.f);
			if (Ahead < 0.f) continue;
			const FOn& X = Seen[W.Street];
			Way = X.Dir;
			BikeSpeed = X.bIn ? FMath::Abs(X.Speed) : 0.f;
			BikeS = X.bIn ? X.S : W.S + 100000.f * Way;
			BikeLat = X.Lat;
		}
		else if (Ahead < -Behind || Ahead > Far || (W.Role < 0 && FMath::Frac(i * 0.61803f) >= Share)) continue;
		if (W.Role < 0)
		{
			if (First == INDEX_NONE) First = i;
			Last = i;
			if (!bFree && i - First >= Pool()) continue;
		}
		++CrowdShown;
		W.Clock += Dt;

		// ---- where they are going
		const float Gap = (W.S - BikeS) * Way;
		bool bRun = false;
		if (BikeSpeed > 300.f && Gap > -250.f && Gap < BikeSpeed * 0.95f && FMath::Abs(W.Lat - BikeLat) < 235.f)
		{
			W.Dodge = W.Lat > BikeLat ? 430.f : -430.f;
			bRun = true;
		}
		if (HornTime > 0.f && Gap > 0.f && Gap < 4500.f && FMath::Abs(W.Lat - BikeLat) < 420.f)
		{
			W.Dodge = W.Lat > BikeLat ? 400.f : -400.f;
			bRun = true;
		}
		for (const FTruck& T : Trucks)
		{
			const float Off = (W.S - T.S) * T.Dir;
			if (Off > -420.f && Off < 1500.f && FMath::Abs(W.Lat - T.Lat) < 185.f) { W.Dodge = 330.f * T.Dir; bRun = true; }
		}
		// When the siren goes they make for the nearest door, some sooner than others, and come out again afterwards.
		const float Door = HalfWidth(W.HomeS) + FMath::Max(Shoulder(W.HomeS) - 45.f, -10.f), Way2 = ZoneAt(W.HomeS) == EZone::Quay ? -1.f : W.HomeLat < 0.f ? -1.f : 1.f;
		const bool bHide = bFree && Alarm > 0.08f + 0.6f * FMath::Frac(i * 0.61803f), bThere = W.Lat * Way2 > Door - 30.f;
		if (bHide && !bThere) { W.Dodge = 300.f * Way2; bRun = true; }
		W.In = FMath::Clamp(W.In + Dt * (bHide && bThere ? 2.5f : -2.f), 0.f, 1.f);
		if (!bRun) W.Dodge = FMath::FInterpTo(W.Dodge, 0.f, Dt, 3.f);
		// Strollers turn back at the end of their beat.
		if (W.Speed != 0.f && FMath::Abs(W.S - W.HomeS) > 1100.f) W.Speed = FMath::Abs(W.Speed) * (W.S > W.HomeS ? -1.f : 1.f);
		const float Home = W.HomeLat - W.Lat, HomeAlong = W.Speed != 0.f ? 0.f : W.HomeS - W.S;
		float Along = W.Speed + (FMath::Abs(HomeAlong) > 12.f ? FMath::Clamp(HomeAlong, -W.Hurry, W.Hurry) : 0.f), Across = FMath::Abs(Home) > 12.f ? FMath::Clamp(Home * 0.8f, -95.f, 95.f) : 0.f;
		if (bHide && bThere) Along = Across = W.Dodge = 0.f;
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
		const float Hash = FMath::Frac(i * 0.61803f), Size = SizeOf(i);
		W.Gait = FMath::Frac(W.Gait + Step * Dt / (Stride * Size));
		const float Sink = FMath::Min(Thigh + Shin - FMath::Sqrt(FMath::Max(FMath::Square(77.5f) - Reach * Reach, 1.f)), 13.f);
		const float Dip = (Sink * (0.62f + 0.38f * FMath::Cos(W.Gait * 4.f * PI))) * Move + 0.8f * (1.f - Move);
		const float Hip = W.bSit ? 47.f : HipZ - Dip;

		const float Tall = Size * FMath::Clamp(((bFree ? FreeFar : Far) - Ahead) / 1200.f, 0.01f, 1.f) * FMath::Max(1.f - W.In, 0.01f);
		FVector P, T, R;
		Sample(W.S, P, T, R);
		const FTransform Root(FRotator(0.f, T.Rotation().Yaw + W.Facing, 0.f), P + R * W.Lat, FVector(Tall));
		const int32 Slot = bFree ? W.Slot : i % Pool();
		W.At = Root.GetLocation();

		// ---- body: leans into a run, sways over the standing foot, shoulders turn against the hips
		const float Beat = W.Gait * 2.f * PI, Idle = 1.f - Move;
		W.Bow = FMath::FInterpTo(W.Bow, W.Habit == EHabit::Bow ? 1.f : W.Habit == EHabit::Hold ? 0.55f : 0.f, Dt, 3.f);
		W.Joy = FMath::FInterpTo(W.Joy, W.Habit == EHabit::Glad ? 1.f : 0.f, Dt, 4.f);
		const FQuat Chest = FRotator(-7.f * W.Bow + 5.f * W.Joy, 0.f, 0.f).Quaternion() * FRotator(-(2.f * Move + 13.f * Run) + Idle * 1.2f * FMath::Sin(W.Clock * 0.9f), Move * 6.f * FMath::Cos(Beat) + Idle * 7.f * FMath::Sin(W.Clock * 0.43f + Hash * 9.f), Move * 1.8f * FMath::Sin(Beat) + Idle * 1.6f * FMath::Sin(W.Clock * 0.6f)).Quaternion();
		const FVector Pelvis(0.f, Move * 1.8f * FMath::Sin(Beat) + Idle * 1.5f * FMath::Sin(W.Clock * 0.6f), Hip);

		// ---- head: watches the bike go by when it is close, otherwise glances about
		static const bool bPortraits = FParse::Param(FCommandLine::Get(), TEXT("StormWatch"));
		const float Off = bFree ? Ahead : Gap;
		const int32 Level = FMath::Abs(Off) < (bPortraits || W.Role >= 0 ? 16000.f : bPhone ? 420.f : 1300.f) ? 0 : Off < (bPhone ? 1700.f : 3600.f) ? 1 : 2;
		const float ToBike = FMath::FindDeltaAngleDegrees(W.Facing, FMath::RadiansToDegrees(FMath::Atan2(BikeLat - W.Lat, BikeS - W.S)));
		const bool bNotice = Gap < 2400.f && Gap > -1500.f && FMath::Abs(ToBike) < 115.f && !bRun && W.Habit != EHabit::Hold;
		const float Glance = Idle * 16.f * FMath::Sin(W.Clock * 0.7f + Hash * 20.f) + 7.f * FMath::Sin(W.Clock * 0.37f + Hash * 11.f);
		W.Look = FMath::FInterpTo(W.Look, bNotice ? FMath::Clamp(ToBike, -68.f, 68.f) : W.Habit == EHabit::Hold ? 0.f : Glance, Dt, 5.f);
		const FQuat HeadQ = FQuat::Slerp(Chest, FQuat::Identity, 0.75f) * FRotator((W.Habit == EHabit::Talk ? Idle * 3.f * FMath::Sin(W.Clock * 2.3f) : 0.f) - 21.f * W.Bow + 9.f * W.Joy, W.Look * (1.f - 0.6f * W.Bow), 0.f).Quaternion();
		// Nell, Tomas, Kestrel and Eli have a body each; everybody else shares six.
		static const int32 Own[5] = { 18, 19, 20, INDEX_NONE, 21 };
		const bool bOwn = W.Role >= 0 && Own[W.Role % 5] != INDEX_NONE;
		const int32 Model = bOwn ? Own[W.Role % 5] : Slot % 6 + Level * 6, Place = bOwn ? 0 : Slot / 6;
		SeenOn[Model][Place] = CrowdFrame;
		if (!bDue[Model] && Whose[Model][Place] == i) continue;
		Whose[Model][Place] = i;
		bSend[Model] = true;
		Stands[Model][Place] = Root;
		float* const Pose = &Poses[Model][Place * PoseFloats];
		if (Level == 0)
		{
			// ---- face: blinks every few seconds, now and then twice; the mouth follows the syllables
			const float Beat5 = W.Clock * 0.23f + Hash * 7.f, Since = FMath::Frac(Beat5) / 0.23f, Again = Since - 0.34f;
			auto Shut = [](float U) { return U > 0.f && U < 0.17f ? FMath::Sin(PI * U / 0.17f) : 0.f; };
			const float Blink = FMath::Max(Shut(Since), FMath::Frac(FMath::FloorToFloat(Beat5) * 0.618f) < 0.25f ? Shut(Again) : 0.f);
			const bool bSays = W.Role >= 0 ? W.Clock < W.Speaks : W.Habit == EHabit::Talk && FMath::Sin(W.Clock * 0.9f + Hash * 30.f) > 0.f;
			const float Say = bSays ? 0.72f * FMath::Clamp(0.20f + 0.20f * FMath::Sin(W.Clock * 17.f) + 0.13f * FMath::Sin(W.Clock * 10.3f + 1.f) + 0.08f * FMath::Sin(W.Clock * 29.f), 0.f, 0.5f) : 0.f;
			W.Face[0] = FMath::Clamp(Blink + 0.16f * W.Bow, 0.f, 1.f);
			W.Face[1] = FMath::FInterpTo(W.Face[1], Say, Dt, 22.f);
			W.Face[2] = FMath::FInterpTo(W.Face[2], 0.55f * W.Joy + (W.Habit == EHabit::Hold ? 0.4f : 0.f), Dt, 5.f);
			W.Face[3] = FMath::FInterpTo(W.Face[3], W.Habit == EHabit::Bow ? 0.62f : W.Habit == EHabit::Hold ? 0.35f : 0.f, Dt, 3.f);
			for (int32 k = 0; k < 4; ++k) Pose[36 + k] = W.Face[k];
		}
		auto Turn = [Pose](int32 At, const FQuat& Q) { const float Sign = Q.W < 0.f ? -1.f : 1.f; Pose[At] = Q.X * Sign; Pose[At + 1] = Q.Y * Sign; Pose[At + 2] = Q.Z * Sign; };
		// Those with a part to play always wear the same.
		static const FLinearColor Dressed3[5][3] = { { {.075f,.105f,.12f}, {.06f,.05f,.045f}, {.36f,.22f,.14f} }, { {.17f,.105f,.065f}, {.085f,.09f,.065f}, {.40f,.255f,.17f} }, { {.03f,.12f,.08f}, {.05f,.05f,.055f}, {.42f,.27f,.18f} }, { {.2f,.09f,.04f}, {.05f,.05f,.055f}, {.40f,.255f,.17f} }, { {.13f,.045f,.028f}, {.055f,.062f,.085f}, {.38f,.24f,.155f} } };
		const FLinearColor Dyes[3] = { Cloth[(i * 7 + i / 10) % UE_ARRAY_COUNT(Cloth)], Legs[(i * 3 + i / 7) % UE_ARRAY_COUNT(Legs)], Skins[Slot % 6][(i / 6 + i / 40) % 3] };
		for (int32 k = 0; k < 3; ++k) { const FLinearColor& Y = W.Role >= 0 ? Dressed3[W.Role % 5][k] : Dyes[k]; Pose[k * 3] = Y.R; Pose[k * 3 + 1] = Y.G; Pose[k * 3 + 2] = Y.B; }
		Pose[9] = Pelvis.Y; Pose[10] = Pelvis.Z;
		Turn(12, Chest);
		Turn(15, HeadQ);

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
			if (W.bSit) { FootX = 43.f - 5.f * k; Lift = 0.f; Tip = 0.f; }
			// Two-bone leg from hip to ankle, knee forward.
			const FVector HipAt = Pelvis + FVector(0.f, 9.2f * Side, -1.f);
			const float Dx = FootX - HipAt.X, Dz = HipAt.Z - (8.f + Lift), D = FMath::Clamp(FMath::Sqrt(Dx * Dx + Dz * Dz), 20.f, Thigh + Shin - 0.4f);
			const float Bend = FMath::Acos((Thigh * Thigh + D * D - Shin * Shin) / (2.f * Thigh * D)), Knee = PI - FMath::Acos((Thigh * Thigh + Shin * Shin - D * D) / (2.f * Thigh * Shin));
			const float A1 = FMath::Atan2(Dx, Dz) + Bend, A2 = A1 - Knee;
			Pose[18 + 3 * k] = A1; Pose[19 + 3 * k] = A2; Pose[20 + 3 * k] = FMath::DegreesToRadians(Tip);

			// Arms swing against the legs; standing people talk with their hands, fold their arms or let them hang.
			float Arm = -FMath::Lerp(20.f, 42.f, Run) * FMath::Cos(Phase * 2.f * PI), Elbow = FMath::Lerp(16.f, 82.f, Run) + 9.f * FMath::Cos(Phase * 2.f * PI + PI), In = 0.f, Out = 5.f;
			float RestArm = 3.f, RestElbow = 12.f, RestIn = 0.f;
			if (W.Habit == EHabit::Talk && (k || Hash > 0.5f)) { const float G = W.Clock * 2.1f + k * 1.7f; RestArm = 22.f + 12.f * FMath::Sin(G); RestElbow = 72.f + 26.f * FMath::Sin(G * 1.37f + 1.f); RestIn = 14.f * FMath::Sin(G * 0.8f); }
			if (W.Habit == EHabit::Fold) { RestArm = 24.f + 5.f * k; RestElbow = 82.f; RestIn = 62.f; }
			if (W.Habit == EHabit::Bow) { RestArm = 16.f; RestElbow = 50.f; RestIn = 40.f; }
			if (W.Habit == EHabit::Glad) { RestArm = 58.f + 10.f * FMath::Sin(W.Clock * 5.f + k); RestElbow = 74.f + 12.f * FMath::Sin(W.Clock * 5.f + k * 2.f); RestIn = -14.f; }
			if (W.Habit == EHabit::Hold) { RestArm = 60.f - 16.f * k; RestElbow = 38.f; RestIn = 34.f; }
			if (W.bSit && W.Habit != EHabit::Glad && W.Habit != EHabit::Talk) { RestArm = 24.f; RestElbow = 46.f; RestIn = 14.f; }
			if (W.Role >= 0)
			{
				// In a scene the arms move from one pose to the next instead of jumping.
				W.Rest[k] = FVector3f(FMath::VInterpTo(FVector(W.Rest[k]), FVector(RestArm, RestElbow, RestIn), Dt, 5.f));
				RestArm = W.Rest[k].X; RestElbow = W.Rest[k].Y; RestIn = W.Rest[k].Z;
			}
			Arm = FMath::Lerp(RestArm, Arm, Move); Elbow = FMath::Lerp(RestElbow, Elbow, Move); In = RestIn * Idle;
			const FQuat Upper = Chest * FRotator(Arm, 0.f, -Out * Side).Quaternion();
			const FQuat Lower = Upper * FRotator(0.f, -In * Side, 0.f).Quaternion() * FRotator(Elbow, 0.f, 0.f).Quaternion();
			Turn(24 + 6 * k, Upper);
			Turn(27 + 6 * k, Lower);
		}
	}
	if (First != INDEX_NONE) CrowdPeak = FMath::Max(CrowdPeak, bFree ? CrowdShown : Last - First + 1);
	for (int32 k = 0; k < 22; ++k)
	{
		UInstancedStaticMeshComponent* C = Groups[Person0 + k];
		if (!C) continue;
		// Whoever has gone leaves at once.
		for (int32 i = 0; i < Whose[k].Num(); ++i) if (Whose[k][i] != INDEX_NONE && SeenOn[k][i] != CrowdFrame) { Whose[k][i] = INDEX_NONE; Stands[k][i] = Nowhere; bSend[k] = true; }
		if (!bSend[k]) continue;
		// Only the numbers travel. Marking the render state as well would build everything about the figures anew every frame.
		C->BatchUpdateInstancesTransforms(0, Stands[k], true, false, true);
		C->SetCustomData(0, Stands[k].Num() - 1, Poses[k], false);
	}
}

void AStormWorld::UpdateDust(float Dt, const FVector& Cam, float Storm)
{
	STORM_COST("UpdateDust");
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
	Groups[Dust]->BatchUpdateInstancesTransforms(0, X, true, false, true);
}

float AStormWorld::WeatherAt(float S, EWeather W) const
{
	if (IsFree()) return DistrictWeather(S, W);
	float Most = 0.f;
	for (int32 i = 0; i < Stretches.Num() && i < Job().Weather.Num(); ++i)
	{
		if (Job().Weather[i] != W) continue;
		// Weather comes on gradually in the open, but stops at the door of a hall.
		auto Ease = [this](int32 Next) { return Stretches.IsValidIndex(Next) && Stretches[Next].Zone == EZone::Hall ? 500.f : 5000.f; };
		const float In = i ? FMath::Clamp((S - Stretches[i].From) / Ease(i - 1) + 0.5f, 0.f, 1.f) : 1.f;
		const float Out = i < Stretches.Num() - 1 ? FMath::Clamp((Stretches[i].To - S) / Ease(i + 1) + 0.5f, 0.f, 1.f) : 1.f;
		Most = FMath::Max(Most, FMath::Min(In, Out));
	}
	return FMath::SmoothStep(0.f, 1.f, Most);
}

void AStormWorld::BuildPickups()
{
	FRandomStream Dice(Job().Seed * 17 + 3);
	auto Part = [this](const TCHAR* Model, FVector At, FVector Size, FRotator Turn, UMaterialInterface* M)
	{
		const bool bModel = FCString::Strncmp(Model, TEXT("SM_"), 3) == 0;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->ComponentTags.Add(GenTag);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, bModel ? *FString::Printf(TEXT("/Game/StormRun/Meshes/%s.%s"), Model, Model) : Model);
		C->SetStaticMesh(Mesh);
		if (M) C->SetMaterial(0, M);
		else for (int32 i = 0; i < Mesh->GetStaticMaterials().Num(); ++i) C->SetMaterial(i, PartMaterial(this, Mesh->GetStaticMaterials()[i].MaterialSlotName));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(bModel);
		C->bAffectDistanceFieldLighting = false;
		C->SetWorldLocationAndRotation(At, Turn);
		C->SetWorldScale3D(Size / 100.f);
		C->RegisterComponent();
		PickupParts.Add(C);
	};
	const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FLinearColor Green(.10f, 1.f, .32f), Orange(1.f, .36f, .05f);
	const TArray<FVector2f> Taken = PieceRanges();
	auto Free = [&](float S, float Lat, float Room)
	{
		for (const FObstacle& O : Obstacles) if (O.V == 0.f && !O.bBig && FMath::Abs(O.S - S) < 1100.f && FMath::Abs(O.Lat - Lat) < O.Radius + Room) return false;
		for (const FVector2f& K : Taken) if (FMath::IsWithin(S, K.X - 1800.f, K.Y + 2200.f)) return false;
		for (const FJump& J : Job().Jumps) if (FMath::IsWithin(S, Stretches[J.Stretch].From + J.At - 2500.f, Stretches[J.Stretch].From + J.At + 5500.f)) return false;
		return true;
	};
	auto Place = [&](EPickup Kind, float Near)
	{
		for (int32 Try = 0; Try < 180; ++Try)
		{
			const float S = Near + (Try / 3) * 260.f, Lat = Dice.FRandRange(-270.f, 270.f) * (ZoneAt(S) == EZone::Pipe ? .35f : 1.f);
			if (!Free(S, Lat, Kind == EPickup::Drop ? 230.f : 150.f)) continue;
			if (Pickups.ContainsByPredicate([S](const FPickup& X) { return FMath::Abs(X.S - S) < 1500.f; })) continue;
			FVector P, T, R;
			Sample(S, P, T, R);
			FPickup X{ S, Lat, Kind, PickupParts.Num(), 0 };
			const FVector At = P + R * Lat;
			const FRotator Turn(0.f, T.Rotation().Yaw, 0.f);
			if (Kind == EPickup::Drop)
			{
				UMaterialInterface* M = Tint(Green, .5f, 7.f);
				for (float Side : { -1.f, 1.f }) Part(Cube, At + R * Side * 165.f + FVector(0, 0, 150.f), FVector(12, 12, 300), Turn, M);
				Part(Cube, At + FVector(0, 0, 306.f), FVector(12, 342, 12), Turn, M);
				Part(Cube, At + FVector(0, 0, 3.f), FVector(40, 320, 3), Turn, M);
			}
			else
			{
				const bool bBoost = Kind == EPickup::Boost;
				Part(bBoost ? TEXT("SM_Barrel") : TEXT("SM_Crate"), At + FVector(0, 0, 85.f), bBoost ? FVector(48, 48, 70) : FVector(62, 62, 52), Turn, nullptr);
				UMaterialInterface* M = Tint(bBoost ? Orange : FLinearColor(.25f, .75f, 1.f), .5f, 6.f);
				Part(Cube, At + FVector(0, 0, 3.f), FVector(110, 110, 3), Turn + FRotator(0, 45, 0), M);
				Part(Cube, At + FVector(0, 0, 190.f), FVector(5, 5, 110), Turn, M);
			}
			X.Parts = PickupParts.Num() - X.FirstPart;
			Pickups.Add(X);
			return;
		}
	};
	const float First = 9000.f, Last = BeaconS() - 9000.f;
	for (int32 i = 0; i < Job().Drops; ++i) Place(EPickup::Drop, FMath::Lerp(First, Last - 5000.f, i / FMath::Max(Job().Drops - 1.f, 1.f)));
	for (float S = First + 9000.f, k = 0.f; S < Last; S += Dice.FRandRange(15000.f, 21000.f), k += 1.f) Place(FMath::Fmod(k, 2.f) < 1.f ? EPickup::Boost : EPickup::Repair, S);
	if (const int32 Gates = Pickups.FilterByPredicate([](const FPickup& X) { return X.Kind == EPickup::Drop; }).Num(); Gates != Job().Drops) UE_LOG(LogTemp, Error, TEXT("STORM only %d of %d gates fit"), Gates, Job().Drops);
	Pickups.Sort([](const FPickup& A, const FPickup& B) { return A.S < B.S; });
}

void AStormWorld::Take(FPickup& X, bool bGot)
{
	X.bDone = true;
	for (int32 i = X.FirstPart; i < X.FirstPart + X.Parts; ++i)
	{
		if (X.Kind != EPickup::Drop) PickupParts[i]->SetVisibility(false);
		else PickupParts[i]->SetMaterial(0, bGot ? Tint(FLinearColor(1.f, .55f, .12f), .5f, 9.f) : Tint(FLinearColor(.05f, .05f, .05f), .8f, 0.f));
	}
}

void AStormWorld::UpdatePickups(float Dt, float BikeS)
{
	STORM_COST("UpdatePickups");
	HornTime = FMath::Max(0.f, HornTime - Dt);
	PickupClock += Dt;
	for (const FPickup& X : Pickups)
	{
		if (X.bDone || X.Kind == EPickup::Drop || FMath::Abs(X.S - BikeS) > 12000.f) continue;
		UStaticMeshComponent* C = PickupParts[X.FirstPart];
		FVector At = C->GetComponentLocation(), P, T, R;
		Sample(X.S, P, T, R);
		At.Z = P.Z + 85.f + 9.f * FMath::Sin(PickupClock * 2.4f + X.S);
		C->SetWorldLocationAndRotation(At, FRotator(0.f, PickupClock * 80.f, 0.f));
	}
}

void AStormWorld::BuildRiders()
{
	if (Job().Rival > 0.f) Rival = MakeBike(1, FLinearColor(.02f, .16f, .10f), FLinearColor(.035f, .034f, .038f));
	int32 Most = 0;
	for (const FRaid& X : Job().Raids) Most = FMath::Max(Most, X.Count);
	for (int32 i = 0; i < FMath::Min(Most, 2); ++i)
	{
		Raiders[i] = MakeBike(1, i ? FLinearColor(.20f, .035f, .02f) : FLinearColor(.03f, .028f, .026f), i ? FLinearColor(.03f, .028f, .026f) : FLinearColor(.11f, .03f, .02f));
		HideBike(Raiders[i]);
	}
}

FRoadBike AStormWorld::MakeBike(int32 Kind, const FLinearColor& Paint, const FLinearColor& Suit, bool bGlass)
{
	FRoadBike B;
	B.Kind = Kind;
	auto Add = [this](USceneComponent* C, USceneComponent* To, FVector At)
	{
		C->ComponentTags.Add(GenTag);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(To);
		C->SetRelativeLocation(At);
	};
	B.Root = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
	Add(B.Root, RootComponent, FVector::ZeroVector);
	B.Root->RegisterComponent();
	if (bGlass) B.Glass = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/StormRun/Materials/M_Ghost.M_Ghost")), this);
	auto Model = [&](const TCHAR* Name, FVector At, bool bSuit = false)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Add(C, B.Root, At);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/StormRun/Meshes/%s.%s"), Name, Name));
		C->SetStaticMesh(Mesh);
		for (int32 i = 0; i < Mesh->GetStaticMaterials().Num(); ++i)
		{
			if (bGlass) { C->SetMaterial(i, B.Glass); continue; }
			const FName Slot = Mesh->GetStaticMaterials()[i].MaterialSlotName;
			UMaterialInterface* Mat = PartMaterial(this, Slot);
			if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Mat))
			{
				if (Slot == TEXT("Paint")) D->SetVectorParameterValue(TEXT("Color"), Paint);
				else if (bSuit && i < 2) D->SetVectorParameterValue(TEXT("Color"), i ? Suit * 0.6f : Suit);
			}
			C->SetMaterial(i, Mat);
		}
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->bAffectDistanceFieldLighting = false;
		if (bGlass) C->SetCastShadow(false);
		C->RegisterComponent();
		return C;
	};
	const FBikeSpec& Me = FBikeSpec::Get(Kind);
	const bool bSport = Me.bLow;
	const FVector Lift(0, 0, Me.bCar ? 0.f : 3.f), Seat = Me.Seat() + Lift;
	Model(Me.Body, Me.bCar ? FVector::ZeroVector : FVector(0, 0, 42.f) + Lift);
	if (Me.Fork) Model(Me.Fork, FVector(72, Seat.Y, 42.f) + Lift);
	B.Person.Add(Model(bSport ? TEXT("SM_SportRider") : TEXT("SM_Rider"), Seat));
	B.Person.Add(Model(bSport ? TEXT("SM_SportRiderBody") : TEXT("SM_RiderBody"), Seat, true));
	if (!bSport) B.Person.Add(Model(TEXT("SM_RiderHead"), Seat));
	for (const FVector& At : Me.Wheels()) B.Wheels.Add(Model(Me.Wheel, At + Lift));
	return B;
}

void AStormWorld::ShowBike(FRoadBike& B, float S, float Lat, float Speed, float Lean, float Dt, float Up, float Turn)
{
	if (!B.Root) return;
	FVector P, T, R;
	Sample(S, P, T, R);
	B.Root->SetVisibility(true, true);
	B.Root->SetWorldLocationAndRotation(P + R * Lat + FVector(0, 0, Up), FRotator(T.Rotation().Pitch, T.Rotation().Yaw + Lean * 0.4f + Turn, Lean));
	B.Spin = FMath::Fmod(B.Spin - FMath::RadiansToDegrees(Speed * Dt / 34.f), 360.f);
	for (UStaticMeshComponent* W : B.Wheels)
	{
		const bool bFlip = FBikeSpec::Get(B.Kind).bCar && W->GetRelativeLocation().Y < 0.f;
		W->SetRelativeRotation(FRotator(0.f, bFlip ? 180.f : 0.f, 0.f).Quaternion() * FRotator(bFlip ? -B.Spin : B.Spin, 0.f, 0.f).Quaternion());
	}
}

void AStormWorld::DropBike(FRoadBike& B)
{
	TArray<USceneComponent*> Parts;
	if (B.Root) { B.Root->GetChildrenComponents(true, Parts); Parts.Add(B.Root); }
	for (USceneComponent* C : Parts) C->DestroyComponent();
	B = FRoadBike();
}

void AStormWorld::HideBike(FRoadBike& B) { if (B.Root) B.Root->SetVisibility(false, true); }

void AStormWorld::BuildMess()
{
	// Its own dice, so the litter never moves the trucks and cargo about.
	FRandomStream Mess(Job().Seed * 31 + 5);
	auto Drop = [&](EGroup G, float S, float Lat, float Scale, float Yaw)
	{
		FVector P, T, R;
		Sample(S, P, T, R);
		Pending[G].Add(FTransform(FRotator(0.f, T.Rotation().Yaw + Yaw, 0.f), P + R * Lat, FVector(Scale)));
	};
	for (const FRoadStretch& Z : Stretches)
	{
		const bool bStreet = Z.Zone == EZone::Market || Z.Zone == EZone::Steps || Z.Zone == EZone::Alley;
		if (Z.Zone == EZone::Pipe) continue;
		for (float S = Z.From + 500.f; S < Z.To - 300.f; S += Mess.FRandRange(260.f, 620.f) * (bStreet ? 1.f : 1.8f))
		{
			const float H = HalfWidth(S);
			Drop(Papers, S, Mess.FRandRange(-H, H), Mess.FRandRange(.7f, 1.2f), Mess.FRandRange(0.f, 360.f));
		}
		for (float Side : { -1.f, 1.f })
			for (float S = Z.From + Mess.FRandRange(400.f, 900.f); S < Z.To - 400.f; S += Mess.FRandRange(240.f, 700.f) * (bStreet ? 1.f : 2.f))
			{
				if (NeedsGap(S, Side, 100.f)) continue;
				const float Dice = Mess.FRand(), Wall = HalfWidth(S) + Shoulder(S);
				if (S > BeaconS() - 1500.f) break;
				const EGroup G = Dice < .42f ? Trash : Dice < .70f ? Junk : Rubble;
				Drop(G, S, (Wall - Mess.FRandRange(45.f, bStreet ? 260.f : 60.f)) * Side, Mess.FRandRange(.65f, 1.1f), Mess.FRandRange(0.f, 360.f));
			}
		if (!bStreet) continue;
		// Flags and torn cloth on poles, all streaming the way the wind blows.
		for (float Side : { -1.f, 1.f })
			for (float S = Z.From + Mess.FRandRange(900.f, 1800.f); S < Z.To - 600.f; S += Mess.FRandRange(900.f, 2300.f))
			{
				if (IsFree() && NearCrossing(S, 200.f)) continue;
				const float Wall = HalfWidth(S) + Shoulder(S), H = Mess.FRandRange(380.f, 720.f), Long = Mess.FRandRange(1.3f, 2.4f);
				FVector P, T, R;
				Sample(S, P, T, R);
				Put(Metal, S, (Wall - 70.f) * Side, H, FVector(6.f, 230.f, 6.f));
				Pending[Flag].Add(FTransform(FRotator(0.f, WindDir().Rotation().Yaw, 0.f), P + R * ((Wall - 175.f) * Side) + FVector(0, 0, H + 4.f), FVector(Long, 1.f, Long * Mess.FRandRange(.5f, .7f))));
			}
	}
}

void AStormWorld::BuildAir()
{
	auto Add = [this](const TCHAR* Mesh, const TCHAR* Material, float Scale)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->ComponentTags.Add(GenTag);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Mesh));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bAffectDistanceFieldLighting = false;
		C->SetRelativeScale3D(FVector(Scale));
		C->RegisterComponent();
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, Material), this);
		C->SetMaterial(0, M);
		Air.Add(C);
		AirMat.Add(M);
		return M;
	};
	const TCHAR* Specky = TEXT("/Game/StormRun/Meshes/SM_Weather.SM_Weather");
	const TCHAR* M = TEXT("/Game/StormRun/Materials/M_Weather.M_Weather");
	for (int32 i = 0; i < 3; ++i) Add(Specky, M, 1.f);
	auto Set = [this](int32 i, float Width, float Swirl, float Round, float Opacity, float Tumble)
	{
		AirMat[i]->SetScalarParameterValue(TEXT("Width"), Width); AirMat[i]->SetScalarParameterValue(TEXT("Swirl"), Swirl); AirMat[i]->SetScalarParameterValue(TEXT("Round"), Round);
		AirMat[i]->SetScalarParameterValue(TEXT("Opacity"), Opacity); AirMat[i]->SetScalarParameterValue(TEXT("Tumble"), Tumble);
	};
	Set(0, 1.5f, 0.f, 0.f, .50f, 0.f);
	Set(1, 5.4f, 42.f, 1.f, .95f, 0.f);
	Set(2, 13.f, 60.f, 2.f, 1.f, 1.f);
	AirMat[1]->SetVectorParameterValue(TEXT("Axis"), FLinearColor(0.f, 0.f, 5.4f));
	AirMat[2]->SetVectorParameterValue(TEXT("Axis"), FLinearColor(0.f, 0.f, 10.f));
	Add(TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Game/StormRun/Materials/M_Clouds.M_Clouds"), 7000.f);
	Air[3]->SetTranslucentSortPriority(-100);
	AirMat[3]->SetVectorParameterValue(TEXT("Wind"), FLinearColor(WindDir() * -0.006f));
	for (FVector& X : AirShift) X = FVector::ZeroVector;
}

void AStormWorld::UpdateWeather(float Dt, const FVector& Cam, float S)
{
	STORM_COST("UpdateWeather");
	if (AirMat.Num() < 4) return;
	const bool bIndoors = ZoneAt(S) == EZone::Hall;
	const float Rain = WeatherAt(S, EWeather::Rain), Snow = WeatherAt(S, EWeather::Snow);
	RainNow = bWeatherReady ? FMath::FInterpTo(RainNow, Rain, Dt, 1.5f) : Rain;
	SnowNow = bWeatherReady ? FMath::FInterpTo(SnowNow, Snow, Dt, 1.5f) : Snow;

	// A steady blow with gusts that build over a second or so and die away.
	WindClock += Dt;
	const float Puff = FMath::Max(0.f, FMath::Sin(WindClock * 0.62f) * 0.7f + FMath::Sin(WindClock * 1.37f + 2.f) * 0.45f);
	WindNow = bIndoors ? FMath::FInterpTo(WindNow, 0.f, Dt, 2.f) : FMath::FInterpTo(WindNow, FMath::Min(1.f, 0.35f + Puff * 0.75f + 0.25f * Alarm), Dt, 2.5f);

	const FVector Move = bWeatherReady && FVector::DistSquared(Cam, LastCam) < FMath::Square(1500.f) ? Cam - LastCam : FVector::ZeroVector;
	const FVector Blow = WindDir() * (300.f + 1300.f * WindNow);
	const FVector Fall[3] = { Blow * 0.55f + FVector(0, 0, -2400.f), Blow * 0.75f + FVector(0, 0, -230.f), Blow * 0.9f + FVector(0, 0, 40.f * FMath::Sin(WindClock * 0.9f)) };
	const float Amount[3] = { Rain, Snow, bIndoors ? 0.f : 0.007f + 0.012f * WindNow };
	for (int32 i = 0; i < 3; ++i)
	{
		AirShift[i] += Fall[i] * Dt - Move;
		for (int32 k = 0; k < 3; ++k) AirShift[i][k] = FMath::Fmod(AirShift[i][k], 1800.0);
		Air[i]->SetVisibility(Amount[i] > 0.004f);
		Air[i]->SetWorldLocation(Cam);
		AirMat[i]->SetVectorParameterValue(TEXT("Cam"), FLinearColor(Cam));
		AirMat[i]->SetVectorParameterValue(TEXT("Shift"), FLinearColor(AirShift[i]));
		AirMat[i]->SetScalarParameterValue(TEXT("Amount"), Amount[i]);
	}
	// Drops streak along the way they pass the rider.
	const FVector Pass = Fall[0] - Move / FMath::Max(Dt, 0.005f);
	AirMat[0]->SetVectorParameterValue(TEXT("Axis"), FLinearColor(Pass.GetSafeNormal() * FMath::Clamp(Pass.Size() * 0.018f, 30.f, 80.f)));
	Air[3]->SetWorldLocation(Cam);
	AirMat[3]->SetVectorParameterValue(TEXT("Cam"), FLinearColor(Cam));
	LastCam = Cam;
	bWeatherReady = true;
}

void AStormWorld::SetStorm(float A, float Time)
{
	STORM_COST("SetStorm");
	FMood M = IsFree() ? Mood : Job().Mood;
	// Dust in the air, but not a brown filter over everything: the haze and the sun keep only part of their colour until the storm comes.
	auto Clean = [](const FLinearColor& C, float Much, const FLinearColor& Cool) { return FMath::Lerp(C, Cool * C.GetLuminance(), Much); };
	M.Haze = Clean(M.Haze, 0.60f, FLinearColor(.95f, 1.f, 1.10f));
	M.SunColor = Clean(M.SunColor, 0.48f, FLinearColor(1.06f, 1.f, .90f));
	M.Tint = FMath::Lerp(M.Tint, FLinearColor(1.f, 1.f, 1.f), 0.6f);
	M.Sky *= 1.18f;
	const float Gust = 0.5f + 0.5f * FMath::Sin(Time * 0.7f) * FMath::Sin(Time * 0.31f + 1.f);
	FogNow = FMath::Lerp(0.022f, FMath::Lerp(0.5f, 0.85f, Gust), A * A);
	if (StormPhone::Tier() > 1 && Sun->CastShadows) Sun->SetCastShadows(false);
	Fog->SetFogDensity(FogNow);
	Fog->SetFogHeightFalloff(FMath::Lerp(0.12f, 0.03f, A));
	Fog->SetStartDistance(FMath::Lerp(1500.f, 300.f, A));
	Fog->SetFogInscatteringColor(FMath::Lerp(M.Haze, M.StormHaze, A));
	Sun->SetIntensity(FMath::Lerp(M.Sun, M.StormSun, A) * (1.f - 0.62f * RainNow) * (1.f - 0.45f * SnowNow));
	const float Day = FMath::Clamp(M.Haze.GetLuminance() / 0.28f, 0.2f, 1.f);
	Sun->SetLightColor(FMath::Lerp(FMath::Lerp(M.SunColor, M.SunColor * FLinearColor(1.f, .60f, .38f), A), FLinearColor(.80f, .88f, 1.f), 0.6f * RainNow + 0.55f * SnowNow));
	Sky->SetIntensity(FMath::Lerp(M.Sky, M.StormSky, A));
	// Rain greys the air, snow whitens and thickens it; the storm still has the last word.
	const float Rest = 1.f - 0.65f * A;
	FogNow += (0.05f * RainNow + 0.13f * SnowNow * (0.7f + 0.3f * Gust)) * Rest;
	Fog->SetFogDensity(FogNow);
	Fog->SetFogInscatteringColor(FMath::Lerp(FMath::Lerp(FMath::Lerp(M.Haze, M.StormHaze, A), FLinearColor(.21f, .235f, .27f) * Day, RainNow * Rest), FLinearColor(.50f, .55f, .63f) * Day, SnowNow * Rest));
	Post->Settings.bOverride_SceneColorTint = true;
	Post->Settings.SceneColorTint = FMath::Lerp(FMath::Lerp(M.Tint, FLinearColor(1.f, .84f, .68f), A), FLinearColor(.93f, .98f, 1.05f), 0.8f * FMath::Max(RainNow, SnowNow) * Rest);
	if (AirMat.Num() < 4) return;
	const FLinearColor Bright = FMath::Lerp(M.Haze * 1.5f, FLinearColor(.62f, .68f, .76f) * Day, 0.7f);
	AirMat[0]->SetVectorParameterValue(TEXT("Color"), Bright);
	AirMat[1]->SetVectorParameterValue(TEXT("Color"), FLinearColor(.80f, .86f, .95f) * FMath::Max(Day, .35f));
	AirMat[2]->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(M.Haze, M.StormHaze, A) * 0.75f);
	const float Grey = FMath::Max(RainNow, SnowNow);
	AirMat[3]->SetVectorParameterValue(TEXT("Lit"), FMath::Lerp(M.SunColor * (0.95f * Day), FLinearColor(.42f, .45f, .50f) * Day, 0.8f * Grey));
	AirMat[3]->SetVectorParameterValue(TEXT("Shade"), FMath::Lerp(M.Haze * 0.62f, FLinearColor(.16f, .18f, .215f) * Day, Grey));
	AirMat[3]->SetScalarParameterValue(TEXT("Cover"), FMath::Lerp(0.52f, 0.86f, FMath::Max(Grey, A)));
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
		Groups[Lens]->SetCustomDataValue(LensAt, 0, Glow(1.9f), true);
	}
	const float Up = FMath::Clamp(LitTime / 2.2f, 0.f, 1.f), Beam = FMath::Clamp((LitTime - 1.9f) / 1.2f, 0.f, 1.f);
	if (BeaconLight) BeaconLight->SetIntensity(6.f * Up * (0.94f + 0.06f * FMath::Sin(LitTime * 9.f)));
	if (BeamMat) BeamMat->SetScalarParameterValue(TEXT("Strength"), 0.9f * Beam);
	if (BeamPivot) BeamPivot->AddLocalRotation(FRotator(0.f, 24.f * Dt * Beam, 0.f));
}

void AStormWorld::Load(int32 InDelivery)
{
	const int32 Want = FMath::Clamp(InDelivery, 0, FDelivery::Free);
	const bool bChanged = StormPhone::Settle(), bStanding = bBuilt && bFresh && Want == Delivery && !bChanged;
	Delivery = Want;
	if (!bStanding) Build();
	bFresh = false;
}
