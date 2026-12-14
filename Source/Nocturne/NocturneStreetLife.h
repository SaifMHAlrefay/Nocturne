#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NocturneStreetLife.generated.h"

class ANocturneCity;
class ANocturneWeather;
class UInstancedStaticMeshComponent;
class USkeletalMeshComponent;
class USpotLightComponent;
class UNocturneAssets;

/**
 * People and traffic. A fixed pool of trench-coat pedestrians and cars is kept alive around the player:
 * pedestrians walk the sidewalk loop of their block (umbrellas up when it rains), cars follow the streets
 * with their headlights on. Anything that drifts out of range is quietly reused somewhere nearby.
 */
UCLASS()
class NOCTURNE_API ANocturneStreetLife : public AActor
{
	GENERATED_BODY()

public:
	ANocturneStreetLife();

	void Init(ANocturneCity* InCity, ANocturneWeather* InWeather);
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Street Life") int32 PedestrianCount = 140;
	UPROPERTY(EditAnywhere, Category = "Street Life") int32 CarCount = 34;
	/** How many blocks out from the player people and cars are kept. */
	UPROPERTY(EditAnywhere, Category = "Street Life") int32 RangeInBlocks = 2;
	/** Extra turn (degrees) for the rigged pedestrian model if it walks sideways. */
	UPROPERTY(EditAnywhere, Category = "Street Life") float PedestrianYawFix = 0.f;
	UPROPERTY(EditAnywhere, Category = "Street Life") float HeadlightCandela = 2200.f;

private:
	struct FPed
	{
		FIntPoint Cell = FIntPoint(-1, -1);
		float S = 0.f;
		float Dir = 1.f;
		float Speed = 130.f;
		float Phase = 0.f;
		bool bUmbrella = false;
		bool bActive = false;
	};
	struct FCar
	{
		bool bAlongX = true;
		int32 Line = 0;
		float Pos = 0.f;
		float Dir = 1.f;
		float Speed = 900.f;
		bool bActive = false;
		FVector Location = FVector::ZeroVector;
		float Yaw = 0.f;
	};

	UInstancedStaticMeshComponent* MakePool(const TCHAR* Label, const TCHAR* MeshName, int32 Count, int32 CustomFloats);
	bool RespawnPed(FPed& Ped, const FIntPoint& Around);
	bool RespawnCar(FCar& Car, const FVector& PlayerLocation, const FIntPoint& Around);
	bool CarOnRoad(const FCar& Car) const;
	void TickPeds(float DeltaSeconds, const FIntPoint& Around);
	void CalibrateRig();
	void TickCars(float DeltaSeconds, const FVector& PlayerLocation, const FIntPoint& Around);

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<ANocturneCity> City;
	UPROPERTY() TObjectPtr<ANocturneWeather> Weather;
	UPROPERTY() TObjectPtr<UNocturneAssets> Assets;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BodyPool;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> LegPool;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ArmPool;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> UmbrellaPool;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CarPool;
	UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> RiggedPeds;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Headlights;

	TArray<FPed> Peds;
	TArray<FCar> Cars;
	float Kit = 1.f;
	bool bRigged = false;
	float RigScale = 1.f;
	float RigYaw = -90.f;
	float RigLift = 0.f;
	FQuat RigFix = FQuat::Identity;     // stands the imported figure upright, facing +X
	bool bRigCalibrated = false;
	int32 CalibrationFrames = 0;
	FVector RigToeSum = FVector::ZeroVector;
	bool bReady = false;
};
