#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "NocturneHero.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UPoseableMeshComponent;
class UAudioComponent;
class UInputAction;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UNocturneAssets;
class ANocturneCity;
class ANocturneWeather;

UENUM(BlueprintType)
enum class EHeroState : uint8
{
	Ground,
	Air,
	Swing,
	WallRun
};

UENUM()
enum class EHeroTrick : uint8
{
	None,
	FrontFlip,
	BackFlip,
	TwistLeft,
	TwistRight,
	Starfall
};

/**
 * The night runner: an original masked acrobat who swings on a grapple line.
 *
 * Swing: hold RMB / Left Shift (keep holding to chain). Space mid-swing = boosted release.
 * Tricks: hold the left mouse button (or F) in the air; W/S/A/D picks front flip, back flip or a twist, no direction is a starfall.
 * Run into a wall to wall-run. Ctrl = dive. R = reset. M = switch hero model. N = next weather. H = help.
 * C opens the wardrobe: A / D (or the mouse buttons) step through the skins, C or Space closes it.
 */
UCLASS()
class NOCTURNE_API ANocturneHero : public ACharacter
{
	GENERATED_BODY()

public:
	ANocturneHero();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Landed(const FHitResult& Hit) override;

	// ---- read by the HUD
	EHeroState GetHeroState() const { return State; }
	float GetSpeed() const { return static_cast<float>(GetVelocity().Size()); }
	bool HasPreviewAnchor() const { return bHasPreviewAnchor; }
	FVector GetPreviewAnchor() const { return PreviewAnchor; }
	int32 GetStyleScore() const { return StyleScore; }
	int32 GetCombo() const { return Combo; }
	int32 GetMomentum() const { return Momentum; }
	const FString& GetCallout() const { return Message; }
	float GetCalloutAlpha() const { return FMath::Clamp(MessageTimer / 0.4f, 0.f, 1.f); }
	bool IsDiving() const { return bDiving; }
	bool IsTricking() const { return Trick != EHeroTrick::None; }
	bool ShowHelp() const { return bShowHelp; }
	bool MissedAnchor() const { return NoAnchorTimer > 0.f; }
	const TCHAR* GetDistrictName() const;
	const TCHAR* GetWeatherName() const;

	// ---- wardrobe
	static int32 NumSkins();
	static const TCHAR* SkinName(int32 Index);
	static const TCHAR* SkinNote(int32 Index);
	static const TCHAR* SkinStyle(int32 Index);
	/** The three colours a skin is made of, for the swatches in the selector. */
	static void SkinColours(int32 Index, FLinearColor& Suit, FLinearColor& Coat, FLinearColor& Glow);
	int32 GetSkin() const { return SkinIndex; }
	bool WardrobeOpen() const { return bWardrobe; }
	float WardrobeAlpha() const { return WardrobeFade; }
	UFUNCTION(BlueprintCallable, Category = "Hero") void SetSkin(int32 Index);
	UFUNCTION(BlueprintCallable, Category = "Hero") void SetWardrobeOpen(bool bOpen);
	/** Testing aid: hold the trick key and push the stick from outside the game (the editor's Python console). */
	UFUNCTION(BlueprintCallable, Category = "Hero") void DebugTrick(bool bHeld, float Forward, float Right);
	UFUNCTION(BlueprintCallable, Category = "Hero") FString DebugState() const;

