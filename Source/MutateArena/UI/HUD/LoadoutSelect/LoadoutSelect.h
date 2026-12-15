#pragma once

#include "CoreMinimal.h"
#include "MutateArena/UI/Common/ActivatableWidgetBase.h"
#include "LoadoutSelect.generated.h"

UCLASS()
class MUTATEARENA_API ULoadoutSelect : public UActivatableWidgetBase
{
	GENERATED_BODY()

public:
	ULoadoutSelect();

protected:
	virtual void NativeOnInitialized() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY()
	class ABaseController* BaseController;
	UPROPERTY()
	mutable class UStorageSubsystem* StorageSubsystem;
	UPROPERTY()
	class UUISubsystem* UISubsystem;
	
	UPROPERTY(EditAnywhere)
	TSubclassOf<class ULoadoutSelectButton> LoadoutSelectButtonClass;
	UPROPERTY(meta = (BindWidget))
	class UCommonHierarchicalScrollBox* LoadoutSelectButtonContainer;
	UFUNCTION()
	void OnLoadoutSelectButtonClicked(int32 LoadoutIndex);

	void CloseMenu(bool bClosePauseMenu);

};
