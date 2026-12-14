#include "NocturneStreetLife.h"

#include "Animation/AnimSequence.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NocturneAssets.h"
#include "NocturneCity.h"
#include "NocturneWeather.h"

namespace
{
	constexpr int32 MaxHeadlights = 6;
	constexpr float SidewalkTop = 20.f;
	const FTransform GHidden(FRotator::ZeroRotator, FVector(0.0, 0.0, -100000.0), FVector(0.001));
}

ANocturneStreetLife::ANocturneStreetLife()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	for (int32 Index = 0; Index < MaxHeadlights; ++Index)
	{
		USpotLightComponent* Light = CreateDefaultSubobject<USpotLightComponent>(*FString::Printf(TEXT("Headlight%d"), Index));
		Light->SetupAttachment(Root);
		Light->SetUsingAbsoluteLocation(true);
		Light->SetUsingAbsoluteRotation(true);
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->Intensity = HeadlightCandela;
		Light->LightColor = FColor(255, 236, 200);
		Light->AttenuationRadius = 3800.f;
		Light->OuterConeAngle = 30.f;
		Light->InnerConeAngle = 14.f;
		Light->CastShadows = false;
		Light->VolumetricScatteringIntensity = 0.6f;
		Light->SetVisibility(false);
		Headlights.Add(Light);
	}
}

UInstancedStaticMeshComponent* ANocturneStreetLife::MakePool(const TCHAR* Label, const TCHAR* MeshName, int32 Count, int32 CustomFloats)
{
	UStaticMesh* Mesh = Assets->Mesh(MeshName);
	if (!Mesh || Count <= 0)
	{
		return nullptr;
	}
	UInstancedStaticMeshComponent* Pool = NewObject<UInstancedStaticMeshComponent>(this, FName(Label));
	Pool->SetStaticMesh(Mesh);
	Pool->SetMobility(EComponentMobility::Movable);
	Pool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (CustomFloats > 0)
	{
		Pool->SetNumCustomDataFloats(CustomFloats);
	}
	Pool->SetupAttachment(Root);
	Pool->RegisterComponent();
	Assets->Dress(Pool);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Pool->AddInstance(GHidden, true);
	}
	return Pool;
}

void ANocturneStreetLife::Init(ANocturneCity* InCity, ANocturneWeather* InWeather)
{
	City = InCity;
	Weather = InWeather;
	Assets = UNocturneAssets::Get(this);
	if (!City || !Assets)
	{
		return;
	}
	Kit = Assets->KitScale();
	PedestrianCount = FMath::Clamp(PedestrianCount, 0, 200);
	CarCount = FMath::Clamp(CarCount, 0, 200);
	Peds.SetNum(PedestrianCount);
	Cars.SetNum(CarCount);

	// Prefer the rigged, animated pedestrian; fall back to the jointed kit figure.
	USkeletalMesh* Rig = Assets->Character(TEXT("Ped"));
	UAnimSequence* Walk = Assets->CharacterAnim(TEXT("Ped"));
	FVector Head, Foot, Toe;
	if (Rig && Walk && UNocturneAssets::RefBonePosition(Rig, TEXT("Head"), Head) && UNocturneAssets::RefBonePosition(Rig, TEXT("LeftFoot"), Foot)
		&& UNocturneAssets::RefBonePosition(Rig, TEXT("LeftToeBase"), Toe) && FMath::Abs(Head.Z - Foot.Z) > KINDA_SMALL_NUMBER)
	{
		bRigged = true;
		RigScale = static_cast<float>(142.0 / FMath::Abs(Head.Z - Foot.Z));   // ankle to base of the head is about 1.42 m
		RigLift = static_cast<float>(12.0 - Foot.Z * RigScale);
		const FVector Forward = (Toe - Foot).GetSafeNormal2D();
		RigYaw = Forward.IsNearlyZero() ? -90.f : -FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X));
		RigFix = FQuat(FRotator(0.f, RigYaw, 0.f));
		for (int32 Index = 0; Index < PedestrianCount; ++Index)
		{
			USkeletalMeshComponent* Comp = NewObject<USkeletalMeshComponent>(this, *FString::Printf(TEXT("Pedestrian%d"), Index));
			Comp->SetSkeletalMeshAsset(Rig);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetCastShadow(false);
			Comp->SetUsingAbsoluteLocation(true);
			Comp->SetUsingAbsoluteRotation(true);
			Comp->SetUsingAbsoluteScale(true);
			// The first figure keeps animating while hidden so its real, animated size can be measured (see CalibrateRig).
			Comp->VisibilityBasedAnimTickOption = Index == 0 ? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
				: EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
			Comp->SetupAttachment(Root);
			Comp->RegisterComponent();
			Comp->SetWorldScale3D(FVector(RigScale));
			Comp->PlayAnimation(Walk, true);
			Comp->SetPosition(FMath::FRandRange(0.f, 0.8f), false);
			Comp->SetVisibility(false);
			RiggedPeds.Add(Comp);
		}
	}
	else
	{
		BodyPool = MakePool(TEXT("PedBodies"), TEXT("SM_Ped_Body"), PedestrianCount, 1);
		LegPool = MakePool(TEXT("PedLegs"), TEXT("SM_Ped_Leg"), PedestrianCount * 2, 0);
		ArmPool = MakePool(TEXT("PedArms"), TEXT("SM_Ped_Arm"), PedestrianCount * 2, 1);
		for (int32 Index = 0; Index < PedestrianCount; ++Index)
		{
			const float CoatSeed = FMath::FRand();
			if (BodyPool) { BodyPool->SetCustomDataValue(Index, 0, CoatSeed, false); }
			if (ArmPool) { ArmPool->SetCustomDataValue(Index * 2, 0, CoatSeed, false); ArmPool->SetCustomDataValue(Index * 2 + 1, 0, CoatSeed, false); }
		}
	}
	UmbrellaPool = MakePool(TEXT("Umbrellas"), TEXT("SM_Ped_Umbrella"), PedestrianCount, 0);
	CarPool = MakePool(TEXT("Cars"), TEXT("SM_Car"), CarCount, 0);
	for (USpotLightComponent* Light : Headlights)
	{
		Light->SetIntensity(HeadlightCandela);
	}
	bReady = true;
}

