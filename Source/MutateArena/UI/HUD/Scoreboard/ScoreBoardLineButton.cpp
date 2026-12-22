#include "ScoreBoardLineButton.h"

#include "CommonInputTypeEnum.h"
#include "CommonLazyImage.h"
#include "CommonTextBlock.h"
#include "Components/SizeBox.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/Data/DNAAsset2.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/Utils/LibraryCommon.h"

#define LOCTEXT_NAMESPACE "UScoreBoardLineButton"

void UScoreBoardLineButton::SetColumnWidgetVisibility(UWidget* Widget, bool bVisible)
{
	if (!Widget) return;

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

void UScoreBoardLineButton::ConfigureColumns(EScoreboardMode Mode)
{
	if (bColumnsConfigured && CachedMode == Mode) return;

	bColumnsConfigured = true;
	CachedMode = Mode;

	const bool bIsMutation = (Mode == EScoreboardMode::Mutation);
	SetColumnWidgetVisibility(Survive, bIsMutation);
	SetColumnWidgetVisibility(Infect, bIsMutation);
	SetColumnWidgetVisibility(Kill, !bIsMutation);
	SetColumnWidgetVisibility(Death, !bIsMutation);
}

void UScoreBoardLineButton::UpdateDNAIcon(UCommonLazyImage* ImageWidget, EDNA2 NewDNA, EDNA2& CachedDNA, UAssetSubsystem* AssetSubsystem)
{
	if (!ImageWidget) return;
	if (bRowInitialized && CachedDNA == NewDNA) return;

	CachedDNA = NewDNA;

	if (NewDNA != EDNA2::None && AssetSubsystem)
	{
		if (UDNAAsset2* DNAAsset = AssetSubsystem->GetDNAAssetByType(NewDNA))
		{
			ImageWidget->SetBrushFromLazyTexture(DNAAsset->Icon);
			ImageWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			return;
		}
	}

	ImageWidget->SetVisibility(ESlateVisibility::Hidden);
}

void UScoreBoardLineButton::UpdatePlayerData(const ABasePlayerState* PlayerState, const ABasePlayerState* LocalPlayerState, EScoreboardMode Mode, UAssetSubsystem* AssetSubsystem)
{
	if (!PlayerState) return;

	ConfigureColumns(Mode);

	static FNumberFormattingOptions NoGroupingOpts;
	static bool bOptsInitialized = false;
	if (!bOptsInitialized)
	{
		NoGroupingOpts.SetUseGrouping(false);
		bOptsInitialized = true;
	}

	const bool bFirstInit = !bRowInitialized;

	// 阵营配色
	FLinearColor TargetColor = Colors::White;
	if (Mode == EScoreboardMode::Mutation)
	{
		if (PlayerState->Team == ETeam::Team1)
		{
			TargetColor = Colors::Blue;
		}
		else if (PlayerState->Team == ETeam::Team2)
		{
			TargetColor = Colors::Red;
		}
	}
	else if (LocalPlayerState && PlayerState->Team != ETeam::NoTeam)
	{
		TargetColor = (PlayerState->Team == LocalPlayerState->Team) ? Colors::Blue : Colors::Red;
	}

	// 死亡或观战玩家灰显
	const ABaseCharacter* Char = Cast<ABaseCharacter>(PlayerState->GetPawn());
	const bool bIsInactive = PlayerState->IsSpectator() || (Char && Char->bIsDead);
	if (bIsInactive)
	{
		TargetColor = Colors::Grey;
	}
	if (bFirstInit || bCachedInactive != bIsInactive)
	{
		bCachedInactive = bIsInactive;
		SetRenderOpacity(bIsInactive ? 0.45f : 1.f);
	}

	if (bFirstInit || CachedColor != TargetColor)
	{
		CachedColor = TargetColor;
		Player->SetColorAndOpacity(TargetColor);
		Damage->SetColorAndOpacity(TargetColor);
		if (Mode == EScoreboardMode::Mutation)
		{
			Survive->SetColorAndOpacity(TargetColor);
			Infect->SetColorAndOpacity(TargetColor);
		}
		else
		{
			Kill->SetColorAndOpacity(TargetColor);
			Death->SetColorAndOpacity(TargetColor);
		}
		Platform->SetColorAndOpacity(TargetColor);
		Input->SetColorAndOpacity(TargetColor);
		Ping->SetColorAndOpacity(TargetColor);
	}

	// 玩家名 + AFK 标识
	FString DisplayName = ULibraryCommon::ObfuscateName(PlayerState->GetPlayerName(), this);
	if (PlayerState->bIsAutoHosting)
	{
		DisplayName += TEXT(" [AFK]");
	}
	if (bFirstInit || CachedDisplayName != DisplayName)
	{
		CachedDisplayName = DisplayName;
		Player->SetText(FText::FromString(DisplayName));
	}

	// DNA 图标（缓存防重复加载及复用残留）
	UpdateDNAIcon(DNA1, PlayerState->DNA1, CachedDNA1, AssetSubsystem);
	UpdateDNAIcon(DNA2, PlayerState->DNA2, CachedDNA2, AssetSubsystem);

	// 伤害
	const int32 DamageInt = FMath::RoundToInt(PlayerState->Damage);
	if (bFirstInit || CachedDamage != DamageInt)
	{
		CachedDamage = DamageInt;
		Damage->SetText(FText::AsNumber(DamageInt, &NoGroupingOpts));
	}

	// 模式专属统计
	if (Mode == EScoreboardMode::Mutation)
	{
		if (bFirstInit || CachedSurvive != PlayerState->Survive)
		{
			CachedSurvive = PlayerState->Survive;
			Survive->SetText(FText::AsNumber(CachedSurvive, &NoGroupingOpts));
		}
		if (bFirstInit || CachedInfect != PlayerState->Infect)
		{
			CachedInfect = PlayerState->Infect;
			Infect->SetText(FText::AsNumber(CachedInfect, &NoGroupingOpts));
		}
	}
	else
	{
		if (bFirstInit || CachedKill != PlayerState->Kill)
		{
			CachedKill = PlayerState->Kill;
			Kill->SetText(FText::AsNumber(CachedKill, &NoGroupingOpts));
		}
		if (bFirstInit || CachedDeath != PlayerState->Death)
		{
			CachedDeath = PlayerState->Death;
			Death->SetText(FText::AsNumber(CachedDeath, &NoGroupingOpts));
		}
	}

	// 平台（来自对应玩家上报的同步字段）
	if (bFirstInit || CachedPlatformName != PlayerState->PlatformName)
	{
		CachedPlatformName = PlayerState->PlatformName;
		Platform->SetText(FText::FromString(CachedPlatformName));
	}

	// 输入设备
	if (bFirstInit || CachedInputType != PlayerState->InputType)
	{
		CachedInputType = PlayerState->InputType;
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

	// 延迟 / P2P 房主标识
	const bool bIsHost = PlayerState->bIsHost;
	const int32 PingInt = bIsHost ? 0 : FMath::RoundToInt(PlayerState->GetPingInMilliseconds());
	if (bFirstInit || bCachedIsHost != bIsHost || (!bIsHost && CachedPing != PingInt))
	{
		bCachedIsHost = bIsHost;
		CachedPing = PingInt;
		if (bIsHost)
		{
			Ping->SetText(LOCTEXT("Host", "Host"));
		}
		else
		{
			Ping->SetText(FText::AsNumber(PingInt, &NoGroupingOpts));
		}
	}

	bRowInitialized = true;
}

#undef LOCTEXT_NAMESPACE
