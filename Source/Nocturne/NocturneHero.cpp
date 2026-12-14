#include "NocturneHero.h"

#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PhysicsVolume.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ConfigCacheIni.h"
#include "NocturneAssets.h"
#include "NocturneCity.h"
#include "NocturneWeather.h"
#include "Sound/SoundBase.h"

namespace
{
	struct FJointDef
	{
		const TCHAR* Name;
		int32 Parent;              // index of the parent joint, or -1 for the body root
		FVector Offset;            // cm, relative to the parent
		const TCHAR* Mesh;         // kit model
		const TCHAR* Shape;        // engine stand-in when the kit is missing
		FVector ShapeScale;
		FVector ShapeOffset;
	};

	// Front is +X, right is +Y, up is +Z. Limbs hang down -Z from their joint.
	const FJointDef GJoints[] =
	{
		{ TEXT("Head"),      -1, FVector(0, 0, 56),   TEXT("SM_Hero_Head"),     TEXT("Sphere"),   FVector(0.22, 0.22, 0.26), FVector(0, 0, 15) },
		{ TEXT("ShoulderL"), -1, FVector(0, -21, 47), TEXT("SM_Hero_UpperArm"), TEXT("Cylinder"), FVector(0.11, 0.11, 0.30), FVector(0, 0, -15) },
		{ TEXT("ElbowL"),     1, FVector(0, 0, -30),  TEXT("SM_Hero_Forearm"),  TEXT("Cylinder"), FVector(0.09, 0.09, 0.32), FVector(0, 0, -16) },
		{ TEXT("ShoulderR"), -1, FVector(0, 21, 47),  TEXT("SM_Hero_UpperArm"), TEXT("Cylinder"), FVector(0.11, 0.11, 0.30), FVector(0, 0, -15) },
		{ TEXT("ElbowR"),     3, FVector(0, 0, -30),  TEXT("SM_Hero_Forearm"),  TEXT("Cylinder"), FVector(0.09, 0.09, 0.32), FVector(0, 0, -16) },
		{ TEXT("HipL"),      -1, FVector(0, -9, 0),   TEXT("SM_Hero_Thigh"),    TEXT("Cylinder"), FVector(0.16, 0.16, 0.45), FVector(0, 0, -22) },
		{ TEXT("KneeL"),      5, FVector(0, 0, -45),  TEXT("SM_Hero_Shin"),     TEXT("Cylinder"), FVector(0.12, 0.12, 0.48), FVector(0, 0, -24) },
		{ TEXT("HipR"),      -1, FVector(0, 9, 0),    TEXT("SM_Hero_Thigh"),    TEXT("Cylinder"), FVector(0.16, 0.16, 0.45), FVector(0, 0, -22) },
		{ TEXT("KneeR"),      7, FVector(0, 0, -45),  TEXT("SM_Hero_Shin"),     TEXT("Cylinder"), FVector(0.12, 0.12, 0.48), FVector(0, 0, -24) },
		{ TEXT("Tail"),      -1, FVector(0, 0, 15),   TEXT("SM_Hero_CoatTail"), TEXT("Cube"),     FVector(0.03, 0.30, 0.45), FVector(-13, 0, -22) },
	};

	struct FTrickDef { const TCHAR* Name; int32 Points; };     // points for each full turn
	const FTrickDef GTricks[] =
	{
		{ TEXT(""), 0 },
		{ TEXT("FRONT FLIP"), 150 },
		{ TEXT("BACK FLIP"), 200 },
		{ TEXT("LEFT TWIST"), 90 },
		{ TEXT("RIGHT TWIST"), 90 },
		{ TEXT("STARFALL"), 125 },
	};

	FRotator Rot(float Pitch, float Roll = 0.f)
	{
		return FRotator(Pitch, 0.f, Roll);
	}

	// The wardrobe. Every skin is three colours (suit, jacket, lights) worn in one of six finishes; the hero material
	// reads which parts of the model are suit, jacket and light from the model's own painted texture.
	enum ESkinStyle { Style_Cloth, Style_Metal, Style_Stone, Style_Wire, Style_Ink, Style_Ember };
	struct FSkinDef
	{
		const TCHAR* Name;
		const TCHAR* Note;
		ESkinStyle Style;
		FLinearColor Suit;
		FLinearColor Coat;
		FLinearColor Glow;
		float GlowPower;
	};
	const TCHAR* GStyleNames[] = { TEXT("CLOTH"), TEXT("POLISHED METAL"), TEXT("CARVED STONE"), TEXT("LIGHT"), TEXT("INK"), TEXT("EMBER") };
	const FSkinDef GSkins[] =
	{
		{ TEXT("Nocturne"),      TEXT("The original. Black suit, oxblood jacket, teal lamps"),  Style_Cloth, FLinearColor(0.014f, 0.015f, 0.016f), FLinearColor(0.098f, 0.009f, 0.012f), FLinearColor(0.08f, 0.90f, 0.85f), 2.0f },
		{ TEXT("Ivory Hour"),    TEXT("Ivory suit under a charcoal jacket, amber lamps"),       Style_Cloth, FLinearColor(0.60f, 0.56f, 0.46f),    FLinearColor(0.020f, 0.021f, 0.024f), FLinearColor(1.0f, 0.55f, 0.12f),  2.2f },
		{ TEXT("Blue Note"),     TEXT("Midnight indigo with a powder-blue jacket"),             Style_Cloth, FLinearColor(0.012f, 0.018f, 0.075f), FLinearColor(0.25f, 0.42f, 0.62f),    FLinearColor(0.85f, 0.92f, 1.0f),  2.0f },
		{ TEXT("Absinthe"),      TEXT("Bottle green, mustard jacket, a sour green glow"),       Style_Cloth, FLinearColor(0.006f, 0.035f, 0.022f), FLinearColor(0.42f, 0.27f, 0.03f),    FLinearColor(0.55f, 1.0f, 0.2f),   2.0f },
		{ TEXT("Brass Section"), TEXT("Polished brass with a verdigris jacket"),                Style_Metal, FLinearColor(0.78f, 0.55f, 0.20f),    FLinearColor(0.08f, 0.30f, 0.25f),    FLinearColor(1.0f, 0.85f, 0.6f),   1.8f },
		{ TEXT("Quicksilver"),   TEXT("Liquid chrome from head to foot"),                       Style_Metal, FLinearColor(0.93f, 0.94f, 0.96f),    FLinearColor(0.42f, 0.44f, 0.48f),    FLinearColor(0.4f, 0.75f, 1.0f),   2.4f },
		{ TEXT("Gargoyle"),      TEXT("Cut from the cathedral's own stone, moss and all"),      Style_Stone, FLinearColor(0.17f, 0.17f, 0.175f),   FLinearColor(0.085f, 0.088f, 0.095f), FLinearColor(0.75f, 0.95f, 0.3f),  1.2f },
		{ TEXT("Live Wire"),     TEXT("A figure drawn in the air in magenta and cyan light"),   Style_Wire,  FLinearColor(1.0f, 0.08f, 0.55f),     FLinearColor(0.10f, 0.90f, 1.0f),     FLinearColor(1.0f, 1.0f, 1.0f),    1.5f },
		{ TEXT("Pulp"),          TEXT("Flat colour and black ink, straight off the page"),      Style_Ink,   FLinearColor(0.85f, 0.78f, 0.58f),    FLinearColor(0.75f, 0.10f, 0.04f),    FLinearColor(1.0f, 0.9f, 0.3f),    1.6f },
		{ TEXT("Cinder"),        TEXT("A black crust over a slow fire"),                        Style_Ember, FLinearColor(0.020f, 0.018f, 0.017f), FLinearColor(0.050f, 0.045f, 0.042f), FLinearColor(1.0f, 0.22f, 0.02f),  1.3f },
	};
	const int32 GNumSkins = UE_ARRAY_COUNT(GSkins);
}

// ============================================================================ construction

ANocturneHero::ANocturneHero()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(35.f, 90.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 720.f, 0.f);
	Move->MaxWalkSpeed = RunSpeed;
	Move->MaxAcceleration = 3600.f;
	Move->BrakingDecelerationWalking = 2600.f;
	Move->JumpZVelocity = JumpVelocity;
	Move->AirControl = AirControlAmount;
	Move->GravityScale = DefaultGravityScale;
	Move->BrakingDecelerationFalling = 0.f;
	Move->FallingLateralFriction = 0.f;
	Move->MaxFlySpeed = 5200.f;
	Move->BrakingDecelerationFlying = 0.f;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = BaseArmLength;
	CameraBoom->SocketOffset = FVector(0.f, 0.f, 75.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 11.f;
	CameraBoom->CameraLagMaxDistance = 280.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	FollowCamera->FieldOfView = BaseFOV;

	// Body: a root at the pelvis with jointed limbs, animated in code.
	KeyLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("KeyLight"));
	KeyLight->SetupAttachment(RootComponent);
	KeyLight->SetRelativeLocation(FVector(-90.0, 60.0, 130.0));
	KeyLight->IntensityUnits = ELightUnits::Candelas;
	KeyLight->Intensity = KeyLightCandela;
	KeyLight->LightColor = FColor(190, 225, 255);
	KeyLight->AttenuationRadius = 520.f;
	KeyLight->SourceRadius = 25.f;
	KeyLight->CastShadows = false;
	KeyLight->VolumetricScatteringIntensity = 0.f;
	// The light is for the suit alone. On its own lighting channel it no longer shows up as a white ball in every
	// wet roof and puddle the hero stands on.
	KeyLight->LightingChannels.bChannel0 = false;
	KeyLight->LightingChannels.bChannel1 = true;

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(RootComponent);
	VisualRoot->SetRelativeLocation(FVector(0.f, 0.f, 5.f));
	VisualRoot->SetUsingAbsoluteRotation(true);

	auto MakeMesh = [this](const FString& PartName, USceneComponent* Parent)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(*PartName));
		Part->SetupAttachment(Parent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetLightingChannels(true, true, false);
		return Part;
	};

	TorsoMesh = MakeMesh(TEXT("Mesh_Torso"), VisualRoot);
	for (int32 Index = 0; Index < J_Num; ++Index)
	{
		const FJointDef& Def = GJoints[Index];
		USceneComponent* Joint = CreateDefaultSubobject<USceneComponent>(FName(*FString::Printf(TEXT("Joint_%s"), Def.Name)));
		Joint->SetupAttachment(Def.Parent >= 0 ? Joints[Def.Parent].Get() : VisualRoot.Get());
		Joint->SetRelativeLocation(Def.Offset);
		Joints.Add(Joint);
		JointMeshes.Add(MakeMesh(FString::Printf(TEXT("Mesh_%s"), Def.Name), Joint));
		PoseNow[Index] = FRotator::ZeroRotator;
		PoseVel[Index] = FRotator::ZeroRotator;
		PoseGoal[Index] = FRotator::ZeroRotator;
		RigRef[Index] = FQuat::Identity;
		RigFix[Index] = FQuat::Identity;
	}

	RigMesh = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("RigMesh"));
	RigMesh->SetupAttachment(VisualRoot);
	RigMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RigMesh->SetLightingChannels(true, true, false);
	RigMesh->SetVisibility(false);

	// The grapple line: a thin cylinder stretched from the hand to the anchor every frame.
	WebLine = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WebLine"));
	WebLine->SetupAttachment(RootComponent);
	WebLine->SetUsingAbsoluteLocation(true);
	WebLine->SetUsingAbsoluteRotation(true);
	WebLine->SetUsingAbsoluteScale(true);
	WebLine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WebLine->SetCastShadow(false);
	WebLine->SetVisibility(false);

	WindAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("WindAudio"));
	WindAudio->SetupAttachment(RootComponent);
	WindAudio->bAutoActivate = false;
	WindAudio->bAllowSpatialization = false;

	VoiceAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("VoiceAudio"));
	VoiceAudio->SetupAttachment(RootComponent);
	VoiceAudio->bAutoActivate = false;
	VoiceAudio->bAllowSpatialization = false;
}

