// The story: short scenes at the start line and at the beacon, played live by people of the city, and the film that ends it.
#include "StormGame.h"
#include "StormWorld.h"
#include "SidecarBike.h"
#include "StormAudio.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace
{
	enum EWho { Nell, Tomas, Kestrel, You, Eli, WhoCount };
	const TCHAR* Names[] = { TEXT("NELL"), TEXT("TOMAS"), TEXT("KESTREL"), TEXT("YOU"), TEXT("ELI") };
	const FLinearColor Colors[] = { FLinearColor(1.f, .67f, .22f), FLinearColor(.62f, .80f, 1.f), FLinearColor(.45f, .92f, .58f), FLinearColor(1.f, .92f, .8f), FLinearColor(1.f, .62f, .52f) };
	/** Which of the six bodies of the crowd each of them has. */
	const int32 Bodies[] = { 5, 2, 3, 0, 0 };

	enum EMood { Plain, Low, Glad };
	/** If: only said when choice 1, 2 or 3 went the first way, or the second way when below zero. Ask: the rider picks one of two things to say, which settles that choice. */
	struct FLine { EWho Who; const TCHAR* Say; EMood Mood = Plain; int32 If = 0; int32 Ask = 0; };
	/** Ten scenes before the deliveries, then ten at the beacon after them. They come one after another, so each may lean on those before.
	    Nell's son Eli went out in a boat the night the light failed. Kestrel had the new glass that night and turned back. Tomas is ill, and will see it lit once more. */
	const TArray<TArray<FLine>>& Script()
	{
		static const TArray<TArray<FLine>> All = {
			{ { Nell, TEXT("You came. Nobody else would.") }, { Nell, TEXT("The beacon has been dark for nine nights. Every ship and every road is blind.") }, { Nell, TEXT("That bike was my son's. Eli rode it faster than I liked."), Low }, { You, TEXT("Was?") }, { Nell, TEXT("He took a boat out the night the light failed. To bring the others home."), Low }, { Nell, TEXT("Old Tomas needs glass, up at the dam. Please. Get there before that storm does.") } },
			{ { Nell, TEXT("Tomas lit it for one night. I stood on the quay until dawn.") }, { You, TEXT("Did you see anything?") }, { Nell, TEXT("Water."), Low }, { Nell, TEXT("The oil has run out. So today we carry oil.") } },
			{ { Nell, TEXT("Mirrors, this time. They throw the light out past the harbour.") }, { Kestrel, TEXT("Mirrors? In your hands? I give them two streets.") }, { You, TEXT("Friend of yours?") }, { Nell, TEXT("Kestrel. The fastest courier in the city. She and Eli were always together.") }, { Kestrel, TEXT("Don't. Don't say his name to me."), Low } },
			{ { Kestrel, TEXT("I turned this job down. Quicksilver eats the crate, and then it eats you.") }, { You, TEXT("Why tell me?") }, { Kestrel, TEXT("That's his bike. You even sit on it the way he did.") }, { Kestrel, TEXT("The good ones never last."), Low } },
			{ { Nell, TEXT("It took eleven years to grind this lens. Tomas's wife made it. Ada.") }, { Nell, TEXT("Break it, and there is no beacon. Not this year. Not ever.") }, { You, TEXT("No pressure, then.") }, { Nell, TEXT("Eli used to say that."), Low } },
			{ { You, TEXT("This was behind the seat of the sidecar. He wrote it to you."), Plain, 1 }, { Nell, TEXT("'Ma. If I'm late, leave the lamp on.'"), Low, 1 }, { Nell, TEXT("He was always late."), Low, 1 }, { Nell, TEXT("You look as if you want to tell me something."), Plain, -1 }, { You, TEXT("It can wait. He can tell you himself."), Plain, -1 }, { Nell, TEXT("'Can.' Nobody else says 'can' to me any more."), Low, -1 }, { Nell, TEXT("No lamp parts today. Six sickbeds, and the doctors have nothing left.") }, { Nell, TEXT("Ride through the green gates. They are all somebody's children. Go.") } },
			{ { Kestrel, TEXT("The city pays one courier. One. First to the dam gets the work.") }, { You, TEXT("And the other?") }, { Kestrel, TEXT("Goes home.") }, { Nell, TEXT("Kestrel, stop this. Eli would hate it.") }, { Kestrel, TEXT("Eli isn't here to hate it."), Low } },
			{ { Kestrel, TEXT("So now you know. He was out there, and I turned back."), Low }, { Nell, TEXT("I know. I have known since the first morning.") }, { Nell, TEXT("I was only waiting for you to come and sit with me."), Low }, { You, TEXT("It was the storm, Kestrel. Not you.|Then ride for him now, Kestrel."), Plain, 0, 2 }, { Kestrel, TEXT("It doesn't feel that way. But thank you."), Low, 2 }, { Kestrel, TEXT("Every road. Every night. Until he's home."), Plain, -2 }, { Nell, TEXT("The harbour is gone. The storm walked in and took it. Tomas needs these charts, and it will be right behind you.") }, { You, TEXT("Then I won't look back.") } },
			{ { Nell, TEXT("This lamp travels lit. Your back wheel works the pump. Slow down, and it dies.") }, { Nell, TEXT("It stood in our window when Eli was small. He was afraid of the dark."), Low }, { You, TEXT("It won't go out.") }, { Nell, TEXT("No. I do not think it will.") } },
			{ { Nell, TEXT("Every lamp in the city went out an hour ago. This is the last flame.") }, { Kestrel, TEXT("I'll take the low road and draw the raiders off.") }, { You, TEXT("You don't have to do that.") }, { Kestrel, TEXT("I turned back once.") }, { Nell, TEXT("Come home, both of you. I cannot wait on that quay for three."), Low }, { Nell, TEXT("Light the posts, then the beacon. Go!") } },
			{ { Tomas, TEXT("Is it whole? It is! Nine nights, and you ride in with glass."), Glad }, { Tomas, TEXT("That bike. For a moment I thought it was him."), Low }, { You, TEXT("You knew Eli?") }, { Tomas, TEXT("He brought me soup every Sunday. Terrible soup.") }, { Tomas, TEXT("This will burn tonight, but the wind will have it by morning. Bring me more, and I'll keep looking for him.") } },
			{ { Tomas, TEXT("Good oil. I can smell it from here.") }, { Tomas, TEXT("Forty years I have kept this light, and I never once asked who carried the oil.") }, { You, TEXT("Somebody has to. Are you ill?") }, { Tomas, TEXT("That cough? Forty years of lamp smoke. Pay it no mind."), Low } },
			{ { Tomas, TEXT("Look at that. I can see the harbour wall."), Glad }, { Tomas, TEXT("My eyes are going, you know. But a light that big, even I can find.") }, { You, TEXT("What do you look for out there?") }, { Tomas, TEXT("A mast. Any mast."), Low } },
			{ { Tomas, TEXT("Slowly. Slowly. There. The lamp floats on it, you see.") }, { Tomas, TEXT("Three tons, and one finger can turn it.") }, { You, TEXT("You should sit down.") }, { Tomas, TEXT("I should. But if I sit down, who turns the lamp?"), Low } },
			{ { Tomas, TEXT("My Ada ground this glass. She died in the spring. She never saw it lit."), Low }, { You, TEXT("Everyone saw it tonight.") }, { Tomas, TEXT("What is that in your hand?") }, { You, TEXT("A page of Eli's, from behind the seat. It's for his mother.") }, { Tomas, TEXT("Then what will you do with it?") }, { You, TEXT("Give it to her.|Keep it safe until he's home."), Plain, 0, 1 }, { Tomas, TEXT("Good. She has waited long enough for a word from him."), Plain, 1 }, { Tomas, TEXT("You still think he's coming. Good. That makes two of us."), Plain, -1 } },
			{ { Tomas, TEXT("They told me about the boy on Low Steps. He is sitting up and asking for soup."), Glad }, { You, TEXT("I hope it's better than Eli's.") }, { Tomas, TEXT("Everything is better than Eli's."), Glad }, { Tomas, TEXT("A light is not only a lamp, you know.") } },
			{ { Kestrel, TEXT("Nobody beats me on that road.") }, { You, TEXT("Somebody did.") }, { Kestrel, TEXT("The night the light went out, the new glass was in my bag."), Low }, { You, TEXT("What happened?") }, { Kestrel, TEXT("Come to Nell's in the morning. I can only say it once."), Low } },
			{ { Tomas, TEXT("I have read charts all my life. This storm does not wander. It comes for the light.") }, { Tomas, TEXT("But look here. The outer rocks. Men could sit out a storm there, if they had to.") }, { You, TEXT("Could Eli?") }, { Tomas, TEXT("If somebody showed them the way home."), Low } },
			{ { Tomas, TEXT("Still burning! You carried fire through the rain!"), Glad }, { You, TEXT("You need a doctor, Tomas.") }, { Tomas, TEXT("I need one more night."), Low }, { Tomas, TEXT("One more ride like that, and we finish this.") } },
			{ { Tomas, TEXT("It's holding. It's holding! Look at the storm!"), Glad }, { Kestrel, TEXT("You made it.") }, { You, TEXT("We made it.") }, { Tomas, TEXT("Now the lamp must be turned to the sea. And my hands won't do it."), Low }, { You, TEXT("Put your hands on mine. We turn it together.|Rest, Tomas. Let me turn it for you."), Plain, 0, 3 }, { Tomas, TEXT("Together, then. Oh. Oh, look at it go."), Glad, 3 }, { Tomas, TEXT("Forty years, and I never once just watched it."), Low, -3 }, { Tomas, TEXT("Ada. Look. It's lit."), Low }, { Nell, TEXT("Listen. The whole city is outside.") } } };
		return All;
	}
	/** By the end Tomas can no longer stand for long. */
	bool Sits(int32 Scene) { return Scene >= 17 && Scene <= 19; }

	/** Eli's notebook, from the pocket of the sidecar: a page is read on each delivery. */
	const TCHAR* const Pages[10][2] = {
		{ TEXT("Ma says a courier should keep a notebook. So here it is."), TEXT("This bike pulls to the left. So do I.") },
		{ TEXT("Old Tomas let me turn the big lamp today. One finger!"), TEXT("I told everyone. Nobody believed me.") },
		{ TEXT("Raced Kestrel to the harbour. She won. She always wins."), TEXT("But she waits for me at the last corner. She thinks I don't know.") },
		{ TEXT("Ma mended my coat again, and sewed a coin into the pocket."), TEXT("'So you can always get home,' she said.") },
		{ TEXT("Tomas sings to the lens when he thinks he is alone."), TEXT("I think it is a song for Ada. I went back down very quietly.") },
		{ TEXT("Took medicine to Low Steps. Told them it was already paid for."), TEXT("A little girl there drew me a picture. I look very tall in it.") },
		{ TEXT("Quarrelled with Ma. I said this city was too small for me."), TEXT("She lit the lamp in the window all the same.") },
		{ TEXT("If I ever do leave, I will miss the evenings most."), TEXT("The lamps come on street by street, as if they were talking.") },
		{ TEXT("The wind is rising. The fleet is late, and somebody has to go."), TEXT("I am afraid, and I am going. I think that is all brave is.") },
		{ TEXT("Ma. If I'm late, leave the lamp on."), TEXT("I can always find my way to a light.") } };

	float Reads(const TCHAR* Say) { return 1.5f + 0.058f * FCString::Strlen(Say); }

	// ---- the two films, cut to S_End and S_Night (Tools/make_story.py)
	enum EShot { Harbour, Keeper, Empty, Sea, Reunion, Friends, Road, Curtain, EndCount, Cracked = EndCount, BoatOut, Courier, Turned, Dark, ShotCount };
	constexpr float Lasts[ShotCount] = { 8.f, 9.f, 8.f, 10.f, 13.f, 7.f, 7.f, 13.f, 6.f, 7.f, 6.f, 7.f, 7.f };
	constexpr EWho Nobody = WhoCount;
	struct FSub { int32 Shot; float From, To; EWho Who; const TCHAR* Say; int32 If = 0; };
	const FSub Subs[] = {
		{ Harbour, 1.6f, 6.8f, Nobody, TEXT("That night, the beacon held.") },
		{ Keeper, .8f, 4.3f, Nobody, TEXT("They had turned the lamp together."), 3 }, { Keeper, .8f, 4.3f, Nobody, TEXT("For once, he only had to watch."), -3 },
		{ Keeper, 4.8f, 8.6f, Nobody, TEXT("Tomas stayed with it until the morning.") },
		{ Empty, 1.4f, 4.2f, Nobody, TEXT("He did not see the sun come up.") }, { Empty, 4.7f, 7.6f, Nobody, TEXT("But the light he kept was still burning.") },
		{ Sea, .8f, 3.6f, Nobody, TEXT("And far out, past the harbour wall...") }, { Sea, 5.2f, 9.4f, Nobody, TEXT("...a lamp answered.") },
		{ Reunion, 4.6f, 6.6f, Nell, TEXT("You're late.") }, { Reunion, 7.f, 9.4f, Eli, TEXT("The light was out, Ma.") },
		{ Reunion, 9.8f, 12.6f, Nell, TEXT("I left the lamp on."), 1 }, { Reunion, 9.8f, 12.6f, Nell, TEXT("It's on now. Come home."), -1 },
		{ Friends, .6f, 3.4f, Kestrel, TEXT("He says it was the storm, too."), 2 }, { Friends, .6f, 3.4f, Kestrel, TEXT("Every road, I said. Until he's home."), -2 },
		{ Friends, 3.8f, 6.7f, Eli, TEXT("Keep the bike, courier. It pulls to the left.") },
		{ Road, 1.f, 6.f, Nobody, TEXT("And the road belonged to the riders again.") },
		{ Cracked, .8f, 5.4f, Kestrel, TEXT("The night of the great storm, the lamp cracked.") },
		{ BoatOut, .6f, 3.3f, Kestrel, TEXT("The whole fleet was still out there.") }, { BoatOut, 3.7f, 6.6f, Kestrel, TEXT("So Eli took a boat, to bring them home.") },
		{ Courier, .6f, 5.4f, Kestrel, TEXT("I had the new glass. All I had to do was ride.") },
		{ Turned, .7f, 3.6f, Kestrel, TEXT("The road was under water, and I was afraid.") }, { Turned, 4.1f, 6.7f, Kestrel, TEXT("I turned back.") },
		{ Dark, 3.4f, 6.6f, Kestrel, TEXT("And the light went out.") } };
	/** Delivery to the street it brings back to life. */
	const int32 Wakes[] = { 4, 5, 6, 3, 0, 2, 1 };
}

