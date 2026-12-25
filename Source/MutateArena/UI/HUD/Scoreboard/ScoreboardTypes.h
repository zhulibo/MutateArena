#pragma once

#include "CoreMinimal.h"
#include "CommonInputTypeEnum.h"
#include "Components/SizeBox.h"
#include "Components/Widget.h"
#include "MutateArena/Characters/Data/CharacterType.h"

/**
 * 计分板视图布局模式（按 UI 结构划分，避免与具体玩法 GameState 一一绑定）
 */
enum class EScoreboardMode : uint8
{
	Mutation,  // 突变模式：单列表，展示突变体标签/伤害/存活/感染
	TeamMatch  // 团队对抗模式（TDM / 刀战等）：双阵营列表，展示伤害/击杀/死亡
};

/**
 * 计分板单行只读视图数据快照
 * 由 UScoreboard 统一完成状态判定与数值提取，行控件仅负责脏检查与渲染
 */
struct FScoreboardRowData
{
	// 原始玩家名与混淆版本号（仅当名字或混淆开关变更时，行控件才重新计算混淆名）
	FString RawPlayerName;
	uint32 ObfuscateRevision = 0;

	// 是否为本地玩家自己（仅将自己的玩家名标为 Colors::Yellow）
	bool bIsLocalPlayer = false;

	// 突变体类型（仅突变模式下突变体阵营有效；人类或非突变模式为 None）
	EMutantName MutantName = EMutantName::None;

	// 失活（死亡/观战）标记，行控件据此降低整行不透明度
	bool bIsInactive = false;

	// 携带的 DNA 图标枚举
	EDNA2 DNA1 = EDNA2::None;
	EDNA2 DNA2 = EDNA2::None;

	// 战斗统计数据
	int32 Damage = 0;
	int32 Kill = 0;
	int32 Death = 0;
	int32 Survive = 0;
	int32 Infect = 0;

	// 平台、输入设备及网络状态（P2P 房主显示 Host，客户端显示延迟毫秒数）
	FString PlatformName;
	ECommonInputType InputType = ECommonInputType::MouseAndKeyboard;
	bool bIsHost = false;
	int32 Ping = 0;
};

namespace ScoreboardUtils
{
	/**
	 * 切换计分板表头或数据列的显隐状态
	 * 蓝图中固定宽度的列文本外层通常包裹 USizeBox，需连同外层 USizeBox 一并 Collapsed 才能回收列宽；
	 * 未包裹 USizeBox 的控件则直接切换自身可见性。
	 */
	inline void SetColumnWidgetVisibility(UWidget* Widget, bool bVisible)
	{
		const ESlateVisibility TargetVisibility = bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
		if (USizeBox* ParentSizeBox = Cast<USizeBox>(Widget->GetParent()))
		{
			ParentSizeBox->SetVisibility(TargetVisibility);
		}
		else
		{
			Widget->SetVisibility(TargetVisibility);
		}
	}
}
