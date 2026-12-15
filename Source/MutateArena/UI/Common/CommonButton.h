#pragma once

#include "CoreMinimal.h"
#include "CommonButtonBase.h"
#include "CommonButton.generated.h"

UCLASS()
class MUTATEARENA_API UCommonButton : public UCommonButtonBase
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;
	void RefreshEnhancedInputAction(class UInputAction* InInputAction);

	UPROPERTY(meta = (BindWidget))
	class UCommonTextBlock* ButtonText;

	UPROPERTY()
	FString Name;
	
};
