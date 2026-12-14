#include "NocturneAssets.h"

#include "Animation/AnimSequence.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ReferenceSkeleton.h"
#include "Sound/SoundBase.h"

namespace
{
	struct FMatEntry
	{
		const TCHAR* Key;
		const TCHAR* Asset;
		FLinearColor Fallback;
	};

	// Order matters for slot-name matching: longer, more specific keys come first.
	const FMatEntry GMatTable[] =
	{
		{ TEXT("HeroSkin"), TEXT("M_HeroSkin"), FLinearColor(0.012f, 0.013f, 0.016f) },
		{ TEXT("HeroSuit"), TEXT("M_HeroSuit"), FLinearColor(0.012f, 0.013f, 0.016f) },
		{ TEXT("HeroCoat"), TEXT("M_HeroCoat"), FLinearColor(0.085f, 0.012f, 0.016f) },
		{ TEXT("HeroGlow"), TEXT("M_HeroGlow"), FLinearColor(0.1f, 1.0f, 0.85f) },
		{ TEXT("CarPaint"), TEXT("M_Car"), FLinearColor(0.02f, 0.02f, 0.03f) },
		{ TEXT("CarGlass"), TEXT("M_Glass"), FLinearColor(0.01f, 0.012f, 0.016f) },
		{ TEXT("Trousers"), TEXT("M_Matte"), FLinearColor(0.012f, 0.012f, 0.012f) },
		{ TEXT("Umbrella"), TEXT("M_Matte"), FLinearColor(0.012f, 0.012f, 0.012f) },
		{ TEXT("Sidewalk"), TEXT("M_Sidewalk"), FLinearColor(0.075f, 0.073f, 0.07f) },
		{ TEXT("Facade"), TEXT("M_Facade"), FLinearColor(0.085f, 0.09f, 0.105f) },
		{ TEXT("Beacon"), TEXT("M_Beacon"), FLinearColor(1.0f, 0.05f, 0.03f) },
		{ TEXT("Street"), TEXT("M_Street"), FLinearColor(0.03f, 0.03f, 0.033f) },
		{ TEXT("Stone"), TEXT("M_Stone"), FLinearColor(0.045f, 0.045f, 0.05f) },
		{ TEXT("Brick"), TEXT("M_Brick"), FLinearColor(0.1f, 0.045f, 0.035f) },
		{ TEXT("Metal"), TEXT("M_Metal"), FLinearColor(0.02f, 0.02f, 0.022f) },
		{ TEXT("Water"), TEXT("M_Water"), FLinearColor(0.004f, 0.01f, 0.014f) },
		{ TEXT("Glow"), TEXT("M_Glow"), FLinearColor(1.0f, 0.62f, 0.25f) },
		{ TEXT("Lamp"), TEXT("M_Lamp"), FLinearColor(1.0f, 0.7f, 0.35f) },
		{ TEXT("Neon"), TEXT("M_Neon"), FLinearColor(1.0f, 0.1f, 0.45f) },
		{ TEXT("Road"), TEXT("M_Street"), FLinearColor(0.03f, 0.03f, 0.033f) },
		{ TEXT("Roof"), TEXT("M_Roof"), FLinearColor(0.02f, 0.04f, 0.038f) },
		{ TEXT("Rain"), TEXT("M_Rain"), FLinearColor(0.6f, 0.7f, 0.85f) },
		{ TEXT("Moon"), TEXT("M_Moon"), FLinearColor(0.85f, 0.9f, 1.0f) },
		{ TEXT("Tire"), TEXT("M_Matte"), FLinearColor(0.012f, 0.012f, 0.012f) },
		{ TEXT("Head"), TEXT("M_Headlight"), FLinearColor(1.0f, 0.92f, 0.75f) },
		{ TEXT("Tail"), TEXT("M_Tail"), FLinearColor(1.0f, 0.03f, 0.02f) },
		{ TEXT("Coat"), TEXT("M_Coat"), FLinearColor(0.22f, 0.18f, 0.13f) },
		{ TEXT("Skin"), TEXT("M_Skin"), FLinearColor(0.35f, 0.25f, 0.2f) },
		{ TEXT("Shoe"), TEXT("M_Matte"), FLinearColor(0.012f, 0.012f, 0.012f) },
		{ TEXT("Hat"), TEXT("M_Hat"), FLinearColor(0.02f, 0.02f, 0.022f) },
		{ TEXT("Web"), TEXT("M_Web"), FLinearColor(0.85f, 0.9f, 0.95f) },
	};
}

UNocturneAssets* UNocturneAssets::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UNocturneAssets>() : nullptr;
}

UStaticMesh* UNocturneAssets::Mesh(const TCHAR* Name)
{
	const FName Key(Name);
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Key))
	{
		return Found->Get();
	}
	const FString Path = FString::Printf(TEXT("/Game/Nocturne/Meshes/%s.%s"), Name, Name);
	UStaticMesh* Loaded = LoadObject<UStaticMesh>(nullptr, *Path);
	Meshes.Add(Key, Loaded);
	return Loaded;
}

UStaticMesh* UNocturneAssets::Shape(const TCHAR* Name)
{
	const FName Key(*FString::Printf(TEXT("Shape_%s"), Name));
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Key))
	{
		return Found->Get();
	}
	const FString Path = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name);
	UStaticMesh* Loaded = LoadObject<UStaticMesh>(nullptr, *Path);
	Meshes.Add(Key, Loaded);
	return Loaded;
}

