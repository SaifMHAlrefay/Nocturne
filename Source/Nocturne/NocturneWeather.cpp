#include "NocturneWeather.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NocturneAssets.h"
#include "Sound/SoundBase.h"
#include "UObject/UnrealType.h"

namespace
{
	struct FWeatherPreset { float Rain, Fog, Wind, StrikesPerMinute, Wet; };
	const FWeatherPreset GPresets[3] =
	{
		{ 0.40f, 0.028f, 0.3f, 0.f, 1.0f },    // Drizzle
		{ 1.00f, 0.040f, 1.0f, 5.f, 1.0f },    // Storm
		{ 0.06f, 0.075f, 0.1f, 0.f, 0.75f },   // Fog
	};
	// Drizzle -> Storm -> Drizzle -> Fog -> ...
	const ENocturneWeather GCycle[4] = { ENocturneWeather::Drizzle, ENocturneWeather::Storm, ENocturneWeather::Drizzle, ENocturneWeather::Fog };

	const float GShellRadius[3] = { 300.f, 700.f, 1500.f };
	const float GShellColumns[3] = { 314.f, 520.f, 800.f };
	// How far the rain has fallen, in the rain material's own units. Added up frame by frame so that a change in
	// fall speed changes how fast the streaks move from here on, instead of shifting the whole pattern at once.
	float GRainPhase = 0.f;
	constexpr float GShellHalfHeight = 1000.f;

	// Sets a post-process value by name, so a setting that a given engine version lacks is skipped instead of breaking the build.
	void SetPostFloat(FPostProcessSettings& S, const TCHAR* Name, float Value)
	{
		UScriptStruct* Struct = FPostProcessSettings::StaticStruct();
		FFloatProperty* Number = FindFProperty<FFloatProperty>(Struct, FName(Name));
		FBoolProperty* Flag = FindFProperty<FBoolProperty>(Struct, FName(*FString::Printf(TEXT("bOverride_%s"), Name)));
		if (Number && Flag)
		{
			Number->SetPropertyValue_InContainer(&S, Value);
			Flag->SetPropertyValue_InContainer(&S, true);
		}
	}
}

ANocturneWeather::ANocturneWeather()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Sky = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Sky"));
	Sky->SetupAttachment(Root);
	Sky->RayleighScattering = SkyTint;
	Sky->SkyLuminanceFactor = FLinearColor(SkyBrightness, SkyBrightness, SkyBrightness);

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(Root);
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->Intensity = MoonLux;
	Moon->SetRelativeRotation(FRotator(-34.f, 215.f, 0.f));
	Moon->ForwardShadingPriority = 1;      // the moon, not the lightning, is the light that fog and rain take their cue from
	Moon->CloudScatteredLuminanceScale = FLinearColor(CloudBrightness, CloudBrightness, CloudBrightness);

	Flash = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Lightning"));
	Flash->SetupAttachment(Root);
	Flash->SetMobility(EComponentMobility::Movable);
	Flash->Intensity = 0.f;
	Flash->CastShadows = false;
	Flash->bAtmosphereSunLight = false;
	Flash->SetRelativeRotation(FRotator(-55.f, 40.f, 0.f));

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->Intensity = SkyLightIntensity;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(Root);
	Fog->FogDensity = FogDensity;
	Fog->FogHeightFalloff = 0.08f;
	Fog->FogMaxOpacity = 0.92f;
	Fog->bEnableVolumetricFog = true;
	Fog->VolumetricFogScatteringDistribution = 0.78f;
	Fog->VolumetricFogExtinctionScale = 1.2f;
	Fog->VolumetricFogDistance = 16000.f;
	// A second, low layer: mist that pools in the streets under the taller haze.
	Fog->SecondFogData.FogDensity = GroundMist;
	Fog->SecondFogData.FogHeightFalloff = 0.45f;
	Fog->SecondFogData.FogHeightOffset = 0.f;

	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(Root);

	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Grade"));
	Post->SetupAttachment(Root);
	Post->bUnbound = true;

	MoonDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MoonDisc"));
	MoonDisc->SetupAttachment(Root);
	MoonDisc->SetUsingAbsoluteLocation(true);
	MoonDisc->SetUsingAbsoluteScale(true);
	MoonDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MoonDisc->SetCastShadow(false);

	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Shell = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("RainShell%d"), Index));
		Shell->SetupAttachment(Root);
		Shell->SetUsingAbsoluteLocation(true);
		Shell->SetUsingAbsoluteRotation(true);
		Shell->SetUsingAbsoluteScale(true);
		Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shell->SetCastShadow(false);
		Shell->SetVisibility(false);
		RainShells.Add(Shell);
	}

	auto MakeAudio = [this](const TCHAR* AudioName)
	{
		UAudioComponent* Audio = CreateDefaultSubobject<UAudioComponent>(AudioName);
		Audio->SetupAttachment(Root);
		Audio->bAutoActivate = false;
		Audio->bAllowSpatialization = false;
		Audio->bIsUISound = false;
		return Audio;
	};
	RainAudio = MakeAudio(TEXT("RainAudio"));
	WindAudio = MakeAudio(TEXT("WindAudio"));
	DownpourAudio = MakeAudio(TEXT("DownpourAudio"));
	MusicAudio = MakeAudio(TEXT("MusicAudio"));
}