void ANocturneHero::BeginPlay()
{
	Super::BeginPlay();

	SpawnTransform = GetActorTransform();
	LastSafe = GetActorLocation();
	VisualQuat = GetActorQuat();
	LastYaw = static_cast<float>(GetActorRotation().Yaw);

	// The engine stops anything falling faster than 40 m/s (144 km/h) unless told otherwise. Air drag sets the limit here.
	if (APhysicsVolume* Volume = GetWorld()->GetDefaultPhysicsVolume())
	{
		Volume->TerminalVelocity = 100000.f;
	}

	Assets = UNocturneAssets::Get(this);
	for (TActorIterator<ANocturneCity> It(GetWorld()); It; ++It) { City = *It; break; }
	for (TActorIterator<ANocturneWeather> It(GetWorld()); It; ++It) { Weather = *It; break; }
	if (!Assets)
	{
		return;
	}
	Kit = Assets->KitScale();
	KeyLight->SetIntensity(KeyLightCandela);

	SetupBody();
	SetupRig();
	bUseRig = bRigReady && bPreferRiggedModel;
	ApplyModelChoice();

	// The rigged model wears the skin material when the first-run setup has built it; otherwise it keeps its own.
	if (bRigReady && LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Nocturne/Materials/M_HeroSkin.M_HeroSkin")))
	{
		SkinMat = Assets->UniqueMat(TEXT("HeroSkin"));
		if (SkinMat)
		{
			for (int32 Slot = 0; Slot < RigMesh->GetNumMaterials(); ++Slot)
			{
				RigMesh->SetMaterial(Slot, SkinMat);
			}
		}
	}
	int32 Worn = 0;
	if (GConfig)
	{
		GConfig->GetInt(TEXT("Nocturne"), TEXT("Skin"), Worn, GGameUserSettingsIni);
	}
	SkinIndex = FMath::Clamp(StartSkin >= 0 ? StartSkin : Worn, 0, GNumSkins - 1);
	ApplySkin();

	if (UStaticMesh* Cylinder = Assets->Shape(TEXT("Cylinder")))
	{
		WebLine->SetStaticMesh(Cylinder);
		WebLine->SetMaterial(0, Assets->Mat(TEXT("Web")));
	}
	// Air rushing past: its own loop if this version of the sounds has one, the wind loop otherwise.
	USoundBase* Rush = Assets->Sound(TEXT("S_AirLoop"));
	WindAudio->SetSound(Rush ? Rush : Assets->Sound(TEXT("S_WindLoop")));
}

// ============================================================================ wardrobe

int32 ANocturneHero::NumSkins() { return GNumSkins; }
const TCHAR* ANocturneHero::SkinName(int32 Index) { return GSkins[FMath::Clamp(Index, 0, GNumSkins - 1)].Name; }
const TCHAR* ANocturneHero::SkinNote(int32 Index) { return GSkins[FMath::Clamp(Index, 0, GNumSkins - 1)].Note; }
const TCHAR* ANocturneHero::SkinStyle(int32 Index) { return GStyleNames[GSkins[FMath::Clamp(Index, 0, GNumSkins - 1)].Style]; }

void ANocturneHero::SkinColours(int32 Index, FLinearColor& Suit, FLinearColor& Coat, FLinearColor& Glow)
{
	const FSkinDef& Skin = GSkins[FMath::Clamp(Index, 0, GNumSkins - 1)];
	Suit = Skin.Suit;
	Coat = Skin.Coat;
	Glow = Skin.Glow;
}

void ANocturneHero::ApplySkin()
{
	if (!Assets)
	{
		return;
	}
	const FSkinDef& Skin = GSkins[SkinIndex];
	if (SkinMat)
	{
		SkinMat->SetVectorParameterValue(TEXT("SuitColor"), Skin.Suit);
		SkinMat->SetVectorParameterValue(TEXT("CoatColor"), Skin.Coat);
		SkinMat->SetVectorParameterValue(TEXT("GlowColor"), Skin.Glow);
		SkinMat->SetScalarParameterValue(TEXT("Style"), static_cast<float>(Skin.Style));
		SkinMat->SetScalarParameterValue(TEXT("GlowPower"), Skin.GlowPower);
	}
	// The simple jointed body (M switches to it) takes the same colours through its three plain materials.
	const bool bMetal = Skin.Style == Style_Metal;
	const bool bDark = Skin.Style == Style_Wire;
	if (UMaterialInstanceDynamic* Suit = Assets->Mat(TEXT("HeroSuit")))
	{
		Suit->SetVectorParameterValue(TEXT("Color"), bDark ? Skin.Suit * 0.25f : Skin.Suit);
		Suit->SetScalarParameterValue(TEXT("Roughness"), bMetal ? 0.22f : (Skin.Style == Style_Stone ? 0.93f : 0.38f));
		Suit->SetScalarParameterValue(TEXT("Metallic"), bMetal ? 1.f : 0.2f);
	}
	if (UMaterialInstanceDynamic* Coat = Assets->Mat(TEXT("HeroCoat")))
	{
		Coat->SetVectorParameterValue(TEXT("Color"), bDark ? Skin.Coat * 0.25f : Skin.Coat);
		Coat->SetScalarParameterValue(TEXT("Roughness"), bMetal ? 0.3f : 0.55f);
		Coat->SetScalarParameterValue(TEXT("Metallic"), bMetal ? 1.f : 0.f);
	}
	if (UMaterialInstanceDynamic* Glow = Assets->Mat(TEXT("HeroGlow")))
	{
		Glow->SetVectorParameterValue(TEXT("Color"), Skin.Glow);
		Glow->SetScalarParameterValue(TEXT("Emissive"), Skin.GlowPower);
	}
	// The line is spun from the same light as the suit's lamps.
	if (UMaterialInstanceDynamic* Web = Assets->Mat(TEXT("Web")))
	{
		Web->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(FLinearColor(0.85f, 0.9f, 0.95f), Skin.Glow, 0.45f));
	}
}

void ANocturneHero::SetSkin(int32 Index)
{
	SkinIndex = ((Index % GNumSkins) + GNumSkins) % GNumSkins;
	ApplySkin();
	if (GConfig)
	{
		GConfig->SetInt(TEXT("Nocturne"), TEXT("Skin"), SkinIndex, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void ANocturneHero::StepSkin(int32 Direction)
{
	SetSkin(SkinIndex + Direction);
	PlayCue(TEXT("S_Web"), 0.35f, Direction > 0 ? 1.25f : 1.05f);
}

void ANocturneHero::SetWardrobeOpen(bool bOpen)
{
	bWardrobe = bOpen;
	bStepArmed = true;
	MoveInput = FVector2D::ZeroVector;
	if (bOpen)
	{
		WardrobeLook = GetControlRotation();
		WardrobeTurn = 1.1f;
		WardrobeBack = 0.f;
		bTrickHeld = false;
	}
	else
	{
		WardrobeTurn = 0.f;
		WardrobeBack = 0.8f;
	}
}

void ANocturneHero::OnWardrobe()
{
	SetWardrobeOpen(!bWardrobe);
}

void ANocturneHero::DebugTrick(bool bHeld, float Forward, float Right)
{
	bTrickHeld = bHeld;
	MoveInput = FVector2D(Right, Forward);
}

FString ANocturneHero::DebugState() const
{
	return FString::Printf(TEXT("state %d trick %d angle %.0f rate %.0f turns %d vz %.0f score %d combo %d skin %d (%s) wardrobe %d fall %.2f voice %d quiet %.1f"),
		static_cast<int32>(State), static_cast<int32>(Trick), SpinAngle, SpinRate, SpinsBanked, GetVelocity().Z, StyleScore, Combo, SkinIndex,
		GSkins[SkinIndex].Name, bWardrobe ? 1 : 0, FallTime, (VoiceAudio && VoiceAudio->IsPlaying()) ? 1 : 0, VoiceQuiet);
}

void ANocturneHero::SetupBody()
{
	auto Fit = [this](UStaticMeshComponent* Comp, const TCHAR* MeshName, const TCHAR* Shape, const FVector& ShapeScale, const FVector& ShapeOffset)
	{
		if (UStaticMesh* KitMesh = Assets->Mesh(MeshName))
		{
			Comp->SetStaticMesh(KitMesh);
			Comp->SetRelativeScale3D(FVector(Kit));
			Assets->Dress(Comp);
		}
		else if (UStaticMesh* Basic = Assets->Shape(Shape))
		{
			Comp->SetStaticMesh(Basic);
			Comp->SetRelativeScale3D(ShapeScale);
			Comp->SetRelativeLocation(ShapeOffset);
			Comp->SetMaterial(0, Assets->Mat(TEXT("HeroSuit")));
		}
	};
	Fit(TorsoMesh, TEXT("SM_Hero_Torso"), TEXT("Cylinder"), FVector(0.3, 0.42, 0.6), FVector(0, 0, 25));
	for (int32 Index = 0; Index < J_Num; ++Index)
	{
		const FJointDef& Def = GJoints[Index];
		Fit(JointMeshes[Index], Def.Mesh, Def.Shape, Def.ShapeScale, Def.ShapeOffset);
	}
}

void ANocturneHero::SetupRig()
{
	USkeletalMesh* Skel = Assets->Character(TEXT("Hero"));
	if (!Skel)
	{
		return;
	}
	FVector Head, Foot, Toe, ArmL, ArmR;
	if (!UNocturneAssets::RefBonePosition(Skel, TEXT("Head"), Head) || !UNocturneAssets::RefBonePosition(Skel, TEXT("LeftFoot"), Foot)
		|| !UNocturneAssets::RefBonePosition(Skel, TEXT("LeftToeBase"), Toe) || !UNocturneAssets::RefBonePosition(Skel, TEXT("LeftArm"), ArmL)
		|| !UNocturneAssets::RefBonePosition(Skel, TEXT("RightArm"), ArmR))
	{
		return;
	}
	const double Span = FMath::Abs(Head.Z - Foot.Z);
	if (Span < KINDA_SMALL_NUMBER)
	{
		return;
	}
	// Size and facing are measured from the skeleton itself, so they do not depend on how the file was imported.
	const float Scale = static_cast<float>(139.0 / Span);
	const FVector Forward = (Toe - Foot).GetSafeNormal2D();
	const float Yaw = (Forward.IsNearlyZero() ? -90.f : -FMath::RadiansToDegrees(static_cast<float>(FMath::Atan2(Forward.Y, Forward.X)))) + RiggedYawFix;
	RigOffset = FQuat(FRotator(0.f, Yaw, 0.f));

	RigMesh->SetSkinnedAssetAndUpdate(Skel);
	RigMesh->SetRelativeScale3D(FVector(Scale));
	RigMesh->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	RigMesh->SetRelativeLocation(FVector(0.0, 0.0, -95.0 + 15.0 - Foot.Z * Scale));

	// Which side did "Left" land on after import?
	const bool bSwap = RigOffset.RotateVector(ArmL - ArmR).Y > 0.0;
	const TCHAR* L = bSwap ? TEXT("Right") : TEXT("Left");
	const TCHAR* R = bSwap ? TEXT("Left") : TEXT("Right");
	struct FMap { int32 Joint; const TCHAR* Side; const TCHAR* Bone; const TCHAR* Child; };
	const FMap Maps[] =
	{
		{ J_Head, TEXT(""), TEXT("Head"), nullptr },
		{ J_ShL, L, TEXT("Arm"), TEXT("ForeArm") }, { J_ElL, L, TEXT("ForeArm"), TEXT("Hand") },
		{ J_ShR, R, TEXT("Arm"), TEXT("ForeArm") }, { J_ElR, R, TEXT("ForeArm"), TEXT("Hand") },
		{ J_HipL, L, TEXT("UpLeg"), TEXT("Leg") }, { J_KneeL, L, TEXT("Leg"), TEXT("Foot") },
		{ J_HipR, R, TEXT("UpLeg"), TEXT("Leg") }, { J_KneeR, R, TEXT("Leg"), TEXT("Foot") },
	};
	for (const FMap& Map : Maps)
	{
		const FName Bone(*FString::Printf(TEXT("%s%s"), Map.Side, Map.Bone));
		FQuat Ref;
		if (!UNocturneAssets::RefBoneRotation(Skel, Bone, Ref))
		{
			continue;
		}
		RigBones[Map.Joint] = Bone;
		RigRef[Map.Joint] = Ref;
		RigFix[Map.Joint] = FQuat::Identity;
		// The model rests with arms and legs apart; this turns each limb to hang straight down like the jointed body.
		FVector From, To;
		if (Map.Child && UNocturneAssets::RefBonePosition(Skel, Bone, From)
			&& UNocturneAssets::RefBonePosition(Skel, FName(*FString::Printf(TEXT("%s%s"), Map.Side, Map.Child)), To))
		{
			const FVector Dir = RigOffset.RotateVector((To - From).GetSafeNormal());
			if (!Dir.IsNearlyZero())
			{
				RigFix[Map.Joint] = FQuat::FindBetweenNormals(Dir, FVector(0.0, 0.0, -1.0));
			}
		}
	}
	// What the jointed body does not have: pelvis, spine, neck, ankles, and the hands the line is thrown from.
	auto Rest = [Skel](const FString& Name, FName& OutBone, FQuat& OutRef)
	{
		FQuat Ref;
		if (UNocturneAssets::RefBoneRotation(Skel, FName(*Name), Ref))
		{
			OutBone = FName(*Name);
			OutRef = Ref;
		}
	};
	Rest(TEXT("Hips"), PelvisBone, PelvisRef);
	Rest(TEXT("neck"), NeckBone, NeckRef);
	Rest(FString::Printf(TEXT("%sFoot"), L), FootBones[0], FootRef[0]);
	Rest(FString::Printf(TEXT("%sFoot"), R), FootBones[1], FootRef[1]);
	FQuat Unused;
	Rest(FString::Printf(TEXT("%sHand"), L), HandBones[0], Unused);
	Rest(FString::Printf(TEXT("%sHand"), R), HandBones[1], Unused);

	// The spine bones, lowest first, whatever order the file names them in.
	struct FSpineBone { FName Bone; FQuat Ref; double Height; };
	TArray<FSpineBone> Spine;
	static const TCHAR* SpineNames[] = { TEXT("Spine"), TEXT("Spine01"), TEXT("Spine02") };
	for (const TCHAR* Name : SpineNames)
	{
		FQuat Ref;
		FVector At;
		if (UNocturneAssets::RefBoneRotation(Skel, FName(Name), Ref) && UNocturneAssets::RefBonePosition(Skel, FName(Name), At))
		{
			Spine.Add({ FName(Name), Ref, At.Z });
		}
	}
	Spine.Sort([](const FSpineBone& A, const FSpineBone& B) { return A.Height < B.Height; });
	for (int32 Index = 0; Index < FMath::Min(3, Spine.Num()); ++Index)
	{
		SpineBones[Index] = Spine[Index].Bone;
		SpineRef[Index] = Spine[Index].Ref;
	}
	bRigReady = true;
}

void ANocturneHero::ApplyModelChoice()
{
	const bool bRig = bUseRig && bRigReady;
	RigMesh->SetVisibility(bRig);
	TorsoMesh->SetVisibility(!bRig);
	for (UStaticMeshComponent* Part : JointMeshes)
	{
		Part->SetVisibility(!bRig);
	}
}

// ============================================================================ input

void ANocturneHero::BuildInputAssets()
{
	if (InputContext)
	{
		return;
	}
	auto MakeAction = [this](const TCHAR* ActionName, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this, FName(ActionName));
		Action->ValueType = Type;
		return Action;
	};
	MoveAction = MakeAction(TEXT("IA_Move"), EInputActionValueType::Axis2D);
	LookMouseAction = MakeAction(TEXT("IA_LookMouse"), EInputActionValueType::Axis2D);
	LookStickAction = MakeAction(TEXT("IA_LookStick"), EInputActionValueType::Axis2D);
	JumpAction = MakeAction(TEXT("IA_Jump"), EInputActionValueType::Boolean);
	SwingAction = MakeAction(TEXT("IA_Swing"), EInputActionValueType::Boolean);
	DiveAction = MakeAction(TEXT("IA_Dive"), EInputActionValueType::Boolean);
	TrickAction = MakeAction(TEXT("IA_Trick"), EInputActionValueType::Boolean);
	ResetAction = MakeAction(TEXT("IA_Reset"), EInputActionValueType::Boolean);
	ModelAction = MakeAction(TEXT("IA_Model"), EInputActionValueType::Boolean);
	WeatherAction = MakeAction(TEXT("IA_Weather"), EInputActionValueType::Boolean);
	HelpAction = MakeAction(TEXT("IA_Help"), EInputActionValueType::Boolean);
	WardrobeAction = MakeAction(TEXT("IA_Wardrobe"), EInputActionValueType::Boolean);

	InputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Hero"));
	UInputMappingContext* Ctx = InputContext;

	// WASD -> 2D move vector (X = right, Y = forward)
	{
		FEnhancedActionKeyMapping& Map = Ctx->MapKey(MoveAction, EKeys::W);
		Map.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Ctx));
	}
	{
		FEnhancedActionKeyMapping& Map = Ctx->MapKey(MoveAction, EKeys::S);
		Map.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Ctx));
		Map.Modifiers.Add(NewObject<UInputModifierNegate>(Ctx));
	}
	{
		FEnhancedActionKeyMapping& Map = Ctx->MapKey(MoveAction, EKeys::A);
		Map.Modifiers.Add(NewObject<UInputModifierNegate>(Ctx));
	}
	Ctx->MapKey(MoveAction, EKeys::D);
	{
		FEnhancedActionKeyMapping& Map = Ctx->MapKey(MoveAction, EKeys::Gamepad_Left2D);
		Map.Modifiers.Add(NewObject<UInputModifierDeadZone>(Ctx));
	}
	Ctx->MapKey(LookMouseAction, EKeys::Mouse2D);
	{
		FEnhancedActionKeyMapping& Map = Ctx->MapKey(LookStickAction, EKeys::Gamepad_Right2D);
		Map.Modifiers.Add(NewObject<UInputModifierDeadZone>(Ctx));
	}

	Ctx->MapKey(JumpAction, EKeys::SpaceBar);
	Ctx->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
	Ctx->MapKey(SwingAction, EKeys::RightMouseButton);
	Ctx->MapKey(SwingAction, EKeys::LeftShift);
	Ctx->MapKey(SwingAction, EKeys::Gamepad_RightTrigger);
	Ctx->MapKey(DiveAction, EKeys::LeftControl);
	Ctx->MapKey(DiveAction, EKeys::Gamepad_FaceButton_Right);
	Ctx->MapKey(TrickAction, EKeys::F);
	Ctx->MapKey(TrickAction, EKeys::LeftMouseButton);
	Ctx->MapKey(TrickAction, EKeys::Gamepad_FaceButton_Top);
	Ctx->MapKey(ResetAction, EKeys::R);
	Ctx->MapKey(ResetAction, EKeys::Gamepad_Special_Left);
	Ctx->MapKey(ModelAction, EKeys::M);
	Ctx->MapKey(WeatherAction, EKeys::N);
	Ctx->MapKey(HelpAction, EKeys::H);
	Ctx->MapKey(WardrobeAction, EKeys::C);
	Ctx->MapKey(WardrobeAction, EKeys::Gamepad_DPad_Up);
}

