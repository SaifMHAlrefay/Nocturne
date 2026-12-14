#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NocturneWeather.generated.h"

class USkyAtmosphereComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class UExponentialHeightFogComponent;
class UVolumetricCloudComponent;
class UPostProcessComponent;
class UStaticMeshComponent;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UNocturneAssets;

UENUM()
enum class ENocturneWeather : uint8
{
	Drizzle,
	Storm,
	Fog
};

/**
 * The night: moon, sky, volumetric fog, grading, rain that follows the camera, lightning and thunder,
 * the rain / wind / jazz sound bed, and the wetness that every material reads.
 * Always night; the weather drifts between drizzle, thunderstorm and fog.
 */
UCLASS()
class NOCTURNE_API ANocturneWeather : public AActor
{
	GENERATED_BODY()

public:
	ANocturneWeather();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	float GetRain() const { return Rain; }
	float GetWetness() const { return Wetness; }
	float GetFlash() const { return FlashNow; }
	const TCHAR* GetStateName() const;
	void SetJazzSpots(const TArray<FVector>& Spots) { JazzSpots = Spots; }
	/** Jump straight to the next weather (bound to the N key by the hero). */
	void SkipWeather() { StateTimer = 0.f; }

	// ---- Look. Press F8 while playing, select NocturneWeather in the Outliner and edit these live.
	UPROPERTY(EditAnywhere, Category = "Night|Light") float MoonLux = 4.0f;
	UPROPERTY(EditAnywhere, Category = "Night|Light") FLinearColor MoonColor = FLinearColor(0.72f, 0.82f, 0.95f);
	UPROPERTY(EditAnywhere, Category = "Night|Light") float SkyLightIntensity = 8.0f;
	/** How bright the open sky and the moonlit clouds are allowed to be. Physically a moonlit cloud is as bright as
	 *  a white wall; pulled down here so that the sky stays a night sky behind the lit city. */
	UPROPERTY(EditAnywhere, Category = "Night|Light") float SkyBrightness = 0.22f;
	UPROPERTY(EditAnywhere, Category = "Night|Light") float CloudBrightness = 0.08f;
	UPROPERTY(EditAnywhere, Category = "Night|Light") float LightningLux = 45.f;
	/** The camera's exposure is held inside this band (EV100), so the night stays a night instead of brightening to grey. */
	UPROPERTY(EditAnywhere, Category = "Night|Light") float ExposureMinEV = 0.0f;
	UPROPERTY(EditAnywhere, Category = "Night|Light") float ExposureMaxEV = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Night|Light") float ExposureBias = 0.0f;
	UPROPERTY(EditAnywhere, Category = "Night|Grade") float BloomIntensity = 0.7f;
	UPROPERTY(EditAnywhere, Category = "Night|Grade") float Vignette = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Night|Grade") float FilmGrain = 0.22f;
	UPROPERTY(EditAnywhere, Category = "Night|Grade") float Saturation = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Night|Grade") float Contrast = 1.08f;
	/** Teal in the shadows, amber in the highlights. 0 = neutral. */
	UPROPERTY(EditAnywhere, Category = "Night|Grade") float SplitTone = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Night|Weather") float RainBrightness = 0.45f;
	UPROPERTY(EditAnywhere, Category = "Night|Fog") float GroundMist = 0.02f;
	UPROPERTY(EditAnywhere, Category = "Night|Light") float MoonDistance = 90000.f;
	UPROPERTY(EditAnywhere, Category = "Night|Light") float MoonSize = 45.f;
	UPROPERTY(EditAnywhere, Category = "Night|Fog") FLinearColor FogColor = FLinearColor(0.06f, 0.095f, 0.115f);
	/** Tint of the night sky, and through it of all the ambient light. Steel-teal rather than a pure blue. */
	UPROPERTY(EditAnywhere, Category = "Night|Light") FLinearColor SkyTint = FLinearColor(0.3f, 0.42f, 0.5f);
	UPROPERTY(EditAnywhere, Category = "Night|Fog") float FogScale = 1.2f;
	UPROPERTY(EditAnywhere, Category = "Night|Weather") float MinStateSeconds = 80.f;
	UPROPERTY(EditAnywhere, Category = "Night|Weather") float MaxStateSeconds = 150.f;
	UPROPERTY(EditAnywhere, Category = "Night|Weather") float BlendSpeed = 0.07f;
	UPROPERTY(EditAnywhere, Category = "Night|Sound") float RainVolume = 1.0f;
	/** The roar of a real downpour, brought in on top of the steady rain as the storm builds. */
	UPROPERTY(EditAnywhere, Category = "Night|Sound") float DownpourVolume = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Night|Sound") float WindVolume = 0.7f;
	UPROPERTY(EditAnywhere, Category = "Night|Sound") float MusicVolumeFar = 0.22f;
	UPROPERTY(EditAnywhere, Category = "Night|Sound") float MusicVolumeNear = 0.85f;
	UPROPERTY(EditAnywhere, Category = "Night|Sound") float ThunderVolume = 1.0f;

private:
	void ApplyPost();
	void ApplyLook();
	void UpdateRain(const FVector& View, float DeltaSeconds);
	void UpdateLightning(float DeltaSeconds);
	void UpdateSound(const FVector& View, float DeltaSeconds);
	void KeepLooping(UAudioComponent* Audio);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkyAtmosphereComponent> Sky;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UDirectionalLightComponent> Moon;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UDirectionalLightComponent> Flash;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UVolumetricCloudComponent> Clouds;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPostProcessComponent> Post;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> MoonDisc;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RainShells;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> RainMats;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> RainAudio;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> WindAudio;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> DownpourAudio;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> MusicAudio;
	UPROPERTY() TObjectPtr<UNocturneAssets> Assets;

	TArray<FVector> JazzSpots;
	ENocturneWeather State = ENocturneWeather::Drizzle;
	int32 StateStep = 0;
	float StateTimer = 60.f;
	float Rain = 0.4f;
	float FogDensity = 0.028f;
	float Wind = 0.3f;
	float Wetness = 1.f;
	float LightningRate = 0.f;       // strikes per minute
	float NextStrike = 8.f;
	float FlashTime = -1.f;
	float FlashNow = 0.f;
	float ThunderDelay = -1.f;
	float ThunderGain = 1.f;
	float GlobalTimer = 0.f;
	float MusicNow = 0.2f;
	FVector WindDir = FVector(0.8, 0.6, 0.0);
	FVector LastView = FVector::ZeroVector;
};