const TCHAR* ANocturneWeather::GetStateName() const
{
	switch (State)
	{
	case ENocturneWeather::Storm: return TEXT("THUNDERSTORM");
	case ENocturneWeather::Fog: return TEXT("FOG");
	default: return TEXT("DRIZZLE");
	}
}

void ANocturneWeather::BeginPlay()
{
	Super::BeginPlay();

	Assets = UNocturneAssets::Get(this);
	if (!Assets)
	{
		return;
	}
	const float Kit = Assets->KitScale();

	Fog->SetVolumetricFogAlbedo(FColor(205, 220, 255));
	Flash->SetLightColor(FLinearColor(0.8f, 0.87f, 1.0f));
	ApplyLook();

	// The moon: a bright disc far along the moonlight direction.
	if (UStaticMesh* Sphere = Assets->Shape(TEXT("Sphere")))
	{
		MoonDisc->SetStaticMesh(Sphere);
		MoonDisc->SetMaterial(0, Assets->Mat(TEXT("Moon")));
		MoonDisc->SetWorldScale3D(FVector(MoonSize));
	}

	// Rain: three nested shells of falling streaks that travel with the camera.
	const bool bRainMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Nocturne/Materials/M_Rain.M_Rain")) != nullptr;
	UStaticMesh* ShellMesh = Assets->Mesh(TEXT("SM_RainShell"));
	if (bRainMaterial && ShellMesh)
	{
		for (int32 Index = 0; Index < RainShells.Num(); ++Index)
		{
			UMaterialInstanceDynamic* Mat = Assets->UniqueMat(TEXT("Rain"));
			if (!Mat)
			{
				continue;
			}
			Mat->SetScalarParameterValue(TEXT("Columns"), GShellColumns[Index]);
			RainMats.Add(Mat);
			UStaticMeshComponent* Shell = RainShells[Index];
			Shell->SetStaticMesh(ShellMesh);
			Shell->SetMaterial(0, Mat);
			Shell->SetWorldScale3D(FVector(GShellRadius[Index] / 100.f * Kit, GShellRadius[Index] / 100.f * Kit, GShellHalfHeight / 100.f * Kit));
			Shell->SetVisibility(true);
		}
	}

	RainAudio->SetSound(Assets->Sound(TEXT("S_RainLoop")));
	WindAudio->SetSound(Assets->Sound(TEXT("S_WindLoop")));
	DownpourAudio->SetSound(Assets->Sound(TEXT("S_DownpourLoop")));
	MusicAudio->SetSound(Assets->Sound(TEXT("S_JazzLoop")));
	StateTimer = FMath::FRandRange(45.f, 75.f);
}