void ANocturneHero::AddMappingContextToPlayer()
{
	if (!InputContext)
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Subsystem->RemoveMappingContext(InputContext);
				Subsystem->AddMappingContext(InputContext, 0);
			}
		}
	}
}

void ANocturneHero::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	BuildInputAssets();
	AddMappingContextToPlayer();

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogTemp, Error, TEXT("Nocturne: Enhanced Input is not active. Check Config/DefaultInput.ini."));
		return;
	}
	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ANocturneHero::OnMove);
	Input->BindAction(MoveAction, ETriggerEvent::Completed, this, &ANocturneHero::OnMoveStop);
	Input->BindAction(LookMouseAction, ETriggerEvent::Triggered, this, &ANocturneHero::OnLookMouse);
	Input->BindAction(LookStickAction, ETriggerEvent::Triggered, this, &ANocturneHero::OnLookStick);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ANocturneHero::OnJumpPressed);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ANocturneHero::OnJumpReleased);
	Input->BindAction(SwingAction, ETriggerEvent::Started, this, &ANocturneHero::OnSwingPressed);
	Input->BindAction(SwingAction, ETriggerEvent::Completed, this, &ANocturneHero::OnSwingReleased);
	Input->BindAction(DiveAction, ETriggerEvent::Started, this, &ANocturneHero::OnDivePressed);
	Input->BindAction(DiveAction, ETriggerEvent::Completed, this, &ANocturneHero::OnDiveReleased);
	Input->BindAction(TrickAction, ETriggerEvent::Started, this, &ANocturneHero::OnTrickPressed);
	Input->BindAction(TrickAction, ETriggerEvent::Completed, this, &ANocturneHero::OnTrickReleased);
	Input->BindAction(ResetAction, ETriggerEvent::Started, this, &ANocturneHero::OnReset);
	Input->BindAction(ModelAction, ETriggerEvent::Started, this, &ANocturneHero::OnToggleModel);
	Input->BindAction(WeatherAction, ETriggerEvent::Started, this, &ANocturneHero::OnSkipWeather);
	Input->BindAction(HelpAction, ETriggerEvent::Started, this, &ANocturneHero::OnToggleHelp);
	Input->BindAction(WardrobeAction, ETriggerEvent::Started, this, &ANocturneHero::OnWardrobe);
}

void ANocturneHero::OnMove(const FInputActionValue& Value)
{
	if (bWardrobe)
	{
		// In the wardrobe A / D turn the rack instead of moving the hero: one press, one skin.
		const double Side = Value.Get<FVector2D>().X;
		if (FMath::Abs(Side) < 0.3)
		{
			bStepArmed = true;
		}
		else if (bStepArmed)
		{
			bStepArmed = false;
			StepSkin(Side > 0.0 ? 1 : -1);
		}
		MoveInput = FVector2D::ZeroVector;
		return;
	}
	MoveInput = Value.Get<FVector2D>();
	if (State == EHeroState::WallRun)
	{
		return;   // wall running steers velocity itself
	}
	const FRotator YawRot(0.f, GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::X), MoveInput.Y);
	AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y), MoveInput.X);
}

void ANocturneHero::OnMoveStop()
{
	MoveInput = FVector2D::ZeroVector;
	bStepArmed = true;
}

void ANocturneHero::OnLookMouse(const FInputActionValue& Value)
{
	const FVector2D Delta = Value.Get<FVector2D>();
	ApplyLook(static_cast<float>(Delta.X) * MouseSensitivity, static_cast<float>(Delta.Y) * MouseSensitivity);
}

void ANocturneHero::OnLookStick(const FInputActionValue& Value)
{
	const FVector2D Stick = Value.Get<FVector2D>();
	const float Rate = StickLookRate * GetWorld()->GetDeltaSeconds();
	ApplyLook(static_cast<float>(Stick.X) * Rate, static_cast<float>(Stick.Y) * Rate);
}

void ANocturneHero::ApplyLook(float YawDelta, float PitchDelta)
{
	if (!Controller)
	{
		return;
	}
	FRotator Look = Controller->GetControlRotation();
	Look.Yaw += YawDelta;
	Look.Pitch = FMath::Clamp<double>(FRotator::NormalizeAxis(Look.Pitch + PitchDelta), -80.0, 80.0);
	Look.Roll = 0.0;
	Controller->SetControlRotation(Look);
}

void ANocturneHero::OnJumpPressed()
{
	if (bWardrobe)
	{
		SetWardrobeOpen(false);
		return;
	}
	switch (State)
	{
	case EHeroState::Swing: ReleaseSwing(true); break;
	case EHeroState::WallRun: WallJump(); break;
	default: Jump(); break;
	}
}

void ANocturneHero::OnJumpReleased()
{
	StopJumping();
}

void ANocturneHero::OnSwingPressed()
{
	if (bWardrobe)
	{
		StepSkin(-1);
		return;
	}
	bSwingHeld = true;
	if (State == EHeroState::WallRun)
	{
		WallJump();
	}
	if (State != EHeroState::Swing)
	{
		TryStartSwing();
	}
}

void ANocturneHero::OnSwingReleased()
{
	bSwingHeld = false;
	ReleaseSwing(false);
}

void ANocturneHero::OnDivePressed() { bDiveHeld = true; }
void ANocturneHero::OnDiveReleased() { bDiveHeld = false; }
void ANocturneHero::OnTrickPressed()
{
	if (bWardrobe)
	{
		StepSkin(1);
		return;
	}
	bTrickHeld = true;
}
void ANocturneHero::OnTrickReleased() { bTrickHeld = false; }
void ANocturneHero::OnToggleHelp() { bShowHelp = !bShowHelp; }

void ANocturneHero::OnSkipWeather()
{
	if (Weather)
	{
		Weather->SkipWeather();
		Say(TEXT("THE WEATHER TURNS"), 1.6f);
	}
}

