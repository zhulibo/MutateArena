#include "MutationMutant.h"

#include "AbilitySystemComponent.h"
#include "CommonTextBlock.h"
#include "EnhancedInputSubsystems.h"
#include "GameplayEffect.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/MutantCharacter.h"
#include "MutateArena/Characters/Data/InputAsset.h"
#include "MutateArena/PlayerControllers/MutationController.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/UI/Common/CommonButton.h"
#include "Components/HorizontalBox.h"
#include "Engine/GameInstance.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/System/GameplayTags.h"

void UMutationMutant::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->OnMutantHealthChange.AddUObject(this, &ThisClass::OnMutantHealthChange);
		UISubsystem->OnSkillChange.AddUObject(this, &ThisClass::OnSkillChange);
		UISubsystem->OnRageChange.AddUObject(this, &ThisClass::OnRageChange);
		UISubsystem->OnLevelChange.AddUObject(this, &ThisClass::OnLevelChange);
		UISubsystem->OnKeyBindingsChanged.AddUObject(this, &ThisClass::RefreshSkillKeyIcon);
	}

	if (UEnhancedInputLocalPlayerSubsystem* EISubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetOwningLocalPlayer()))
	{
		// 变身为突变体注入 IMC_Mutant 或重建按键映射时同步刷新技能键位图标
		EISubsystem->ControlMappingsRebuiltDelegate.AddUniqueDynamic(this, &ThisClass::RefreshSkillKeyIcon);
	}
}

void UMutationMutant::NativeDestruct()
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->OnMutantHealthChange.RemoveAll(this);
		UISubsystem->OnSkillChange.RemoveAll(this);
		UISubsystem->OnRageChange.RemoveAll(this);
		UISubsystem->OnLevelChange.RemoveAll(this);
		UISubsystem->OnKeyBindingsChanged.RemoveAll(this);
	}

	if (UEnhancedInputLocalPlayerSubsystem* EISubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetOwningLocalPlayer()))
	{
		EISubsystem->ControlMappingsRebuiltDelegate.RemoveDynamic(this, &ThisClass::RefreshSkillKeyIcon);
	}

	Super::NativeDestruct();
}

void UMutationMutant::NativeConstruct()
{
	Super::NativeConstruct();

	RefreshSkillKeyIcon();
	
	// RageLabel->SetColorAndOpacity(Colors::Yellow);
	// Rage->SetColorAndOpacity(Colors::Yellow);
	// LevelLabel->SetColorAndOpacity(Colors::Yellow);
	// Level->SetColorAndOpacity(Colors::Yellow);
}

void UMutationMutant::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	if (bIsSkillReady) return;

	if (MutantCharacter == nullptr) MutantCharacter = Cast<AMutantCharacter>(GetOwningPlayerPawn());
	if (MutantCharacter && MutantCharacter->GetAbilitySystemComponent())
	{
		FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(TAG_CD_MUTANT_SKILL));
		TArray<float> Times = MutantCharacter->GetAbilitySystemComponent()->GetActiveEffectsTimeRemaining(Query);
		if (Times.Num() > 0)
		{
			float TimeRemaining = Times[0];
			if (TimeRemaining > 1.0f)
			{
				SkillCD->SetText(FText::AsNumber(FMath::CeilToInt(TimeRemaining)));
			}
			else
			{
				FNumberFormattingOptions Opts;
				Opts.SetMaximumFractionalDigits(1);
				Opts.SetMinimumFractionalDigits(1);
				SkillCD->SetText(FText::AsNumber(TimeRemaining, &Opts));
			}
		}
	}
}

void UMutationMutant::OnMutantHealthChange(float TempHealth)
{
	FNumberFormattingOptions Opts;
	Opts.RoundingMode = ERoundingMode::ToPositiveInfinity; // 向上取整
	Opts.SetUseGrouping(false); // 不使用千位分隔符
	Opts.SetMaximumFractionalDigits(0);
	Health->SetText(FText::AsNumber(TempHealth, &Opts));
}

void UMutationMutant::OnSkillChange(bool bIsReady)
{
	// 设置透明度
	SkillButton->SetRenderOpacity(bIsReady ? 1.f : .2f);
	
	bIsSkillReady = bIsReady;
	
	if (bIsReady)
	{
		SkillCD->SetText(FText::FromString(""));
	}
}

void UMutationMutant::RefreshSkillKeyIcon()
{
	if (UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>())
	{
		if (AssetSubsystem->InputAsset && SkillButton)
		{
			SkillButton->RefreshEnhancedInputAction(AssetSubsystem->InputAsset->SkillAction);
		}
	}
}

void UMutationMutant::OnRageChange(float TempRage)
{
	FNumberFormattingOptions Opts;
	Opts.RoundingMode = ERoundingMode::ToPositiveInfinity; // 向上取整
	Opts.SetUseGrouping(false); // 不使用千位分隔符
	Opts.SetMaximumFractionalDigits(0);
	Rage->SetText(FText::AsNumber(TempRage, &Opts));
}

void UMutationMutant::OnLevelChange(float TempLevel)
{
	FNumberFormattingOptions Opts;
	Opts.RoundingMode = ERoundingMode::ToPositiveInfinity; // 向上取整
	Opts.SetUseGrouping(false); // 不使用千位分隔符
	Opts.SetMaximumFractionalDigits(0);
	Level->SetText(FText::AsNumber(TempLevel, &Opts));
}
