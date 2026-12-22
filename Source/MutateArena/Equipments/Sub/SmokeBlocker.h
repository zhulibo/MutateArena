#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SmokeBlocker.generated.h"

class USphereComponent;
class UChemistryComponent;
struct FChemistryReactionContext;

UCLASS()
class MUTATEARENA_API ASmokeBlocker : public AActor
{
	GENERATED_BODY()

public:
	ASmokeBlocker();

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnChemistryReaction(const FChemistryReactionContext& Context);

	// 遮挡视线并用于烟雾化学交互（烟灭火、手雷炸散、子弹穿烟）的球体组件
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<USphereComponent> SmokeBlockerSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UChemistryComponent> ChemistryComp;
};