void ANocturneHero::OnToggleModel()
{
	if (!bRigReady)
	{
		Say(TEXT("RIGGED MODEL NOT IMPORTED"), 1.6f);
		return;
	}
	bUseRig = !bUseRig;
	ApplyModelChoice();
}

void ANocturneHero::OnReset()
{
	if (State == EHeroState::Swing) { EndSwing(); }
	if (State == EHeroState::WallRun) { EndWallRun(); }
	SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->Velocity = FVector::ZeroVector;
	Move->SetMovementMode(MOVE_Falling);
	State = EHeroState::Air;
	EndTrick();
	Combo = 0;
	Momentum = 0;
}

// ============================================================================ main loop

void ANocturneHero::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = DeltaSeconds;

	SwingCooldown = FMath::Max(0.f, SwingCooldown - Dt);
	WallRunCooldown = FMath::Max(0.f, WallRunCooldown - Dt);
	MessageTimer = FMath::Max(0.f, MessageTimer - Dt);
	NoAnchorTimer = FMath::Max(0.f, NoAnchorTimer - Dt);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = RunSpeed;
	Move->JumpZVelocity = JumpVelocity;
	Move->AirControl = AirControlAmount;

	switch (State)
	{
	case EHeroState::Swing:
		TickSwing(Dt);
		break;

	case EHeroState::WallRun:
		TickWallRun(Dt);
		break;

	default:
	{
		const bool bGrounded = Move->IsMovingOnGround();
		State = bGrounded ? EHeroState::Ground : EHeroState::Air;
		AirTime = bGrounded ? 0.f : AirTime + Dt;

		if (bGrounded)
		{
			SafeTimer -= Dt;
			if (SafeTimer <= 0.f)
			{
				SafeTimer = 0.5f;
				LastSafe = GetActorLocation();
			}
		}

		// Holding swing keeps chaining: the next line goes out as soon as you start to drop.
		if (State == EHeroState::Air && bSwingHeld && SwingCooldown <= 0.f && (Move->Velocity.Z < 300.0 || AirTime > 0.5f) && TryStartSwing())
		{
			break;
		}
		if (MoveInput.SizeSquared() > 0.09 && Trick == EHeroTrick::None && TryWallRun(GetMoveWorldDir(), bGrounded))
		{
			break;
		}
		TickTricks(Dt);
		TickDive(Dt);
		if (State == EHeroState::Air)
		{
			Move->Velocity -= Move->Velocity * FMath::Min(1.0, AirDrag * Move->Velocity.Size() * Dt);
		}
		break;
	}
	}

	// Fell in the water: back to the last solid ground.
	if (GetActorLocation().Z < -380.0)
	{
		if (State == EHeroState::Swing) { EndSwing(); }
		if (State == EHeroState::WallRun) { EndWallRun(); }
		SetActorLocation(LastSafe + FVector(0.0, 0.0, 150.0), false, nullptr, ETeleportType::TeleportPhysics);
		Move->Velocity = FVector::ZeroVector;
		Move->SetMovementMode(MOVE_Falling);
		State = EHeroState::Air;
		EndTrick();
		Combo = 0;
		Say(TEXT("FISHED OUT OF THE NARROWS"), 2.f);
	}

	bHasPreviewAnchor = (State == EHeroState::Ground || State == EHeroState::Air) && FindSwingPoint(PreviewAnchor);

	UpdatePose(Dt);
	UpdateVisuals(Dt);
	if (bUseRig && bRigReady)
	{
		UpdateRig();
	}
	UpdateWebLine(Dt);
	UpdateCamera(Dt);

	// Wind in the ears, louder and higher with speed.
	if (WindAudio->Sound)
	{
		if (!WindAudio->IsPlaying()) { WindAudio->Play(); }
		const float N = FMath::Clamp((GetSpeed() - 900.f) / 6500.f, 0.f, 1.f);
		WindAudio->SetVolumeMultiplier(FMath::Max(0.01f, FMath::Pow(N, 0.8f) * 1.1f));
		WindAudio->SetPitchMultiplier(0.75f + 0.75f * N);
	}
	TickVoice(Dt);
}

bool ANocturneHero::Shout(const TCHAR* Name, float Volume)
{
	if (!bVoice || !Assets || VoiceVolume <= 0.f)
	{
		return false;
	}
	USoundBase* Sound = Assets->Sound(Name);
	if (!Sound)
	{
		return false;
	}
	VoiceAudio->Stop();
	VoiceAudio->SetSound(Sound);
	VoiceAudio->SetVolumeMultiplier(VoiceVolume * Volume);
	VoiceAudio->SetPitchMultiplier(FMath::FRandRange(0.96f, 1.05f));
	VoiceAudio->Play();
	VoiceQuiet = FMath::FRandRange(VoiceGapMin, VoiceGapMax);
	return true;
}

void ANocturneHero::TickVoice(float Dt)
{
	VoiceQuiet = FMath::Max(0.f, VoiceQuiet - Dt);

	// Falling fast and far, with nothing coming up underneath yet.
	const bool bFalling = State == EHeroState::Air && GetVelocity().Z < -2600.0;
	FallTime = bFalling ? FallTime + Dt : 0.f;
	if (bFalling && FallTime > FallYellAfter && VoiceQuiet <= 0.f && GroundBelow > 1500.f)
	{
		// A dive or a trick on the way down is on purpose, and gets a whoop. A plain long drop gets the yell.
		static const TCHAR* Whoops[] = { TEXT("S_Whoo1"), TEXT("S_Whoo2"), TEXT("S_Whoo3") };
		static const TCHAR* Yells[] = { TEXT("S_Aah1"), TEXT("S_Aah2"), TEXT("S_Aah3") };
		const bool bOnPurpose = bDiving || Trick != EHeroTrick::None;
		if (bOnPurpose)
		{
			Shout(Whoops[FMath::RandRange(0, 2)]);
		}
		else
		{
			bYelling = Shout(Yells[FMath::RandRange(0, 2)]);
		}
	}
	// Caught by a line, a wall or the ground: the yell is cut short.
	if (bYelling && State != EHeroState::Air)
	{
		bYelling = false;
		if (VoiceAudio->IsPlaying())
		{
			VoiceAudio->FadeOut(State == EHeroState::Ground ? 0.08f : 0.3f, 0.f);
		}
	}
}

void ANocturneHero::Landed(const FHitResult& Hit)
{
	const float Impact = static_cast<float>(FMath::Abs(GetVelocity().Z));
	const float Speed2D = static_cast<float>(GetVelocity().Size2D());
	Super::Landed(Hit);

	if (State == EHeroState::Swing)
	{
		EndSwing();
	}
	State = EHeroState::Ground;
	bDiving = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->GravityScale = DefaultGravityScale;

	// Coming down mid-flip, anywhere but nearly upright, is a bail. Twists land on the feet whichever way they face.
	const float Off = FMath::Fmod(SpinAngle, 360.f);
	const bool bFlip = Trick == EHeroTrick::FrontFlip || Trick == EHeroTrick::BackFlip;
	const bool bBailed = Trick == EHeroTrick::Starfall || (bFlip && Off > 70.f && Off < 295.f);
	if (bBailed)
	{
		Say(TEXT("BAILED"), 1.4f);
		Momentum = 0;
		Move->Velocity *= 0.4;
		PlayCue(TEXT("S_Oof"), 0.9f, FMath::FRandRange(0.95f, 1.05f));
	}
	else
	{
		if (bFlip && Off >= 295.f)
		{
			ScoreTurn();     // all but round: it counts
		}
		if (Combo > 1)
		{
			Say(FString::Printf(TEXT("\u00D7%d COMBO LANDED"), Combo), 1.4f);
		}
	}
	// The legs take the hit; a hard landing at speed goes into a roll instead of a dead stop.
	LandKick = FMath::Clamp(Impact / 2400.f, 0.f, 1.f);
	CrouchVel += (bBailed ? 16.f : 13.f) * LandKick;
	if (!bBailed && Impact > 1500.f && Speed2D > 650.f)
	{
		RollTimer = RollLength;
	}
	EndTrick();
	Combo = 0;
	PlayCue(TEXT("S_Land"), FMath::Clamp(Impact / 2200.f, 0.15f, 1.f));
}

void ANocturneHero::Say(const FString& Text, float Seconds)
{
	Message = Text;
	MessageTimer = Seconds;
}

void ANocturneHero::PlayCue(const TCHAR* Name, float Volume, float Pitch)
{
	if (Assets)
	{
		if (USoundBase* Sound = Assets->Sound(Name))
		{
			UGameplayStatics::PlaySound2D(this, Sound, Volume, Pitch);
		}
	}
}

const TCHAR* ANocturneHero::GetDistrictName() const
{
	return City ? ANocturneCity::DistrictName(City->DistrictAt(GetActorLocation())) : TEXT("");
}

const TCHAR* ANocturneHero::GetWeatherName() const
{
	return Weather ? Weather->GetStateName() : TEXT("");
}

// ============================================================================ helpers

FVector ANocturneHero::GetCameraYawForward() const
{
	const FRotator YawRot(0.f, GetControlRotation().Yaw, 0.f);
	return FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
}

FVector ANocturneHero::GetMoveWorldDir() const
{
	const FRotator YawRot(0.f, GetControlRotation().Yaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);
	return (Forward * MoveInput.Y + Right * MoveInput.X).GetClampedToMaxSize(1.0);
}

FVector ANocturneHero::GetTravelDir() const
{
	// Where the player wants to go: the camera heading, pulled toward where they are already going.
	FVector Dir = GetCameraYawForward();
	const FVector Velocity = GetVelocity();
	if (Velocity.Size2D() > 500.0)
	{
		Dir = (Dir * 0.6 + Velocity.GetSafeNormal2D() * 0.4).GetSafeNormal2D();
	}
	return Dir.IsNearlyZero() ? GetActorForwardVector() : Dir;
}

// ============================================================================ swinging

bool ANocturneHero::FindSwingPoint(FVector& OutAnchor) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FVector Pos = GetActorLocation();
	const FVector Forward = GetTravelDir();

	// A fan of rays up and ahead, on both sides. Lines stick to real surfaces only.
	static const float Yaws[] = { 25.f, -25.f, 45.f, -45.f, 65.f, -65.f, 8.f, -8.f };
	static const float Elevations[] = { 40.f, 55.f, 68.f };
	const float PreferredSide = -LastSwingSide;     // alternate arms from swing to swing

	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwingTrace), false, this);
	double BestScore = -1.0e9;
	bool bFound = false;
	for (const float Yaw : Yaws)
	{
		const FVector Flat = Forward.RotateAngleAxis(Yaw, FVector::UpVector);
		for (const float Elevation : Elevations)
		{
			const float Rad = FMath::DegreesToRadians(Elevation);
			const FVector Dir = Flat * FMath::Cos(Rad) + FVector::UpVector * FMath::Sin(Rad);
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Pos + Dir * 120.0, Pos + Dir * MaxWebLength, ECC_Visibility, Params))
			{
				continue;
			}
			const double Height = Hit.ImpactPoint.Z - Pos.Z;
			const double Distance = FVector::Dist(Pos, Hit.ImpactPoint);
			if (Height < MinAnchorHeight || Distance < 700.0)
			{
				continue;
			}
			const double Ahead = FVector::DotProduct((FVector(Hit.ImpactPoint) - Pos).GetSafeNormal2D(), Forward);
			double Score = Ahead * 1.6
				+ FMath::Min(Height / 3000.0, 1.0) * 0.8
				- FMath::Abs(Distance - IdealWebLength) / IdealWebLength * 0.9
				- FMath::Abs(Yaw) / 90.0 * 0.3;
			if ((Yaw > 0.f ? 1.f : -1.f) == PreferredSide)
			{
				Score += 0.35;
			}
			if (Score > BestScore)
			{
				BestScore = Score;
				OutAnchor = Hit.ImpactPoint;
				bFound = true;
			}
		}
	}
	return bFound;
}

FVector ANocturneHero::SwingPivot(const FVector& Travel) const
{
	// A real pendulum would drag you sideways into the building the line is stuck to.
	// Most of that sideways offset is removed, so the swing carries you along the street instead.
	const FVector Lateral = FVector::CrossProduct(FVector::UpVector, Travel);
	const double Offset = FVector::DotProduct(SwingAnchor - GetActorLocation(), Lateral);
	return SwingAnchor - Lateral * (Offset * LateralAssist);
}