// ============================================================================ pedestrians

bool ANocturneStreetLife::RespawnPed(FPed& Ped, const FIntPoint& Around)
{
	for (int32 Try = 0; Try < 8; ++Try)
	{
		const FIntPoint Cell(Around.X + FMath::RandRange(-RangeInBlocks, RangeInBlocks), Around.Y + FMath::RandRange(-RangeInBlocks, RangeInBlocks));
		if (City->IsLandCell(Cell.X, Cell.Y) && City->IsBlockCell(Cell.X, Cell.Y))
		{
			Ped.Cell = Cell;
			Ped.S = FMath::FRandRange(0.f, 8.f * (City->GetBlockHalf() - 200.f));
			Ped.Dir = FMath::RandBool() ? 1.f : -1.f;
			Ped.Speed = FMath::FRandRange(105.f, 165.f);
			Ped.Phase = FMath::FRandRange(0.f, 6.28f);
			Ped.bUmbrella = FMath::FRand() < 0.6f;
			Ped.bActive = true;
			return true;
		}
	}
	Ped.bActive = false;
	return false;
}

void ANocturneStreetLife::CalibrateRig()
{
	// An imported walk clip can carry its own root scale and rotation, so the figure is measured while the clip plays:
	// whatever size and orientation it arrives in, it ends up upright, 1.8 m tall and facing the way it walks.
	USkeletalMeshComponent* Probe = RiggedPeds.Num() > 0 ? RiggedPeds[0].Get() : nullptr;
	if (!Probe)
	{
		bRigCalibrated = true;
		return;
	}
	if (++CalibrationFrames < 30)
	{
		return;     // give the walk clip a moment to take over from the rest pose before measuring
	}
	const FVector Head = Probe->GetBoneLocation(TEXT("Head"), EBoneSpaces::ComponentSpace);
	const FVector FootL = Probe->GetBoneLocation(TEXT("LeftFoot"), EBoneSpaces::ComponentSpace);
	const FVector FootR = Probe->GetBoneLocation(TEXT("RightFoot"), EBoneSpaces::ComponentSpace);
	const FVector ToeL = Probe->GetBoneLocation(TEXT("LeftToeBase"), EBoneSpaces::ComponentSpace);
	const FVector ToeR = Probe->GetBoneLocation(TEXT("RightToeBase"), EBoneSpaces::ComponentSpace);
	const FVector Spine = Head - (FootL + FootR) * 0.5;
	const double Span = Spine.Size();
	// Which way the toes point is averaged over most of a stride, so one odd frame cannot turn the whole crowd.
	RigToeSum += (ToeL - FootL).GetSafeNormal() + (ToeR - FootR).GetSafeNormal();
	if (CalibrationFrames < 75 && Span >= 1.0e-4)
	{
		return;
	}
	if (Span < 1.0e-4)
	{
		if (CalibrationFrames < 180)
		{
			return;     // the clip has not posed the skeleton yet
		}
	}
	else
	{
		const FQuat Upright = FQuat::FindBetweenNormals(Spine / Span, FVector::UpVector);
		const FVector Forward = Upright.RotateVector(RigToeSum).GetSafeNormal2D();
		// Imported rigs face along an axis, so the measured heading (toes splay a little) is squared up to a quarter turn.
		const float RawTurn = Forward.IsNearlyZero() ? 0.f : -FMath::RadiansToDegrees(static_cast<float>(FMath::Atan2(Forward.Y, Forward.X)));
		const float Turn = FMath::RoundToFloat(RawTurn / 90.f) * 90.f;
		RigFix = FQuat(FRotator(0.f, Turn, 0.f)) * Upright;
		RigScale = static_cast<float>(142.0 / Span);     // ankles to the base of the head
		const double LowFoot = FMath::Min(RigFix.RotateVector(FootL).Z, RigFix.RotateVector(FootR).Z);
		RigLift = static_cast<float>(18.0 - LowFoot * RigScale);
		UE_LOG(LogTemp, Display, TEXT("Nocturne: pedestrian rig measured, span %.3f, scale %.3f, lift %.1f, turn %.0f (raw %.0f)"), Span, RigScale, RigLift, Turn, RawTurn);
	}
	for (USkeletalMeshComponent* Comp : RiggedPeds)
	{
		Comp->SetWorldScale3D(FVector(RigScale));
	}
	Probe->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	bRigCalibrated = true;
}

