#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Engine/EngineBaseTypes.h"
#include "ActivatableWidgetBase.generated.h"

UENUM(BlueprintType)
enum class EWidgetInputMode : uint8
{
	Default,
	GameAndMenu,
	Game,
	Menu
};

UCLASS(Abstract)
class MUTATEARENA_API UActivatableWidgetBase : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UActivatableWidgetBase(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

protected:
	// 控件激活时请求的 CommonUI 输入模式，由 ActionRouter 统一托管焦点与鼠标捕获
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	EWidgetInputMode InputConfig = EWidgetInputMode::Default;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	EMouseCaptureMode GameMouseCaptureMode = EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown;
};
