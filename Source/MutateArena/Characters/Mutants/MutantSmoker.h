#pragma once

#include "CoreMinimal.h"
#include "MutateArena/Characters/MutantCharacter.h"
#include "MutantSmoker.generated.h"

UCLASS(Abstract)
class MUTATEARENA_API AMutantSmoker : public AMutantCharacter
{
	GENERATED_BODY()

public:
	AMutantSmoker(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;

	virtual void LightAttackButtonPressed(const FInputActionValue& Value) override;
	virtual void LightAttackButtonReleased(const FInputActionValue& Value) override;
	virtual void HeavyAttackButtonPressed(const FInputActionValue& Value) override;
	virtual void HeavyAttackButtonReleased(const FInputActionValue& Value) override;
	
};