bool ANocturneHero::TryStartSwing()
{
	FVector Anchor;
	if (!FindSwingPoint(Anchor))
	{
		NoAnchorTimer = 0.5f;
		return false;
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Travel = GetTravelDir();
	if (Move->IsMovingOnGround())
	{
		LaunchCharacter(FVector(0.f, 0.f, GroundSwingLaunch) + Travel * 450.0, false, true);
	}

	const FVector Pos = GetActorLocation();
	SwingAnchor = Anchor;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Travel);
	SwingSide = FVector::DotProduct(Anchor - Pos, Right) >= 0.0 ? 1.f : -1.f;
	LastSwingSide = SwingSide;

	const FVector Pivot = SwingPivot(Travel);
	const float Distance = static_cast<float>(FVector::Dist(Pos, Pivot));

	// Keep the bottom of the arc above whatever lies ahead (street or rooftop).
	double GroundZ = Pos.Z - 6000.0;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwingGround), false, this);
	FHitResult Hit;
	const FVector Mid = Pos + Travel * (Distance * 0.5);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Mid + FVector(0.0, 0.0, 300.0), Mid - FVector(0.0, 0.0, 30000.0), ECC_Visibility, Params))
	{
		GroundZ = Hit.ImpactPoint.Z;
	}
	const float MaxLength = static_cast<float>(Pivot.Z - (GroundZ + SwingClearance));
	TargetRope = FMath::Clamp(FMath::Min(Distance, MaxLength), MinRopeLength, MaxWebLength);
	RopeLength = Distance;

	// A dead-slow start gets a push so the first swing already moves.
	if (Move->Velocity.Size2D() < 900.0)
	{
		Move->Velocity += Travel * 700.0;
	}

	State = EHeroState::Swing;
	SwingTime = 0.f;
	WebShoot = 0.f;
	bDiving = false;
	EndTrick();
	Move->GravityScale = SwingGravityScale;
	PlayCue(TEXT("S_Web"), 0.7f, FMath::FRandRange(0.92f, 1.1f));
	return true;
}

void ANocturneHero::TickSwing(float Dt)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Pos = GetActorLocation();
	SwingTime += Dt;

	// Swung into a building: stick to it and wall-run.
	if (WallRunCooldown <= 0.f && SwingTime > 0.2f)
	{
		FVector Normal;
		if (CheckForWall(Move->Velocity, Normal, false))
		{
			EndSwing();
			StartWallRun(Normal);
			return;
		}
	}

	const FVector Travel = GetTravelDir();
	const FVector Pivot = SwingPivot(Travel);
	const FVector ToPivot = Pivot - Pos;
	const float Distance = static_cast<float>(ToPivot.Size());
	if (Distance < 1.f || Pos.Z > Pivot.Z - 200.0 || SwingTime > 7.f)
	{
		ReleaseSwing(false);
		return;
	}
	const FVector RopeDir = ToPivot / Distance;

	if (!Move->IsFalling())
	{
		return;   // still leaving the ground this frame
	}

	FVector Vel = Move->Velocity;

	// Steer and pump with the movement keys.
	Vel += FVector::VectorPlaneProject(GetMoveWorldDir(), RopeDir) * (SwingPumpAccel * Dt);

	// Extra drive through the bottom of the arc: this is the "whoosh".
	const double Low = FMath::Clamp<double>(RopeDir.Z, 0.0, 1.0);
	Vel += FVector::VectorPlaneProject(Vel, RopeDir).GetSafeNormal() * (SwingBottomBoost * Low * Low * Dt);

	// The line reels in toward a length that clears the ground, then holds.
	RopeLength = FMath::FInterpConstantTo(RopeLength, TargetRope, Dt, ReelSpeed);

	// Rope constraint: never further from the pivot than the line allows.
	if (Distance > RopeLength)
	{
		const double Radial = FVector::DotProduct(Vel, RopeDir);
		if (Radial < 0.0)
		{
			Vel -= RopeDir * Radial;
		}
		AddActorWorldOffset(RopeDir * FMath::Min(Distance - RopeLength, ReelSpeed * Dt * 1.5f), true);
	}

	// Air resistance instead of a ceiling: the faster you go, the more each extra km/h costs.
	Vel -= Vel * FMath::Min(1.0, AirDrag * Vel.Size() * Dt);
	Move->Velocity = MaxSwingSpeed > 0.f ? Vel.GetClampedToMaxSize(MaxSwingSpeed) : Vel;

	// Let go by itself at the top of the upswing; holding the button throws the next line.
	const double Ahead = FVector::DotProduct(Pos - Pivot, Travel);
	if (Vel.Z > 0.0 && Ahead > RopeLength * FMath::Sin(FMath::DegreesToRadians(AutoReleaseAngle)))
	{
		ReleaseSwing(false);
	}
}

void ANocturneHero::EndSwing()
{
	if (State != EHeroState::Swing)
	{
		return;
	}
	State = EHeroState::Air;
	AirTime = 0.f;
	SwingCooldown = 0.28f;
	GetCharacterMovement()->GravityScale = DefaultGravityScale;
}

void ANocturneHero::ReleaseSwing(bool bJumpBoost)
{
	if (State != EHeroState::Swing)
	{
		return;
	}
	EndSwing();

	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Flat = Move->Velocity.GetSafeNormal2D();
	if (bJumpBoost)
	{
		Move->Velocity += Flat * JumpReleaseForward;
		Move->Velocity.Z = FMath::Max<double>(Move->Velocity.Z, 0.0) + JumpReleaseUp;
	}
	else
	{
		Move->Velocity += Flat * ReleaseForwardBoost + FVector::UpVector * ReleaseUpBoost;
	}
	// Tricks bank momentum; the next release spends it.
	if (Momentum > 0)
	{
		Move->Velocity += Flat * (MomentumBoost * Momentum);
		Say(FString::Printf(TEXT("MOMENTUM x%d"), Momentum), 1.f);
		Momentum = 0;
	}
	if (Move->MovementMode != MOVE_Falling)
	{
		Move->SetMovementMode(MOVE_Falling);
	}
	// A boosted release at real speed is worth a whoop now and then.
	if (bJumpBoost && Move->Velocity.Size() > 3600.0 && VoiceQuiet <= 0.f && FMath::FRand() < 0.6f)
	{
		static const TCHAR* Whoops[] = { TEXT("S_Whoo1"), TEXT("S_Whoo2"), TEXT("S_Whoo3") };
		Shout(Whoops[FMath::RandRange(0, 2)], 0.9f);
	}
}

// ============================================================================ wall running

bool ANocturneHero::CheckForWall(const FVector& Direction, FVector& OutNormal, bool bRequireHeadOn) const
{
	const FVector Flat = Direction.GetSafeNormal2D();
	if (Flat.IsNearlyZero())
	{
		return false;
	}
	const FVector Pos = GetActorLocation();
	const float Reach = GetCapsuleComponent()->GetScaledCapsuleRadius() + WallDetectDistance;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WallTrace), false, this);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Pos, Pos + Flat * Reach, ECC_Visibility, Params))
	{
		return false;
	}
	const FVector Normal = Hit.ImpactNormal;
	if (FMath::Abs(Normal.Z) > 0.3)
	{
		return false;   // floor or roof, not a wall
	}
	if (FVector::DotProduct(Flat, -Normal) < (bRequireHeadOn ? 0.6 : 0.35))
	{
		return false;
	}
	OutNormal = FVector(Normal.X, Normal.Y, 0.0).GetSafeNormal();
	return true;
}

bool ANocturneHero::TryWallRun(const FVector& Direction, bool bGrounded)
{
	if (WallRunCooldown > 0.f)
	{
		return false;
	}
	FVector Normal;
	if (!CheckForWall(Direction, Normal, bGrounded))   // from the ground, only a straight run at the wall climbs it
	{
		return false;
	}
	StartWallRun(Normal);
	return true;
}

void ANocturneHero::StartWallRun(const FVector& Normal)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	State = EHeroState::WallRun;
	WallNormal = Normal;
	bWallVertical = true;
	bDiving = false;
	EndTrick();
	CurrentWallSpeed = FMath::Clamp(static_cast<float>(Move->Velocity.Size()) * 0.7f, WallRunSpeed, MaxWallRunSpeed);
	Move->GravityScale = DefaultGravityScale;
	Move->SetMovementMode(MOVE_Flying);
	Move->Velocity = FVector::ZeroVector;
}

void ANocturneHero::TickWallRun(float Dt)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Pos = GetActorLocation();
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WallRunTrace), false, this);
	FHitResult Hit;
	const bool bOnWall = GetWorld()->LineTraceSingleByChannel(Hit, Pos, Pos - WallNormal * (Radius + 80.0), ECC_Visibility, Params)
		&& FMath::Abs(Hit.ImpactNormal.Z) < 0.5;
	if (!bOnWall)
	{
		// Ran out of wall: climbing -> vault onto the roof; running sideways -> drop off.
		if (bWallVertical) { Vault(); }
		else { EndWallRun(); }
		return;
	}

	WallNormal = FVector(Hit.ImpactNormal.X, Hit.ImpactNormal.Y, 0.0).GetSafeNormal();
	CurrentWallSpeed = FMath::FInterpTo(CurrentWallSpeed, WallRunSpeed, Dt, 0.8f);

	const FVector Wish = GetMoveWorldDir();
	const double Into = FVector::DotProduct(Wish, -WallNormal);
	FVector Vel;
	FVector FaceDir;
	if (Wish.SizeSquared() < 0.04)
	{
		bWallVertical = false;                              // no input: slide down slowly
		Vel = FVector(0.0, 0.0, -WallSlideSpeed);
		FaceDir = -WallNormal;
	}
	else if (Into > 0.5)
	{
		bWallVertical = true;                               // pushing into the wall: straight up
		Vel = FVector::UpVector * CurrentWallSpeed;
		FaceDir = -WallNormal;
	}
	else
	{
		bWallVertical = false;                              // pushing along the wall: run sideways
		const FVector Along = FVector::VectorPlaneProject(Wish, WallNormal).GetSafeNormal2D();
		Vel = Along * CurrentWallSpeed + FVector(0.0, 0.0, -120.0);
		FaceDir = Along;
	}
	Vel -= WallNormal * 150.0;                              // stay glued to the wall
	Move->Velocity = Vel;
	if (!FaceDir.IsNearlyZero())
	{
		SetActorRotation(FRotator(0.0, FaceDir.Rotation().Yaw, 0.0));
	}

	if (Vel.Z <= 0.0)
	{
		FHitResult Floor;
		const double HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (GetWorld()->LineTraceSingleByChannel(Floor, Pos, Pos - FVector(0.0, 0.0, HalfHeight + 20.0), ECC_Visibility, Params))
		{
			State = EHeroState::Ground;
			WallRunCooldown = 0.35f;
			Move->SetMovementMode(MOVE_Walking);
		}
	}
}

void ANocturneHero::EndWallRun()
{
	State = EHeroState::Air;
	AirTime = 0.f;
	WallRunCooldown = 0.3f;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
}

void ANocturneHero::Vault()
{
	const FVector OverTheTop = -WallNormal;
	EndWallRun();
	GetCharacterMovement()->Velocity = FVector::UpVector * VaultUp + OverTheTop * VaultForward;
}

void ANocturneHero::WallJump()
{
	const FVector Away = WallNormal;
	EndWallRun();
	WallRunCooldown = 0.45f;
	GetCharacterMovement()->Velocity = Away * WallJumpOut + FVector::UpVector * WallJumpUp + GetMoveWorldDir() * 300.0;
}

// ============================================================================ dive and tricks

void ANocturneHero::TickDive(float Dt)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	bDiving = bDiveHeld && State == EHeroState::Air && Trick == EHeroTrick::None;
	// Tricks never touch gravity: a flip falls exactly as fast as a plain drop.
	Move->GravityScale = bDiving ? DiveGravityScale : DefaultGravityScale;
	if (bDiving)
	{
		Move->Velocity += GetCameraYawForward() * (DiveForwardAccel * Dt);
	}
}

EHeroTrick ANocturneHero::TrickFromInput() const
{
	if (FMath::Abs(MoveInput.Y) < 0.3 && FMath::Abs(MoveInput.X) < 0.3)
	{
		return EHeroTrick::Starfall;
	}
	if (FMath::Abs(MoveInput.Y) >= FMath::Abs(MoveInput.X))
	{
		return MoveInput.Y > 0.0 ? EHeroTrick::FrontFlip : EHeroTrick::BackFlip;
	}
	return MoveInput.X > 0.0 ? EHeroTrick::TwistRight : EHeroTrick::TwistLeft;
}