// ---------------------------------------------------------------- the city wakes up

int32 AStormGameMode::Wins() const
{
	static const int32 Forced = [] { int32 V = -1; FParse::Value(FCommandLine::Get(), TEXT("StormWins="), V); return V; }();
	if (Forced >= 0) return Forced;
	if (bAuto && !bScenes) return FDelivery::All().Num();
	int32 N = 0;
	for (int32 i = 0; i < FDelivery::All().Num(); ++i) N += Save->Best[i].Stars > 0;
	return N;
}

void AStormGameMode::WakeStreets()
{
	const int32 N = Wins(), Total = FDelivery::All().Num();
	for (int32 i = 0; i < UE_ARRAY_COUNT(Wakes); ++i) World->Awake[Wakes[i]] = N >= Total || bNextIsEnding || bNextIsNight || (Save->Told & (1 << 20)) || (bAuto ? i < N : Save->Best[i].Stars > 0);
}

int32 AStormGameMode::StreetsAwake() const
{
	int32 N = 0;
	for (bool b : World->Awake) N += b;
	return N;
}

/** What the win just made has changed in free ride. */
FString AStormGameMode::WokeUp() const
{
	if (!bFirstWin) return FString();
	FString Out;
	static const TCHAR* Streets[] = { TEXT("SALT QUAY"), TEXT("THE SIDINGS"), TEXT("LOW STEPS"), TEXT("FOUNDRY ROAD"), TEXT("COPPER ROW"), TEXT("LANTERN ALLEY"), TEXT("GLASS LANE") };
	if (Delivery < UE_ARRAY_COUNT(Wakes)) Out = FString::Printf(TEXT("%s comes back to life"), Streets[Wakes[Delivery]]);
	for (const FErrand& E : AStormWorld::Errands()) if (E.Wins > 0 && E.Wins == Wins()) Out += FString(Out.IsEmpty() ? TEXT("") : TEXT(".  ")) + TEXT("New race: ") + E.Name;
	return Out;
}

