#include "StormDelivery.h"
#include "Kismet/GameplayStatics.h"

void FDelivery::Lay()
{
	FVector At(0, 0, 0);
	float Heading = 0.f;
	Road = { FVector(-100, 0, 0), At };
	for (const FLeg& G : Legs)
	{
		Stretches.Add(TPair<EZone, int32>(G.Zone, Road.Num() - 1));
		Weather.Add(G.Weather);
		for (const FBend& B : G.Road)
		{
			Long += B.Length;
			// Short steps in the bends keep them round.
			const int32 N = FMath::Max(1, FMath::RoundToInt(B.Length / (B.Turn != 0.f ? 55.f : 100.f)));
			for (int32 i = 0; i < N; ++i)
			{
				Heading += B.Turn / N * 0.5f;
				At += FVector(FMath::Cos(FMath::DegreesToRadians(Heading)), FMath::Sin(FMath::DegreesToRadians(Heading)), 0.f) * (B.Length / N) + FVector(0, 0, B.Climb / N);
				Heading += B.Turn / N * 0.5f;
				Road.Add(At);
			}
		}
	}
	Road.Add(At + FVector(FMath::Cos(FMath::DegreesToRadians(Heading)), FMath::Sin(FMath::DegreesToRadians(Heading)), 0.f) * 100.f);
}

