#include "MAControllerData.h"

UMAControllerData::UMAControllerData()
{
	DefaultKeyBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
}

bool UMAControllerData::TryGetInputBrush(FSlateBrush& OutBrush, const FKey& Key) const
{
	if (Super::TryGetInputBrush(OutBrush, Key))
	{
		return true;
	}

	// 仅在存在有效键位绑定且配置了默认画刷时回退，未绑定键位仍保持隐藏
	if (Key.IsValid() && DefaultKeyBrush.DrawAs != ESlateBrushDrawType::NoDrawType)
	{
		OutBrush = DefaultKeyBrush;
		return true;
	}

	return false;
}

bool UMAControllerData::TryGetInputBrush(FSlateBrush& OutBrush, const TArray<FKey>& Keys) const
{
	if (Super::TryGetInputBrush(OutBrush, Keys))
	{
		return true;
	}

	if (Keys.Num() > 0 && Keys[0].IsValid() && DefaultKeyBrush.DrawAs != ESlateBrushDrawType::NoDrawType)
	{
		OutBrush = DefaultKeyBrush;
		return true;
	}

	return false;
}
