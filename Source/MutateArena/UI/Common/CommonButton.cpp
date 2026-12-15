#include "CommonButton.h"

#include "CommonActionWidget.h"
#include "CommonTextBlock.h"
#include "InputAction.h"

void UCommonButton::NativeConstruct()
{
	Super::NativeConstruct();

	if (InputActionWidget)
	{
		ButtonText->SetText(InputActionWidget->GetDisplayText());
	}
}

void UCommonButton::RefreshEnhancedInputAction(UInputAction* InInputAction)
{
	if (InputActionWidget)
	{
		// 先置空再重新赋值，强制刷新同个 InputAction 改键后的图标显示
		InputActionWidget->SetEnhancedInputAction(nullptr);
		InputActionWidget->SetEnhancedInputAction(InInputAction);
	}
}