float ANocturneHero::TrickRate(EHeroTrick Which) const
{
	switch (Which)
	{
	case EHeroTrick::FrontFlip:
	case EHeroTrick::BackFlip: return FlipRate;
	case EHeroTrick::TwistLeft:
	case EHeroTrick::TwistRight: return TwistRate;
	case EHeroTrick::Starfall: return StarfallRate;
	default: return 0.f;
	}
}

void ANocturneHero::TickTricks(float Dt)
{
	if (State != EHeroState::Air)
	{
		return;
	}
	if (Trick == EHeroTrick::None)
	{
		if (bTrickHeld && AirTime > 0.12f)
		{
			StartTrick();
		}
		return;
	}

	const float Rate = TrickRate(Trick);
	if (bTrickHeld && !bSpinFinishing)
	{
		// Held: wind up to full speed and keep turning.
		SpinRate = FMath::FInterpConstantTo(SpinRate, Rate, Dt, SpinAcceleration);
	}
	else
	{
		if (!bSpinFinishing)
		{
			// Let go: commit to the turn in progress and come round to upright.
			bSpinFinishing = true;
			SpinGoal = FMath::CeilToFloat((SpinAngle - 25.f) / 360.f) * 360.f;
			if (SpinsBanked == 0)
			{
				SpinGoal = FMath::Max(SpinGoal, 360.f);     // a trick, once thrown, is at least one turn
			}
		}
		if (SpinAngle >= SpinGoal)
		{
			// Let go just past upright: settle back the last few degrees instead of going round again.
			SpinRate = 0.f;
			SpinAngle = FMath::FInterpTo(SpinAngle, SpinGoal, Dt, 16.f);
			if (SpinAngle - SpinGoal < 1.f)
			{
				EndTrick();
			}
			return;
		}
		// Opening out of the tuck slows the turn, but never so far that it stalls short.
		const float Left = SpinGoal - SpinAngle;
		const float Want = FMath::Clamp(Left * 5.5f, Rate * 0.3f, Rate);
		SpinRate = FMath::FInterpConstantTo(SpinRate, Want, Dt, SpinAcceleration);
	}
	SpinAngle += SpinRate * Dt;

	// Every whole turn scores the moment it comes round.
	while (Trick != EHeroTrick::None && SpinAngle >= (SpinsBanked + 1) * 360.f - 0.5f)
	{
		++SpinsBanked;
		ScoreTurn();
		if (bSpinFinishing && SpinAngle >= SpinGoal - 0.5f)
		{
			EndTrick();
		}
		else if (!bSpinFinishing && bTrickHeld && TrickFromInput() != Trick)
		{
			// Upright with the key still down and a new direction pressed: roll straight into the other trick.
			const float Carry = SpinRate;
			EndTrick();
			StartTrick();
			SpinRate = FMath::Min(Carry, TrickRate(Trick));
		}
	}
}

void ANocturneHero::StartTrick()
{
	Trick = TrickFromInput();
	SpinAngle = 0.f;
	SpinRate = TrickRate(Trick) * 0.35f;     // the throw that starts it
	SpinGoal = 360.f;
	SpinsBanked = 0;
	bSpinFinishing = false;
}

void ANocturneHero::ScoreTurn()
{
	const FTrickDef& Def = GTricks[static_cast<int32>(Trick)];
	++Combo;
	const int32 Points = Def.Points * Combo;
	StyleScore += Points;
	Momentum = FMath::Min(Momentum + 1, 3);
	Say(FString::Printf(TEXT("%s  +%d"), Def.Name, Points), 1.2f);
	PlayCue(TEXT("S_Trick"), 0.55f, 1.f + 0.06f * FMath::Min(Combo, 8));
}

void ANocturneHero::EndTrick()
{
	Trick = EHeroTrick::None;
	SpinAngle = 0.f;
	SpinRate = 0.f;
	SpinGoal = 0.f;
	SpinsBanked = 0;
	bSpinFinishing = false;
}

// ============================================================================ body animation

namespace
{
	// A damped spring on each angle: parts accelerate toward their goal, overshoot a little and settle,
	// which is what separates a moving body from a row of dials.
	void SpringAngle(double& Now, double& Vel, double Goal, float Dt, float Stiffness, float Damping)
	{
		const double Delta = FRotator::NormalizeAxis(Goal - Now);
		Vel += (Delta * Stiffness - Vel * Damping) * Dt;
		Now += Vel * Dt;
	}

	void SpringRot(FRotator& Now, FRotator& Vel, const FRotator& Goal, float Dt, float Stiffness)
	{
		const float Damping = 2.f * 0.66f * FMath::Sqrt(Stiffness);
		SpringAngle(Now.Pitch, Vel.Pitch, Goal.Pitch, Dt, Stiffness, Damping);
		SpringAngle(Now.Yaw, Vel.Yaw, Goal.Yaw, Dt, Stiffness, Damping);
		SpringAngle(Now.Roll, Vel.Roll, Goal.Roll, Dt, Stiffness, Damping);
	}
}

void ANocturneHero::PoseRunCycle(float Pace, float Amp)
{
	const float S = FMath::Sin(RunPhase);
	const float C = FMath::Cos(RunPhase);
	// Legs: the thigh swings; the knee folds while that leg comes forward, then opens to reach for the ground.
	PoseGoal[J_HipL] = Rot(S * Amp + 10.f * Pace);
	PoseGoal[J_HipR] = Rot(-S * Amp + 10.f * Pace);
	PoseGoal[J_KneeL] = Rot(-(10.f + 96.f * Pace * FMath::Square(FMath::Max(0.f, C))) - 14.f * Pace * FMath::Max(0.f, -S));
	PoseGoal[J_KneeR] = Rot(-(10.f + 96.f * Pace * FMath::Square(FMath::Max(0.f, -C))) - 14.f * Pace * FMath::Max(0.f, S));
	// Ankles: toes drop in recovery, the heel leads into the plant.
	FootGoal[0] = -32.f * Pace * FMath::Max(0.f, C) + 14.f * Pace * FMath::Max(0.f, S);
	FootGoal[1] = -32.f * Pace * FMath::Max(0.f, -C) + 14.f * Pace * FMath::Max(0.f, -S);
	// Arms drive against the legs, elbows closing as each hand comes up in front.
	const float ArmAmp = Amp * 0.9f;
	PoseGoal[J_ShL] = Rot(-S * ArmAmp - 4.f, 7.f);
	PoseGoal[J_ShR] = Rot(S * ArmAmp - 4.f, -7.f);
	PoseGoal[J_ElL] = Rot(35.f + 50.f * Pace - 22.f * Pace * S);
	PoseGoal[J_ElR] = Rot(35.f + 50.f * Pace + 22.f * Pace * S);
	// Shoulders turn against the hips, and the body rises twice a stride.
	ChestGoal.Yaw = -S * 11.f * Pace;
	PelvisGoal.Yaw = S * 6.f * Pace;
	PelvisGoal.Roll = C * 3.f * Pace;
	BobGoal = FMath::Abs(C) * 4.5f * Pace;
}

void ANocturneHero::PoseGround(float Dt, float Time)
{
	const float Speed2D = static_cast<float>(GetVelocity().Size2D());
	const float Pace = FMath::Clamp(Speed2D / FMath::Max(RunSpeed, 1.f), 0.f, 1.f);

	if (RollTimer > 0.f)
	{
		// Shoulder roll: a tight ball until the feet come back under.
		PoseGoal[J_HipL] = Rot(112.f, 8.f);   PoseGoal[J_HipR] = Rot(104.f, -8.f);
		PoseGoal[J_KneeL] = Rot(-128.f);      PoseGoal[J_KneeR] = Rot(-120.f);
		PoseGoal[J_ShL] = Rot(70.f, -18.f);   PoseGoal[J_ShR] = Rot(55.f, 18.f);
		PoseGoal[J_ElL] = Rot(100.f);         PoseGoal[J_ElR] = Rot(95.f);
		PoseGoal[J_Head] = Rot(-30.f);
		ChestGoal.Pitch = -36.f;
		PoseStiffness = 420.f;
		return;
	}

	if (Pace < 0.06f)
	{
		// Idle: breathing, and weight settling from one leg to the other.
		const float Breath = FMath::Sin(Time * 1.5f);
		const float Shift = FMath::Sin(Time * 0.45f);
		PoseGoal[J_ShL] = Rot(2.f + Breath * 1.5f, 8.f);   PoseGoal[J_ShR] = Rot(2.f + Breath * 1.5f, -8.f);
		PoseGoal[J_ElL] = Rot(14.f + Breath);              PoseGoal[J_ElR] = Rot(14.f - Breath);
		PoseGoal[J_HipL] = Rot(2.f + Shift * 2.f, 3.f);    PoseGoal[J_HipR] = Rot(2.f - Shift * 2.f, -3.f);
		PoseGoal[J_KneeL] = Rot(-4.f - FMath::Max(0.f, Shift) * 5.f);
		PoseGoal[J_KneeR] = Rot(-4.f - FMath::Max(0.f, -Shift) * 5.f);
		ChestGoal.Pitch = -2.f + Breath * 1.2f;
		PelvisGoal.Roll = Shift * 2.5f;
		ChestGoal.Roll = -Shift * 1.5f;
	}
	else
	{
		RunPhase += Dt * FMath::Clamp(Speed2D * 0.0185f, 6.5f, 26.f);
		PoseRunCycle(Pace, FMath::Lerp(20.f, 56.f, Pace));
		// Lean into the run, into any acceleration, and into the turn.
		const float Bank = FMath::Clamp(TurnRate * 0.07f, -16.f, 16.f) * Pace;
		LeanGoal = FRotator(-(4.f + 9.f * Pace) - FMath::Clamp(Surge * 0.004f, -10.f, 10.f), 0.f, Bank);
		ChestGoal.Pitch = -(3.f + 6.f * Pace);
		ChestGoal.Roll = Bank * 0.35f;
		PoseGoal[J_Head] = Rot((4.f + 9.f * Pace) * 0.6f);      // eyes stay level
	}

	// A landing is taken through the legs, arms out for balance.
	if (Crouch > 0.01f)
	{
		PoseGoal[J_HipL].Pitch += 72.f * Crouch;   PoseGoal[J_HipR].Pitch += 66.f * Crouch;
		PoseGoal[J_KneeL].Pitch -= 116.f * Crouch; PoseGoal[J_KneeR].Pitch -= 110.f * Crouch;
		PoseGoal[J_ShL].Pitch += 18.f * Crouch;    PoseGoal[J_ShL].Roll += 34.f * Crouch;
		PoseGoal[J_ShR].Pitch += 18.f * Crouch;    PoseGoal[J_ShR].Roll -= 34.f * Crouch;
		ChestGoal.Pitch -= 26.f * Crouch;
		FootGoal[0] += 24.f * Crouch;
		FootGoal[1] += 24.f * Crouch;
	}
}

void ANocturneHero::PoseWallRun(float Dt, float Time)
{
	RunPhase += Dt * FMath::Clamp(CurrentWallSpeed * 0.0185f, 9.f, 26.f);
	const float S = FMath::Sin(RunPhase);
	const float C = FMath::Cos(RunPhase);
	if (bWallVertical)
	{
		// Straight up the wall: hand over hand, knees driving high.
		PoseGoal[J_ShL] = Rot(150.f + 22.f * S, 10.f);   PoseGoal[J_ShR] = Rot(150.f - 22.f * S, -10.f);
		PoseGoal[J_ElL] = Rot(28.f - 20.f * S);          PoseGoal[J_ElR] = Rot(28.f + 20.f * S);
		PoseGoal[J_HipL] = Rot(52.f + 36.f * S);         PoseGoal[J_HipR] = Rot(52.f - 36.f * S);
		PoseGoal[J_KneeL] = Rot(-(58.f + 40.f * FMath::Max(0.f, C)));
		PoseGoal[J_KneeR] = Rot(-(58.f + 40.f * FMath::Max(0.f, -C)));
		PoseGoal[J_Head] = Rot(24.f);
		ChestGoal = FRotator(10.f, -S * 9.f, 0.f);
		FootGoal[0] = FootGoal[1] = 18.f;
	}
	else
	{
		// Along the wall: a full sprint, with the near hand trailing on the stone.
		PoseRunCycle(1.f, 52.f);
		const float Side = FVector::DotProduct(-WallNormal, GetActorRightVector()) > 0.0 ? 1.f : -1.f;     // +1: wall on the right
		const int32 Near = Side > 0.f ? J_ShR : J_ShL;
		const int32 NearElbow = Side > 0.f ? J_ElR : J_ElL;
		PoseGoal[Near] = Rot(18.f, -Side * 64.f);
		PoseGoal[NearElbow] = Rot(14.f);
		ChestGoal.Roll = -Side * 8.f;
		ChestGoal.Pitch = -8.f;
		PoseGoal[J_Head] = FRotator(4.f, -Side * 12.f, 0.f);
	}
	BobGoal = FMath::Abs(C) * 3.f;
}

