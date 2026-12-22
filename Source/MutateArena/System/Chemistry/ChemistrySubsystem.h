#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameplayTagContainer.h"
#include "ChemistryTypes.h"
#include "ChemistrySubsystem.generated.h"

class UChemistryComponent;
class UDataTable;

/**
 * 化学交互规则矩阵子系统：集中管理 (SourceTag + TargetTag -> ReactionTag) 规则并派发反应上下文
 */
UCLASS()
class MUTATEARENA_API UChemistrySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	void RegisterRule(const FChemistryRule& Rule);
	void LoadRulesFromDataTable(const UDataTable* RuleTable);

	// 评估两个活跃化学组件之间的单向作用（Source -> Target）
	void EvaluateDirectionalInteraction(UChemistryComponent* Source, UChemistryComponent* Target, const FVector& Origin, const FVector& Direction,
	                                    float Radius = 0.f, float Intensity = 1.f);

	// 由无常驻化学组件的瞬时刺激源（如子弹）直接向目标施加刺激
	void TriggerDirectStimulus(FGameplayTag StimulusTag, AActor* SourceActor, UChemistryComponent* Target, const FVector& Origin, const FVector& Direction,
	                           float Radius = 0.f, float Intensity = 1.f);

	// 向半径内所有处于 ECC::Chemistry 通道的化学组件广播径向刺激（如手雷爆炸）
	void BroadcastRadialStimulus(FGameplayTag StimulusTag, AActor* SourceActor, const FVector& Origin, float Radius, float Intensity = 1.f);

private:
	TArray<FChemistryRule> Rules;
};
