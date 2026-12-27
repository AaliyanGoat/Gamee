#pragma once
#include "CoreMinimal.h"

/** What is different on a phone: lighter pictures held at sixty a second, and fingers instead of keys. -StormPhone tries it on a PC. */
namespace StormPhone
{
	bool On();
	/** Sets the light picture up, once. */
	void Start();
	/** Watches how long frames take and draws fewer pixels, then fewer things, until sixty fit into a second. */
	void Pace(float RealDt);
	/** 0 is everything a phone gets, 2 is the least. */
	int32 Tier();
	float DrawScale();
	/** The same advice in words for fingers. */
	FString Words(const FString& Say);
}