// ---------------------------------------------------------------- the cast

int32 AStormWorld::PutOnStage(int32 Part, int32 Body, float S, float Lat, float Stand)
{
	// Borrow whoever has the right body and lives nearest.
	int32 Best = INDEX_NONE;
	float Least = TNumericLimits<float>::Max();
	for (int32 i = Body; i < Walkers.Num(); i += 6)
		if (const float D = FMath::Abs(Walkers[i].HomeS - S); Walkers[i].Role < 0 && D < Least && (!IsFree() || Walkers[i].Slot != INDEX_NONE || D > 0.f)) { Least = D; Best = i; }
	if (Best == INDEX_NONE) return Best;
	FWalker& W = Walkers[Best];
	Stage.Emplace(Best, W);
	W.S = W.HomeS = S; W.Lat = W.HomeLat = Lat; W.Speed = W.Pace = W.Dodge = W.In = 0.f;
	W.Stand = W.Facing = Stand;
	W.Habit = EHabit::Hang;
	W.Role = Part;
	W.bSit = false;
	W.Hurry = 95.f;
	W.Bow = W.Joy = W.Speaks = 0.f;
	for (float& X : W.Face) X = 0.f;
	StageS = S;
	if (IsFree())
	{
		W.Street = StreetAt(S);
		FVector P, T, R;
		Sample(S, P, T, R);
		W.At = P + R * Lat;
	}
	return Best;
}

void AStormWorld::ClearStage()
{
	for (const auto& X : Stage) if (Walkers.IsValidIndex(X.Key)) { const int32 Slot = Walkers[X.Key].Slot; Walkers[X.Key] = X.Value; Walkers[X.Key].Slot = Slot; }
	Stage.Reset();
	HideBike(Guest);
	HideBike(Double);
	for (UStaticMeshComponent* C : StageProps) if (C) C->DestroyComponent();
	StageProps.Reset();
	if (StageLight) StageLight->SetVisibility(false);
}

UStaticMeshComponent* AStormWorld::PutProp(const TCHAR* Model, const FVector& At, float Yaw, float High, const FLinearColor* Paint)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/StormRun/Meshes/%s.%s"), Model, Model));
	if (!Mesh) { UE_LOG(LogTemp, Error, TEXT("STORM missing model %s"), Model); return nullptr; }
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(RootComponent);
	C->SetStaticMesh(Mesh);
	for (int32 i = 0; i < Mesh->GetStaticMaterials().Num(); ++i)
	{
		const FName Slot = Mesh->GetStaticMaterials()[i].MaterialSlotName;
		UMaterialInterface* Mat = PartMaterial(this, Slot == TEXT("Main") ? FName(TEXT("Wood")) : Slot);
		if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Mat); D && Paint && Slot == TEXT("Paint")) D->SetVectorParameterValue(TEXT("Color"), *Paint);
		C->SetMaterial(i, Mat);
	}
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->bAffectDistanceFieldLighting = false;
	// High says how tall it should stand; its foot is always on the spot.
	const FBox Box = Mesh->GetBoundingBox();
	const float Scale = High > 0.f ? High / Box.GetSize().Z : 1.f;
	C->SetWorldLocationAndRotation(At - FVector(0, 0, High > 0.f ? Box.Min.Z * Scale : 0.f), FRotator(0.f, Yaw, 0.f));
	C->SetWorldScale3D(FVector(Scale));
	C->RegisterComponent();
	StageProps.Add(C);
	return C;
}

/** Takes the small things off a piece of ground, so nothing lies where a film is shot. They are back when the district is next built. */
void AStormWorld::ClearGround(const FVector& Mid, float Around)
{
	int32 Gone = 0;
	TInlineComponentArray<UInstancedStaticMeshComponent*> All(this);
	for (UInstancedStaticMeshComponent* C : All)
	{
		if (!C->GetStaticMesh()) continue;
		const FBoxSphereBounds Size = C->GetStaticMesh()->GetBounds();
		TArray<int32> Near;
		for (int32 i = 0; i < C->GetInstanceCount(); ++i)
		{
			FTransform X;
			if (C->GetInstanceTransform(i, X, true) && FVector::DistSquared2D(X.GetLocation(), Mid) < Around * Around && FMath::Abs(X.GetLocation().Z - Mid.Z) < 250.f && Size.SphereRadius * X.GetMaximumAxisScale() < 190.f) Near.Add(i);
		}
		for (int32 i : Near) { FTransform X; C->GetInstanceTransform(i, X, true); X.AddToTranslation(FVector(0, 0, -6000.f)); C->UpdateInstanceTransform(i, X, true, i == Near.Last(), true); }
		Gone += Near.Num();
	}
	UE_LOG(LogTemp, Display, TEXT("STORM cleared %d small things"), Gone);
}

/** A small warm light beside those on stage. */
void AStormWorld::Glimmer(const FVector& At, float Bright)
{
	if (!StageLight)
	{
		StageLight = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		StageLight->SetMobility(EComponentMobility::Movable);
		StageLight->SetupAttachment(RootComponent);
		StageLight->SetIntensityUnits(ELightUnits::Candelas);
		StageLight->SetLightColor(FLinearColor(1.f, .60f, .28f));
		StageLight->SetAttenuationRadius(900.f);
		StageLight->SetCastShadows(false);
		StageLight->RegisterComponent();
	}
	StageLight->SetWorldLocation(At);
	StageLight->SetIntensity(Bright);
	StageLight->SetVisibility(true);
}

/** Middle of the face. */
FVector AStormWorld::FaceOf(int32 Walker) const { return Walkers.IsValidIndex(Walker) ? Walkers[Walker].At + FVector(0, 0, (Walkers[Walker].bSit ? 119.f : 160.f) * SizeOf(Walker)) : FVector::ZeroVector; }

void AStormWorld::LeaveBike(FRoadBike& B, float S, float Lat, float Turn)
{
	ShowBike(B, S, Lat, 0.f, -6.f, 0.f, 0.f, Turn);
	for (UStaticMeshComponent* C : B.Person) C->SetVisibility(false);
}

// ---------------------------------------------------------------- scenes

void AStormGameMode::StartScene(int32 Which)
{
	const TArray<FLine>& L = Script()[Which];
	bScene = true;
	Scene = Which;
	SceneLine = -1;
	SceneShown = 0;
	SetFocus(false);
	if (Audio)
	{
		// Eli's song, low, under all they say.
		if (SceneMusic) SceneMusic->Stop();
		SceneMusic = Audio->Music(TEXT("S_Heart"));
		if (SceneMusic) SceneMusic->FadeIn(2.5f, Audio->Master * 0.85f * FMath::Square(Save->Music / 8.f));
	}
	Bike->SetControls(0.f, 1.f, 0.f, true);
	for (int32& X : OnSet) X = INDEX_NONE;
	const float Edge = World->HalfWidth(S) - 45.f;
	auto Facing = [&](float AtS, float AtLat) { return FMath::RadiansToDegrees(FMath::Atan2(Lat - 20.f - AtLat, S - AtS)); };
	int32 N = 0;
	for (const FLine& X : L)
	{
		if (X.Who == You || OnSet[X.Who] != INDEX_NONE) continue;
		// The first stands to the left of the bike, the next beyond the sidecar, the third ahead between them.
		const FVector2f Spots[] = { { 95.f, -185.f }, { 150.f, 235.f }, { 330.f, -70.f } };
		const FVector2f At = Spots[FMath::Min(N++, 2)];
		const float AtS = S + At.X, AtLat = FMath::Clamp(Lat + At.Y, -Edge, Edge);
		OnSet[X.Who] = World->PutOnStage(X.Who, Bodies[X.Who], AtS, AtLat, Facing(AtS, AtLat));
		if (X.Who == Tomas && Sits(Which) && World->Walkers.IsValidIndex(OnSet[Tomas]))
		{
			World->Walkers[OnSet[Tomas]].bSit = true;
			FVector P, T, R;
			World->Sample(AtS, P, T, R);
			World->PutProp(TEXT("SM_Crate"), P + R * AtLat, T.Rotation().Yaw + Facing(AtS, AtLat), 40.f);
			World->PutProp(TEXT("SM_Lantern"), P + R * (AtLat + 48.f) + T * 30.f, 0.f);
			World->Glimmer(P + R * (AtLat + 48.f) + T * 30.f + FVector(0, 0, 70.f), 1.2f);
		}
		if (X.Who == Kestrel)
		{
			if (!World->Guest.Root) World->Guest = World->MakeBike(1, FLinearColor(.02f, .16f, .10f), FLinearColor(.035f, .034f, .038f));
			const float Side = FMath::Sign(AtLat - Lat);
			World->LeaveBike(World->Guest, AtS + 150.f, FMath::Clamp(AtLat + 60.f * Side, -Edge, Edge), 150.f * Side);
		}
	}
	AStormWorld::HideBike(World->Rival);
	AStormWorld::HideBike(World->Ghost);
	UE_LOG(LogTemp, Display, TEXT("STORM scene %d starts, %d on stage"), Which, N);
	NextLine();
}

