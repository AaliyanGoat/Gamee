#pragma once
#include "CoreMinimal.h"

/** Upgrades fit both bikes and go up in three steps. */
enum class EPart : uint8 { Engine, Tyres, Padding, Tank, Count };
/** Things you own and choose between. */
enum class ELook : uint8 { Bike, Paint, Helmet, Count };

struct FLookItem
{
	const TCHAR* Name;
	int32 Cost;
	FLinearColor Color;
	float Metallic;
	/** Delivery that has to be won before it can be had, or INDEX_NONE. */
	int32 Needs;
};

/** Everything the garage sells, what it costs and what it does. */
struct FGarage
{
	static constexpr int32 Parts = (int32)EPart::Count, Looks = (int32)ELook::Count, MaxLevel = 3;

	static const TCHAR* PartName(EPart Part);
	/** What a level does, in plain words. */
	static FString Effect(EPart Part, int32 Level);
	/** Price of going up from this level. */
	static int32 PartCost(int32 Level);

	static const TCHAR* LookName(ELook Look);
	static const TArray<FLookItem>& Items(ELook Look);

	static float TopSpeed(int32 Level) { return 1.f + 0.04f * Level; }
	static float Acceleration(int32 Level) { return 1.f + 0.07f * Level; }
	/** Share of the grip lost to rain and snow that is still lost. */
	static float WetLoss(int32 Level) { return 1.f - 0.25f * Level; }
	static float Breakage(int32 Level) { return 1.f - 0.13f * Level; }
	static float BoostDrain(int32 Level) { return 1.f / (1.f + 0.25f * Level); }
};

/** What one ride paid. */
struct FPay
{
	int32 Fee = 0, Cargo = 0, Stunts = 0, Stars = 0, NewStars = 0, Bonus = 0;
	static constexpr int32 PerGoal = 120;
	int32 Total() const { return Fee + Cargo + Stunts + Stars + NewStars + Bonus; }
	static FPay ForWin(int32 Delivery, float CargoLeft, int32 StuntScore, int32 Stars, int32 StarsBefore);
	/** A lost ride still pays a little for the distance covered, 0 to 1. */
	static FPay ForLoss(float Way);
};
