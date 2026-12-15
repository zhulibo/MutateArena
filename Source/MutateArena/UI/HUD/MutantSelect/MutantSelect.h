#pragma once

#include "CoreMinimal.h"
#include "MutateArena/UI/Common/ActivatableWidgetBase.h"
#include "MutantSelect.generated.h"

enum class EMutantName : uint8;

UCLASS()
class MUTATEARENA_API UMutantSelect : public UActivatableWidgetBase
{
	GENERATED_BODY()

public:
	UMutantSelect();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY()
	class ABaseController* BaseController;

	UPROPERTY()
	class ABasePlayerState* BasePlayerState;

	UPROPERTY()
	class AMutationGameState* MutationGameState;

	UPROPERTY()
	class UStorageSubsystem* StorageSubsystem;

	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;

	UPROPERTY(meta = (BindWidget))
	class UWrapBox* MutantSelectButtonContainer;

	UPROPERTY(EditAnywhere)
	TSubclassOf<class UMutantSelectButton> MutantSelectButtonClass;

	UFUNCTION()
	void OnMutantSelectButtonClicked(EMutantName MutantName);

	void OnRoundEnded();

	void CloseMenu(bool bClosePauseMenu);
};
