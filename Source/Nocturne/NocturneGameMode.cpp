#include "NocturneGameMode.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "NocturneCity.h"
#include "NocturneHUD.h"
#include "NocturneHero.h"
#include "NocturneStreetLife.h"
#include "NocturneWeather.h"

ANocturneGameMode::ANocturneGameMode()
{
	DefaultPawnClass = ANocturneHero::StaticClass();
	HUDClass = ANocturneHUD::StaticClass();
}

void ANocturneGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	EnsureWorldBuilt();
}

AActor* ANocturneGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	EnsureWorldBuilt();
	if (HeroStart)
	{
		return HeroStart.Get();
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ANocturneGameMode::ClearTemplateActors()
{
	// The starter map comes with a sun, sky, fog and a floor. Nocturne brings its own night.
	static const TCHAR* Unwanted[] =
	{
		TEXT("DirectionalLight"), TEXT("SkyLight"), TEXT("ExponentialHeightFog"), TEXT("SkyAtmosphere"),
		TEXT("VolumetricCloud"), TEXT("StaticMeshActor"), TEXT("SkySphere"), TEXT("Sky_Sphere"), TEXT("PostProcessVolume"),
	};
	TArray<AActor*> Doomed;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const FString ClassName = It->GetClass()->GetName();
		for (const TCHAR* Word : Unwanted)
		{
			if (ClassName.Contains(Word))
			{
				Doomed.Add(*It);
				break;
			}
		}
	}
	for (AActor* Actor : Doomed)
	{
		Actor->Destroy();
	}
}

void ANocturneGameMode::EnsureWorldBuilt()
{
	if (bBuilt)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	bBuilt = true;

	ClearTemplateActors();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	Weather = World->SpawnActor<ANocturneWeather>(ANocturneWeather::StaticClass(), FTransform::Identity, Params);
	City = World->SpawnActor<ANocturneCity>(ANocturneCity::StaticClass(), FTransform::Identity, Params);
	if (City)
	{
		City->Build();
		if (Weather)
		{
			Weather->SetJazzSpots(City->GetJazzSpots());
		}
		StreetLife = World->SpawnActor<ANocturneStreetLife>(ANocturneStreetLife::StaticClass(), FTransform::Identity, Params);
		if (StreetLife)
		{
			StreetLife->Init(City, Weather);
		}
		// Face the clock tower from the starting rooftop.
		const FTransform Start(FRotator(0.0, 0.0, 0.0), City->GetSpawnLocation());
		HeroStart = World->SpawnActor<APlayerStart>(APlayerStart::StaticClass(), Start, Params);
	}
}