void ANocturneWeather::ApplyLook()
{
	Moon->SetIntensity(MoonLux);
	Moon->SetLightColor(MoonColor);
	Fog->SetFogInscatteringColor(FogColor);
	if (!Sky->RayleighScattering.Equals(SkyTint))
	{
		Sky->SetRayleighScattering(SkyTint);
	}
	const FLinearColor SkyDim(SkyBrightness, SkyBrightness, SkyBrightness);
	if (!Sky->SkyLuminanceFactor.Equals(SkyDim))
	{
		Sky->SetSkyLuminanceFactor(SkyDim);
	}
	const FLinearColor CloudDim(CloudBrightness, CloudBrightness, CloudBrightness);
	if (!Moon->CloudScatteredLuminanceScale.Equals(CloudDim))
	{
		Moon->CloudScatteredLuminanceScale = CloudDim;
		Moon->MarkRenderStateDirty();
	}
	if (!FMath::IsNearlyEqual(Fog->SecondFogData.FogDensity, GroundMist))
	{
		Fog->SecondFogData.FogDensity = GroundMist;
		Fog->MarkRenderStateDirty();
	}
	ApplyPost();
}

void ANocturneWeather::ApplyPost()
{
	FPostProcessSettings& S = Post->Settings;
	// Exposure: held in a narrow band so lit windows, lamps and neon stay bright against a wall that stays dark.
	S.bOverride_AutoExposureMethod = true;        S.AutoExposureMethod = AEM_Histogram;
	S.bOverride_AutoExposureMinBrightness = true; S.AutoExposureMinBrightness = ExposureMinEV;
	S.bOverride_AutoExposureMaxBrightness = true; S.AutoExposureMaxBrightness = FMath::Max(ExposureMinEV, ExposureMaxEV);
	S.bOverride_AutoExposureBias = true;          S.AutoExposureBias = ExposureBias;
	S.bOverride_AutoExposureSpeedUp = true;       S.AutoExposureSpeedUp = 2.f;
	S.bOverride_AutoExposureSpeedDown = true;     S.AutoExposureSpeedDown = 1.f;
	SetPostFloat(S, TEXT("LocalExposureHighlightContrastScale"), 0.8f);
	SetPostFloat(S, TEXT("LocalExposureShadowContrastScale"), 0.85f);

	S.bOverride_BloomIntensity = true;            S.BloomIntensity = BloomIntensity;
	S.bOverride_LensFlareIntensity = true;        S.LensFlareIntensity = 0.25f;
	S.bOverride_VignetteIntensity = true;         S.VignetteIntensity = Vignette;
	S.bOverride_FilmGrainIntensity = true;        S.FilmGrainIntensity = FilmGrain;
	S.bOverride_SceneFringeIntensity = true;      S.SceneFringeIntensity = 0.3f;
	S.bOverride_MotionBlurAmount = true;          S.MotionBlurAmount = 0.6f;

	// Grade: a noir split tone, with a soft filmic toe so the blacks roll off instead of crushing.
	const double T = SplitTone;
	S.bOverride_ColorSaturation = true;           S.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.0);
	S.bOverride_ColorContrast = true;             S.ColorContrast = FVector4(Contrast, Contrast, Contrast, 1.0);
	S.bOverride_ColorGain = true;                 S.ColorGain = FVector4(1.0, 1.0, 1.0, 1.0);
	S.bOverride_ColorGainShadows = true;          S.ColorGainShadows = FVector4(1.0 - 0.14 * T, 1.0 + 0.02 * T, 1.0 + 0.12 * T, 1.0);
	S.bOverride_ColorGainHighlights = true;       S.ColorGainHighlights = FVector4(1.0 + 0.07 * T, 1.0, 1.0 - 0.09 * T, 1.0);
	S.bOverride_ColorSaturationShadows = true;    S.ColorSaturationShadows = FVector4(0.9, 0.9, 0.9, 1.0);
	S.bOverride_FilmToe = true;                   S.FilmToe = 0.6f;
	S.bOverride_FilmSlope = true;                 S.FilmSlope = 0.9f;
	S.bOverride_WhiteTemp = true;                 S.WhiteTemp = 6300.f;
}