void AStormGameMode::NextLine()
{
	const TArray<FLine>& L = Script()[Scene];
	// Lines that belong to the choice not made are passed over.
	do ++SceneLine; while (L.IsValidIndex(SceneLine) && !Holds(L[SceneLine].If));
	if (SceneLine >= L.Num()) { EndScene(); return; }
	SceneClock = 0.f;
	++SceneShown;
	AskAt = 0;
	const FLine& Now = L[SceneLine];
	for (int32 i = 0; i < WhoCount; ++i) if (OnSet[i] != INDEX_NONE)
	{
		FWalker& W = World->Walkers[OnSet[i]];
		// A mood stays with them until they speak again.
		if (Now.Who == i) W.Speaks = W.Clock + FCString::Strlen(Now.Say) * 0.058f;
		if (Now.Who == i) W.Habit = Now.Mood == Low ? EHabit::Bow : Now.Mood == Glad ? EHabit::Glad : EHabit::Talk;
		else if (W.Habit != EHabit::Bow) W.Habit = i == Kestrel ? EHabit::Fold : EHabit::Hang;
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

/** Whether something that hangs on a choice is so. Nothing hangs on 0. A choice never made counts as the first way. */
bool AStormGameMode::Holds(int32 If) const { return If == 0 || (Chose(FMath::Abs(If)) == 2) == (If < 0); }

void AStormGameMode::Choose(int32 Which, int32 Pick)
{
	Save->Choices = (Save->Choices & ~(3 << (Which * 2))) | Pick << (Which * 2);
	Save->Store(SaveSlot);
	UE_LOG(LogTemp, Display, TEXT("STORM choice %d: %d"), Which, Pick);
}

void AStormGameMode::EndScene()
{
	if (!bScene) return;
	bScene = false;
	World->ClearStage();
	if (SceneMusic) SceneMusic->FadeOut(1.6f, 0.f);
	SceneMusic = nullptr;
	Save->Told |= 1 << Scene;
	Save->Store(SaveSlot);
	StateTime = Scene < 10 ? 0.f : 99.f;
	if (Scene < 10 && World->Rival.Root) World->ShowBike(World->Rival, RivalS, RivalLat, 0.f, 0.f, 0.f);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetViewTarget(Bike);
		if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	UE_LOG(LogTemp, Display, TEXT("STORM scene %d over"), Scene);
}

/** Plays the scene that belongs here, if it has not been seen. */
bool AStormGameMode::TryScene(int32 Which)
{
	if (bScene || (bAuto && !bScenes) || World->IsFree() || !Script().IsValidIndex(Which) || (Save->Told & (1 << Which))) return false;
	StartScene(Which);
	return bScene;
}

bool AStormGameMode::IsAsked() const { return bScene && Script()[Scene].IsValidIndex(SceneLine) && Script()[Scene][SceneLine].Ask != 0; }

void AStormGameMode::UpdateScene(float Real)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !bScene) return;
	Bike->SetControls(0.f, 1.f, 0.f, true);
	Real = FMath::Min(Real, 0.1f);
	SceneClock += Real;
	const TArray<FLine>& L = Script()[Scene];
	const bool bLate = SceneClock > 0.25f;
	auto Hit = [&](std::initializer_list<FKey> Keys) { for (const FKey& K : Keys) if (PC->WasInputKeyJustPressed(K)) return true; return false; };
	if (!bAuto && bLate && Hit({ EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right })) { EndScene(); return; }
	if (const int32 Ask = L[SceneLine].Ask)
	{
		// Something to decide: nothing moves on until it is.
		if (Hit({ EKeys::Left, EKeys::A, EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left })) AskAt = 0;
		if (Hit({ EKeys::Right, EKeys::D, EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right })) AskAt = 1;
		bool bTake = Hit({ EKeys::SpaceBar, EKeys::Enter, EKeys::E, EKeys::Gamepad_FaceButton_Bottom });
		if (Hit({ EKeys::One })) { AskAt = 0; bTake = true; }
		if (Hit({ EKeys::Two })) { AskAt = 1; bTake = true; }
		static const int32 Always = [] { int32 V = 1; FParse::Value(FCommandLine::Get(), TEXT("StormChoice="), V); return V; }();
		if (bAuto) { AskAt = Always - 1; bTake = SceneClock > 2.f; }
		if (bLate && bTake) { Choose(Ask, AskAt + 1); NextLine(); if (!bScene) return; }
	}
	else if (bLate && ((!bAuto && Hit({ EKeys::SpaceBar, EKeys::Enter, EKeys::E, EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Bottom })) || SceneClock > (bScenes ? 2.f : Reads(L[SceneLine].Say)))) NextLine();
	if (!bScene) return;

	const FLine& Now = L[SceneLine];
	const FTransform B = Bike->GetActorTransform();
	const FBikeSpec& Mine = Bike->Spec();
	const FVector Rider = B.TransformPosition(FVector(-8.f, Mine.Seat().Y, Mine.bLow ? 88.f : Mine.bCar ? 96.f : 98.f));
	// Whoever is being spoken to, or is speaking, is the other end of the picture.
	int32 Other = INDEX_NONE;
	for (int32 i = SceneLine; i >= 0 && Other == INDEX_NONE; --i) if (L[i].Who != You) Other = OnSet[L[i].Who];
	for (int32 i = SceneLine; i < L.Num() && Other == INDEX_NONE; ++i) if (L[i].Who != You) Other = OnSet[L[i].Who];
	const FVector Head = World->FaceOf(Now.Who == You || OnSet[Now.Who] == INDEX_NONE ? Other : OnSet[Now.Who]);
	const FVector Toward = (Rider - Head).GetSafeNormal2D(), Side = FVector::CrossProduct(FVector::UpVector, Toward);
	const bool bWide = SceneShown == 1, bLow = Now.Mood == Low;
	const float Push = 1.f - (bLow ? 0.034f : 0.018f) * FMath::Min(SceneClock, 6.f);
	FVector From, To;
	float Wide = 40.f;
	if (bWide)
	{
		// The first picture shows where everybody is.
		const FVector Mid = (Rider + Head) * 0.5f, Out = Scene < 10 ? B.GetUnitAxis(EAxis::X) : -B.GetUnitAxis(EAxis::X);
		From = Mid + Out * 430.f * Push + B.GetUnitAxis(EAxis::Y) * (Scene < 10 ? -120.f : 60.f) + FVector(0, 0, Scene < 10 ? 25.f : -30.f);
		To = Mid + FVector(0, 0, Scene < 10 ? -12.f : 55.f);
		Wide = Scene < 10 ? 46.f : 58.f;
	}
	else if (Now.Who == You)
	{
		To = Rider + FVector(0, 0, Mine.bCar ? -3.f : 7.f);
		From = To - Toward.RotateAngleAxis(-24.f, FVector::UpVector) * 185.f * Push + FVector(0, 0, 4.f);
		// Into the car it looks straight in between the windscreen posts.
		if (Mine.bCar) From = To + B.GetUnitAxis(EAxis::X).RotateAngleAxis(FVector::DotProduct(Toward, B.GetUnitAxis(EAxis::Y)) > 0.f ? -13.f : 9.f, FVector::UpVector) * 175.f * Push + FVector(0, 0, 6.f);
	}
	else
	{
		// Close, a little to one side, and to the other side the next time.
		// What is hard to say is said close.
		const float Turn = SceneLine % 2 ? 26.f : -20.f;
		To = Head + FVector(0, 0, bLow ? -13.f : 3.f) + (bLow ? Toward * 6.f : FVector::ZeroVector);
		From = To + Toward.RotateAngleAxis(Turn, FVector::UpVector) * (bLow ? 142.f : SceneLine % 2 ? 135.f : 170.f) * Push + FVector(0, 0, bLow ? -5.f : 3.f);
	}
	{ FVector P, T, R; float Q; const float At = World->Project(From, S, Q); World->Sample(At, P, T, R); From.Z = FMath::Max(From.Z, P.Z + 40.f); }
	Film(From, To, Wide, bWide ? 0.f : FVector::Dist(From, To));

	if (bScenes && bShots && SceneClock > 1.2f && ScenePic != Scene * 10 + SceneLine)
	{
		ScenePic = Scene * 10 + SceneLine;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/scene%02d_%d.png"), Scene, SceneLine), true, false);
	}
}

