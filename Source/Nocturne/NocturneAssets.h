#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NocturneAssets.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class USoundBase;
class USkeletalMesh;
class UAnimSequence;

/**
 * Finds the imported city kit (models, materials, sounds) by name and hands out shared dynamic materials.
 * Everything has a plain fallback, so the game still runs if the first-run import has not happened.
 */
UCLASS()
class NOCTURNE_API UNocturneAssets : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UNocturneAssets* Get(const UObject* WorldContext);

	/** Kit model from /Game/Nocturne/Meshes, or nullptr when it has not been imported. */
	UStaticMesh* Mesh(const TCHAR* Name);
	/** Engine basic shape: Cube, Sphere, Cylinder, Cone or Plane. */
	UStaticMesh* Shape(const TCHAR* Name);
	/** Shared dynamic material for a slot key such as "Facade", "Stone" or "Street". */
	UMaterialInstanceDynamic* Mat(FName Key);
	/** Private copy of a material, for parameters that differ per object. */
	UMaterialInstanceDynamic* UniqueMat(FName Key);
	/** Gives every material slot of the component the shared material that matches its slot name. */
	void Dress(UStaticMeshComponent* Comp);
	/** Sets a scalar on every material handed out so far (Wetness, RainIntensity ...). */
	void SetGlobal(FName Param, float Value);
	USoundBase* Sound(const TCHAR* Name);
	/** Rigged character from /Game/Nocturne/Characters (SK_<Name>), or nullptr. */
	USkeletalMesh* Character(const TCHAR* Name);
	/** Animation that was imported with a character (A_<Name>), or nullptr. */
	UAnimSequence* CharacterAnim(const TCHAR* Name);
	/** Position of a bone in the mesh's reference pose, in component space. */
	static bool RefBonePosition(const USkeletalMesh* Skel, FName Bone, FVector& Out);
	/** Rotation of a bone in the mesh's reference pose, in component space. */
	static bool RefBoneRotation(const USkeletalMesh* Skel, FName Bone, FQuat& Out);
	/** Uniform scale that turns an imported kit model into centimetres (measured from a 1 m reference cube). */
	float KitScale();
	bool HasKit();

private:
	UMaterialInstanceDynamic* MakeMat(FName Key);

	UPROPERTY() TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> Mats;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> AllMats;
	UPROPERTY() TMap<FName, TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY() TMap<FName, TObjectPtr<USoundBase>> Sounds;
	float CachedKitScale = -1.f;
};
