#include "ScoreBoardLine.h"

#include "CommonLazyImage.h"
#include "CommonTextBlock.h"
#include "Components/Border.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/Characters/Data/DNAAsset2.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/Utils/LibraryCommon.h"

#define LOCTEXT_NAMESPACE "UScoreBoardLine"

void UScoreBoardLine::NativeConstruct()
{
	Super::NativeConstruct();

	MutantBackground->SetBrushColor(FLinearColor(Colors::Green).CopyWithNewOpacity(0.8f));

	// OverlayStack 对象池复用时会重建 Slate 控件，触发 UCommonTextBlock::SynchronizeProperties() 将颜色重置回 Style 默认值（白色）
	// 若该行已初始化，在 Construct 完成（SynchronizeProperties 之后）立即恢复本地玩家黄色名字
	if (bRowInitialized)
	{
		Player->SetColorAndOpacity(bCachedIsLocalPlayer ? Colors::Yellow : Colors::White);
	}
}

void UScoreBoardLine::ConfigureColumns(EScoreboardMode Mode)
{
	if (bColumnsConfigured && CachedMode == Mode)
	{
		return;
	}

	bColumnsConfigured = true;
	CachedMode = Mode;

	const bool bIsMutation = (Mode == EScoreboardMode::Mutation);
	ScoreboardUtils::SetColumnWidgetVisibility(MutantBackground, bIsMutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Survive, bIsMutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Infect, bIsMutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Kill, !bIsMutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Death, !bIsMutation);
}

void UScoreBoardLine::UpdateDNAIcon(UCommonLazyImage* ImageWidget, EDNA2 NewDNA, EDNA2& CachedDNA, UAssetSubsystem* AssetSubsystem)
{
	if (bRowInitialized && CachedDNA == NewDNA) return;

	if (NewDNA == EDNA2::None)
	{
		CachedDNA = EDNA2::None;
		ImageWidget->SetVisibility(ESlateVisibility::Hidden);
		return;
	}

	// 仅当资产成功查到时才写入 CachedDNA，避免子系统未就绪时过早锁死缓存导致图标永久不显示
	if (AssetSubsystem)
	{
		if (UDNAAsset2* DNAAsset = AssetSubsystem->GetDNAAssetByType(NewDNA))
		{
			CachedDNA = NewDNA;
			ImageWidget->SetBrushFromLazyTexture(DNAAsset->Icon);
			ImageWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			return;
		}
	}

	ImageWidget->SetVisibility(ESlateVisibility::Hidden);
}

void UScoreBoardLine::UpdateMutantTag(EMutantName NewMutantName, UAssetSubsystem* AssetSubsystem)
{
	if (bRowInitialized && CachedMutantName == NewMutantName) return;

	if (NewMutantName == EMutantName::None)
	{
		CachedMutantName = EMutantName::None;
		MutantBackground->SetVisibility(ESlateVisibility::Hidden);
		return;
	}

	// 仅当资产成功查到时才写入 CachedMutantName，避免子系统未就绪时锁死缓存
	if (AssetSubsystem)
	{
		if (UMutantAsset* MutantAsset = AssetSubsystem->GetMutantAssetByName(NewMutantName))
		{
			CachedMutantName = NewMutantName;
			MutantName->SetText(MutantAsset->ShowName);
			MutantBackground->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			return;
		}
	}

	MutantBackground->SetVisibility(ESlateVisibility::Hidden);
}