/** Points the film camera. Sharp is the distance in focus, or 0 for everything. */
void AStormGameMode::Film(const FVector& From, const FVector& To, float Wide, float Sharp)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!IntroCam)
	{
		IntroCam = GetWorld()->SpawnActor<ACameraActor>();
		IntroCam->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	UCameraComponent* C = IntroCam->GetCameraComponent();
	C->SetFieldOfView(Wide);
	C->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = C->PostProcessSettings.bOverride_DepthOfFieldFstop = Sharp > 0.f;
	C->PostProcessSettings.DepthOfFieldFocalDistance = Sharp;
	C->PostProcessSettings.DepthOfFieldFstop = 2.8f;
	IntroCam->SetActorLocationAndRotation(From, (To - From).Rotation());
	if (PC && PC->GetViewTarget() != IntroCam) PC->SetViewTarget(IntroCam);
}

void AStormHUD::DrawScene(AStormGameMode* G)
{
	const float W = Canvas->SizeX / U, Mid = W * 0.5f;
	const float Bar = 118.f * U * FMath::Clamp(G->SceneShown > 1 ? 1.f : G->SceneClock * 3.f, 0.f, 1.f);
	DrawRect(FLinearColor::Black, 0, 0, Canvas->SizeX, Bar);
	DrawRect(FLinearColor::Black, 0, Canvas->SizeY - Bar, Canvas->SizeX, Bar + 1.f);
	const TArray<FLine>& All = Script()[G->Scene];
	if (!All.IsValidIndex(G->SceneLine)) return;
	const FLine& L = All[G->SceneLine];
	const float A = FMath::Clamp((G->SceneClock - 0.1f) * 5.f, 0.f, 1.f);
	for (int32 i = 0; i < 20; ++i) DrawRect(FLinearColor(0, 0, 0, .55f * A * i / 20.f), 0, FMath::FloorToFloat((800 + i * 8.1f) * U), Canvas->SizeX, FMath::FloorToFloat((800 + (i + 1) * 8.1f) * U) - FMath::FloorToFloat((800 + i * 8.1f) * U));
	Text(Names[L.Who], Mid, 838, 24, Colors[L.Who].CopyWithNewOpacity(A), .5f);
	if (L.Ask)
	{
		// Two things to say, side by side.
		FString One, Two;
		FString(L.Say).Split(TEXT("|"), &One, &Two);
		for (int32 i = 0; i < 2; ++i)
		{
			const bool bHere = G->AskAt == i;
			const float X = Mid + (i ? 20.f : -780.f);
			DrawRect(bHere ? FLinearColor(1.f, .67f, .22f, .22f * A) : FLinearColor(0, 0, 0, .55f * A), X * U, 874 * U, 760 * U, 62 * U);
			if (bHere) DrawRect(FLinearColor(1.f, .67f, .22f, A), X * U, 932 * U, 760 * U, 4 * U);
			Text(i ? Two : One, X + 380.f, 886, 30, bHere ? FLinearColor(1.f, .78f, .42f, A) : FLinearColor(1.f, .92f, .8f, .7f * A), .5f);
		}
		Text(G->bPad ? TEXT("LEFT  RIGHT  choose     A  say it") : TEXT("LEFT  RIGHT  choose     SPACE  say it"), W - 60, 1010, 22, FLinearColor(1.f, .85f, .68f, .5f), 1.f);
	}
	else Text(L.Say, Mid, 872, FCString::Strlen(L.Say) > 95 ? 31 : 36, FLinearColor(1.f, .95f, .88f, A), .5f);
	if (!L.Ask) Text(G->bPad ? TEXT("A  next     B  skip") : TEXT("SPACE  next     ESC  skip"), W - 60, 1010, 22, FLinearColor(1.f, .85f, .68f, .5f), 1.f);
	if (G->Fade > 0.f) DrawRect(FLinearColor(0, 0, 0, FMath::Min(G->Fade, 1.f)), 0, 0, Canvas->SizeX, Canvas->SizeY);
}

// ---------------------------------------------------------------- Eli's notebook

const TCHAR* AStormGameMode::PageLine(int32 Page, int32 Line) { return Pages[FMath::Clamp(Page, 0, 9)][Line & 1]; }

/** Once on each delivery, when the road has settled down, a page is read. */
void AStormGameMode::UpdatePage(float Dt)
{
	if (PageNow == INDEX_NONE)
	{
		if (State != ERunState::Riding || (Save->Pages & (1 << Delivery)) || Delivery > 9 || RunTime < 9.f || S < World->BeaconS() * 0.2f || NearRaider() || WreckTime > 0.f) return;
		PageNow = Delivery;
		PageClock = 0.f;
		Save->Pages |= 1 << Delivery;
		Save->Store(SaveSlot);
		if (Audio && !PageMusic) PageMusic = Audio->Music(TEXT("S_Heart"));
		if (PageMusic) PageMusic->FadeIn(1.2f, Audio->Master * 0.95f * FMath::Square(Save->Music / 8.f));
		UE_LOG(LogTemp, Display, TEXT("STORM page %d read at %.0f m"), PageNow + 1, S / 100.f);
		return;
	}
	PageClock += Dt;
	if (PageClock > PageLong() || State != ERunState::Riding) ClosePage();
}

float AStormGameMode::PageLong() const { return PageNow == INDEX_NONE ? 0.f : Reads(Pages[PageNow][0]) + Reads(Pages[PageNow][1]) + 1.6f; }

void AStormGameMode::ClosePage()
{
	PageNow = INDEX_NONE;
	if (PageMusic) PageMusic->FadeOut(2.f, 0.f);
	PageMusic = nullptr;
}

/** The story from the beginning, with everything else kept. */
void AStormGameMode::HearAgain()
{
	Save->Told &= 1 << 20;
	Save->Pages = Save->Choices = 0;
	Save->Store(SaveSlot);
}

void AStormHUD::DrawPage(AStormGameMode* G)
{
	const float W = Canvas->SizeX / U, Mid = W * 0.5f, First = Reads(Pages[G->PageNow][0]) + 0.6f, Long = G->PageLong();
	const bool bSecond = G->PageClock > First;
	const float X = bSecond ? G->PageClock - First : G->PageClock, Left = bSecond ? Long - G->PageClock : First - G->PageClock;
	const float A = FMath::Clamp(FMath::Min(X, Left) * 2.5f, 0.f, 1.f), Box = FMath::Clamp(FMath::Min(G->PageClock, Long - G->PageClock) * 2.5f, 0.f, 1.f);
	// Dark in the middle and gone at the ends, so the road shows through.
	for (int32 i = 0; i < 40; ++i) { const float L = Mid - 620.f + i * 31.f; DrawRect(FLinearColor(.012f, .007f, .004f, .62f * Box * FMath::Sin(PI * (i + .5f) / 40.f)), FMath::FloorToFloat(L * U), 124 * U, FMath::FloorToFloat((L + 31.f) * U) - FMath::FloorToFloat(L * U), 96 * U); }
	Text(FString::Printf(TEXT("ELI'S NOTEBOOK,  PAGE %d"), G->PageNow + 1), Mid, 132, 20, Colors[Eli].CopyWithNewOpacity(Box * .9f), .5f);
	Text(Pages[G->PageNow][bSecond], Mid, 162, 32, FLinearColor(1.f, .94f, .84f, A), .5f);
}

// ---------------------------------------------------------------- the films: the night the light went out, and the ending

/** Goes to the district first; the film starts when it stands. */
void AStormGameMode::RollFilm(bool bNight)
{
	if (LoadNext != INDEX_NONE) return;
	UGameplayStatics::SetGamePaused(this, false);
	LoadNext = FDelivery::Free;
	bNextIsTitle = false;
	bNextIsEnding = !bNight;
	bNextIsNight = bNight;
}