void ANocturneHero::PoseSwing(float Time)
{
	const FVector Vel = GetVelocity();
	const FVector Travel = Vel.GetSafeNormal2D();
	const float Through = FMath::Clamp(static_cast<float>(FVector::DotProduct(GetActorLocation() - SwingAnchor, Travel)) / FMath::Max(RopeLength, 1.f) + 0.5f, 0.f, 1.f);
	// The legs hang back through the drop and whip through late, like a gymnast's tap on the bar.
	const float Kick = FMath::SmoothStep(0.25f, 0.9f, Through);
	const int32 Up = SwingSide > 0.f ? J_ShR : J_ShL;
	const int32 UpElbow = SwingSide > 0.f ? J_ElR : J_ElL;
	const int32 Free = SwingSide > 0.f ? J_ShL : J_ShR;
	const int32 FreeElbow = SwingSide > 0.f ? J_ElL : J_ElR;

	PoseGoal[Up] = Rot(176.f, SwingSide * 6.f);
	PoseGoal[UpElbow] = Rot(4.f);
	// The free arm trails, then throws forward for the next line near the top of the rise.
	const bool bReach = Through > 0.72f && bSwingHeld && Vel.Z > 0.0;
	PoseGoal[Free] = bReach ? Rot(148.f, SwingSide * 12.f) : Rot(FMath::Lerp(-58.f, 34.f, Through), SwingSide * 22.f);
	PoseGoal[FreeElbow] = Rot(bReach ? 12.f : FMath::Lerp(18.f, 48.f, Through));

	const float Lead = FMath::Lerp(-34.f, 74.f, Kick);
	PoseGoal[J_HipL] = Rot(Lead + 12.f, 4.f);
	PoseGoal[J_HipR] = Rot(Lead - 10.f, -4.f);
	PoseGoal[J_KneeL] = Rot(FMath::Lerp(-78.f, -8.f, Kick));
	PoseGoal[J_KneeR] = Rot(FMath::Lerp(-58.f, -22.f, Kick));
	FootGoal[0] = FootGoal[1] = -40.f;

	// Back arched while the legs trail, hollow as they come through; the chest opens toward the line.
	ChestGoal = FRotator(FMath::Lerp(14.f, -18.f, Kick), SwingSide * 9.f, -SwingSide * 6.f);
	PelvisGoal.Pitch = FMath::Lerp(6.f, -8.f, Kick);
	PoseGoal[J_Head] = Rot(FMath::Lerp(20.f, -12.f, Through));
	PoseStiffness = 210.f;
}

void ANocturneHero::PoseAir(float Time)
{
	const FVector Vel = GetVelocity();
	const float Rise = static_cast<float>(Vel.Z);
	if (bDiving)
	{
		// Head-first and narrow: arms swept back along the body, legs together, toes pointed.
		const float Flutter = FMath::Sin(Time * 11.f) * 3.f;
		PoseGoal[J_ShL] = Rot(-24.f, 10.f);           PoseGoal[J_ShR] = Rot(-24.f, -10.f);
		PoseGoal[J_ElL] = Rot(6.f);                   PoseGoal[J_ElR] = Rot(6.f);
		PoseGoal[J_HipL] = Rot(-4.f + Flutter, 3.f);  PoseGoal[J_HipR] = Rot(-4.f - Flutter, -3.f);
		PoseGoal[J_KneeL] = Rot(-5.f);                PoseGoal[J_KneeR] = Rot(-5.f);
		PoseGoal[J_Head] = Rot(24.f);
		ChestGoal.Pitch = 6.f;
		FootGoal[0] = FootGoal[1] = -52.f;
		PoseStiffness = 260.f;
		return;
	}

	if (Rise > 250.f)
	{
		// A leap: one knee drives up, the other leg extends behind, arms opposed.
		const bool bLeftLeads = FMath::Sin(RunPhase) > 0.f;
		const int32 LeadHip = bLeftLeads ? J_HipL : J_HipR, LeadKnee = bLeftLeads ? J_KneeL : J_KneeR;
		const int32 TrailHip = bLeftLeads ? J_HipR : J_HipL, TrailKnee = bLeftLeads ? J_KneeR : J_KneeL;
		const int32 FrontArm = bLeftLeads ? J_ShR : J_ShL, FrontElbow = bLeftLeads ? J_ElR : J_ElL;
		const int32 BackArm = bLeftLeads ? J_ShL : J_ShR, BackElbow = bLeftLeads ? J_ElL : J_ElR;
		const float Sign = bLeftLeads ? 1.f : -1.f;
		PoseGoal[LeadHip] = Rot(78.f);        PoseGoal[LeadKnee] = Rot(-106.f);
		PoseGoal[TrailHip] = Rot(-28.f);      PoseGoal[TrailKnee] = Rot(-22.f);
		PoseGoal[FrontArm] = Rot(96.f, -Sign * 10.f);   PoseGoal[FrontElbow] = Rot(42.f);
		PoseGoal[BackArm] = Rot(-46.f, Sign * 16.f);    PoseGoal[BackElbow] = Rot(24.f);
		ChestGoal = FRotator(-6.f, -Sign * 9.f, 0.f);
		FootGoal[0] = FootGoal[1] = -30.f;
		return;
	}

	const float Fall = FMath::Clamp(-Rise / 1800.f, 0.f, 1.f);
	const float TimeToGround = Rise < -1.f ? GroundBelow / -Rise : 100.f;
	if (TimeToGround < 0.32f && GroundBelow < 900.f)
	{
		// The ground is coming: legs reach for it, feet flexed, arms wide.
		PoseGoal[J_HipL] = Rot(16.f, 4.f);    PoseGoal[J_HipR] = Rot(6.f, -4.f);
		PoseGoal[J_KneeL] = Rot(-24.f);       PoseGoal[J_KneeR] = Rot(-20.f);
		PoseGoal[J_ShL] = Rot(10.f, 50.f);    PoseGoal[J_ShR] = Rot(10.f, -50.f);
		PoseGoal[J_ElL] = Rot(22.f);          PoseGoal[J_ElR] = Rot(22.f);
		ChestGoal.Pitch = -6.f;
		FootGoal[0] = FootGoal[1] = 12.f;
		PoseStiffness = 300.f;
		return;
	}

	// Falling: arms float up and out, legs tread the air, the body tips forward as the speed builds.
	const float Tread = FMath::Sin(Time * 5.2f) * Fall;
	const float Tread2 = FMath::Sin(Time * 5.2f + 1.3f) * Fall;
	PoseGoal[J_ShL] = Rot(-12.f + Tread * 6.f, 56.f + 32.f * Fall);
	PoseGoal[J_ShR] = Rot(-12.f - Tread * 6.f, -(56.f + 32.f * Fall));
	PoseGoal[J_ElL] = Rot(30.f + Tread2 * 8.f);   PoseGoal[J_ElR] = Rot(30.f - Tread2 * 8.f);
	PoseGoal[J_HipL] = Rot(26.f + Tread * 16.f, 5.f);
	PoseGoal[J_HipR] = Rot(-2.f - Tread * 16.f, -5.f);
	PoseGoal[J_KneeL] = Rot(-52.f - Tread2 * 14.f);
	PoseGoal[J_KneeR] = Rot(-38.f + Tread2 * 14.f);
	PoseGoal[J_Head] = Rot(-14.f * Fall);
	ChestGoal.Pitch = -8.f * Fall;
	LeanGoal = Rot(-9.f * Fall);
	FootGoal[0] = FootGoal[1] = -24.f;
	PoseStiffness = 170.f;
}

void ANocturneHero::PoseTrick(float Time)
{
	PoseStiffness = 430.f;
	if (Trick == EHeroTrick::FrontFlip || Trick == EHeroTrick::BackFlip)
	{
		// Tight while turning; opening out, arms overhead, for the last third of the final turn.
		const float Tuck = bSpinFinishing ? FMath::Clamp((SpinGoal - SpinAngle) / 120.f, 0.f, 1.f) : FMath::Clamp(SpinAngle / 50.f, 0.25f, 1.f);
		const bool bBack = Trick == EHeroTrick::BackFlip;
		PoseGoal[J_HipL] = Rot(118.f * Tuck, 6.f);    PoseGoal[J_HipR] = Rot(118.f * Tuck, -6.f);
		PoseGoal[J_KneeL] = Rot(-132.f * Tuck - 6.f); PoseGoal[J_KneeR] = Rot(-132.f * Tuck - 6.f);
		PoseGoal[J_ShL] = Rot(FMath::Lerp(166.f, 62.f, Tuck), -14.f * Tuck);
		PoseGoal[J_ShR] = Rot(FMath::Lerp(166.f, 62.f, Tuck), 14.f * Tuck);
		PoseGoal[J_ElL] = Rot(100.f * Tuck + 5.f);    PoseGoal[J_ElR] = Rot(100.f * Tuck + 5.f);
		PoseGoal[J_Head] = Rot(FMath::Lerp(bBack ? 20.f : 0.f, -24.f, Tuck));
		ChestGoal.Pitch = FMath::Lerp(bBack ? 14.f : -4.f, -38.f, Tuck);
		FootGoal[0] = FootGoal[1] = -36.f;
	}
	else if (Trick == EHeroTrick::TwistLeft || Trick == EHeroTrick::TwistRight)
	{
		// Layout twist: a straight line from head to pointed toes, arms wrapped across the chest, head spotting the turn.
		const float Dir = Trick == EHeroTrick::TwistRight ? 1.f : -1.f;
		PoseGoal[J_ShL] = Rot(48.f, -38.f);   PoseGoal[J_ShR] = Rot(48.f, 38.f);
		PoseGoal[J_ElL] = Rot(118.f);         PoseGoal[J_ElR] = Rot(118.f);
		PoseGoal[J_HipL] = Rot(2.f, 2.f);     PoseGoal[J_HipR] = Rot(2.f, -2.f);
		PoseGoal[J_KneeL] = Rot(-4.f);        PoseGoal[J_KneeR] = Rot(-4.f);
		PoseGoal[J_Head] = FRotator(0.f, Dir * 30.f, 0.f);
		ChestGoal.Yaw = Dir * 12.f;
		FootGoal[0] = FootGoal[1] = -46.f;
	}
	else
	{
		// Starfall: spread-eagle and face down, back arched.
		PoseGoal[J_ShL] = Rot(0.f, 105.f);    PoseGoal[J_ShR] = Rot(0.f, -105.f);
		PoseGoal[J_ElL] = Rot(12.f);          PoseGoal[J_ElR] = Rot(12.f);
		PoseGoal[J_HipL] = Rot(-12.f, 32.f);  PoseGoal[J_HipR] = Rot(-12.f, -32.f);
		PoseGoal[J_KneeL] = Rot(-28.f);       PoseGoal[J_KneeR] = Rot(-28.f);
		PoseGoal[J_Head] = Rot(26.f);
		ChestGoal.Pitch = 12.f;
		LeanGoal = Rot(-78.f);
		FootGoal[0] = FootGoal[1] = -40.f;
		PoseStiffness = 200.f;
	}
}

