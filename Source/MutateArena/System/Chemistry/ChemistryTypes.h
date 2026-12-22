#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "ChemistryTypes.generated.h"

class UChemistryComponent;

/**
 * 化学反应上下文：统一承载反应类型、刺激源与空间信息（供灭火、炸散烟雾、子弹穿烟打洞等复用）
 */
USTRUCT(BlueprintType)
struct MUTATEARENA_API FChemistryReactionContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Chemistry")
	FGameplayTag ReactionTag;

	UPROPERTY(BlueprintReadOnly, Category = "Chemistry")
	FGameplayTag StimulusTag;

	UPROPERTY(BlueprintReadOnly, Category = "Chemistry")
	TWeakObjectPtr<AActor> SourceActor;

	UPROPERTY(BlueprintReadOnly, Category = "Chemistry")
	TWeakObjectPtr<UChemistryComponent> SourceComp;

	// 接触点 / 爆炸中心 / 子弹入射点
	UPROPERTY(BlueprintReadOnly, Category = "Chemistry")
	FVector Origin = FVector::ZeroVector;

	// 冲击或弹道单位方向
	UPROPERTY(BlueprintReadOnly, Category = "Chemistry")
	FVector Direction = FVector::ZeroVector;

	// 影响半径（如手雷爆炸半径 / 子弹穿孔半径）
	UPROPERTY(BlueprintReadOnly, Category = "Chemistry")
	float Radius = 0.f;

	// 强度（如伤害或穿透力）
	UPROPERTY(BlueprintReadOnly, Category = "Chemistry")
	float Intensity = 1.f;
};

/**
 * 化学交互规则矩阵单行定义（支持代码注册或 DataTable 配置）
 */
USTRUCT(BlueprintType)
struct MUTATEARENA_API FChemistryRule : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chemistry")
	FGameplayTag SourceTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chemistry")
	FGameplayTag TargetTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chemistry")
	FGameplayTag ReactionTag;

	// 是否仅在权威端（服务端）结算
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chemistry")
	bool bAuthorityOnly = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnChemistryReactionSignature, const FChemistryReactionContext&, Context);