void AStormGameMode::StartFilm(bool bNight)
{
	Open(EScreen::None);
	bIntro = bEnding = true;
	bNightFilm = bNight;
	IntroShot = -1;
	IntroClock = 0.f;
	Bike->SetActorHiddenInGame(true);
	World->LightTower(0);
	if (Audio) IntroMusic = Audio->Music(bNight ? TEXT("S_Night") : TEXT("S_End"));
	UE_LOG(LogTemp, Display, TEXT("STORM %s starts"), bNight ? TEXT("night film") : TEXT("ending"));
	{
		const float Spot = World->PlaceS(World->SwitchPlace(0)) - 2300.f;
		FVector P, T, R;
		World->Sample(Spot, P, T, R);
		World->ClearGround(P + R * (World->HalfWidth(Spot) + World->Shoulder(Spot) - 90.f), 480.f);
	}
	CutFilm(bNight ? Cracked : Harbour);
}

void AStormGameMode::EndFilm()
{
	if (!bEnding || LoadNext != INDEX_NONE) return;
	UE_LOG(LogTemp, Display, TEXT("STORM %s over in shot %d"), bNightFilm ? TEXT("night film") : TEXT("ending"), IntroShot + 1);
	if (IntroMusic) IntroMusic->FadeOut(1.5f, 0.f);
	IntroMusic = nullptr;
	Save->Told |= bNightFilm ? 1 << 21 : 1 << 20 | 1 << 22;
	Save->Store(SaveSlot);
	Fade = 0.f;
	if (bNightFilm) StartDelivery(7);
	else GoToTitle();
}