void ANocturneStreetLife::TickPeds(float DeltaSeconds, const FIntPoint& Around)
{
	if (bRigged && !bRigCalibrated)
	{
		CalibrateRig();
	}
	const float Half = City->GetBlockHalf() - 200.f;       // middle of the sidewalk
	const float Loop = 8.f * Half;
	const bool bRaining = Weather && Weather->GetRain() > 0.25f;
	const FVector PartScale(Kit);
	const int32 Last = Peds.Num() - 1;

	for (int32 Index = 0; Index < Peds.Num(); ++Index)
	{
		FPed& Ped = Peds[Index];
		const bool bFar = FMath::Abs(Ped.Cell.X - Around.X) > RangeInBlocks || FMath::Abs(Ped.Cell.Y - Around.Y) > RangeInBlocks;
		if (!Ped.bActive || bFar)
		{
			RespawnPed(Ped, Around);
		}
		const bool bDirty = Index == Last;

		if (!Ped.bActive)
		{
			if (bRigged) { RiggedPeds[Index]->SetVisibility(false); }
			if (BodyPool) { BodyPool->UpdateInstanceTransform(Index, GHidden, true, bDirty, true); }
			if (LegPool) { LegPool->UpdateInstanceTransform(Index * 2, GHidden, true, false, true); LegPool->UpdateInstanceTransform(Index * 2 + 1, GHidden, true, bDirty, true); }
			if (ArmPool) { ArmPool->UpdateInstanceTransform(Index * 2, GHidden, true, false, true); ArmPool->UpdateInstanceTransform(Index * 2 + 1, GHidden, true, bDirty, true); }
			if (UmbrellaPool) { UmbrellaPool->UpdateInstanceTransform(Index, GHidden, true, bDirty, true); }
			continue;
		}

		Ped.S = FMath::Fmod(Ped.S + Ped.Dir * Ped.Speed * DeltaSeconds + Loop, Loop);
		Ped.Phase += DeltaSeconds * Ped.Speed / 34.f;

		// Walk the rectangle around the block.
		const int32 Side = FMath::Clamp(FMath::FloorToInt32(Ped.S / (2.f * Half)), 0, 3);
		const float T = Ped.S - Side * 2.f * Half - Half;
		FVector2D Local, Heading;
		switch (Side)
		{
		case 0: Local = FVector2D(T, -Half); Heading = FVector2D(1, 0); break;
		case 1: Local = FVector2D(Half, T); Heading = FVector2D(0, 1); break;
		case 2: Local = FVector2D(-T, Half); Heading = FVector2D(-1, 0); break;
		default: Local = FVector2D(-Half, -T); Heading = FVector2D(0, -1); break;
		}
		Heading *= Ped.Dir;
		const FVector Centre = City->CellCenter(Ped.Cell.X, Ped.Cell.Y);
		const FVector Feet(Centre.X + Local.X, Centre.Y + Local.Y, SidewalkTop);
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Heading.Y, Heading.X));
		const FTransform Base(FRotator(0.f, Yaw, 0.f), Feet);
		const bool bHoldUmbrella = Ped.bUmbrella && bRaining;

		if (bRigged)
		{
			USkeletalMeshComponent* Comp = RiggedPeds[Index];
			Comp->SetWorldLocationAndRotation(Feet + FVector(0.0, 0.0, RigLift), FQuat(FRotator(0.f, Yaw + PedestrianYawFix, 0.f)) * RigFix);
			Comp->SetPlayRate(Ped.Speed / 135.f);
			if (bRigCalibrated && !Comp->IsVisible()) { Comp->SetVisibility(true); }
		}
		else
		{
			const float Swing = FMath::Sin(Ped.Phase);
			const float Bob = FMath::Abs(FMath::Cos(Ped.Phase)) * 2.5f;
			const FTransform Hips = FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, 92.0 + Bob)) * Base;
			if (BodyPool)
			{
				BodyPool->UpdateInstanceTransform(Index, FTransform(FRotator(-3.f, 0.f, 0.f), FVector::ZeroVector, PartScale) * Hips, true, bDirty, true);
			}
			if (LegPool)
			{
				LegPool->UpdateInstanceTransform(Index * 2, FTransform(FRotator(Swing * 30.f, 0.f, 0.f), FVector(0.0, -9.0, 0.0), PartScale) * Hips, true, false, true);
				LegPool->UpdateInstanceTransform(Index * 2 + 1, FTransform(FRotator(-Swing * 30.f, 0.f, 0.f), FVector(0.0, 9.0, 0.0), PartScale) * Hips, true, bDirty, true);
			}
			if (ArmPool)
			{
				ArmPool->UpdateInstanceTransform(Index * 2, FTransform(FRotator(-Swing * 22.f, 0.f, 0.f), FVector(0.0, -25.0, 50.0), PartScale) * Hips, true, false, true);
				ArmPool->UpdateInstanceTransform(Index * 2 + 1, FTransform(FRotator(bHoldUmbrella ? 78.f : Swing * 22.f, 0.f, 0.f), FVector(0.0, 25.0, 50.0), PartScale) * Hips, true, bDirty, true);
			}
		}
		if (UmbrellaPool)
		{
			const FTransform Grip = bHoldUmbrella ? FTransform(FRotator(0.f, 0.f, 4.f), FVector(22.0, 27.0, 128.0), PartScale) * Base : GHidden;
			UmbrellaPool->UpdateInstanceTransform(Index, Grip, true, bDirty, true);
		}
	}
}

