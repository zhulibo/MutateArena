#pragma once

#include "CoreMinimal.h"
#include "ScoreboardTypes.h"
#include "MutateArena/UI/Common/ActivatableWidgetBase.h"
#include "Scoreboard.generated.h"

class ABaseGameState;
class ABasePlayerState;
class UAssetSubsystem;
class UCommonHierarchicalScrollBox;
class UCommonTextBlock;
class UEOSSubsystem;
class UScoreBoardLine;

/**
 * 局内计分板主面板（压入 UGameLayout::OverlayStack 动态激活与回收复用）
 * 职责：激活期间按 10Hz 定时从 ABaseGameState 拉取玩家数据、组装行视图快照并刷新列表与帧率
 */
UCLASS()
class MUTATEARENA_API UScoreboard : public UActivatableWidgetBase
{
	GENERATED_BODY()

public:
	UScoreboard();

protected:
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void NativeDestruct() override;

	// 懒加载缓存的全局状态与子系统指针
	UPROPERTY()
	ABaseGameState* BaseGameState;
	UPROPERTY()
	UEOSSubsystem* EOSSubsystem;
	UPROPERTY()
	UAssetSubsystem* AssetSubsystem;

	// 单行控件蓝图类
	UPROPERTY(EditAnywhere)
	TSubclassOf<UScoreBoardLine> ScoreBoardLineClass;

	// 玩家列表容器（突变模式仅使用 Team1 容器；团队模式 Team1 放主视角阵营，Team2 放对手阵营）
	UPROPERTY(meta = (BindWidget))
	UCommonHierarchicalScrollBox* Team1ScoreBoardContainer;
	UPROPERTY(meta = (BindWidget))
	UCommonHierarchicalScrollBox* Team2ScoreBoardContainer;

	// 模式专属表头列（按 EScoreboardMode 动态折叠）
	UPROPERTY(meta = (BindWidget))
	UWidget* Mutant;
	UPROPERTY(meta = (BindWidget))
	UWidget* Kill;
	UPROPERTY(meta = (BindWidget))
	UWidget* Death;
	UPROPERTY(meta = (BindWidget))
	UWidget* Survive;
	UPROPERTY(meta = (BindWidget))
	UWidget* Infect;

	// 顶部/底部信息：房间名与实时平滑帧率
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Server;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* FPS;

	// 停止定时刷新并解绑激活期事件
	void StopRefresh();

	// 主播模式设置变更回调
	void OnStreamerModeChanged();

	// 刷新房间服务器名称
	void UpdateServerName();

	// 10Hz 定时刷新计分板主入口
	UFUNCTION()
	void RefreshScoreBoard();

	// 按计分板模式初始化表头列显隐
	void ConfigureHeaderColumns(EScoreboardMode Mode);

	// 将单个 PlayerState 转换为行控件所需的只读视图数据
	FScoreboardRowData BuildRowData(const ABasePlayerState* PlayerState, const ABasePlayerState* LocalPlayerState, EScoreboardMode Mode, bool bMatchInProgress) const;

	// 按对象池方式复用或创建行控件，并折叠多余行
	void PopulateContainer(UCommonHierarchicalScrollBox* Container, const TArray<ABasePlayerState*>& Players, const ABasePlayerState* LocalPlayerState, EScoreboardMode Mode, bool bMatchInProgress);

	FTimerHandle TimerHandle;

	// 隐私混淆版本号：每次激活或修改混淆设置时递增，驱动行控件按需重算混淆名称
	uint32 ObfuscateRevision = 0;

	// 表头模式与顶栏数值脏检查缓存，避免无变化时重复触发 Slate 文本重排
	bool bHeaderConfigured = false;
	EScoreboardMode CachedHeaderMode = EScoreboardMode::Mutation;
	int32 CachedFPS = INT32_MIN;
};
