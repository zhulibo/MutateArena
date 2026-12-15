#pragma once

#include "CoreMinimal.h"
#include "MutateArena/UI/Common/ActivatableWidgetBase.h"
#include "DNASelectScreen.generated.h"

class UWrapBox;
enum class EDNA2 : uint8;
class UDNASelectButton;

DECLARE_DELEGATE_OneParam(FDNASelectComplete, class UDNAAsset2*);

UCLASS(Abstract)
class MUTATEARENA_API UDNASelectScreen : public UActivatableWidgetBase
{
	GENERATED_BODY()

public:
	UDNASelectScreen();

	void Setup(FDNASelectComplete InCallback);

protected:
	virtual void NativeOnInitialized() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWrapBox> DNAContainer;

	UPROPERTY(EditAnywhere)
	TSubclassOf<UDNASelectButton> DNASelectButtonClass;

	void OnDNAButtonClicked(UDNAAsset2* SelectedDNA);

private:
	FDNASelectComplete Callback;

};