	// ---- tuning: press F8 while playing, select the hero in the Outliner and edit these live
	UPROPERTY(EditAnywhere, Category = "Hero|Ground") float RunSpeed = 1150.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Ground") float JumpVelocity = 1050.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Ground") float DefaultGravityScale = 1.7f;
	UPROPERTY(EditAnywhere, Category = "Hero|Ground") float AirControlAmount = 0.45f;

	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float MaxWebLength = 7500.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float IdealWebLength = 4200.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float MinAnchorHeight = 900.f;
	/** How far above the street (or roof) the bottom of every swing is kept. */
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float SwingClearance = 320.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float MinRopeLength = 900.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float ReelSpeed = 2600.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float SwingGravityScale = 2.3f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float SwingPumpAccel = 1500.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float SwingBottomBoost = 1300.f;
	/** 0 = true pendulum (pulls you into the building), 1 = the web behaves as if it hung straight ahead. */
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float LateralAssist = 0.8f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float AutoReleaseAngle = 50.f;
	/** Hard limit on swing speed in cm/s. 0 = none: air resistance is then the only thing that slows you. */
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float MaxSwingSpeed = 0.f;
	/** Air resistance, growing with the square of speed. It gives a free fall a top speed near 290 km/h and lets a
	 *  dive or a well-pumped swing go past it. 0 = no air at all. */
	UPROPERTY(EditAnywhere, Category = "Hero|Air") float AirDrag = 0.000025f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float ReleaseUpBoost = 420.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float ReleaseForwardBoost = 300.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float JumpReleaseUp = 1100.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float JumpReleaseForward = 850.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float GroundSwingLaunch = 1150.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Swing") float MomentumBoost = 260.f;

	UPROPERTY(EditAnywhere, Category = "Hero|WallRun") float WallDetectDistance = 55.f;
	UPROPERTY(EditAnywhere, Category = "Hero|WallRun") float WallRunSpeed = 1350.f;
	UPROPERTY(EditAnywhere, Category = "Hero|WallRun") float MaxWallRunSpeed = 2600.f;
	UPROPERTY(EditAnywhere, Category = "Hero|WallRun") float WallSlideSpeed = 250.f;
	UPROPERTY(EditAnywhere, Category = "Hero|WallRun") float WallJumpOut = 1150.f;
	UPROPERTY(EditAnywhere, Category = "Hero|WallRun") float WallJumpUp = 1000.f;
	UPROPERTY(EditAnywhere, Category = "Hero|WallRun") float VaultUp = 1000.f;
	UPROPERTY(EditAnywhere, Category = "Hero|WallRun") float VaultForward = 600.f;

	UPROPERTY(EditAnywhere, Category = "Hero|Air") float DiveGravityScale = 4.2f;
	UPROPERTY(EditAnywhere, Category = "Hero|Air") float DiveForwardAccel = 900.f;
	/** Tricks are real rotation: hold the key and the body keeps turning at these rates (degrees a second), scoring each
	 *  full turn; let go and it finishes the turn it is in. Gravity and momentum are untouched throughout. */
	UPROPERTY(EditAnywhere, Category = "Hero|Tricks") float FlipRate = 640.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Tricks") float TwistRate = 1050.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Tricks") float StarfallRate = 280.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Tricks") float SpinAcceleration = 3800.f;

	UPROPERTY(EditAnywhere, Category = "Hero|Camera") float BaseFOV = 88.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Camera") float SpeedFOVBonus = 30.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Camera") float BaseArmLength = 400.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Camera") float SpeedArmBonus = 320.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Camera") float MouseSensitivity = 2.0f;
	UPROPERTY(EditAnywhere, Category = "Hero|Camera") float StickLookRate = 140.f;

	/** Start with the rigged, textured hero model when it has been imported (M switches at any time). */
	UPROPERTY(EditAnywhere, Category = "Hero|Model") bool bPreferRiggedModel = true;
	/** Extra turn (degrees) for the rigged model if it faces the wrong way. */
	UPROPERTY(EditAnywhere, Category = "Hero|Model") float RiggedYawFix = 0.f;
	/** A faint cool light that travels with the hero so the dark suit still reads against a dark city. 0 = off. */
	UPROPERTY(EditAnywhere, Category = "Hero|Model") float KeyLightCandela = 22.f;
	/** Skin to start in. -1 = whichever was worn last time. */
	UPROPERTY(EditAnywhere, Category = "Hero|Model") int32 StartSkin = -1;

	/** The runner's voice: whoops on a big launch or a dive, a yell on a long plain fall. */
	UPROPERTY(EditAnywhere, Category = "Hero|Voice") bool bVoice = true;
	UPROPERTY(EditAnywhere, Category = "Hero|Voice") float VoiceVolume = 0.9f;
	/** Seconds of fast, straight falling before the runner makes a sound about it. */
	UPROPERTY(EditAnywhere, Category = "Hero|Voice") float FallYellAfter = 1.0f;
	/** Shortest and longest pause between two shouts. */
	UPROPERTY(EditAnywhere, Category = "Hero|Voice") float VoiceGapMin = 6.f;
	UPROPERTY(EditAnywhere, Category = "Hero|Voice") float VoiceGapMax = 11.f;