void AStormGameMode::CutFilm(int32 Shot)
{
	IntroShot = Shot;
	ShotClock = 0.f;
	World->ClearStage();
	// Quay is by the light; Edge is the seaward side of the road there, and the sea is to the right.
	const float Quay = World->PlaceS(World->SwitchPlace(0)), Copper = World->PlaceS({ 4, 315.f }), Spot = Quay - 2300.f;
	const float Edge = World->HalfWidth(Spot) + World->Shoulder(Spot) - 70.f;
	auto Park = [&](float At) { Bike->PlaceAt(World, At); S = LastS = SafeS = At; World->TrackBike(Bike->GetActorLocation(), FVector::ZeroVector, Bike->GetActorForwardVector()); };
	auto At = [&](float AtS, float AtLat, float Up = 0.f) { FVector P, T, R; World->Sample(AtS, P, T, R); return P + R * AtLat + FVector(0, 0, Up); };
	auto Yaw = [&](float AtS) { FVector P, T, R; World->Sample(AtS, P, T, R); return T.Rotation().Yaw; };
	auto Cast = [&](EWho Who, float AtS, float AtLat, float Stand, EHabit Habit)
	{
		const int32 i = World->PutOnStage(Who, Bodies[Who], AtS, AtLat, Stand);
		if (World->Walkers.IsValidIndex(i)) World->Walkers[i].Habit = Habit;
		return i;
	};
	auto Boat = [&](float AtS, float Out, float Turn, int32 Coat)
	{
		static const FLinearColor Coats[] = { { .30f, .018f, .012f }, { .012f, .09f, .16f }, { .10f, .16f, .09f }, { .34f, .22f, .06f }, { .05f, .05f, .06f } };
		return World->PutProp(TEXT("SM_Boat"), At(AtS, Edge + Out, -592.f), Yaw(AtS) + Turn, 0.f, &Coats[Coat % 5]);
	};
	auto Green = [&] { if (!World->Guest.Root) World->Guest = World->MakeBike(1, FLinearColor(.02f, .16f, .10f), FLinearColor(.035f, .034f, .038f)); };
	auto Seat = [&](float AtS, float AtLat)
	{
		World->PutProp(TEXT("SM_Crate"), At(AtS, AtLat), Yaw(AtS), 40.f);
		World->PutProp(TEXT("SM_Lantern"), At(AtS + 52.f, AtLat + 8.f), 0.f);
		World->Glimmer(At(AtS + 58.f, AtLat + 30.f, 62.f), 1.5f);
	};
	switch (Shot)
	{
	case Harbour: case Curtain: case Cracked: case Dark: Park(Quay - 2500.f); break;
	case Keeper:
	{
		Park(Spot - 900.f);
		Seat(Spot, Edge);
		if (const int32 i = Cast(Tomas, Spot, Edge, 90.f, EHabit::Hang); World->Walkers.IsValidIndex(i)) World->Walkers[i].bSit = true;
		break;
	}
	case Empty: Park(Spot - 900.f); Seat(Spot, Edge); break;
	case Sea:
		Park(Spot - 900.f);
		for (int32 i = 0; i < 6; ++i) { static const float X[] = { 300.f, -1500.f, 1900.f, -600.f, 3400.f, -3000.f }, Out[] = { 7800.f, 9800.f, 11200.f, 13000.f, 12600.f, 12000.f }; if (UStaticMeshComponent* C = Boat(Spot + X[i], Out[i], -90.f + 14.f * FMath::Sin(i * 2.1f), i)) C->SetVisibility(false); }
		break;
	case Reunion:
		Park(Spot - 1600.f);
		Boat(Spot + 330.f, 420.f, 4.f, 0); Boat(Spot + 1700.f, 900.f, -12.f, 1); Boat(Spot + 700.f, 2600.f, -70.f, 3);
		OnSet[Eli] = Cast(Eli, Spot, Edge - 60.f, 180.f, EHabit::Hang);
		OnSet[Nell] = Cast(Nell, Spot - 820.f, Edge - 60.f, 0.f, EHabit::Hang);
		if (OnSet[Nell] != INDEX_NONE) { FWalker& W = World->Walkers[OnSet[Nell]]; W.HomeS = Spot - 44.f; W.Hurry = 330.f; }
		break;
	case Friends:
		Park(Copper + 500.f);
		Cast(Kestrel, Copper, 250.f, 172.f, EHabit::Talk);
		Cast(Eli, Copper + 25.f, 335.f, 186.f, EHabit::Hang);
		break;
	case Road:
	{
		Park(Copper - 6000.f);
		const FLinearColor Mine = FGarage::Items(ELook::Paint)[Save->Paint].Color;
		if (!World->Double.Root) World->Double = World->MakeBike(Save->Bike, Mine, FLinearColor(.20f, .09f, .04f));
		Green();
		break;
	}
	case BoatOut:
		Park(Spot - 1200.f);
		Boat(Spot + 420.f, 420.f, -20.f, 0);
		Cast(Eli, Spot + 40.f, Edge - 30.f, 80.f, EHabit::Hang);
		Cast(Nell, Spot - 70.f, Edge - 70.f, 60.f, EHabit::Bow);
		break;
	case Courier: Park(Copper - 6000.f); Green(); break;
	case Turned:
		Park(Copper + 700.f);
		Green();
		Cast(Kestrel, Copper, 60.f, 178.f, EHabit::Bow);
		World->LeaveBike(World->Guest, Copper + 190.f, -20.f, 14.f);
		break;
	default: break;
	}
	World->SnapWeather();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

void AStormGameMode::UpdateFilm(float Real)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	Bike->SetControls(0.f, 1.f, 0.f, true);
	// Only Escape leaves: a knocked key should not cost anyone the end of the story.
	if (!bAuto && LoadNext == INDEX_NONE && IntroClock > 0.5f && (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::BackSpace) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right))) { EndFilm(); return; }
	Real = FMath::Min(Real, 0.1f);
	IntroClock += Real;
	const float Before = ShotClock;
	ShotClock += Real;
	const int32 Last = bNightFilm ? Dark : Curtain;
	if (ShotClock >= Lasts[IntroShot])
	{
		if (IntroShot >= Last) { ShotClock = Lasts[IntroShot]; EndFilm(); }
		else { const float Over = ShotClock - Lasts[IntroShot]; CutFilm(IntroShot + 1); ShotClock = Over; }
	}
	const float K = ShotClock / Lasts[IntroShot], Ease = FMath::SmoothStep(0.f, 1.f, K);
	const float Quay = World->PlaceS(World->SwitchPlace(0)), Copper = World->PlaceS({ 4, 315.f }), Spot = Quay - 2300.f;
	const float Edge = World->HalfWidth(Spot) + World->Shoulder(Spot) - 70.f;
	static const float Hours[ShotCount][2] = { { 3.2f, 3.8f }, { 3.8f, 4.2f }, { 4.95f, 5.3f }, { 5.3f, 5.65f }, { 6.6f, 6.9f }, { 8.2f, 8.3f }, { 8.6f, 8.7f }, { 17.6f, 20.4f }, { 22.f, 22.1f }, { 22.2f, 22.3f }, { 22.6f, 22.7f }, { 22.8f, 22.9f }, { 23.f, 23.1f } };
	static const float Storms[ShotCount][2] = { { .40f, .12f }, { .08f, .03f }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { .22f, .32f }, { .15f, .22f }, { .28f, .40f }, { .34f, .42f }, { .30f, .45f } };
	StormAlpha = FMath::Lerp(Storms[IntroShot][0], Storms[IntroShot][1], K);
	World->SetHour(FMath::Lerp(Hours[IntroShot][0], Hours[IntroShot][1], K));
	FVector P, T, R, From, To;
	float Wide = 60.f, Sharp = 0.f;
	const FVector Tower = World->LanternOf(0);
	// A place in the air beside the light, above the cranes, so many degrees round from straight across the road.
	auto Circle = [&](float Deg, float Away, float Up)
	{
		World->Sample(Quay, P, T, R);
		const FVector Out = (P - Tower).GetSafeNormal2D().RotateAngleAxis(Deg, FVector::UpVector);
		From = Tower + Out * Away + FVector(0, 0, Up);
		To = Tower - FVector(0, 0, 260.f);
	};
	World->Sample(Spot, P, T, R);
	const FVector Bank = P + R * Edge;
	switch (IntroShot)
	{
	case Harbour: // round the light, high over the wet quay
		Circle(FMath::Lerp(-55.f, -20.f, K), FMath::Lerp(4200.f, 2700.f, Ease), FMath::Lerp(1500.f, 650.f, Ease));
		break;
	case Keeper: // over his shoulder, out to where the light goes
		To = Bank + FVector(0, 0, 66.f) + T * 26.f + R * 40.f;
		From = Bank - R * FMath::Lerp(330.f, 250.f, Ease) - T * FMath::Lerp(210.f, 165.f, Ease) + FVector(0, 0, 135.f);
		Wide = 40.f; Sharp = FVector::Dist(From, Bank + FVector(0, 0, 90.f));
		break;
	case Empty: // the same place in the morning
		To = Bank + FVector(0, 0, FMath::Lerp(36.f, 58.f, Ease)) + T * 26.f + R * 40.f;
		From = Bank - R * FMath::Lerp(250.f, 400.f, Ease) - T * FMath::Lerp(165.f, 250.f, Ease) + FVector(0, 0, FMath::Lerp(135.f, 170.f, Ease));
		Wide = 40.f; Sharp = FVector::Dist(From, Bank + FVector(0, 0, 40.f));
		break;
	case Sea: // out over the water, and one lamp after another
		From = Bank + R * 120.f + FVector(0, 0, FMath::Lerp(260.f, 420.f, Ease)) - T * FMath::Lerp(260.f, 60.f, K);
		To = Bank + R * 9000.f + T * 300.f + FVector(0, 0, -250.f);
		Wide = FMath::Lerp(44.f, 34.f, Ease);
		for (int32 i = 0; i < World->StageProps.Num(); ++i) if (UStaticMeshComponent* C = World->StageProps[i])
		{
			const float Comes = 3.4f + i * 1.05f;
			if (Before < Comes && ShotClock >= Comes) C->SetVisibility(true);
			C->AddWorldOffset(-R * 210.f * Real);
			C->SetWorldRotation(FRotator(1.6f * FMath::Sin(ShotClock * 1.1f + i), C->GetComponentRotation().Yaw, 2.6f * FMath::Sin(ShotClock * 0.8f + i * 2.f)));
		}
		break;
	case Reunion:
	{
		const FVector A = World->FaceOf(OnSet[Eli]), B = World->FaceOf(OnSet[Nell]);
		// She has forgotten how old she is.
		if (OnSet[Nell] != INDEX_NONE && OnSet[Eli] != INDEX_NONE)
		{
			FWalker& N = World->Walkers[OnSet[Nell]]; FWalker& E = World->Walkers[OnSet[Eli]];
			const bool bClose = E.S - N.S < 85.f;
			N.Habit = bClose ? EHabit::Hold : EHabit::Hang;
			E.Habit = E.S - N.S < 170.f ? EHabit::Hold : E.S - N.S < 520.f ? EHabit::Glad : EHabit::Hang;
		}
		const float In = FMath::SmoothStep(0.f, 4.6f, ShotClock);
		const FVector Mid = FMath::Lerp(A - T * 160.f, (A + B) * 0.5f, In);
		// From the street, with the masts and their lamps behind.
		From = Mid - R * FMath::Lerp(560.f, 238.f - 5.f * ShotClock, In) - T * FMath::Lerp(240.f, 60.f, In) + FVector(0, 0, FMath::Lerp(20.f, 4.f, In));
		To = Mid + FVector(0, 0, -8.f);
		Wide = 40.f; Sharp = FVector::Dist(From, To);
		break;
	}
	case Friends:
	{
		int32 A = INDEX_NONE, C = INDEX_NONE;
		for (const auto& X : World->Stage) (A == INDEX_NONE ? A : C) = X.Key;
		if (World->Walkers.IsValidIndex(A) && World->Walkers.IsValidIndex(C)) { const bool bHis = ShotClock > 3.6f; World->Walkers[A].Habit = bHis ? EHabit::Fold : EHabit::Talk; World->Walkers[C].Habit = bHis ? EHabit::Talk : EHabit::Hang; }
		const FVector Mid = (World->FaceOf(A) + World->FaceOf(C)) * 0.5f;
		World->Sample(Copper, P, T, R);
		From = Mid - T * FMath::Lerp(330.f, 260.f, Ease) - R * 40.f;
		To = Mid + FVector(0, 0, -14.f);
		Wide = 42.f; Sharp = FVector::Dist(From, To);
		break;
	}
	case Road: // two riders side by side
	{
		const float Speed = 1900.f, Now = Copper - 7600.f + Speed * ShotClock;
		World->ShowBike(World->Double, Now, -95.f + 25.f * FMath::Sin(ShotClock * 0.9f), Speed, 4.f * FMath::Cos(ShotClock * 0.9f), Real);
		World->ShowBike(World->Guest, Now + 160.f * FMath::Sin(ShotClock * 0.55f - 0.6f), 130.f + 20.f * FMath::Sin(ShotClock * 1.1f + 1.f), Speed, 3.f * FMath::Cos(ShotClock * 1.1f + 1.f), Real);
		World->Sample(Now + FMath::Lerp(620.f, 460.f, Ease), P, T, R);
		From = P + R * FMath::Lerp(230.f, -140.f, Ease) + FVector(0, 0, FMath::Lerp(60.f, 150.f, Ease));
		World->Sample(Now + 40.f, P, T, R);
		To = P + FVector(0, 0, 95.f);
		Wide = 58.f;
		break;
	}
	case BoatOut: // over their shoulders to the boat
		From = Bank - R * FMath::Lerp(330.f, 270.f, Ease) - T * FMath::Lerp(330.f, 250.f, Ease) + FVector(0, 0, 185.f);
		To = Bank + T * 110.f + R * 60.f + FVector(0, 0, 105.f);
		Wide = 46.f;
		break;
	case Courier: // alone, fast, in the rain
	{
		const float Speed = 2500.f, Now = Copper - 8600.f + Speed * ShotClock;
		World->ShowBike(World->Guest, Now, 20.f + 40.f * FMath::Sin(ShotClock * 1.3f), Speed, 7.f * FMath::Cos(ShotClock * 1.3f), Real);
		World->Sample(Now + FMath::Lerp(560.f, 330.f, Ease), P, T, R);
		From = P + R * FMath::Lerp(-190.f, 150.f, Ease) + FVector(0, 0, FMath::Lerp(55.f, 120.f, Ease));
		World->Sample(Now + 20.f, P, T, R);
		To = P + FVector(0, 0, 100.f);
		Wide = 56.f;
		break;
	}
	case Turned: // close, and slowly closer
	{
		const FVector Eyes = World->Stage.Num() ? World->FaceOf(World->Stage[0].Key) : FVector::ZeroVector;
		World->Sample(Copper, P, T, R);
		From = Eyes - T * FMath::Lerp(400.f, 165.f, Ease) - R * FMath::Lerp(110.f, 40.f, Ease) - FVector(0, 0, 12.f);
		To = Eyes + FVector(0, 0, FMath::Lerp(-30.f, -5.f, Ease));
		Wide = 40.f; Sharp = FVector::Dist(From, To);
		break;
	}
	case Cracked:
		Circle(FMath::Lerp(-40.f, -28.f, K), FMath::Lerp(3300.f, 2100.f, Ease), FMath::Lerp(900.f, 420.f, Ease));
		break;
	case Dark:
		Circle(FMath::Lerp(-28.f, -36.f, K), FMath::Lerp(2100.f, 3600.f, Ease), FMath::Lerp(420.f, 1000.f, Ease));
		if (Before < 2.8f && ShotClock >= 2.8f) { World->PutOut(); Sound(TEXT("S_Glass"), 0.7f, 0.7f); }
		break;
	default: // evening, and the light coming on over the harbour
		Circle(FMath::Lerp(150.f, 185.f, K), FMath::Lerp(2600.f, 5600.f, Ease), FMath::Lerp(350.f, 1000.f, Ease));
		To -= FVector(0, 0, FMath::Lerp(350.f, 700.f, Ease)); // the light above the title
		Wide = 62.f;
		break;
	}
	// Whoever a line belongs to says it, if they are in the picture. Kestrel only tells the night film.
	if (!bNightFilm) for (const FSub& Q : Subs) if (Q.Shot == IntroShot && Before < Q.From && ShotClock >= Q.From && Holds(Q.If))
		for (const auto& X : World->Stage) if (FWalker& W = World->Walkers[X.Key]; W.Role == Q.Who) W.Speaks = W.Clock + FCString::Strlen(Q.Say) * 0.058f;
	Film(From, To, Wide, Sharp);
	if (bShots && ShotClock > Lasts[IntroShot] * 0.5f && ScenePic != 900 + IntroShot * 2 + (ShotClock > Lasts[IntroShot] * 0.88f))
	{
		ScenePic = 900 + IntroShot * 2 + (ShotClock > Lasts[IntroShot] * 0.88f);
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("StormShots/end%02d.png"), ScenePic - 900), true, false);
	}
}