void ANocturneWeather::KeepLooping(UAudioComponent* Audio)
{
	if (Audio && Audio->Sound && !Audio->IsPlaying())
	{
		Audio->Play();
	}
}

void ANocturneWeather::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Assets)
	{
		return;
	}

	// ---- weather state machine
	StateTimer -= DeltaSeconds;
	if (StateTimer <= 0.f)
	{
		StateStep = (StateStep + 1) % static_cast<int32>(UE_ARRAY_COUNT(GCycle));
		State = GCycle[StateStep];
		StateTimer = FMath::FRandRange(MinStateSeconds, MaxStateSeconds);
		WindDir = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
		if (WindDir.IsNearlyZero()) { WindDir = FVector(1.0, 0.0, 0.0); }
	}
	const FWeatherPreset& Target = GPresets[static_cast<int32>(State)];
	Rain = FMath::FInterpTo(Rain, Target.Rain, DeltaSeconds, BlendSpeed);
	FogDensity = FMath::FInterpTo(FogDensity, Target.Fog, DeltaSeconds, BlendSpeed);
	Wind = FMath::FInterpTo(Wind, Target.Wind, DeltaSeconds, BlendSpeed);
	Wetness = FMath::FInterpTo(Wetness, Target.Wet, DeltaSeconds, BlendSpeed * 0.3f);
	LightningRate = Target.StrikesPerMinute * FMath::Clamp((Rain - 0.6f) / 0.3f, 0.f, 1.f);

	Fog->SetFogDensity(FogDensity * FogScale);

	FVector View = LastView;
	FVector MoonDir = Moon->GetForwardVector();
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		View = Camera->GetCameraLocation();
	}
	MoonDisc->SetWorldLocation(View - MoonDir * MoonDistance);

	UpdateRain(View, DeltaSeconds);
	UpdateLightning(DeltaSeconds);
	UpdateSound(View, DeltaSeconds);
	LastView = View;

	// Push wetness and rain strength into every material a few times a second.
	GlobalTimer -= DeltaSeconds;
	if (GlobalTimer <= 0.f)
	{
		GlobalTimer = 0.25f;
		Assets->SetGlobal(TEXT("Wetness"), Wetness);
		Assets->SetGlobal(TEXT("RainIntensity"), Rain);
		ApplyLook();    // cheap, and it lets the look be tuned live from the Details panel
	}
}

void ANocturneWeather::UpdateRain(const FVector& View, float DeltaSeconds)
{
	if (RainMats.Num() == 0)
	{
		return;
	}
	// Streaks lean with the wind and against the camera's own motion, so speed reads in the rain.
	const FVector CameraVelocity = DeltaSeconds > KINDA_SMALL_NUMBER ? (View - LastView) / DeltaSeconds : FVector::ZeroVector;
	const FVector RainVelocity = WindDir * (Wind * 350.0) + FVector(0.0, 0.0, -950.0);
	FVector Relative = RainVelocity - CameraVelocity.GetClampedToMaxSize(4000.0) * 0.5;
	if (Relative.Z > -200.0) { Relative.Z = -200.0; }
	const FRotator Lean = FRotationMatrix::MakeFromZ(-Relative.GetSafeNormal()).Rotator();
	const float Speed = static_cast<float>(Relative.Size() / 100.0);
	GRainPhase = FMath::Fmod(GRainPhase + Speed * DeltaSeconds, 4096.f);

	for (int32 Index = 0; Index < RainShells.Num(); ++Index)
	{
		RainShells[Index]->SetWorldLocationAndRotation(View, Lean);
	}
	for (UMaterialInstanceDynamic* Mat : RainMats)
	{
		Mat->SetScalarParameterValue(TEXT("Intensity"), Rain);
		Mat->SetScalarParameterValue(TEXT("Phase"), GRainPhase);
		Mat->SetScalarParameterValue(TEXT("Brightness"), RainBrightness + FlashNow * 6.f);
	}
}

