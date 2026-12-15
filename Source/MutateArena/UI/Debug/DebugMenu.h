#pragma once

#include "CoreMinimal.h"
#include "MutateArena/UI/Common/ActivatableWidgetBase.h"
#include "DebugMenu.generated.h"

struct FGameplayTag;
class UCommonButton;
enum class EMsgResult : uint8;

UCLASS()
class MUTATEARENA_API UDebugMenu : public UActivatableWidgetBase
{
	GENERATED_BODY()

public:
	UDebugMenu();

protected:
	virtual void NativeOnInitialized() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY()
	class UUISubsystem* UISubsystem;
	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;

	// Environment
	UPROPERTY(meta = (BindWidget))
	UCommonButton* EnvButton_BloodMoon;
	UPROPERTY(meta = (BindWidget))
	UCommonButton* EnvButton_AcidRain;
	UPROPERTY(meta = (BindWidget))
	UCommonButton* EnvButton_Snow;
	UPROPERTY(meta = (BindWidget))
	UCommonButton* EnvButton_Fog;
	void OnEnvButtonClicked(FGameplayTag EnvironmentTag);

};
