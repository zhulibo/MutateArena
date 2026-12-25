#pragma once

#include "CoreMinimal.h"
#include "LayoutBase.h"
#include "GameLayout.generated.h"

class UDebugMenu;
class UPauseMenu;
class UTeamDeadMatchContainer;
class UMeleeContainer;
class UMutationContainer;
class UScoreboard;
class UCommonActivatableWidget;

UENUM(BlueprintType)
enum class EHUDState : uint8
{
	Playing,
	Spectating,
	Inactive
};

/**
 * 局内根布局（纯抽象层栈架构）
 * 按 Z-Order 从低到高依次维护：GameStack -> OverlayStack -> MenuStack -> ModalStack
 */
UCLASS()
class MUTATEARENA_API UGameLayout : public ULayoutBase
{
	GENERATED_BODY()

public:
	// 游戏层：承载各玩法模式的常驻 HUD 容器
	UPROPERTY(meta = (BindWidget))
	class UCommonActivatableWidgetStack* GameStack;
	// 覆层：承载计分板等压在 HUD 之上、但不阻断战斗输入且低于菜单的界面
	UPROPERTY(meta = (BindWidget))
	UCommonActivatableWidgetStack* OverlayStack;
	// 菜单层：承载暂停菜单、聊天输入、配装/突变体选择、设置等
	UPROPERTY(meta = (BindWidget))
	UCommonActivatableWidgetStack* MenuStack;
	// 模态层：承载最高优先级的确认弹窗
	UPROPERTY(meta = (BindWidget))
	UCommonActivatableWidgetStack* ModalStack;

	UPROPERTY(EditAnywhere)
	TSubclassOf<UMutationContainer> MutationContainerClass;
	UPROPERTY(EditAnywhere)
	TSubclassOf<UMeleeContainer> MeleeContainerClass;
	UPROPERTY(EditAnywhere)
	TSubclassOf<UTeamDeadMatchContainer> TeamDeadMatchContainerClass;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditAnywhere)
	TSubclassOf<UPauseMenu> PauseMenuClass;
	void ShowPauseMenu();

	UPROPERTY(EditAnywhere)
	TSubclassOf<UDebugMenu> DebugMenuClass;
	void ShowDebugMenu();

	// 计分板类及显隐状态机（综合按键长按请求、对局结算常驻请求及上层菜单/轮盘互斥状态）
	UPROPERTY(EditAnywhere)
	TSubclassOf<UScoreboard> ScoreboardClass;
	TWeakObjectPtr<UScoreboard> ActiveScoreboard;
	bool bScoreboardInputRequested = false;
	bool bScoreboardForcedByMatchEnd = false;
	bool bRadialMenuOpen = false;

	void OnShowScoreboardInput(bool bIsShow);
	void OnRadialMenuVisibilityChanged(bool bIsShow);
	void OnMatchEnded();
	void OnBlockingStackChanged(UCommonActivatableWidget* DisplayedWidget);
	bool HasBlockingOverlay() const;
	void UpdateScoreboardState();
};
