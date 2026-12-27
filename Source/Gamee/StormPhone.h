#pragma once
#include "CoreMinimal.h"

/**
 * What is different on a phone: lighter pictures held at sixty a second, and fingers instead of keys. -StormPhone tries it on a PC.
 * Laptops without a graphics card of their own get the lighter pictures and keep their keys. -StormLight tries that.
 */
namespace StormPhone
{
	/** Fingers, and everything else only a phone has. */
	bool On();
	/** The lighter picture: phones and weak graphics chips. Only changes when a city is built. */
	bool Light();
	/** The player's own choice: 1 light, 0 one of the full pictures, -1 whatever suits the machine. */
	int32 Choice();
	void Choose(int32 Which);
	/** True while the game picks the picture by itself, and which one it is on: 0 light, then 1 to 3. */
	bool Auto();
	int32 Level();
	/** Called before a city is built. True if the picture changed over, so the city has to be built for it. */
	bool Settle();
	/** Sets the light picture up, once. */
	void Start();
	/** Watches how long frames take and draws fewer pixels, then fewer things, until sixty fit into a second. */
	void Pace(float RealDt);
	/** Faces fill the screen in a scene, so skin gets its glow back for as long as that lasts. */
	void Closeup(bool bNow);
	/** 0 is everything a phone gets, 2 is the least. */
	int32 Tier();
	float DrawScale();
	/** The same advice in words for fingers. */
	FString Words(const FString& Say);
}
