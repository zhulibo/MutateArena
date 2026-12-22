#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "ChemistryTypes.h"
#include "ChemistryComponent.generated.h"

class UPrimitiveComponent;

/**
 * 化学/元素组件：描述 Actor 的材质、当前散发的元素与状态标签，并绑定现有体积触发涌现反应
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class MUTATEARENA_API UChemistryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UChemistryComponent();

	// 物理材质标签（如 Chem.Material.Electronics / Chem.Material.Wood）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chemistry")
	FGameplayTagContainer MaterialTags;

	// 当前散发的元素标签（如 Chem.Element.Water / Fire / Smoke）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chemistry")
	FGameplayTagContainer ElementTags;

	// 当前附着的状态标签（如 Chem.State.Wet / Burning）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chemistry")
	FGameplayTagContainer StateTags;

	// 刺激源与接收端总开关（例如燃烧瓶未投出前保持关闭）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chemistry")
	bool bStimulusActive = true;

	// 反应触发委托，由宿主 Actor 绑定各自具体行为
	UPROPERTY(BlueprintAssignable, Category = "Chemistry")
	FOnChemistryReactionSignature OnReaction;

	// 绑定宿主已有的检测体积（不新建多余碰撞体）
	UFUNCTION(BlueprintCallable, Category = "Chemistry")
	void BindVolume(UPrimitiveComponent* InVolume);

	// 切换刺激源激活状态；从 false 变为 true 时自动评估当前已存在的重叠
	UFUNCTION(BlueprintCallable, Category = "Chemistry")
	void SetStimulusActive(bool bActive);

	// 主动扫描所有已绑定体积当前的重叠目标，双向触发一次规则判定
	UFUNCTION(BlueprintCallable, Category = "Chemistry")
	void EvaluateCurrentOverlaps();

	// 查询 MaterialTags / ElementTags / StateTags 中是否包含指定标签（支持层级匹配）
	UFUNCTION(BlueprintPure, Category = "Chemistry")
	bool HasAnyTag(FGameplayTag Tag) const;

	// 查询是否处于激活状态且带有指定元素标签
	UFUNCTION(BlueprintPure, Category = "Chemistry")
	bool HasElementTag(FGameplayTag Tag) const;

	// 查询当前已绑定体积是否重叠着携带指定元素标签的活跃 UChemistryComponent
	bool IsOverlappingElement(FGameplayTag ElementTag, UChemistryComponent** OutSourceComp = nullptr) const;

	// 由 UChemistrySubsystem 调用，向宿主广播化学反应
	void NotifyReaction(const FChemistryReactionContext& Context);

protected:
	UFUNCTION()
	void OnVolumeBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
	                          const FHitResult& SweepResult);

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UPrimitiveComponent>> BoundVolumes;
};
