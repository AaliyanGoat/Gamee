// The district's clock: afternoon, sunset, night and dawn go by in free ride, and lamps and windows light up as it darkens.
#include "StormWorld.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	/** A whole day takes this many minutes. Night goes by half as fast again. */
	constexpr float DayMinutes = 14.f;

	FMood Mix(const FMood& A, const FMood& B, float K)
	{
		FMood M = A;
		M.Sun = FMath::Lerp(A.Sun, B.Sun, K); M.Sky = FMath::Lerp(A.Sky, B.Sky, K);
		M.StormSun = FMath::Lerp(A.StormSun, B.StormSun, K); M.StormSky = FMath::Lerp(A.StormSky, B.StormSky, K);
		M.SunColor = FMath::Lerp(A.SunColor, B.SunColor, K); M.Haze = FMath::Lerp(A.Haze, B.Haze, K);
		M.StormHaze = FMath::Lerp(A.StormHaze, B.StormHaze, K); M.Tint = FMath::Lerp(A.Tint, B.Tint, K);
		return M;
	}
	struct FHourMood { float Hour; FMood Mood; };
	const TArray<FHourMood>& Keys()
	{
		static const TArray<FHourMood> K = []
		{
			FMood Day; Day.Sky = 2.6f;
			FMood Noon = Day; Noon.Sun = 10.f; Noon.SunColor = FLinearColor(1.f, .86f, .68f); Noon.Haze = FLinearColor(.47f, .35f, .24f); Noon.Tint = FLinearColor(1.f, .98f, .94f);
			FMood Red; Red.Sun = 7.5f; Red.Sky = 3.1f; Red.SunColor = FLinearColor(1.f, .42f, .20f); Red.Haze = FLinearColor(.50f, .19f, .10f); Red.Tint = FLinearColor(1.f, .91f, .85f); Red.StormHaze = FLinearColor(.55f, .15f, .05f);
			FMood Dusk; Dusk.Sun = 0.f; Dusk.Sky = 2.7f; Dusk.StormSun = 0.f; Dusk.StormSky = 1.f; Dusk.SunColor = FLinearColor(.75f, .5f, .6f); Dusk.Haze = FLinearColor(.17f, .115f, .15f); Dusk.Tint = FLinearColor(.98f, .95f, .98f); Dusk.StormHaze = FLinearColor(.32f, .13f, .07f);
			FMood Night; Night.Sun = 1.9f; Night.Sky = 1.9f; Night.StormSun = .8f; Night.StormSky = .95f; Night.SunColor = FLinearColor(.60f, .68f, 1.f); Night.Haze = FLinearColor(.075f, .09f, .14f); Night.Tint = FLinearColor(.95f, .97f, 1.f); Night.StormHaze = FLinearColor(.20f, .105f, .065f);
			FMood Dawn = Red; Dawn.Sun = 6.f; Dawn.SunColor = FLinearColor(1.f, .56f, .40f); Dawn.Haze = FLinearColor(.40f, .22f, .19f);
			return TArray<FHourMood>{ { 0.f, Night }, { 4.4f, Night }, { 5.6f, Dusk }, { 6.8f, Dawn }, { 9.f, Day }, { 12.5f, Noon }, { 15.f, Day }, { 16.8f, Day }, { 18.6f, Red }, { 19.8f, Dusk }, { 21.f, Night }, { 24.f, Night } };
		}();
		return K;
	}
}

void AStormWorld::SetHour(float H)
{
	Hour = FMath::Fmod(H + 24.f, 24.f);
	if (!IsFree()) return;
	const TArray<FHourMood>& K = Keys();
	int32 i = 0;
	while (i < K.Num() - 2 && Hour >= K[i + 1].Hour) ++i;
	Mood = Mix(K[i].Mood, K[i + 1].Mood, FMath::SmoothStep(0.f, 1.f, (Hour - K[i].Hour) / (K[i + 1].Hour - K[i].Hour)));
	Dark = Hour > 12.f ? FMath::SmoothStep(18.3f, 20.2f, Hour) : 1.f - FMath::SmoothStep(5.2f, 6.9f, Hour);

	// The sun crosses the sky; while neither gives any light, the moon takes its place. It moves in small steps, as every
	// move makes all the shadows be drawn afresh.
	const bool bMoon = Hour < 5.6f || Hour > 19.8f;
	const float Up = FMath::Sin(PI * FMath::Clamp((Hour - 5.4f) / 14.6f, 0.f, 1.f));
	const FRotator Want = bMoon ? FRotator(-27.f, 58.f, 0.f) : FRotator(-(2.5f + 41.f * FMath::Pow(Up, 1.25f)), 118.f + (Hour - 16.f) * 11.f, 0.f);
	if (FMath::Abs(Want.Pitch - SunNow.Pitch) + FMath::Abs(Want.Yaw - SunNow.Yaw) > 0.45f) { SunNow = Want; Sun->SetRelativeRotation(Want); }

	if (FMath::Abs(Dark - LampsNow) > 0.04f || (Dark != LampsNow && (Dark == 0.f || Dark == 1.f)))
	{
		LampsNow = Dark;
		for (const auto& X : Lamps) if (X.Key.IsValid()) X.Key->SetIntensity(X.Value * (1.f + 0.9f * Dark));
	}
	// Shops open their shutters to the evening first, then the rooms above.
	auto Light = [this](EGroup G, bool bOn, bool& bWas)
	{
		if (bOn == bWas || !Groups.IsValidIndex(G) || !Groups[G]) return;
		bWas = bOn;
		const TArray<FStaticMaterial>& Slots = Groups[G]->GetStaticMesh()->GetStaticMaterials();
		const FLinearColor None(0, 0, 0);
		for (int32 m = 0; m < Slots.Num(); ++m) Groups[G]->SetMaterial(m, Slots[m].MaterialSlotName == TEXT("Pane") ? PaneMaterial(this, bOn) : PartMaterial(this, Slots[m].MaterialSlotName, &None, bOn));
	};
	Light(ShopDusk, Dark > 0.25f, bShopsLit);
	Light(WindowDusk, Dark > 0.55f, bRoomsLit);
}

void AStormWorld::UpdateDay(float Dt)
{
	static const float Rate = [] { float V = 1.f; FParse::Value(FCommandLine::Get(), TEXT("StormDayRate="), V); return V; }();
	if (IsFree()) SetHour(Hour + Rate * Dt * 24.f / (DayMinutes * 60.f) * (IsNight() ? 1.5f : 1.f));
}