void ANocturneWeather::UpdateLightning(float DeltaSeconds)
{
	if (LightningRate > 0.01f)
	{
		NextStrike -= DeltaSeconds;
		if (NextStrike <= 0.f)
		{
			NextStrike = (60.f / LightningRate) * FMath::FRandRange(0.4f, 1.6f);
			FlashTime = 0.f;
			const float Distance = FMath::FRandRange(0.f, 1.f);
			ThunderDelay = 0.35f + Distance * 2.6f;
			ThunderGain = FMath::Lerp(1.f, 0.45f, Distance);
			Flash->SetWorldRotation(FRotator(FMath::FRandRange(-70.f, -35.f), FMath::FRandRange(0.f, 360.f), 0.f));
		}
	}

	FlashNow = 0.f;
	if (FlashTime >= 0.f)
	{
		FlashTime += DeltaSeconds;
		auto Pulse = [](float T, float Start, float Length) { const float X = (T - Start) / Length; return (X < 0.f || X > 1.f) ? 0.f : FMath::Square(1.f - X); };
		FlashNow = FMath::Max3(Pulse(FlashTime, 0.f, 0.09f), 0.75f * Pulse(FlashTime, 0.13f, 0.12f), 0.45f * Pulse(FlashTime, 0.3f, 0.3f));
		if (FlashTime > 0.7f)
		{
			FlashTime = -1.f;
		}
	}
	Flash->SetIntensity(LightningLux * FlashNow);
	SkyLight->SetIntensity(SkyLightIntensity * (1.f + FlashNow * 12.f));

	if (ThunderDelay >= 0.f)
	{
		ThunderDelay -= DeltaSeconds;
		if (ThunderDelay < 0.f)
		{
			// Three thunders, from a crack overhead to a long roll far off; an older sound set only has the first two.
			static const TCHAR* Claps[] = { TEXT("S_Thunder1"), TEXT("S_Thunder2"), TEXT("S_Thunder3") };
			USoundBase* Thunder = Assets->Sound(Claps[FMath::RandRange(0, 2)]);
			if (!Thunder)
			{
				Thunder = Assets->Sound(Claps[FMath::RandRange(0, 1)]);
			}
			if (Thunder)
			{
				UGameplayStatics::PlaySound2D(this, Thunder, ThunderVolume * ThunderGain, FMath::FRandRange(0.85f, 1.1f));
			}
		}
	}
}

void ANocturneWeather::UpdateSound(const FVector& View, float DeltaSeconds)
{
	KeepLooping(RainAudio);
	KeepLooping(WindAudio);
	KeepLooping(MusicAudio);

	KeepLooping(DownpourAudio);

	// Up among the roofs there is less rain on stone to hear and a great deal more wind.
	const float Height = FMath::Clamp(static_cast<float>(View.Z) / 30000.f, 0.f, 1.f);
	RainAudio->SetVolumeMultiplier(FMath::Max(0.02f, RainVolume * FMath::Lerp(0.3f, 1.f, FMath::Sqrt(Rain)) * (1.f - 0.3f * Height)));
	DownpourAudio->SetVolumeMultiplier(FMath::Max(0.001f, DownpourVolume * FMath::Clamp((Rain - 0.5f) / 0.4f, 0.f, 1.f) * (1.f - 0.25f * Height)));
	WindAudio->SetVolumeMultiplier(FMath::Max(0.02f, WindVolume * FMath::Lerp(0.4f, 1.f, Wind) * (1.f + 0.6f * Height)));

	// The jazz swells as you pass a club and falls back to a distant radio between them.
	float Nearest = 1.0e9f;
	for (const FVector& Spot : JazzSpots)
	{
		Nearest = FMath::Min(Nearest, static_cast<float>(FVector::DistSquared(Spot, View)));
	}
	const float Distance = FMath::Sqrt(Nearest);
	const float Wanted = FMath::Lerp(MusicVolumeNear, MusicVolumeFar, FMath::Clamp((Distance - 1200.f) / 6000.f, 0.f, 1.f));
	MusicNow = FMath::FInterpTo(MusicNow, Wanted, DeltaSeconds, 1.5f);
	MusicAudio->SetVolumeMultiplier(FMath::Max(0.02f, MusicNow));
}
