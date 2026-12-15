#pragma once

#include "CoreMinimal.h"
#include "CommonInputBaseTypes.h"
#include "MAControllerData.generated.h"

UCLASS(Abstract, Blueprintable)
class MUTATEARENA_API UMAControllerData : public UCommonInputBaseControllerData
{
	GENERATED_BODY()

public:
	UMAControllerData();

	virtual bool TryGetInputBrush(FSlateBrush& OutBrush, const FKey& Key) const override;
	virtual bool TryGetInputBrush(FSlateBrush& OutBrush, const TArray<FKey>& Keys) const override;

protected:
	// 当有效键位未在 InputBrushDataMap 中配置贴图时使用的默认回退图标
	UPROPERTY(EditDefaultsOnly, Category = "Default")
	FSlateBrush DefaultKeyBrush;
};
