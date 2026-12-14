#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "NocturneHUD.generated.h"

/**
 * Sparse noir HUD: line target, speed, momentum, style score, district and weather, controls.
 *
 * Set in two typefaces loaded from the project's Fonts folder: Marcellus (a flared roman, for names and call-outs)
 * and Barlow Condensed (for figures and small tracked capitals). Everything scales with the height of the view.
 */
UCLASS()
class NOCTURNE_API ANocturneHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Overall size of the HUD. 1 suits a 1080-line view; the HUD already follows the view's height by itself. */
	UPROPERTY(EditAnywhere, Category = "HUD") float HudScale = 1.f;

private:
	float ShownSpeed = 0.f;
	float ShownScore = 0.f;
};
