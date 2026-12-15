#include "ActivatableWidgetBase.h"

#include "Input/CommonUIInputTypes.h"
#include "Input/UIActionBindingHandle.h"

UActivatableWidgetBase::UActivatableWidgetBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TOptional<FUIInputConfig> UActivatableWidgetBase::GetDesiredInputConfig() const
{
	switch (InputConfig)
	{
	case EWidgetInputMode::GameAndMenu:
		// 游戏与 UI 同时响应输入，并保持鼠标捕获以支持视角转动
		return FUIInputConfig(ECommonInputMode::All, GameMouseCaptureMode, EMouseLockMode::LockOnCapture);
	case EWidgetInputMode::Game:
		// 纯战斗输入，永久捕获并锁定鼠标，隐藏光标
		return FUIInputConfig(ECommonInputMode::Game, GameMouseCaptureMode, EMouseLockMode::LockOnCapture);
	case EWidgetInputMode::Menu:
		// 纯菜单输入，阻断游戏输入并释放鼠标捕获、显示光标（最后一个参数 false 表示不隐藏光标）
		return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, EMouseLockMode::DoNotLock, false);
	case EWidgetInputMode::Default:
	default:
		// 不指定配置，沿用父级或上一层激活控件的输入设置
		return TOptional<FUIInputConfig>();
	}
}