void UScoreBoardLine::UpdateRowData(const FScoreboardRowData& Data, EScoreboardMode Mode, UAssetSubsystem* AssetSubsystem)
{
	ConfigureColumns(Mode);
	const bool bFirstInit = !bRowInitialized;
	const FNumberFormattingOptions& NoGroupingOpts = FNumberFormattingOptions::DefaultNoGrouping();

	// 1. 失活（死亡/观战）行仅降低整行不透明度
	if (bFirstInit || bCachedInactive != Data.bIsInactive)
	{
		bCachedInactive = Data.bIsInactive;
		SetRenderOpacity(Data.bIsInactive ? 0.5f : 1.f);
	}

	// 2. 仅高亮本地玩家自己的名字为黄色，其余玩家保持默认白色
	if (bFirstInit || bCachedIsLocalPlayer != Data.bIsLocalPlayer)
	{
		bCachedIsLocalPlayer = Data.bIsLocalPlayer;
		Player->SetColorAndOpacity(Data.bIsLocalPlayer ? Colors::Yellow : Colors::White);
	}

	// 3. 突变体名称标签 + 玩家名（仅在原名或混淆版本变更时才调用 ObfuscateName）
	UpdateMutantTag(Data.MutantName, AssetSubsystem);

	if (bFirstInit
		|| CachedRawPlayerName != Data.RawPlayerName
		|| CachedObfuscateRevision != Data.ObfuscateRevision)
	{
		CachedRawPlayerName = Data.RawPlayerName;
		CachedObfuscateRevision = Data.ObfuscateRevision;

		Player->SetText(FText::FromString(ULibraryCommon::ObfuscateName(Data.RawPlayerName, this)));
	}

	// 4. DNA 图标
	UpdateDNAIcon(DNA1, Data.DNA1, CachedDNA1, AssetSubsystem);
	UpdateDNAIcon(DNA2, Data.DNA2, CachedDNA2, AssetSubsystem);

	// 5. 通用伤害与模式专属统计
	if (bFirstInit || CachedDamage != Data.Damage)
	{
		CachedDamage = Data.Damage;
		Damage->SetText(FText::AsNumber(CachedDamage, &NoGroupingOpts));
	}

	if (Mode == EScoreboardMode::Mutation)
	{
		if (bFirstInit || CachedSurvive != Data.Survive)
		{
			CachedSurvive = Data.Survive;
			Survive->SetText(FText::AsNumber(CachedSurvive, &NoGroupingOpts));
		}
		if (bFirstInit || CachedInfect != Data.Infect)
		{
			CachedInfect = Data.Infect;
			Infect->SetText(FText::AsNumber(CachedInfect, &NoGroupingOpts));
		}
	}
	else
	{
		if (bFirstInit || CachedKill != Data.Kill)
		{
			CachedKill = Data.Kill;
			Kill->SetText(FText::AsNumber(CachedKill, &NoGroupingOpts));
		}
		if (bFirstInit || CachedDeath != Data.Death)
		{
			CachedDeath = Data.Death;
			Death->SetText(FText::AsNumber(CachedDeath, &NoGroupingOpts));
		}
	}

	// 6. 平台与输入设备标识
	if (bFirstInit || CachedPlatformName != Data.PlatformName)
	{
		CachedPlatformName = Data.PlatformName;
		Platform->SetText(FText::FromString(CachedPlatformName));
	}

	if (bFirstInit || CachedInputType != Data.InputType)
	{
		CachedInputType = Data.InputType;
		FString InputTypeStr;
		switch (CachedInputType)
		{
		case ECommonInputType::MouseAndKeyboard:
			InputTypeStr = TEXT("KBM");
			break;
		case ECommonInputType::Gamepad:
			InputTypeStr = TEXT("Controller");
			break;
		case ECommonInputType::Touch:
			InputTypeStr = TEXT("Touch");
			break;
		default:
			break;
		}
		Input->SetText(FText::FromString(InputTypeStr));
	}

	// 7. P2P 聆听服房主标识 / 客户端网络延迟
	if (bFirstInit || bCachedIsHost != Data.bIsHost || (!Data.bIsHost && CachedPing != Data.Ping))
	{
		bCachedIsHost = Data.bIsHost;
		CachedPing = Data.Ping;
		if (Data.bIsHost)
		{
			Ping->SetText(LOCTEXT("Host", "Host"));
		}
		else
		{
			Ping->SetText(FText::AsNumber(CachedPing, &NoGroupingOpts));
		}
	}

	bRowInitialized = true;
}

#undef LOCTEXT_NAMESPACE
