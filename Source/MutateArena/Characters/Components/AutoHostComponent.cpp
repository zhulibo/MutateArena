#include "AutoHostComponent.h"

#include "TimerManager.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/DevSetting.h"
#include "MutateArena/System/UISubsystem.h"
#include "Components/StateTreeComponent.h"
#include "Engine/LocalPlayer.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"

UAutoHostComponent::UAutoHostComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAutoHostComponent::SetupPerceptionComponents(
	UStateTreeComponent* InStateTreeComp,
	UAIPerceptionComponent* InAIPerceptionComp,
	UAISenseConfig_Sight* InSightConfig,
	UAIPerceptionStimuliSourceComponent* InStimuliSourceComp)
{
	InStateTreeComp->SetStartLogicAutomatically(false);

	InAIPerceptionComp->SetAutoActivate(false);
	InSightConfig->SightRadius = 2000.0f; // 视野半径
	InSightConfig->LoseSightRadius = 2200.0f; // 丢失视野半径
	InSightConfig->PeripheralVisionAngleDegrees = 90.0f; // 视角(90度，即前方180度范围)
	InSightConfig->SetMaxAge(3.0f); // 记忆时间 (目标消失3秒后忘记)
	// 让感知系统能检测所有阵营（因为默认只能检测"敌人"，而PlayerController没有默认的TeamID逻辑，可能需实现队伍接口）
	InSightConfig->DetectionByAffiliation.bDetectEnemies = true;
	InSightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	InSightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	InAIPerceptionComp->ConfigureSense(*InSightConfig);
	InAIPerceptionComp->SetDominantSense(InSightConfig->GetSenseImplementation());

	InStimuliSourceComp->RegisterForSense(UAISense_Sight::StaticClass());
	InStimuliSourceComp->RegisterWithPerceptionSystem();
}

void UAutoHostComponent::BeginPlay()
{
	Super::BeginPlay();

	BaseChar = Cast<ABaseCharacter>(GetOwner());
	if (BaseChar)
	{
		StateTreeComp = BaseChar->FindComponentByClass<UStateTreeComponent>();
		AIPerceptionComp = BaseChar->FindComponentByClass<UAIPerceptionComponent>();
	}
	
	if (AIPerceptionComp)
	{
		AIPerceptionComp->OnTargetPerceptionUpdated.AddDynamic(this, &ThisClass::OnTargetPerceptionUpdated);
	}
}

void UAutoHostComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bIsAutoHosting)
	{
		bIsAutoHosting = false;
		if (BaseChar)
		{
			if (ABasePlayerState* PS = BaseChar->GetPlayerState<ABasePlayerState>())
			{
				PS->ServerSetAutoHosting(false);
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}

void UAutoHostComponent::StartAFKCheck()
{
	// 只有本地激活感知
	if (AIPerceptionComp)
	{
		AIPerceptionComp->Activate(true);
	}

	if (!GetWorld()) return;
	
	GetWorld()->GetTimerManager().SetTimer(AFKCheckTimerHandle, this, &ThisClass::CheckIdleStatus, 1.0f, true);
}

void UAutoHostComponent::UpdateActiveTime()
{
	if (!GetWorld() || BaseChar == nullptr) return;
	
	ABaseController* BaseController = Cast<ABaseController>(BaseChar->GetController());
	if (BaseController == nullptr) return;
	
	BaseController->LastActiveTime = GetWorld()->GetTimeSeconds();
	
	if (bIsAutoHosting)
	{
		StopAutoHost();
	}
}

void UAutoHostComponent::CheckIdleStatus()
{
	if (!GetWorld() || BaseChar == nullptr) return;

	ABaseController* BaseController = Cast<ABaseController>(BaseChar->GetController());
	if (BaseController == nullptr) return;
	
	const float CurrentTime = GetWorld()->GetTimeSeconds();
	
	float AFKHostingTime = 60.f;
	
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::PIE)
	{
		AFKHostingTime = GetDefault<UDevSetting>()->AFKHostingTime;
	}
#endif
	
	if (CurrentTime - BaseController->LastActiveTime > AFKHostingTime)
	{
		if (!bIsAutoHosting)
		{
			StartAutoHost();
		}
	}
}

void UAutoHostComponent::StartAutoHost()
{
	bIsAutoHosting = true;
	if (BaseChar)
	{
		if (ABasePlayerState* PS = BaseChar->GetPlayerState<ABasePlayerState>())
		{
			PS->ServerSetAutoHosting(true);
		}
	}
	
	if (StateTreeComp)
	{
		StateTreeComp->StartLogic();
	}
	
	BroadcastAFKUIState(true);
}

void UAutoHostComponent::StopAutoHost()
{
	bIsAutoHosting = false;
	if (BaseChar)
	{
		if (ABasePlayerState* PS = BaseChar->GetPlayerState<ABasePlayerState>())
		{
			PS->ServerSetAutoHosting(false);
		}
	}
	
	if (StateTreeComp)
	{
		StateTreeComp->StopLogic(TEXT("PlayerInput"));
	}
	
	BroadcastAFKUIState(false);
}

void UAutoHostComponent::BroadcastAFKUIState(bool bIsHosting)
{
	if (!BaseChar) return;
	
	if (ABaseController* BaseController = Cast<ABaseController>(BaseChar->GetController()))
	{
		if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(BaseController->GetLocalPlayer()))
		{
			UISubsystem->OnAFKHosting.Broadcast(bIsHosting);
		}
	}
}

void UAutoHostComponent::OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	// if (Stimulus.WasSuccessfullySensed())
	// {
	// 	UE_LOG(LogTemp, Warning, TEXT("I see you: %s"), *Actor->GetName());
	// }
	// else
	// {
	// 	UE_LOG(LogTemp, Warning, TEXT("Lost sight of: %s"), *Actor->GetName());
	// }
}

AActor* UAutoHostComponent::GetBestPerceivedTarget()
{
	if (AIPerceptionComp == nullptr || BaseChar == nullptr) return nullptr;

	TArray<AActor*> PerceivedActors;
	AIPerceptionComp->GetKnownPerceivedActors(UAISense_Sight::StaticClass(), PerceivedActors);

	AActor* BestTarget = nullptr;
	float MinDistSq = FLT_MAX;
	FVector MyLoc = BaseChar->GetActorLocation();
	ABasePlayerState* MyPlayerState = BaseChar->GetPlayerState<ABasePlayerState>();

	for (AActor* Target : PerceivedActors)
	{
		if (Target == nullptr || Target == BaseChar) continue;
		
		ABaseCharacter* TargetBaseCharacter = Cast<ABaseCharacter>(Target);
		if (MyPlayerState && TargetBaseCharacter)
		{
			if (TargetBaseCharacter->bIsDead) continue;
			
			if (ABasePlayerState* TargetPlayerState = TargetBaseCharacter->GetPlayerState<ABasePlayerState>())
			{
				if (MyPlayerState->Team == TargetPlayerState->Team)
				{
					continue;
				}
			}
		}
		
		float DistSq = FVector::DistSquared(MyLoc, Target->GetActorLocation());
		if (DistSq < MinDistSq)
		{
			MinDistSq = DistSq;
			BestTarget = Target;
		}
	}
	
	return BestTarget;
}