void AStormHUD::DrawEnding(AStormGameMode* G)
{
	if (!FMath::IsWithin(G->IntroShot, 0, (int32)ShotCount)) return;
	const float W = Canvas->SizeX / U, Mid = W * 0.5f, X = G->ShotClock, Left = Lasts[G->IntroShot] - X, Bar = 118.f * U;
	const bool bFirst = G->IntroShot == (G->bNightFilm ? Cracked : Harbour), bLast = G->IntroShot == (G->bNightFilm ? Dark : Curtain);
	DrawRect(FLinearColor::Black, 0, 0, Canvas->SizeX, Bar);
	DrawRect(FLinearColor::Black, 0, Canvas->SizeY - Bar, Canvas->SizeX, Bar + 1.f);
	auto In = [&](float From) { return FMath::Clamp((X - From) * 1.6f, 0.f, 1.f); };
	for (const FSub& Q : Subs)
	{
		if (Q.Shot != G->IntroShot || X < Q.From || X > Q.To || !G->Holds(Q.If)) continue;
		const float A = FMath::Clamp(FMath::Min(X - Q.From, Q.To - X) * 2.5f, 0.f, 1.f);
		for (int32 i = 0; i < 20; ++i) DrawRect(FLinearColor(0, 0, 0, .5f * A * i / 20.f), 0, FMath::FloorToFloat((800 + i * 8.1f) * U), Canvas->SizeX, FMath::FloorToFloat((800 + (i + 1) * 8.1f) * U) - FMath::FloorToFloat((800 + i * 8.1f) * U));
		if (Q.Who != Nobody) Text(Names[Q.Who], Mid, 832, 24, Colors[Q.Who].CopyWithNewOpacity(A), .5f);
		Text(Q.Say, Mid, Q.Who == Nobody ? 852 : 868, 44, FLinearColor(1.f, .92f, .8f, A), .5f);
	}
	if (G->IntroShot == Curtain)
	{
		for (int32 i = 0; i < 40; ++i) DrawRect(FLinearColor(.02f, .008f, .003f, .6f * In(1.8f) * FMath::Sin(PI * (i + 0.5f) / 40.f)), 0, FMath::FloorToFloat((540 + i * 10.f) * U), Canvas->SizeX, FMath::FloorToFloat((540 + (i + 1) * 10.f) * U) - FMath::FloorToFloat((540 + i * 10.f) * U));
		Text(TEXT("STORM RUN"), Mid, 610 - 12.f * In(1.8f), 150, FLinearColor(1.f, .92f, .8f, In(1.8f)), .5f);
		Text(TEXT("For everyone who leaves a lamp on."), Mid, 792, 36, FLinearColor(1.f, .92f, .8f, In(3.6f)), .5f);
		Text(TEXT("Thank you for riding.  The city is yours."), Mid, 850, 28, FLinearColor(1.f, .85f, .68f, .8f * In(6.f)), .5f);
	}
	if (G->IntroClock < 6.f) Text(G->bPad ? TEXT("B  skip") : TEXT("ESC  skip"), W - 60, 1010, 22, FLinearColor(1.f, .85f, .68f, .5f * FMath::Clamp(6.f - G->IntroClock, 0.f, 1.f)), 1.f);
	float Black = bFirst ? FMath::Clamp(1.f - (X - 0.3f) / 1.4f, 0.f, 1.f) : FMath::Clamp((0.3f - X) / 0.15f, 0.f, 1.f);
	// The morning comes up slowly out of the dark.
	if (G->IntroShot == Empty) Black = FMath::Clamp(1.f - X / 1.3f, 0.f, 1.f);
	Black = FMath::Max3(Black, bLast ? FMath::Clamp(1.f - Left / 1.2f, 0.f, 1.f) : G->IntroShot == Keeper ? FMath::Clamp(1.f - Left / 0.8f, 0.f, 1.f) : FMath::Clamp(1.f - Left / 0.08f, 0.f, 1.f), G->Fade);
	if (Black > 0.f) DrawRect(FLinearColor(0, 0, 0, FMath::Min(Black, 1.f)), 0, 0, Canvas->SizeX, Canvas->SizeY);
}

// ---------------------------------------------------------------- -StormScenes: plays every scene and the ending, then leaves

void AStormGameMode::TestScenes()
{
	if (bScene || bIntro || LoadNext != INDEX_NONE || Fade > 0.f) return;
	static const int32 Last = [] { int32 V = 10; FParse::Value(FCommandLine::Get(), TEXT("StormTo="), V); return V; }();
	switch (SceneStep)
	{
	case 0: if (FParse::Param(FCommandLine::Get(), TEXT("StormEnding"))) { SceneStep = 4; RollFilm(false); break; }
		if (FParse::Param(FCommandLine::Get(), TEXT("StormNight"))) { SceneStep = 4; StartDelivery(7); break; }
		Save->Told = 0; if (Delivery >= Last || !TryScene(Delivery)) UE_LOG(LogTemp, Error, TEXT("STORM scene %d would not play"), Delivery); ++SceneStep; break;
	case 1: SafeS = World->BeaconS() - 900.f; Bike->PlaceAt(World, SafeS); S = LastS = SafeS; State = ERunState::Riding; Finish(ERunState::Won); ++SceneStep; break;
	case 2: if (Save->Told & (1 << (10 + Delivery))) ++SceneStep; break;
	case 3:
		if (Delivery + 1 < Last) { SceneStep = 0; StartDelivery(Delivery + 1); }
		else if (Last < 10) { UE_LOG(LogTemp, Display, TEXT("STORM SCENES DONE told=%x choices=%x"), Save->Told, Save->Choices); FPlatformMisc::RequestExit(false); SceneStep = 5; }
		else { SceneStep = 4; RollFilm(false); }
		break;
	default:
		if (Save->Told & (FParse::Param(FCommandLine::Get(), TEXT("StormNight")) ? 1 << 21 : 1 << 22)) { UE_LOG(LogTemp, Display, TEXT("STORM SCENES DONE told=%x"), Save->Told); FPlatformMisc::RequestExit(false); SceneStep = 5; }
		break;
	}
}
