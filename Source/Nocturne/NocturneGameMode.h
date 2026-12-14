#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "NocturneGameMode.generated.h"

class ANocturneCity;
class ANocturneWeather;
class ANocturneStreetLife;
class APlayerStart;

/**
 * Builds the whole night on whatever map is open: clears the template's daylight, then spawns the weather,
 * the city, the street life and the hero on a rooftop beside the clock tower.
 * Set as the global default game mode in Config/DefaultEngine.ini.
 */
UCLASS()
class NOCTURNE_API ANocturneGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANocturneGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

private:
	void EnsureWorldBuilt();
	void ClearTemplateActors();

	UPROPERTY() TObjectPtr<ANocturneCity> City;
	UPROPERTY() TObjectPtr<ANocturneWeather> Weather;
	UPROPERTY() TObjectPtr<ANocturneStreetLife> StreetLife;
	UPROPERTY() TObjectPtr<APlayerStart> HeroStart;
	bool bBuilt = false;
};
