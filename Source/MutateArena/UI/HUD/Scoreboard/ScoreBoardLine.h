#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "ScoreboardTypes.h"
#include "ScoreBoardLine.generated.h"

class UAssetSubsystem;
class UBorder;
class UCommonLazyImage;
class UCommonTextBlock;

/**
 * 计分板单行展示控件
 * 职责：纯视图层渲染，对每个字段做脏检查缓存，仅在数据实际变化时更新 Slate 控件
 */
UCLASS()
class MUTATEARENA_API UScoreBoardLine : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	// 突变体标签容器（显隐按模式与阵营控制，底色固定为 Colors::Green）
	UPROPERTY(meta = (BindWidget))
	UBorder* MutantBackground;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* MutantName;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Player;
	UPROPERTY(meta = (BindWidget))
	UCommonLazyImage* DNA1;
	UPROPERTY(meta = (BindWidget))
	UCommonLazyImage* DNA2;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Damage;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Kill;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Death;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Survive;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Infect;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Platform;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Input;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Ping;

	// 根据最新行数据快照增量更新 UI
	void UpdateRowData(const FScoreboardRowData& Data, EScoreboardMode Mode, UAssetSubsystem* AssetSubsystem);

protected:
	virtual void NativeConstruct() override;

	// 按模式折叠不相关的统计列
	void ConfigureColumns(EScoreboardMode Mode);

	// 按需加载并缓存 DNA 图标
	void UpdateDNAIcon(UCommonLazyImage* ImageWidget, EDNA2 NewDNA, EDNA2& CachedDNA, UAssetSubsystem* AssetSubsystem);

	// 更新突变体名称标签（突变体显示半透明绿底白字，人类 Hidden 留白以保持玩家名对齐）
	void UpdateMutantTag(EMutantName NewMutantName, UAssetSubsystem* AssetSubsystem);

	// 列配置与各字段脏检查缓存
	bool bColumnsConfigured = false;
	EScoreboardMode CachedMode = EScoreboardMode::Mutation;
	bool bRowInitialized = false;

	bool bCachedIsLocalPlayer = false;
	EMutantName CachedMutantName = EMutantName::None;

	EDNA2 CachedDNA1 = EDNA2::None;
	EDNA2 CachedDNA2 = EDNA2::None;
	bool bCachedInactive = false;

	FString CachedRawPlayerName;
	uint32 CachedObfuscateRevision = 0;

	int32 CachedDamage = INT32_MIN;
	int32 CachedKill = INT32_MIN;
	int32 CachedDeath = INT32_MIN;
	int32 CachedSurvive = INT32_MIN;
	int32 CachedInfect = INT32_MIN;

	FString CachedPlatformName;
	ECommonInputType CachedInputType = ECommonInputType::MouseAndKeyboard;
	bool bCachedIsHost = false;
	int32 CachedPing = INT32_MIN;
};