protected:
	virtual void BeginPlay() override;

private:
	enum EJoint { J_Head, J_ShL, J_ElL, J_ShR, J_ElR, J_HipL, J_KneeL, J_HipR, J_KneeR, J_Tail, J_Num };

	// ---- components
	UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> CameraBoom;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> FollowCamera;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> KeyLight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> VisualRoot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> TorsoMesh;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Joints;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> JointMeshes;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPoseableMeshComponent> RigMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> WebLine;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> WindAudio;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> VoiceAudio;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SkinMat;
	UPROPERTY() TObjectPtr<UNocturneAssets> Assets;
	UPROPERTY() TObjectPtr<ANocturneCity> City;
	UPROPERTY() TObjectPtr<ANocturneWeather> Weather;

	// ---- input (built in code, so no input assets are needed)
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> InputContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookMouseAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookStickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SwingAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DiveAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TrickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ResetAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ModelAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> WeatherAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> HelpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> WardrobeAction;

	void BuildInputAssets();
	void AddMappingContextToPlayer();
	void OnMove(const FInputActionValue& Value);
	void OnMoveStop();
	void OnLookMouse(const FInputActionValue& Value);
	void OnLookStick(const FInputActionValue& Value);
	void ApplyLook(float YawDelta, float PitchDelta);
	void OnJumpPressed();
	void OnJumpReleased();
	void OnSwingPressed();
	void OnSwingReleased();
	void OnDivePressed();
	void OnDiveReleased();
	void OnTrickPressed();
	void OnTrickReleased();
	void OnReset();
	void OnToggleModel();
	void OnSkipWeather();
	void OnToggleHelp();
	void OnWardrobe();
	void StepSkin(int32 Direction);
	void ApplySkin();
	void TickVoice(float Dt);
	bool Shout(const TCHAR* Name, float Volume = 1.f);

	// ---- movement
	FVector GetMoveWorldDir() const;
	FVector GetCameraYawForward() const;
	FVector GetTravelDir() const;
	bool FindSwingPoint(FVector& OutAnchor) const;
	FVector SwingPivot(const FVector& Travel) const;
	bool TryStartSwing();
	void TickSwing(float Dt);
	void EndSwing();
	void ReleaseSwing(bool bJumpBoost);
	bool CheckForWall(const FVector& Direction, FVector& OutNormal, bool bRequireHeadOn) const;
	bool TryWallRun(const FVector& Direction, bool bGrounded);
	void StartWallRun(const FVector& Normal);
	void TickWallRun(float Dt);
	void EndWallRun();
	void Vault();
	void WallJump();
	void TickDive(float Dt);
	void TickTricks(float Dt);
	void StartTrick();
	void ScoreTurn();
	void EndTrick();
	EHeroTrick TrickFromInput() const;
	float TrickRate(EHeroTrick Which) const;
	void Say(const FString& Text, float Seconds = 1.3f);
	void PlayCue(const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);

	// ---- presentation
	void SetupBody();
	void SetupRig();
	void ApplyModelChoice();
	void UpdatePose(float Dt);
	void UpdateRig();
	void PoseGround(float Dt, float Time);
	void PoseWallRun(float Dt, float Time);
	void PoseSwing(float Time);
	void PoseAir(float Time);
	void PoseTrick(float Time);
	void PoseRunCycle(float Pace, float Amp);
	void UpdateVisuals(float Dt);
	void UpdateWebLine(float Dt);
	void UpdateCamera(float Dt);

	// ---- state
	EHeroState State = EHeroState::Ground;
	FVector2D MoveInput = FVector2D::ZeroVector;
	bool bSwingHeld = false;
	bool bDiveHeld = false;
	bool bDiving = false;
	bool bTrickHeld = false;
	bool bShowHelp = true;

	int32 SkinIndex = 0;
	bool bWardrobe = false;
	float WardrobeFade = 0.f;      // 0 closed .. 1 open, for the HUD
	float WardrobeTurn = 0.f;      // seconds left of the camera coming round to the front
	float WardrobeBack = 0.f;      // seconds left of the camera going back to where it was
	FRotator WardrobeLook = FRotator::ZeroRotator;   // where the camera was looking when the wardrobe opened
	bool bStepArmed = true;        // one press of A / D = one skin
	float FallTime = 0.f;          // seconds of fast falling so far
	float VoiceQuiet = 4.f;        // seconds before the next shout is allowed
	bool bYelling = false;         // the fall yell is sounding: it stops when the fall does

	FVector SwingAnchor = FVector::ZeroVector;
	float RopeLength = 0.f;
	float TargetRope = 0.f;
	float SwingTime = 0.f;
	float SwingSide = 1.f;
	float LastSwingSide = -1.f;
	float WebShoot = 1.f;
	bool bHasPreviewAnchor = false;
	FVector PreviewAnchor = FVector::ZeroVector;

	FVector WallNormal = FVector::ForwardVector;
	bool bWallVertical = false;
	float CurrentWallSpeed = 0.f;

	float SwingCooldown = 0.f;
	float WallRunCooldown = 0.f;
	float NoAnchorTimer = 0.f;
	float AirTime = 0.f;
	float SafeTimer = 0.f;
	FVector LastSafe = FVector::ZeroVector;

	EHeroTrick Trick = EHeroTrick::None;
	float SpinAngle = 0.f;        // degrees turned so far in this trick
	float SpinRate = 0.f;         // degrees a second
	float SpinGoal = 0.f;         // where the turn will stop once the key is let go (a whole number of turns)
	bool bSpinFinishing = false;
	int32 SpinsBanked = 0;        // whole turns already scored in this trick
	int32 StyleScore = 0;
	int32 Combo = 0;
	int32 Momentum = 0;
	FString Message;
	float MessageTimer = 0.f;

	// ---- body animation: every part is driven toward a goal by a damped spring, so it overshoots and settles
	FRotator PoseNow[J_Num];
	FRotator PoseGoal[J_Num];
	FRotator PoseVel[J_Num];
	FRotator LeanNow = FRotator::ZeroRotator;
	FRotator LeanGoal = FRotator::ZeroRotator;
	FRotator LeanVel = FRotator::ZeroRotator;
	// Rigged model only: chest, pelvis and ankles, which the simple jointed body does not have.
	FRotator ChestNow = FRotator::ZeroRotator, ChestGoal = FRotator::ZeroRotator, ChestVel = FRotator::ZeroRotator;
	FRotator PelvisNow = FRotator::ZeroRotator, PelvisGoal = FRotator::ZeroRotator, PelvisVel = FRotator::ZeroRotator;
	float FootNow[2] = { 0.f, 0.f };
	float FootGoal[2] = { 0.f, 0.f };
	float RunPhase = 0.f;
	float Bob = 0.f;
	float BobGoal = 0.f;
	float PoseStiffness = 240.f;
	float Crouch = 0.f;            // 0 standing .. 1 deep, absorbed landing
	float CrouchVel = 0.f;
	float LandKick = 0.f;          // how hard the last landing was, fading out
	float RollTimer = 0.f;         // a shoulder roll out of a hard, fast landing
	float RollLength = 0.5f;
	float GroundBelow = 100000.f;  // distance to whatever is under the feet
	float LastYaw = 0.f;
	float TurnRate = 0.f;          // degrees a second, smoothed
	FVector LastVel = FVector::ZeroVector;
	float Surge = 0.f;             // forward acceleration, smoothed: lean into it
	FQuat VisualQuat = FQuat::Identity;
	FTransform SpawnTransform;
	float Kit = 1.f;

	// ---- rigged model
	bool bRigReady = false;
	bool bUseRig = false;
	FName RigBones[J_Num];
	FQuat RigRef[J_Num];
	FQuat RigFix[J_Num];
	FQuat RigOffset = FQuat::Identity;
	FName PelvisBone;
	FQuat PelvisRef = FQuat::Identity;
	FName SpineBones[3];           // lowest first
	FQuat SpineRef[3];
	FName NeckBone;
	FQuat NeckRef = FQuat::Identity;
	FName FootBones[2];            // left, right (as the body sees them)
	FQuat FootRef[2];
	FName HandBones[2];
};