// ============================================================================ traffic

bool ANocturneStreetLife::CarOnRoad(const FCar& Car) const
{
	const FVector2D Origin = City->GetOrigin();
	const float Pitch = City->GetPitch();
	if (Car.bAlongX)
	{
		const int32 Cx = FMath::FloorToInt32((Car.Pos - Origin.X) / Pitch);
		return City->IsLandCell(Cx, Car.Line - 1) && City->IsLandCell(Cx, Car.Line);
	}
	const int32 Cy = FMath::FloorToInt32((Car.Pos - Origin.Y) / Pitch);
	return City->IsLandCell(Car.Line - 1, Cy) && City->IsLandCell(Car.Line, Cy);
}

bool ANocturneStreetLife::RespawnCar(FCar& Car, const FVector& PlayerLocation, const FIntPoint& Around)
{
	const float Pitch = City->GetPitch();
	for (int32 Try = 0; Try < 6; ++Try)
	{
		Car.bAlongX = FMath::RandBool();
		Car.Line = (Car.bAlongX ? Around.Y : Around.X) + FMath::RandRange(-RangeInBlocks, RangeInBlocks + 1);
		Car.Pos = static_cast<float>(Car.bAlongX ? PlayerLocation.X : PlayerLocation.Y) + FMath::FRandRange(-1.f, 1.f) * (RangeInBlocks + 0.8f) * Pitch;
		Car.Dir = FMath::RandBool() ? 1.f : -1.f;
		Car.Speed = FMath::FRandRange(650.f, 1250.f);
		if (CarOnRoad(Car))
		{
			Car.bActive = true;
			return true;
		}
	}
	Car.bActive = false;
	return false;
}

