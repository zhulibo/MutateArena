#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AutoHostComponent.generated.h"

struct FAIStimulus;
class UStateTreeComponent;
class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAIPerceptionStimuliSourceComponent;

UCLASS()
class MUTATEARENA_API UAutoHostComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	UAutoHostComponent();
	
	// 在角色构造函数中调用，配置 AFK 状态树与视觉感知组件默认值
	static void SetupPerceptionComponents(
		UStateTreeComponent* InStateTreeComp,
		UAIPerceptionComponent* InAIPerceptionComp,
		UAISenseConfig_Sight* InSightConfig,
		UAIPerceptionStimuliSourceComponent* InStimuliSourceComp
	);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	void StartAFKCheck();
	void UpdateActiveTime();
	UFUNCTION()
	AActor* GetBestPerceivedTarget();

protected:
	UPROPERTY()
	class ABaseCharacter* BaseChar;
	UPROPERTY()
	class UStateTreeComponent* StateTreeComp;
	UPROPERTY()
	class UAIPerceptionComponent* AIPerceptionComp;
	
	FTimerHandle AFKCheckTimerHandle;
	bool bIsAutoHosting = false;
	
	UFUNCTION()
	void CheckIdleStatus();

	void StartAutoHost();
	void StopAutoHost();

	void BroadcastAFKUIState(bool bIsHosting);
	
	UFUNCTION()
	void OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
	
};
