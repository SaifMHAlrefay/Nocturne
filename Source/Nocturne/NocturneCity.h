#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NocturneCity.generated.h"

class UInstancedStaticMeshComponent;
class USpotLightComponent;
class UPointLightComponent;
class UStaticMesh;
class UNocturneAssets;

/**
 * Builds Nocturne at runtime: three islands (Old Quarter, The Spires, Ironworks) joined by bridges,
 * about 5 km x 4 km. Buildings are stacked from the gothic / art-deco kit; gameplay collision is a set
 * of invisible boxes that match the building shapes, so swinging and wall running stay smooth.
 */
UCLASS()
class NOCTURNE_API ANocturneCity : public AActor
{
	GENERATED_BODY()

public:
	ANocturneCity();

	virtual void Tick(float DeltaSeconds) override;

	void Build();

	FVector GetSpawnLocation() const { return SpawnLocation; }
	FIntPoint CellAt(const FVector& P) const;
	FVector CellCenter(int32 X, int32 Y) const;
	/** 0 = water, 1 = Old Quarter, 2 = The Spires, 3 = Ironworks. */
	int32 DistrictOfCell(int32 X, int32 Y) const;
	int32 DistrictAt(const FVector& P) const { const FIntPoint C = CellAt(P); return DistrictOfCell(C.X, C.Y); }
	bool IsLandCell(int32 X, int32 Y) const { return DistrictOfCell(X, Y) != 0; }
	/** True for an ordinary city block with a sidewalk ring (not a plaza or landmark). */
	bool IsBlockCell(int32 X, int32 Y) const;
	static const TCHAR* DistrictName(int32 District);
	const TArray<FVector>& GetJazzSpots() const { return JazzSpots; }
	float GetPitch() const { return Pitch; }
	FVector2D GetOrigin() const { return Origin; }
	float GetBlockHalf() const { return BlockHalf; }

	UPROPERTY(EditAnywhere, Category = "City") int32 Seed = 1947;
	UPROPERTY(EditAnywhere, Category = "City") int32 CellsX = 64;
	UPROPERTY(EditAnywhere, Category = "City") int32 CellsY = 52;
	/** Distance between street centre lines (cm). */
	UPROPERTY(EditAnywhere, Category = "City") float Pitch = 7800.f;
	/** Half size of a block including its sidewalk (cm). The street is what is left between blocks. */
	UPROPERTY(EditAnywhere, Category = "City") float BlockHalf = 3000.f;
	UPROPERTY(EditAnywhere, Category = "City") float SidewalkWidth = 400.f;
	UPROPERTY(EditAnywhere, Category = "City") float WaterLevel = -600.f;
	UPROPERTY(EditAnywhere, Category = "City|Lights") int32 LampLightCount = 40;
	UPROPERTY(EditAnywhere, Category = "City|Lights") float LampCandela = 1500.f;
	UPROPERTY(EditAnywhere, Category = "City|Lights") float LampFogScattering = 0.7f;
	/** Each neon sign near the camera gets a real light in its own colour, so it stains the wall, the street and the mist. */
	UPROPERTY(EditAnywhere, Category = "City|Lights") float NeonCandela = 110.f;
	UPROPERTY(EditAnywhere, Category = "City|Lights") float NeonFogScattering = 3.0f;

private:
	struct FBatch
	{
		TArray<FTransform> Transforms;
		TArray<float> Data;      // 3 floats per instance when used
	};

	// --- layout
	void BuildLayout(FRandomStream& R);
	void ForceLand(int32 X, int32 Y, int32 District);
	void PlaceBridges();
	void BuildGround();
	void BuildBlocks(FRandomStream& R);
	void BuildLandmarks(FRandomStream& R);
	void Commit();

	// --- pieces
	void AddBuilding(const FVector2D& C, float BaseZ, float Hx, float Hy, float TargetH, int32 Style, FRandomStream& R, const TCHAR* ForceCrown = nullptr, FVector* OutRoof = nullptr);
	void AddDressing(const FVector2D& C, float BaseZ, float Hx, float Hy, float Height, int32 Style, const FVector2D& BlockCentre, FRandomStream& R);
	void AddModule(const TCHAR* MeshName, const FVector& Loc, float Hx, float Hy, float ZScale, const float* Data3);
	void AddProp(const TCHAR* MeshName, const FVector& Loc, float YawDeg, float Scale);
	void AddProp(const TCHAR* MeshName, const FVector& Loc, float YawDeg, const FVector& Scale);
	void AddBox(const FVector& Centre, const FVector& Half);                       // invisible gameplay collision
	void AddBoxBase(const FVector2D& C, float Z0, float Z1, float Hx, float Hy);
	void AddSlab(FBatch& Batch, const FVector& Centre, const FVector& Half);
	UInstancedStaticMeshComponent* MakeISM(const TCHAR* Label, UStaticMesh* Mesh, bool bCollide, int32 CustomFloats);

	void AddNeon(const TCHAR* MeshName, const FVector& Loc, const FVector2D& Outward, float Scale, FRandomStream& R);
	void UpdateLampLights();
	void UpdateNeonLights(const FVector& Ahead);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Components;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> LampLights;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> NeonLights;
	UPROPERTY() TObjectPtr<UNocturneAssets> Assets;

	TMap<FName, FBatch> Modules;     // kit building modules (with per-instance facade data)
	TMap<FName, FBatch> Props;       // everything else from the kit
	FBatch Boxes, Ground, Sidewalks;

	TArray<uint8> Cells;             // district per cell
	TArray<uint8> Reserved;          // 1 = plaza / landmark (no ordinary block)
	TArray<FVector> LampPoints;      // world position of every lamp lantern
	TArray<int32> CellLampFirst;
	TArray<int32> LampAssigned;     // which lamp each pooled light currently sits on     // index of the first lamp of each cell, 8 lamps per block
	TArray<FVector> JazzSpots;
	TArray<FVector> NeonPoints;      // where each sign's light sits, just off the wall
	TArray<FLinearColor> NeonTints;
	TArray<int32> NeonAssigned;
	FVector SpawnLocation = FVector(0.0, 0.0, 500.0);
	FVector2D Origin = FVector2D::ZeroVector;
	float Kit = 1.f;
	bool bHasKit = false;
	bool bBuilt = false;
	float LampTimer = 0.f;
};