const TArray<FDelivery>& FDelivery::All()
{
	static const TArray<FDelivery> Jobs = []
	{
		TArray<FDelivery> A;
		{
			FDelivery D;
			D.Name = TEXT("THE LAMP GLASS");
			D.Brief = TEXT("The beacon has gone dark and a storm is coming.|Carry new glass to the dam before it lands.");
			D.Cargo = TEXT("GLASS"); D.Broken = TEXT("THE LAMP GLASS IS GONE");
			D.CargoColor = FLinearColor(.55f, .68f, .64f); D.CargoMetal = .15f;
			D.Seed = 7;
			D.Legs = {
				{ EZone::Market, EWeather::Dry, { {200.f,0.f,0.f}, {120.f,40.f,1.f}, {170.f,0.f,1.f} } },
				{ EZone::Hall, EWeather::Dry, { {150.f,0.f,-1.f}, {120.f,30.f,-2.f} } },
				{ EZone::Dam, EWeather::Dry, { {120.f,0.f,0.f}, {280.f,-16.f,0.f}, {220.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 330.f, EPiece::Wreck, 1.f} };
			D.Goals = { { EGoal::Perfect, 1.f }, { EGoal::Tricks, 1.f }, { EGoal::Cargo, 90.f } };
			D.Jumps = { {2, 12500.f, 0.f, 1500.f} };
			D.Front = 44.f; D.SecondWall = 60.f; D.Fragile = 0.75f; D.TruckGap = 14000.f; D.ClutterGap = 2.1f; D.Target = 70.f;
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("LAMP OIL");
			D.Brief = TEXT("The glass is in, but the tanks are dry.|Morning traffic is heavy and the conduit is the only way round.");
			D.Cargo = TEXT("OIL"); D.Broken = TEXT("THE OIL HAS ALL SPILLED");
			D.CargoColor = FLinearColor(.62f, .28f, .03f); D.CargoMetal = 0.f;
			D.Seed = 21;
			D.Legs = {
				{ EZone::Quay, EWeather::Rain, { {230.f,0.f,0.f}, {110.f,-45.f,0.f}, {130.f,0.f,1.f} } },
				{ EZone::Market, EWeather::Dry, { {110.f,45.f,2.f}, {150.f,0.f,1.f} } },
				{ EZone::Pipe, EWeather::Rain, { {110.f,0.f,5.f}, {150.f,-40.f,4.f} } },
				{ EZone::Dam, EWeather::Dry, { {130.f,0.f,0.f}, {320.f,20.f,0.f}, {220.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 190.f, EPiece::Stacks, 1.f}, {1, 170.f, EPiece::Wreck, -1.f}, {2, 150.f, EPiece::Low, 1.f} };
			D.Goals = { { EGoal::Ducks, 1.f }, { EGoal::Near, 5.f }, { EGoal::Cargo, 90.f } };
			D.Jumps = { {3, 12500.f, 0.f, 1500.f} };
			D.Front = 44.f; D.SecondWall = 54.f; D.Fragile = 0.85f; D.TruckGap = 12000.f; D.ClutterGap = 1.75f; D.Target = 83.f;
			FMood& M = D.Mood;
			M.SunPitch = -32.f; M.SunYaw = 60.f; M.SunColor = FLinearColor(1.f, .86f, .68f); M.Haze = FLinearColor(.44f, .36f, .27f); M.Tint = FLinearColor(1.f, .97f, .93f); M.StormHaze = FLinearColor(.58f, .33f, .15f);
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("THE MIRRORS");
			D.Brief = TEXT("Silvered plates to throw the light further out.|They crack easily, and the back streets are full of people.");
			D.Cargo = TEXT("MIRRORS"); D.Broken = TEXT("EVERY MIRROR IS BROKEN");
			D.CargoColor = FLinearColor(.80f, .82f, .84f); D.CargoMetal = 1.f;
			D.Seed = 34;
			D.Legs = {
				{ EZone::Alley, EWeather::Dry, { {120.f,0.f,-2.f}, {90.f,45.f,-4.f}, {80.f,0.f,-3.f}, {110.f,-60.f,-4.f} } },
				{ EZone::Steps, EWeather::Snow, { {110.f,40.f,-3.f}, {160.f,0.f,0.f} } },
				{ EZone::Yard, EWeather::Dry, { {190.f,0.f,0.f}, {110.f,-50.f,0.f}, {110.f,0.f,0.f} } },
				{ EZone::Market, EWeather::Snow, { {110.f,-35.f,2.f}, {140.f,0.f,0.f} } },
				{ EZone::Dam, EWeather::Dry, { {130.f,0.f,0.f}, {330.f,-22.f,0.f}, {230.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 95.f, EPiece::Roll, -1.f}, {0, 300.f, EPiece::Pipes, 1.f}, {2, 170.f, EPiece::Train, -1.f}, {3, 160.f, EPiece::PullOut, -1.f}, {4, 420.f, EPiece::Low, 1.f} };
			D.Goals = { { EGoal::Tricks, 1.f }, { EGoal::Drift, 4.f }, { EGoal::Clean, 1.f } };
			D.Raids = { {0.5f, 1} };
			D.Jumps = { {1, 10000.f, 60.f, 520.f}, {4, 12500.f, 0.f, 1500.f} };
			D.Front = 46.f; D.SecondWall = 48.f; D.Fragile = 0.95f; D.TruckGap = 10500.f; D.ClutterGap = 1.5f; D.Target = 99.f;
			FMood& M = D.Mood;
			M.SunPitch = -48.f; M.SunYaw = 160.f; M.Sun = 6.f; M.Sky = 2.9f; M.SunColor = FLinearColor(1.f, .90f, .78f); M.Haze = FLinearColor(.50f, .41f, .30f); M.Tint = FLinearColor(1.f, .97f, .92f); M.StormHaze = FLinearColor(.66f, .42f, .20f);
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("QUICKSILVER");
			D.Brief = TEXT("The great lens floats on a bath of mercury.|The sun is going down and the front is close behind you.");
			D.Cargo = TEXT("MERCURY"); D.Broken = TEXT("THE MERCURY IS LOST");
			D.CargoColor = FLinearColor(.45f, .47f, .52f); D.CargoMetal = 1.f;
			D.Seed = 58;
			D.Legs = {
				{ EZone::Quarry, EWeather::Dry, { {150.f,0.f,-3.f}, {110.f,60.f,-6.f}, {90.f,0.f,-3.f}, {120.f,-75.f,-5.f} } },
				{ EZone::Pipe, EWeather::Rain, { {120.f,0.f,4.f}, {150.f,50.f,7.f}, {110.f,0.f,3.f} } },
				{ EZone::Quay, EWeather::Rain, { {140.f,0.f,-6.f}, {110.f,-45.f,-4.f}, {190.f,0.f,0.f} } },
				{ EZone::Alley, EWeather::Dry, { {100.f,50.f,2.f}, {90.f,0.f,3.f}, {100.f,-40.f,2.f} } },
				{ EZone::Dam, EWeather::Snow, { {140.f,0.f,0.f}, {380.f,18.f,0.f}, {250.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 75.f, EPiece::Cross, 1.f}, {0, 210.f, EPiece::Roll, -1.f}, {1, 200.f, EPiece::Low, 1.f}, {2, 120.f, EPiece::Swing, -1.f}, {2, 320.f, EPiece::Works, -1.f}, {3, 180.f, EPiece::Pipes, 1.f}, {4, 430.f, EPiece::Roll, 1.f} };
			D.Goals = { { EGoal::Dodges, 1.f }, { EGoal::Perfect, 1.f }, { EGoal::Score, 6000.f } };
			D.Raids = { {0.35f, 1} };
			D.Jumps = { {0, 34000.f, 0.f, 560.f}, {4, 12500.f, 0.f, 1500.f} };
			D.Front = 44.f; D.SecondWall = 44.f; D.Fragile = 1.1f; D.TruckGap = 9400.f; D.ClutterGap = 1.35f; D.Target = 114.f;
			FMood& M = D.Mood;
			M.SunPitch = -7.f; M.SunYaw = 118.f; M.Sun = 8.f; M.Sky = 2.1f; M.SunColor = FLinearColor(1.f, .44f, .22f); M.Haze = FLinearColor(.50f, .18f, .09f); M.Tint = FLinearColor(1.f, .91f, .85f); M.StormHaze = FLinearColor(.55f, .15f, .05f); M.LitWindows = .28f;
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("THE GREAT LENS");
			D.Brief = TEXT("One lens, ground over eleven years. There is no second one.|Night, bad roads, and the storm is already here.");
			D.Cargo = TEXT("LENS"); D.Broken = TEXT("THE GREAT LENS IS SHATTERED");
			D.CargoColor = FLinearColor(.38f, .80f, .70f); D.CargoMetal = .1f;
			D.Seed = 89;
			D.Legs = {
				{ EZone::Pipe, EWeather::Snow, { {160.f,0.f,3.f}, {130.f,45.f,5.f}, {110.f,0.f,0.f} } },
				{ EZone::Alley, EWeather::Snow, { {100.f,0.f,-4.f}, {90.f,-60.f,-3.f}, {120.f,0.f,0.f} } },
				{ EZone::Yard, EWeather::Rain, { {220.f,0.f,0.f}, {120.f,55.f,0.f}, {130.f,0.f,0.f} } },
				{ EZone::Quarry, EWeather::Rain, { {120.f,-55.f,5.f}, {120.f,0.f,5.f}, {110.f,-45.f,3.f} } },
				{ EZone::Hall, EWeather::Dry, { {150.f,30.f,-2.f}, {140.f,-30.f,-3.f} } },
				{ EZone::Dam, EWeather::Snow, { {150.f,0.f,0.f}, {400.f,-18.f,0.f}, {280.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 260.f, EPiece::Low, 1.f}, {1, 150.f, EPiece::Pipes, -1.f}, {1, 250.f, EPiece::Pipes, 1.f}, {2, 130.f, EPiece::Train, 1.f}, {2, 340.f, EPiece::Works, 1.f}, {3, 180.f, EPiece::Cross, -1.f}, {4, 140.f, EPiece::Stacks, -1.f}, {5, 400.f, EPiece::Wreck, -1.f}, {5, 560.f, EPiece::Low, 1.f} };
			D.Goals = { { EGoal::Cargo, 90.f }, { EGoal::Ducks, 2.f }, { EGoal::Dodges, 2.f } };
			D.Raids = { {0.25f, 1}, {0.62f, 1} };
			D.Jumps = { {5, 12500.f, 0.f, 1500.f} };
			D.Front = 36.f; D.SecondWall = 40.f; D.Fragile = 1.25f; D.TruckGap = 8500.f; D.ClutterGap = 1.2f; D.Target = 126.f;
			FMood& M = D.Mood;
			M.SunPitch = -5.f; M.SunYaw = 140.f; M.Sun = 1.8f; M.Sky = 1.7f; M.StormSun = .8f; M.StormSky = .9f; M.SunColor = FLinearColor(.60f, .68f, 1.f); M.Haze = FLinearColor(.075f, .09f, .14f); M.Tint = FLinearColor(.95f, .97f, 1.f); M.StormHaze = FLinearColor(.20f, .105f, .065f); M.LitWindows = .45f;
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("THE MEDICINE ROUND");
			D.Brief = TEXT("Six sickbeds between the harbour and the dam.|Ride through each green gate to hand a parcel over.");
			D.Twist = TEXT("Hand over at least 6 of 8 parcels");
			D.Cargo = TEXT("MEDICINE"); D.Broken = TEXT("THE MEDICINE IS RUINED");
			D.CargoColor = FLinearColor(.16f, .42f, .24f); D.CargoMetal = .05f;
			D.Seed = 113;
			D.Legs = {
				{ EZone::Steps, EWeather::Rain, { {130.f,0.f,-5.f}, {110.f,-50.f,-7.f}, {150.f,0.f,-3.f}, {110.f,55.f,0.f} } },
				{ EZone::Market, EWeather::Dry, { {180.f,0.f,0.f}, {120.f,55.f,1.f}, {200.f,0.f,0.f} } },
				{ EZone::Alley, EWeather::Dry, { {90.f,-50.f,2.f}, {110.f,0.f,2.f}, {90.f,45.f,0.f} } },
				{ EZone::Quay, EWeather::Snow, { {200.f,0.f,-2.f}, {120.f,-50.f,0.f}, {160.f,0.f,0.f} } },
				{ EZone::Yard, EWeather::Rain, { {150.f,0.f,0.f}, {110.f,45.f,0.f}, {120.f,0.f,0.f} } },
				{ EZone::Dam, EWeather::Dry, { {150.f,0.f,0.f}, {420.f,22.f,0.f}, {280.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 80.f, EPiece::Wreck, -1.f}, {0, 230.f, EPiece::Topple, -1.f}, {0, 380.f, EPiece::Low, 1.f}, {1, 60.f, EPiece::Works, -1.f}, {1, 290.f, EPiece::PullOut, 1.f}, {2, 150.f, EPiece::Low, 1.f}, {3, 120.f, EPiece::Swing, 1.f}, {3, 300.f, EPiece::Stacks, 1.f}, {4, 200.f, EPiece::Train, 1.f}, {5, 440.f, EPiece::Pipes, -1.f} };
			D.Goals = { { EGoal::Tricks, 2.f }, { EGoal::Near, 12.f }, { EGoal::Clean, 1.f } };
			D.Raids = { {0.5f, 2} };
			D.Jumps = { {1, 40000.f, 0.f, 560.f}, {5, 12500.f, 0.f, 1500.f} };
			D.Front = 58.f; D.SecondWall = 44.f; D.Fragile = 1.2f; D.TruckGap = 7900.f; D.ClutterGap = 1.1f; D.Target = 150.f;
			D.Drops = 8; D.DropsSpare = 2;
			FMood& M = D.Mood;
			M.SunPitch = -38.f; M.SunYaw = 75.f; M.SunColor = FLinearColor(1.f, .88f, .72f); M.Haze = FLinearColor(.42f, .37f, .29f); M.Tint = FLinearColor(1.f, .98f, .95f); M.StormHaze = FLinearColor(.56f, .34f, .17f);
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("THE RIVAL");
			D.Brief = TEXT("Another courier wants the beacon contract.|First to the dam gets it. Second goes home.");
			D.Twist = TEXT("Reach the beacon before the rival");
			D.Cargo = TEXT("SPARES"); D.Broken = TEXT("THE SPARES ARE SCRAP");
			D.CargoColor = FLinearColor(.70f, .48f, .16f); D.CargoMetal = .9f;
			D.Seed = 131;
			D.Legs = {
				{ EZone::Yard, EWeather::Dry, { {330.f,0.f,0.f}, {130.f,55.f,0.f}, {160.f,0.f,0.f} } },
				{ EZone::Quarry, EWeather::Dry, { {130.f,-60.f,5.f}, {130.f,0.f,4.f}, {140.f,65.f,-4.f} } },
				{ EZone::Hall, EWeather::Rain, { {160.f,0.f,-3.f}, {200.f,-50.f,-2.f} } },
				{ EZone::Market, EWeather::Dry, { {180.f,0.f,0.f}, {110.f,-45.f,0.f}, {170.f,0.f,0.f} } },
				{ EZone::Steps, EWeather::Rain, { {140.f,0.f,0.f}, {110.f,50.f,-3.f}, {170.f,0.f,0.f} } },
				{ EZone::Dam, EWeather::Rain, { {150.f,0.f,0.f}, {480.f,20.f,0.f}, {300.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 95.f, EPiece::Stacks, 1.f}, {0, 260.f, EPiece::PullOut, -1.f}, {0, 390.f, EPiece::Low, 1.f}, {0, 510.f, EPiece::Works, 1.f}, {1, 170.f, EPiece::Cross, 1.f}, {1, 330.f, EPiece::Roll, 1.f}, {2, 170.f, EPiece::Chicane, 1.f}, {3, 200.f, EPiece::Wreck, 1.f}, {3, 340.f, EPiece::Low, 1.f}, {4, 190.f, EPiece::Topple, 1.f}, {5, 430.f, EPiece::Barricade, 1.f} };
			D.Goals = { { EGoal::Perfect, 1.f }, { EGoal::Combo, 5.f }, { EGoal::Tricks, 1.f } };
			D.Jumps = { {5, 12500.f, 0.f, 1500.f} };
			D.Front = 70.f; D.SecondWall = 44.f; D.Fragile = 1.2f; D.TruckGap = 7300.f; D.ClutterGap = 1.f; D.Target = 148.f;
			D.Rival = 2060.f;
			FMood& M = D.Mood;
			M.SunPitch = -11.f; M.SunYaw = 135.f; M.Sun = 8.5f; M.SunColor = FLinearColor(1.f, .58f, .32f); M.Haze = FLinearColor(.50f, .23f, .12f); M.Tint = FLinearColor(1.f, .93f, .87f); M.LitWindows = .22f;
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("AHEAD OF THE WALL");
			D.Brief = TEXT("The storm has already taken the harbour.|It is right behind you and it does not stop for traffic.");
			D.Twist = TEXT("Stay ahead of the storm wall");
			D.Cargo = TEXT("CHARTS"); D.Broken = TEXT("THE STORM TOOK THE CHARTS");
			D.CargoColor = FLinearColor(.62f, .55f, .38f); D.CargoMetal = 0.f;
			D.Seed = 149;
			D.Legs = {
				{ EZone::Steps, EWeather::Snow, { {200.f,0.f,-8.f}, {120.f,60.f,-6.f}, {110.f,0.f,-3.f} } },
				{ EZone::Alley, EWeather::Dry, { {100.f,-55.f,0.f}, {110.f,0.f,1.f}, {90.f,50.f,2.f} } },
				{ EZone::Quay, EWeather::Rain, { {230.f,0.f,0.f}, {110.f,50.f,0.f}, {120.f,0.f,0.f} } },
				{ EZone::Pipe, EWeather::Rain, { {120.f,-45.f,6.f}, {130.f,0.f,5.f}, {110.f,-30.f,0.f} } },
				{ EZone::Market, EWeather::Snow, { {150.f,0.f,-5.f}, {120.f,50.f,-4.f}, {130.f,0.f,0.f} } },
				{ EZone::Quarry, EWeather::Dry, { {140.f,0.f,2.f}, {110.f,-55.f,4.f}, {150.f,0.f,0.f} } },
				{ EZone::Yard, EWeather::Dry, { {170.f,0.f,0.f}, {110.f,50.f,0.f}, {110.f,0.f,0.f} } },
				{ EZone::Dam, EWeather::Dry, { {150.f,0.f,0.f}, {450.f,-24.f,0.f}, {300.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 90.f, EPiece::Topple, 1.f}, {0, 330.f, EPiece::Pipes, -1.f}, {1, 180.f, EPiece::Barricade, 1.f}, {2, 70.f, EPiece::Swing, 1.f}, {2, 170.f, EPiece::Roll, -1.f}, {3, 180.f, EPiece::Low, 1.f}, {4, 140.f, EPiece::PullOut, -1.f}, {4, 320.f, EPiece::Works, 1.f}, {5, 120.f, EPiece::Cross, 1.f}, {5, 300.f, EPiece::Stacks, -1.f}, {6, 170.f, EPiece::Train, -1.f}, {7, 440.f, EPiece::Pipes, 1.f}, {7, 570.f, EPiece::Low, 1.f} };
			D.Goals = { { EGoal::Clean, 1.f }, { EGoal::Score, 8000.f }, { EGoal::Ducks, 2.f } };
			D.Jumps = { {2, 34000.f, 0.f, 560.f}, {7, 12500.f, 0.f, 1500.f} };
			D.Front = 999.f; D.SecondWall = 999.f; D.Fragile = 1.3f; D.TruckGap = 6900.f; D.ClutterGap = 0.93f; D.Target = 167.f;
			D.Wall = 2085.f; D.WallBack = 10000.f;
			FMood& M = D.Mood;
			M.SunPitch = -14.f; M.SunYaw = 20.f; M.Sun = 6.5f; M.SunColor = FLinearColor(1.f, .74f, .50f); M.Haze = FLinearColor(.44f, .30f, .20f); M.Tint = FLinearColor(1.f, .95f, .90f); M.StormHaze = FLinearColor(.50f, .19f, .06f); M.LitWindows = .25f;
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("THE PRESSURE LAMP");
			D.Brief = TEXT("A burning lamp, fed by a pump on the back wheel.|Ride slowly and it dies. Ride it into a truck and it dies faster.");
			D.Twist = TEXT("Keep above 55 km/h or the lamp goes out");
			D.Cargo = TEXT("LAMP"); D.Broken = TEXT("THE LAMP IS SMASHED");
			D.CargoColor = FLinearColor(1.f, .50f, .12f); D.CargoMetal = .1f;
			D.Seed = 167;
			D.Legs = {
				{ EZone::Hall, EWeather::Dry, { {200.f,0.f,-2.f}, {150.f,50.f,-3.f}, {90.f,0.f,0.f} } },
				{ EZone::Yard, EWeather::Rain, { {180.f,0.f,0.f}, {130.f,-60.f,0.f}, {180.f,0.f,0.f} } },
				{ EZone::Steps, EWeather::Snow, { {110.f,-45.f,-4.f}, {130.f,0.f,-3.f}, {120.f,50.f,-3.f} } },
				{ EZone::Quay, EWeather::Rain, { {200.f,0.f,0.f}, {120.f,45.f,0.f}, {150.f,0.f,0.f} } },
				{ EZone::Alley, EWeather::Snow, { {100.f,-50.f,2.f}, {110.f,0.f,1.f}, {100.f,45.f,0.f} } },
				{ EZone::Quarry, EWeather::Dry, { {160.f,0.f,3.f}, {110.f,55.f,5.f}, {140.f,0.f,2.f} } },
				{ EZone::Market, EWeather::Rain, { {130.f,-40.f,-3.f}, {170.f,0.f,0.f} } },
				{ EZone::Dam, EWeather::Dry, { {150.f,0.f,0.f}, {450.f,16.f,0.f}, {300.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 75.f, EPiece::Pipes, 1.f}, {0, 190.f, EPiece::Pipes, -1.f}, {0, 300.f, EPiece::Works, 1.f}, {1, 90.f, EPiece::Swing, -1.f}, {1, 340.f, EPiece::Barricade, 1.f}, {2, 180.f, EPiece::Topple, 1.f}, {3, 110.f, EPiece::Stacks, -1.f}, {3, 260.f, EPiece::Low, 1.f}, {3, 380.f, EPiece::Roll, 1.f}, {4, 170.f, EPiece::Pipes, 1.f}, {5, 110.f, EPiece::Cross, 1.f}, {5, 300.f, EPiece::Roll, -1.f}, {6, 180.f, EPiece::Wreck, -1.f}, {7, 430.f, EPiece::Works, -1.f}, {7, 570.f, EPiece::Low, 1.f} };
			D.Goals = { { EGoal::Near, 12.f }, { EGoal::Cargo, 95.f }, { EGoal::Dodges, 2.f } };
			D.Raids = { {0.3f, 1}, {0.55f, 2} };
			D.Jumps = { {7, 12500.f, 0.f, 1500.f} };
			D.Front = 62.f; D.SecondWall = 44.f; D.Fragile = 1.4f; D.TruckGap = 6400.f; D.ClutterGap = 0.87f; D.Target = 167.f;
			D.KeepKmh = 55.f;
			FMood& M = D.Mood;
			M.SunPitch = -6.f; M.SunYaw = 105.f; M.Sun = 5.f; M.Sky = 1.9f; M.SunColor = FLinearColor(1.f, .50f, .34f); M.Haze = FLinearColor(.30f, .15f, .13f); M.Tint = FLinearColor(1.f, .93f, .90f); M.StormHaze = FLinearColor(.40f, .14f, .06f); M.LitWindows = .38f;
			D.Lay(); A.Add(D);
		}
		{
			FDelivery D;
			D.Name = TEXT("LAST LIGHT");
			D.Brief = TEXT("Every lamp in the city is out and the wall is coming.|Light the watch posts on your way, then the beacon itself.");
			D.Twist = TEXT("Light at least 6 of 8 posts, ahead of the wall");
			D.Cargo = TEXT("FLAME"); D.Broken = TEXT("THE LAST FLAME IS OUT");
			D.CargoColor = FLinearColor(1.f, .62f, .20f); D.CargoMetal = .1f;
			D.Seed = 191;
			D.Legs = {
				{ EZone::Quay, EWeather::Rain, { {200.f,0.f,0.f}, {120.f,55.f,0.f}, {150.f,0.f,0.f} } },
				{ EZone::Pipe, EWeather::Rain, { {110.f,0.f,6.f}, {150.f,-55.f,7.f}, {110.f,0.f,0.f} } },
				{ EZone::Quarry, EWeather::Snow, { {120.f,0.f,-5.f}, {110.f,-60.f,-5.f}, {170.f,0.f,0.f} } },
				{ EZone::Alley, EWeather::Snow, { {90.f,55.f,-2.f}, {120.f,0.f,-1.f}, {100.f,-45.f,0.f} } },
				{ EZone::Yard, EWeather::Dry, { {240.f,0.f,0.f}, {120.f,-50.f,0.f}, {150.f,0.f,0.f} } },
				{ EZone::Steps, EWeather::Snow, { {150.f,0.f,-3.f}, {120.f,55.f,-4.f}, {150.f,0.f,0.f} } },
				{ EZone::Hall, EWeather::Dry, { {160.f,0.f,0.f}, {190.f,45.f,0.f} } },
				{ EZone::Market, EWeather::Snow, { {190.f,0.f,0.f}, {110.f,45.f,0.f}, {130.f,0.f,0.f} } },
				{ EZone::Dam, EWeather::Rain, { {150.f,0.f,0.f}, {500.f,-22.f,0.f}, {300.f,0.f,0.f} } },
			};
			D.Pieces = { {0, 70.f, EPiece::Roll, 1.f}, {0, 260.f, EPiece::Swing, 1.f}, {1, 180.f, EPiece::Low, 1.f}, {2, 90.f, EPiece::Cross, -1.f}, {2, 245.f, EPiece::Chicane, 1.f}, {3, 190.f, EPiece::Pipes, -1.f}, {4, 150.f, EPiece::Works, -1.f}, {4, 360.f, EPiece::Train, -1.f}, {5, 110.f, EPiece::Topple, -1.f}, {5, 260.f, EPiece::Wreck, 1.f}, {6, 100.f, EPiece::Pipes, 1.f}, {6, 210.f, EPiece::Pipes, -1.f}, {7, 120.f, EPiece::PullOut, 1.f}, {7, 340.f, EPiece::Low, 1.f}, {8, 440.f, EPiece::Stacks, 1.f}, {8, 600.f, EPiece::Wreck, 1.f} };
			D.Goals = { { EGoal::Tricks, 2.f }, { EGoal::Dodges, 1.f }, { EGoal::Score, 12000.f } };
			D.Jumps = { {7, 24000.f, 0.f, 560.f}, {8, 12500.f, 0.f, 1500.f} };
			D.Front = 999.f; D.SecondWall = 999.f; D.Fragile = 1.6f; D.TruckGap = 5900.f; D.ClutterGap = 0.8f; D.Target = 215.f;
			D.Drops = 8; D.DropsSpare = 2; D.Wall = 2000.f; D.WallBack = 13000.f;
			FMood& M = D.Mood;
			M.SunPitch = -5.f; M.SunYaw = 150.f; M.Sun = 1.8f; M.Sky = 1.8f; M.StormSun = .8f; M.StormSky = .9f; M.SunColor = FLinearColor(.58f, .68f, 1.f); M.Haze = FLinearColor(.07f, .09f, .145f); M.Tint = FLinearColor(.95f, .97f, 1.f); M.StormHaze = FLinearColor(.20f, .10f, .06f); M.LitWindows = .10f;
			D.Lay(); A.Add(D);
		}
		return A;
	}();
	return Jobs;
}

FString FGoal::Say() const
{
	const int32 N = FMath::RoundToInt(Need);
	switch (Kind)
	{
	case EGoal::Perfect: return TEXT("Make a perfect start");
	case EGoal::Tricks: return N == 1 ? FString(TEXT("Land an air trick")) : FString::Printf(TEXT("Land %d air tricks"), N);
	case EGoal::Ducks: return N == 1 ? FString(TEXT("Duck a low beam")) : FString::Printf(TEXT("Duck %d low beams"), N);
	case EGoal::Dodges: return N == 1 ? FString(TEXT("Dodge a lightning strike")) : FString::Printf(TEXT("Dodge %d lightning strikes"), N);
	case EGoal::Near: return FString::Printf(TEXT("Make %d near misses"), N);
	case EGoal::Drift: return FString::Printf(TEXT("Drift for %d seconds in all"), N);
	case EGoal::Combo: return FString::Printf(TEXT("Reach a x%d combo"), N);
	case EGoal::Score: return FString::Printf(TEXT("Score %d from stunts"), N);
	case EGoal::Cargo: return FString::Printf(TEXT("Arrive with %d cargo"), N);
	default: return TEXT("Never reset or have a wreck");
	}
}

UStormSave* UStormSave::LoadFrom(const FString& Slot)
{
	UStormSave* S = Cast<UStormSave>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!S) S = Cast<UStormSave>(UGameplayStatics::CreateSaveGameObject(StaticClass()));
	S->Best.SetNum(FMath::Max(S->Best.Num(), FDelivery::All().Num()));
	S->Volume = FMath::Clamp(S->Volume, 0, 10);
	S->Taught.SetNumZeroed(16);
	S->Levels.SetNumZeroed(FGarage::Parts);
	S->Owned.SetNumZeroed(FGarage::Looks);
	for (int32& L : S->Levels) L = FMath::Clamp(L, 0, FGarage::MaxLevel);
	for (int32& O : S->Owned) O |= 1; // the first of each is free
	if (S->Version < 1)
	{
		// Progress from before there was money: pay for the stars already won, and nobody loses a bike they were riding.
		for (int32 i = 0; i < FDelivery::All().Num(); ++i) if (S->Best[i].Stars > 0) S->Coins += FPay::ForWin(i, S->Best[i].Cargo, 0, S->Best[i].Stars, 0).Total();
		if (S->Bike > 0) S->Owned[(int32)ELook::Bike] |= 1 << S->Bike;
		S->Version = 1;
	}
	if (S->Version < 2)
	{
		// Every road is new, so the old times and scores no longer mean anything. Stars and money stay.
		for (FBestRide& B : S->Best) { B.Time = 0.f; B.Score = 0; }
		S->Version = 2;
	}
	if (S->Version < 3)
	{
		// The roads were laid again, from short and easy to long and hard. Stars, bonuses and money stay.
		for (FBestRide& B : S->Best) { B.Time = 0.f; B.Score = 0; }
		S->Version = 3;
	}
	if (S->Version < 4)
	{
		// The story is a new one, so it is told again. Only the streets that woke up stay awake.
		S->Told &= 1 << 20;
		S->Version = 4;
	}
	for (int32 k = 0; k < FGarage::Looks; ++k)
	{
		int32& W = S->Worn((ELook)k);
		if (!FGarage::Items((ELook)k).IsValidIndex(W) || !S->Owns((ELook)k, W)) W = 0;
	}
	return S;
}

void UStormSave::Store(const FString& Slot)
{
	if (!UGameplayStatics::SaveGameToSlot(this, Slot, 0)) UE_LOG(LogTemp, Error, TEXT("STORM could not save progress to %s"), *Slot);
}

bool UStormSave::BuyPart(EPart Part)
{
	int32& L = Levels[(int32)Part];
	if (L >= FGarage::MaxLevel || Coins < FGarage::PartCost(L)) return false;
	Coins -= FGarage::PartCost(L++);
	return true;
}

bool UStormSave::BuyLook(ELook Look, int32 Item)
{
	const TArray<FLookItem>& Items = FGarage::Items(Look);
	if (!Items.IsValidIndex(Item) || Owns(Look, Item) || !Allowed(Items[Item]) || Coins < Items[Item].Cost) return false;
	Coins -= Items[Item].Cost;
	Owned[(int32)Look] |= 1 << Item;
	Worn(Look) = Item;
	return true;
}

bool UStormSave::Record(int32 Delivery, int32 Stars, float Time, float Cargo, int32 Score)
{
	FBestRide& B = Best[Delivery];
	const bool bFirst = B.Stars == 0;
	const bool bBeaten = bFirst || Stars > B.Stars || B.Time <= 0.f || Time < B.Time || Cargo > B.Cargo || Score > B.Score;
	B.Stars = FMath::Max(B.Stars, Stars);
	B.Time = bFirst || B.Time <= 0.f ? Time : FMath::Min(B.Time, Time);
	B.Cargo = FMath::Max(B.Cargo, Cargo);
	B.Score = FMath::Max(B.Score, Score);
	return bBeaten;
}