USoundBase* UNocturneAssets::Sound(const TCHAR* Name)
{
	const FName Key(Name);
	if (const TObjectPtr<USoundBase>* Found = Sounds.Find(Key))
	{
		return Found->Get();
	}
	const FString Path = FString::Printf(TEXT("/Game/Nocturne/Audio/%s.%s"), Name, Name);
	USoundBase* Loaded = LoadObject<USoundBase>(nullptr, *Path);
	Sounds.Add(Key, Loaded);
	return Loaded;
}

float UNocturneAssets::KitScale()
{
	if (CachedKitScale < 0.f)
	{
		CachedKitScale = 1.f;
		if (UStaticMesh* Ref = Mesh(TEXT("SM_Ref_Cube")))
		{
			const double HalfHeight = Ref->GetBounds().BoxExtent.Z;   // authored as a 1 m cube, so 50 cm expected
			if (HalfHeight > 0.0001)
			{
				CachedKitScale = static_cast<float>(50.0 / HalfHeight);
			}
		}
	}
	return CachedKitScale;
}

bool UNocturneAssets::HasKit()
{
	return Mesh(TEXT("SM_Mid_Plain")) != nullptr && Mesh(TEXT("SM_Base_Arcade")) != nullptr;
}

UMaterialInstanceDynamic* UNocturneAssets::MakeMat(FName Key)
{
	const FString KeyString = Key.ToString();
	for (const FMatEntry& Entry : GMatTable)
	{
		if (KeyString.Equals(Entry.Key))
		{
			const FString Path = FString::Printf(TEXT("/Game/Nocturne/Materials/%s.%s"), Entry.Asset, Entry.Asset);
			UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, *Path);
			UMaterialInstanceDynamic* Mid = nullptr;
			if (Parent)
			{
				Mid = UMaterialInstanceDynamic::Create(Parent, this);
			}
			else if (UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
			{
				Mid = UMaterialInstanceDynamic::Create(Basic, this);
				Mid->SetVectorParameterValue(TEXT("Color"), Entry.Fallback);
			}
			if (Mid)
			{
				AllMats.Add(Mid);
			}
			return Mid;
		}
	}
	return nullptr;
}

UMaterialInstanceDynamic* UNocturneAssets::Mat(FName Key)
{
	if (const TObjectPtr<UMaterialInstanceDynamic>* Found = Mats.Find(Key))
	{
		return Found->Get();
	}
	UMaterialInstanceDynamic* Mid = MakeMat(Key);
	Mats.Add(Key, Mid);
	return Mid;
}

UMaterialInstanceDynamic* UNocturneAssets::UniqueMat(FName Key)
{
	return MakeMat(Key);
}

void UNocturneAssets::Dress(UStaticMeshComponent* Comp)
{
	if (!Comp)
	{
		return;
	}
	const TArray<FName> SlotNames = Comp->GetMaterialSlotNames();
	for (const FName& Slot : SlotNames)
	{
		const int32 Index = Comp->GetMaterialIndex(Slot);
		if (Index == INDEX_NONE)
		{
			continue;
		}
		FString Label = Slot.ToString();
		if (const UMaterialInterface* Current = Comp->GetMaterial(Index))
		{
			Label += TEXT("|");
			Label += Current->GetName();
		}
		for (const FMatEntry& Entry : GMatTable)
		{
			if (Label.Contains(Entry.Key, ESearchCase::CaseSensitive))
			{
				if (UMaterialInstanceDynamic* Mid = Mat(FName(Entry.Key)))
				{
					Comp->SetMaterial(Index, Mid);
				}
				break;
			}
		}
	}
}

void UNocturneAssets::SetGlobal(FName Param, float Value)
{
	for (UMaterialInstanceDynamic* Mid : AllMats)
	{
		if (Mid)
		{
			Mid->SetScalarParameterValue(Param, Value);
		}
	}
}

USkeletalMesh* UNocturneAssets::Character(const TCHAR* Name)
{
	const FString Path = FString::Printf(TEXT("/Game/Nocturne/Characters/SK_%s.SK_%s"), Name, Name);
	return LoadObject<USkeletalMesh>(nullptr, *Path);
}

UAnimSequence* UNocturneAssets::CharacterAnim(const TCHAR* Name)
{
	const FString Path = FString::Printf(TEXT("/Game/Nocturne/Characters/A_%s.A_%s"), Name, Name);
	return LoadObject<UAnimSequence>(nullptr, *Path);
}

namespace
{
	bool RefBoneTransform(const USkeletalMesh* Skel, FName Bone, FTransform& Out)
	{
		if (!Skel)
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Skel->GetRefSkeleton();
		const int32 Index = Ref.FindBoneIndex(Bone);
		if (Index == INDEX_NONE)
		{
			return false;
		}
		const TArray<FTransform>& Pose = Ref.GetRefBonePose();
		FTransform Result = Pose[Index];
		for (int32 Parent = Ref.GetParentIndex(Index); Parent != INDEX_NONE; Parent = Ref.GetParentIndex(Parent))
		{
			Result = Result * Pose[Parent];
		}
		Out = Result;
		return true;
	}
}

bool UNocturneAssets::RefBonePosition(const USkeletalMesh* Skel, FName Bone, FVector& Out)
{
	FTransform T;
	if (!RefBoneTransform(Skel, Bone, T))
	{
		return false;
	}
	Out = T.GetLocation();
	return true;
}

bool UNocturneAssets::RefBoneRotation(const USkeletalMesh* Skel, FName Bone, FQuat& Out)
{
	FTransform T;
	if (!RefBoneTransform(Skel, Bone, T))
	{
		return false;
	}
	Out = T.GetRotation();
	return true;
}