void ANocturneHero::UpdatePose(float DeltaSeconds)
{
	const float Dt = FMath::Clamp(DeltaSeconds, 0.0001f, 1.f / 30.f);
	const FVector Vel = GetVelocity();
	const float Time = GetWorld()->GetTimeSeconds();

	// What the body is going through: how fast it is turning, and how hard it is accelerating forward.
	const float Yaw = static_cast<float>(GetActorRotation().Yaw);
	TurnRate = FMath::FInterpTo(TurnRate, FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / Dt, Dt, 8.f);
	LastYaw = Yaw;
	Surge = FMath::FInterpTo(Surge, static_cast<float>(FVector::DotProduct(Vel - LastVel, GetActorForwardVector())) / Dt, Dt, 6.f);
	LastVel = Vel;

	// How far down the ground is, so the legs can reach for it before a landing.
	GroundBelow = 100000.f;
	if (State == EHeroState::Air && Vel.Z < 0.0)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(FName(TEXT("HeroGround")), false, this);
		const FVector Start = GetActorLocation();
		if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0.0, 0.0, 1500.0), ECC_Visibility, Params))
		{
			GroundBelow = FMath::Max(0.f, Hit.Distance - GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		}
	}

	for (FRotator& Goal : PoseGoal)
	{
		Goal = FRotator::ZeroRotator;
	}
	LeanGoal = ChestGoal = PelvisGoal = FRotator::ZeroRotator;
	FootGoal[0] = FootGoal[1] = 0.f;
	BobGoal = 0.f;
	PoseStiffness = 240.f;
	RollTimer = FMath::Max(0.f, RollTimer - Dt);

	bool bFreeHead = false;
	if (Trick != EHeroTrick::None)
	{
		PoseTrick(Time);
	}
	else
	{
		switch (State)
		{
		case EHeroState::Swing: PoseSwing(Time); break;
		case EHeroState::Ground: PoseGround(Dt, Time); bFreeHead = RollTimer <= 0.f; break;
		case EHeroState::WallRun: PoseWallRun(Dt, Time); break;
		default: PoseAir(Time); bFreeHead = !bDiving; break;
		}
	}

	// The head turns to where the player is looking, and the chest follows a little.
	if (bFreeHead)
	{
		FRotator Look = (GetControlRotation() - GetActorRotation()).GetNormalized();
		if (bWardrobe)
		{
			// Trying something on: look into the camera, as into a mirror, instead of where the camera looks.
			Look = FRotator(-Look.Pitch, Look.Yaw + 180.0, 0.0).GetNormalized();
		}
		const float LookYaw = FMath::Clamp(static_cast<float>(Look.Yaw), -70.f, 70.f);
		PoseGoal[J_Head].Yaw += LookYaw * 0.7f;
		PoseGoal[J_Head].Pitch += FMath::Clamp(static_cast<float>(Look.Pitch), -35.f, 35.f) * 0.45f;
		ChestGoal.Yaw += LookYaw * 0.22f;
	}

	// Coat tails stream behind with speed.
	const float SpeedN = FMath::Clamp(static_cast<float>(Vel.Size()) / 3000.f, 0.f, 1.f);
	PoseGoal[J_Tail] = Rot(-(8.f + 70.f * SpeedN) + FMath::Sin(Time * 15.f) * 7.f * SpeedN);

	// Landing: the legs give, then push back up.
	CrouchVel += (-Crouch * 130.f - CrouchVel * 15.f) * Dt;
	Crouch = FMath::Clamp(Crouch + CrouchVel * Dt, 0.f, 1.f);
	if (Crouch <= 0.f && CrouchVel < 0.f)
	{
		CrouchVel = 0.f;
	}

	for (int32 Index = 0; Index < J_Num; ++Index)
	{
		SpringRot(PoseNow[Index], PoseVel[Index], PoseGoal[Index], Dt, PoseStiffness);
		Joints[Index]->SetRelativeRotation(PoseNow[Index]);
	}
	SpringRot(LeanNow, LeanVel, LeanGoal, Dt, 110.f);
	SpringRot(ChestNow, ChestVel, ChestGoal, Dt, PoseStiffness * 0.8f);
	SpringRot(PelvisNow, PelvisVel, PelvisGoal, Dt, PoseStiffness * 0.8f);
	FootNow[0] = FMath::FInterpTo(FootNow[0], FootGoal[0], Dt, 16.f);
	FootNow[1] = FMath::FInterpTo(FootNow[1], FootGoal[1], Dt, 16.f);
	Bob = FMath::FInterpTo(Bob, BobGoal, Dt, 20.f);
}

void ANocturneHero::UpdateRig()
{
	// The rigged model takes the jointed body's pose, and adds what that body lacks: a pelvis and a spine that
	// bend and twist, a neck, and ankles. Each bone is turned from its rest pose by a rotation in the body's own frame.
	const FQuat RootInverse = VisualRoot->GetComponentQuat().Inverse();
	const FQuat OffsetInverse = RigOffset.Inverse();
	auto Turn = [&](FName Bone, const FQuat& BodyTurn, const FQuat& Rest)
	{
		if (!Bone.IsNone())
		{
			RigMesh->SetBoneRotationByName(Bone, (OffsetInverse * BodyTurn * RigOffset * Rest).Rotator(), EBoneSpaces::ComponentSpace);
		}
	};

	const FQuat Pelvis(PelvisNow);
	const FQuat Chest(ChestNow);
	Turn(PelvisBone, Pelvis, PelvisRef);
	static const float Share[3] = { 0.3f, 0.65f, 1.f };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Turn(SpineBones[Index], Pelvis * FQuat::Slerp(FQuat::Identity, Chest, Share[Index]), SpineRef[Index]);
	}
	const FQuat Upper = Pelvis * Chest;      // everything hung from the shoulders rides on this

	// Parents first.
	static const int32 Order[] = { J_Head, J_ShL, J_ElL, J_ShR, J_ElR, J_HipL, J_KneeL, J_HipR, J_KneeR };
	for (const int32 Joint : Order)
	{
		if (RigBones[Joint].IsNone())
		{
			continue;
		}
		FQuat Local = RootInverse * Joints[Joint]->GetComponentQuat();
		if (Joint == J_Head)
		{
			Turn(NeckBone, Upper * FQuat::Slerp(FQuat::Identity, Local, 0.4f), NeckRef);
		}
		if (Joint <= J_ElR)
		{
			Local = Upper * Local;
		}
		Turn(RigBones[Joint], Local * RigFix[Joint], RigRef[Joint]);
	}
	// Ankles: each foot follows its shin, then points or flexes.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Knee = Side == 0 ? J_KneeL : J_KneeR;
		if (!RigBones[Knee].IsNone())
		{
			const FQuat Shin = RootInverse * Joints[Knee]->GetComponentQuat();
			Turn(FootBones[Side], Shin * FQuat(Rot(FootNow[Side])) * RigFix[Knee], FootRef[Side]);
		}
	}
}

void ANocturneHero::UpdateVisuals(float Dt)
{
	const FVector Vel = GetVelocity();
	const FVector VelDir = Vel.GetSafeNormal();
	FQuat Target = GetActorQuat();

	if (Trick == EHeroTrick::None)
	{
		switch (State)
		{
		case EHeroState::Swing:
		{
			// The body hangs along the line and faces the direction of travel.
			const FVector Up = (SwingAnchor - GetActorLocation()).GetSafeNormal();
			FVector Fwd = FVector::VectorPlaneProject(Vel, Up).GetSafeNormal();
			if (Fwd.IsNearlyZero()) { Fwd = GetActorForwardVector(); }
			Target = FRotationMatrix::MakeFromZX(Up, Fwd).ToQuat();
			break;
		}
		case EHeroState::WallRun:
		{
			// Lean off the wall with feet planted on it.
			const FVector Up = (WallNormal * (bWallVertical ? 0.5 : 0.6) + FVector::UpVector).GetSafeNormal();
			const FVector Fwd = bWallVertical ? FVector::UpVector : GetActorForwardVector();
			Target = FRotationMatrix::MakeFromZX(Up, Fwd).ToQuat();
			break;
		}
		case EHeroState::Air:
			if (bDiving && !VelDir.IsNearlyZero())
			{
				Target = FRotationMatrix::MakeFromZX(VelDir, GetActorForwardVector()).ToQuat();   // head leads
			}
			break;
		default:
			break;
		}
	}
	VisualQuat = FQuat::Slerp(VisualQuat, Target, FMath::Clamp(Dt * 10.f, 0.f, 1.f));

	// Trick rotation, in the body's own frame. The angle is the real, accumulated turn, not a canned clip.
	FQuat Spin = FQuat::Identity;
	switch (Trick)
	{
	case EHeroTrick::FrontFlip: Spin = FQuat(FVector::RightVector, FMath::DegreesToRadians(SpinAngle)); break;
	case EHeroTrick::BackFlip: Spin = FQuat(FVector::RightVector, -FMath::DegreesToRadians(SpinAngle)); break;
	case EHeroTrick::TwistLeft: Spin = FQuat(FVector::UpVector, -FMath::DegreesToRadians(SpinAngle)); break;
	case EHeroTrick::TwistRight: Spin = FQuat(FVector::UpVector, FMath::DegreesToRadians(SpinAngle)); break;
	case EHeroTrick::Starfall: Spin = FQuat(FVector::UpVector, FMath::DegreesToRadians(SpinAngle)); break;
	default: break;
	}
	float Sink = 36.f * Crouch;
	if (RollTimer > 0.f && RollLength > 0.f)
	{
		// The roll out of a hard landing: once over the shoulder, low to the ground.
		const float Alpha = 1.f - RollTimer / RollLength;
		const float Eased = Alpha * Alpha * (3.f - 2.f * Alpha);
		Spin = FQuat(FVector::RightVector, FMath::DegreesToRadians(360.f * Eased));
		Sink = FMath::Max(Sink, 40.f * FMath::Sin(Alpha * PI));
	}
	VisualRoot->SetWorldRotation(VisualQuat * Spin * FQuat(LeanNow));
	VisualRoot->SetRelativeLocation(FVector(0.f, 0.f, 5.f + Bob - Sink));
}

void ANocturneHero::UpdateWebLine(float Dt)
{
	if (State != EHeroState::Swing)
	{
		if (WebLine->IsVisible())
		{
			WebLine->SetVisibility(false);
		}
		return;
	}
	// The line shoots out over a tenth of a second, then stays taut from the raised hand.
	WebShoot = FMath::Min(1.f, WebShoot + Dt / 0.1f);
	const USceneComponent* Elbow = Joints[SwingSide > 0.f ? J_ElR : J_ElL];
	FVector Hand = Elbow->GetComponentLocation() - Elbow->GetUpVector() * 30.0;
	const FName HandBone = HandBones[SwingSide > 0.f ? 1 : 0];
	if (bUseRig && bRigReady && !HandBone.IsNone())
	{
		Hand = RigMesh->GetBoneLocationByName(HandBone, EBoneSpaces::WorldSpace);     // the rigged model's own hand
	}
	const FVector Span = (SwingAnchor - Hand) * WebShoot;
	const double Length = Span.Size();
	if (Length < 1.0)
	{
		return;
	}
	WebLine->SetWorldLocationAndRotation(Hand + Span * 0.5, FRotationMatrix::MakeFromZ(Span / Length).Rotator());
	WebLine->SetWorldScale3D(FVector(0.022, 0.022, Length / 100.0));
	if (!WebLine->IsVisible())
	{
		WebLine->SetVisibility(true);
	}
}

void ANocturneHero::UpdateCamera(float Dt)
{
	// Wider and further back as speed builds.
	const float T = FMath::Clamp((GetSpeed() - 800.f) / 6500.f, 0.f, 1.f);
	float WantFOV = BaseFOV + SpeedFOVBonus * T;
	float WantArm = BaseArmLength + SpeedArmBonus * T;
	WardrobeFade = FMath::FInterpTo(WardrobeFade, bWardrobe ? 1.f : 0.f, Dt, 9.f);
	if (bWardrobe)
	{
		// Come round to a three-quarter view of the front, close in, then leave the mouse free to look.
		WantFOV = BaseFOV - 26.f;
		WantArm = 390.f;
		if (WardrobeTurn > 0.f && Controller)
		{
			WardrobeTurn -= Dt;
			const FRotator Want(-4.0, GetActorRotation().Yaw + 180.0 - 26.0, 0.0);
			Controller->SetControlRotation(FMath::RInterpTo(Controller->GetControlRotation(), Want, Dt, 6.5f));
		}
	}
	else if (WardrobeBack > 0.f && Controller)
	{
		// Done: the camera goes back behind the hero, to where it was looking before.
		WardrobeBack -= Dt;
		Controller->SetControlRotation(FMath::RInterpTo(Controller->GetControlRotation(), WardrobeLook, Dt, 7.f));
	}
	FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, WantFOV, Dt, bWardrobe ? 6.f : 3.f));
	CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, WantArm, Dt, bWardrobe ? 6.f : 2.5f);
	// In the wardrobe the camera drops, so the whole figure stands clear above the panel along the bottom of the screen.
	CameraBoom->SocketOffset.Z = FMath::FInterpTo(CameraBoom->SocketOffset.Z, bWardrobe ? -26.0 : 75.0, Dt, 6.f);
}
