#include "GameLayout.h"

#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/UI/HUD/PauseMenu.h"
#include "MutateArena/UI/HUD/Scoreboard/Scoreboard.h"
#include "MutateArena/UI/Debug/DebugMenu.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

void UGameLayout::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->ShowPauseMenu.AddUObject(this, &ThisClass::ShowPauseMenu);
		UISubsystem->ShowDebugMenu.AddUObject(this, &ThisClass::ShowDebugMenu);
		UISubsystem->ShowScoreboard.AddUObject(this, &ThisClass::OnShowScoreboardInput);
		UISubsystem->ShowRadialMenu.AddUObject(this, &ThisClass::OnRadialMenuVisibilityChanged);
		UISubsystem->OnMatchEnd.AddUObject(this, &ThisClass::OnMatchEnded);
	}

	// 监听菜单栈与模态栈顶控件变化（涵盖暂停菜单、调试菜单、聊天输入弹窗、确认框），统一协调计分板互斥显隐
	MenuStack->OnDisplayedWidgetChanged().AddUObject(this, &ThisClass::OnBlockingStackChanged);
	ModalStack->OnDisplayedWidgetChanged().AddUObject(this, &ThisClass::OnBlockingStackChanged);
}

void UGameLayout::NativeDestruct()
{
	MenuStack->OnDisplayedWidgetChanged().RemoveAll(this);
	ModalStack->OnDisplayedWidgetChanged().RemoveAll(this);

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->ShowPauseMenu.RemoveAll(this);
		UISubsystem->ShowDebugMenu.RemoveAll(this);
		UISubsystem->ShowScoreboard.RemoveAll(this);
		UISubsystem->ShowRadialMenu.RemoveAll(this);
		UISubsystem->OnMatchEnd.RemoveAll(this);
	}

	Super::NativeDestruct();
}

void UGameLayout::NativeConstruct()
{
	Super::NativeConstruct();

	RegisterLayer(TAG_UI_LAYER_GAME, GameStack);
	RegisterLayer(TAG_UI_LAYER_OVERLAY, OverlayStack);
	RegisterLayer(TAG_UI_LAYER_MENU, MenuStack);
	RegisterLayer(TAG_UI_LAYER_MODAL, ModalStack);
}

void UGameLayout::ShowPauseMenu()
{
	MenuStack->AddWidget(PauseMenuClass);
}

void UGameLayout::ShowDebugMenu()
{
	MenuStack->AddWidget(DebugMenuClass);
}

bool UGameLayout::HasBlockingOverlay() const
{
	return bRadialMenuOpen
		|| MenuStack->GetActiveWidget() != nullptr
		|| ModalStack->GetActiveWidget() != nullptr;
}

void UGameLayout::OnShowScoreboardInput(bool bIsShow)
{
	// 有上层菜单、弹窗或轮盘打开时，忽略按住 Tab 打开计分板的请求
	if (bIsShow && HasBlockingOverlay())
	{
		return;
	}

	bScoreboardInputRequested = bIsShow;
	UpdateScoreboardState();
}

void UGameLayout::OnRadialMenuVisibilityChanged(bool bIsShow)
{
	bRadialMenuOpen = bIsShow;
	if (bIsShow)
	{
		bScoreboardInputRequested = false;
	}
	UpdateScoreboardState();
}

void UGameLayout::OnMatchEnded()
{
	// 对局结束进入结算阶段时常驻展示计分板
	bScoreboardForcedByMatchEnd = true;
	UpdateScoreboardState();
}

void UGameLayout::OnBlockingStackChanged(UCommonActivatableWidget* DisplayedWidget)
{
	// 一旦有菜单或模态框压栈，清除玩家之前的按键查看状态；关闭所有菜单后若处于对局结算态则自动恢复计分板
	if (DisplayedWidget != nullptr)
	{
		bScoreboardInputRequested = false;
	}
	UpdateScoreboardState();
}

void UGameLayout::UpdateScoreboardState()
{
	const bool bShouldShow = (bScoreboardInputRequested || bScoreboardForcedByMatchEnd) && !HasBlockingOverlay();

	if (bShouldShow)
	{
		if (!ActiveScoreboard.IsValid() || !ActiveScoreboard->IsActivated())
		{
			// 压入 OverlayStack（由栈内部对象池自动复用已有 UScoreboard 实例）
			ActiveScoreboard = OverlayStack->AddWidget<UScoreboard>(ScoreboardClass);
		}
	}
	else if (ActiveScoreboard.IsValid())
	{
		UScoreboard* ScoreboardToRemove = ActiveScoreboard.Get();
		ActiveScoreboard.Reset();
		// 从栈中移除并自动触发 DeactivateWidget，归还至 OverlayStack 内部对象池
		OverlayStack->RemoveWidget(*ScoreboardToRemove);
	}
}