void ANocturneStreetLife::TickCars(float DeltaSeconds, const FVector& PlayerLocation, const FIntPoint& Around)
{
	if (!CarPool)
	{
		return;
	}
	const FVector2D Origin = City->GetOrigin();
	const float Pitch = City->GetPitch();
	const float MaxDistance = (RangeInBlocks + 1.5f) * Pitch;
	const int32 Last = Cars.Num() - 1;
	TArray<TPair<float, int32>> Nearest;

	for (int32 Index = 0; Index < Cars.Num(); ++Index)
	{
		FCar& Car = Cars[Index];
		if (Car.bActive)
		{
			Car.Pos += Car.Dir * Car.Speed * DeltaSeconds;
			const float Along = static_cast<float>(Car.bAlongX ? PlayerLocation.X : PlayerLocation.Y);
			const float Across = static_cast<float>(Car.bAlongX ? PlayerLocation.Y : PlayerLocation.X);
			const float LineCoord = static_cast<float>(Car.bAlongX ? Origin.Y : Origin.X) + Car.Line * Pitch;
			if (FMath::Abs(Car.Pos - Along) > MaxDistance || FMath::Abs(LineCoord - Across) > MaxDistance || !CarOnRoad(Car))
			{
				Car.bActive = false;
			}
		}
		if (!Car.bActive)
		{
			RespawnCar(Car, PlayerLocation, Around);
		}
		if (!Car.bActive)
		{
			CarPool->UpdateInstanceTransform(Index, GHidden, true, Index == Last, true);
			continue;
		}

		// Right-hand traffic: keep to the right of the centre line.
		const float Lane = 320.f;
		if (Car.bAlongX)
		{
			Car.Location = FVector(Car.Pos, Origin.Y + Car.Line * Pitch + Car.Dir * Lane, 0.0);
			Car.Yaw = Car.Dir > 0.f ? 0.f : 180.f;
		}
		else
		{
			Car.Location = FVector(Origin.X + Car.Line * Pitch - Car.Dir * Lane, Car.Pos, 0.0);
			Car.Yaw = Car.Dir > 0.f ? 90.f : -90.f;
		}
		CarPool->UpdateInstanceTransform(Index, FTransform(FRotator(0.f, Car.Yaw, 0.f), Car.Location, FVector(Kit)), true, Index == Last, true);
		Nearest.Emplace(static_cast<float>(FVector::DistSquared(Car.Location, PlayerLocation)), Index);
	}

	// Real headlight beams for the closest few cars.
	Nearest.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
	for (int32 Index = 0; Index < Headlights.Num(); ++Index)
	{
		USpotLightComponent* Light = Headlights[Index];
		if (Index < Nearest.Num())
		{
			const FCar& Car = Cars[Nearest[Index].Value];
			const FRotator Facing(-5.f, Car.Yaw, 0.f);
			Light->SetWorldLocationAndRotation(Car.Location + FRotator(0.f, Car.Yaw, 0.f).Vector() * 235.0 + FVector(0.0, 0.0, 72.0), Facing);
			if (!Light->IsVisible()) { Light->SetVisibility(true); }
		}
		else if (Light->IsVisible())
		{
			Light->SetVisibility(false);
		}
	}
}

void ANocturneStreetLife::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bReady || !City)
	{
		return;
	}
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn)
	{
		return;
	}
	const FVector PlayerLocation = Pawn->GetActorLocation();
	const FIntPoint Around = City->CellAt(PlayerLocation);
	TickPeds(DeltaSeconds, Around);
	TickCars(DeltaSeconds, PlayerLocation, Around);
}
