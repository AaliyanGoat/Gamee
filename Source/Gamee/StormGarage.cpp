#include "StormGarage.h"
#include "SidecarBike.h"

const TCHAR* FGarage::PartName(EPart Part)
{
	static const TCHAR* Names[] = { TEXT("ENGINE"), TEXT("TYRES"), TEXT("PADDING"), TEXT("BOOST TANK") };
	return Names[(int32)Part];
}

FString FGarage::Effect(EPart Part, int32 Level)
{
	if (Level <= 0) return TEXT("standard");
	auto Percent = [](float V) { return FMath::RoundToInt(V * 100.f); };
	switch (Part)
	{
	case EPart::Engine: return FString::Printf(TEXT("%d%% more speed, %d%% more pull"), Percent(TopSpeed(Level) - 1.f), Percent(Acceleration(Level) - 1.f));
	case EPart::Tyres: return FString::Printf(TEXT("rain and snow cost %d%% less grip"), Percent(1.f - WetLoss(Level)));
	case EPart::Padding: return FString::Printf(TEXT("knocks do %d%% less harm to cargo and machine"), Percent(1.f - Breakage(Level)));
	default: return FString::Printf(TEXT("boost and slow time last %d%% longer"), Percent(1.f / BoostDrain(Level) - 1.f));
	}
}

int32 FGarage::PartCost(int32 Level)
{
	static const int32 Costs[MaxLevel] = { 400, 900, 1800 };
	return Costs[FMath::Clamp(Level, 0, MaxLevel - 1)];
}

const TCHAR* FGarage::LookName(ELook Look)
{
	static const TCHAR* Names[] = { TEXT("RIDE"), TEXT("PAINT"), TEXT("HELMET") };
	return Names[(int32)Look];
}

const TArray<FLookItem>& FGarage::Items(ELook Look)
{
	static const TArray<FLookItem> Bikes = {
		{ FBikeSpec::Get(0).Name, 0, FLinearColor::White, 0.f, INDEX_NONE },
		{ FBikeSpec::Get(1).Name, 2500, FLinearColor::White, 0.f, INDEX_NONE },
		{ FBikeSpec::Get(2).Name, 4000, FLinearColor::White, 0.f, INDEX_NONE },
		{ FBikeSpec::Get(3).Name, 9000, FLinearColor::White, 0.f, INDEX_NONE },
		{ FBikeSpec::Get(4).Name, 6000, FLinearColor::White, 0.f, INDEX_NONE } };
	static const TArray<FLookItem> Paints = {
		{ TEXT("RED"), 0, FLinearColor(.30f, .018f, .012f), .1f, INDEX_NONE },
		{ TEXT("BLACK"), 150, FLinearColor(.012f, .012f, .013f), .2f, INDEX_NONE },
		{ TEXT("SEA BLUE"), 150, FLinearColor(.010f, .085f, .24f), .1f, INDEX_NONE },
		{ TEXT("IVORY"), 200, FLinearColor(.58f, .48f, .34f), .0f, INDEX_NONE },
		{ TEXT("MUSTARD"), 200, FLinearColor(.58f, .27f, .015f), .1f, INDEX_NONE },
		{ TEXT("RIVAL GREEN"), 0, FLinearColor(.02f, .16f, .10f), .1f, 6 },
		{ TEXT("COPPER"), 500, FLinearColor(.62f, .22f, .09f), 1.f, INDEX_NONE },
		{ TEXT("BEACON GOLD"), 1200, FLinearColor(.85f, .52f, .12f), 1.f, INDEX_NONE } };
	// The standard helmet is plain black with the sidecar and matches the paint on the sport bike.
	static const TArray<FLookItem> Helmets = {
		{ TEXT("STANDARD"), 0, FLinearColor(.030f, .027f, .025f), .1f, INDEX_NONE },
		{ TEXT("RED"), 100, FLinearColor(.36f, .02f, .014f), .1f, INDEX_NONE },
		{ TEXT("WHITE"), 100, FLinearColor(.62f, .60f, .56f), .0f, INDEX_NONE },
		{ TEXT("BLUE"), 100, FLinearColor(.010f, .085f, .24f), .1f, INDEX_NONE },
		{ TEXT("ORANGE"), 150, FLinearColor(.72f, .16f, .01f), .1f, INDEX_NONE },
		{ TEXT("BRASS"), 600, FLinearColor(.75f, .45f, .13f), 1.f, INDEX_NONE } };
	return Look == ELook::Bike ? Bikes : Look == ELook::Paint ? Paints : Helmets;
}

FPay FPay::ForWin(int32 Delivery, float CargoLeft, int32 StuntScore, int32 Stars, int32 StarsBefore)
{
	FPay P;
	P.Fee = 200 + 30 * Delivery;
	P.Cargo = FMath::RoundToInt(CargoLeft);
	P.Stunts = FMath::Clamp(StuntScore / 100, 0, 300);
	P.Stars = 75 * FMath::Max(Stars - 1, 0);
	// Each star pays a bonus once, the first time it is won.
	P.NewStars = 150 * FMath::Max(Stars - StarsBefore, 0);
	return P;
}

FPay FPay::ForLoss(float Way)
{
	FPay P;
	P.Fee = FMath::RoundToInt(60.f * FMath::Clamp(Way, 0.f, 1.f));
	return P;
}
