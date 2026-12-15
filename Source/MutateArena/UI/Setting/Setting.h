#pragma once

#include "CoreMinimal.h"
#include "MutateArena/UI/Common/ActivatableWidgetBase.h"
#include "Setting.generated.h"

UCLASS()
class MUTATEARENA_API USetting : public UActivatableWidgetBase
{
	GENERATED_BODY()

public:
	USetting();

protected:
	virtual void NativeOnInitialized() override;

};
