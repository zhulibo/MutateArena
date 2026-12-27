#include "StateTreeTask_Mutant.h"

#include "AbilitySystemComponent.h"
#include "InputActionValue.h"
#include "StateTreeExecutionContext.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMathLibrary.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/Characters/MutantCharacter.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/GameplayTags.h"

// 追逐目标
EStateTreeRunStatus FStateTreeTask_MutantChase::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData<FInstanceDataType>(*this);
	if (InstanceData.TargetActor == nullptr) return EStateTreeRunStatus::Failed;

	AHumanCharacter* TargetHumanCharacter = Cast<AHumanCharacter>(InstanceData.TargetActor);
	AMutantCharacter* MyMutantCharacter = Cast<AMutantCharacter>(Context.GetOwner());
	
	if (TargetHumanCharacter == nullptr || TargetHumanCharacter->bIsDead
		|| MyMutantCharacter == nullptr || MyMutantCharacter->bIsDead) return EStateTreeRunStatus::Failed;

	ABasePlayerState* TargetBasePlayerState = TargetHumanCharacter->GetPlayerState<ABasePlayerState>();
	ABasePlayerState* MyBasePlayerState = MyMutantCharacter->GetPlayerState<ABasePlayerState>();
	if (TargetBasePlayerState && MyBasePlayerState)
	{
		if (TargetBasePlayerState->Team == MyBasePlayerState->Team)
		{
			return EStateTreeRunStatus::Failed;
		}
	}

	InstanceData.RepathTimer = 0.f;
	InstanceData.CachedPathPoints.Empty();
	InstanceData.CurrentPathIndex = 1;
	
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FStateTreeTask_MutantChase::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData<FInstanceDataType>(*this);
	if (InstanceData.TargetActor == nullptr) return EStateTreeRunStatus::Failed;
	
	AHumanCharacter* TargetHumanCharacter = Cast<AHumanCharacter>(InstanceData.TargetActor);
	AMutantCharacter* MyMutantCharacter = Cast<AMutantCharacter>(Context.GetOwner());
	
	if (TargetHumanCharacter == nullptr || TargetHumanCharacter->bIsDead
		|| MyMutantCharacter == nullptr || MyMutantCharacter->bIsDead) return EStateTreeRunStatus::Failed;
	
	ABasePlayerState* TargetBasePlayerState = TargetHumanCharacter->GetPlayerState<ABasePlayerState>();
	ABasePlayerState* MyBasePlayerState = MyMutantCharacter->GetPlayerState<ABasePlayerState>();
	if (TargetBasePlayerState && MyBasePlayerState)
	{
		if (TargetBasePlayerState->Team == MyBasePlayerState->Team)
		{
			return EStateTreeRunStatus::Failed;
		}
	}
	
	// [3. 获取位置]
	FVector MyLoc = MyMutantCharacter->GetActorLocation();
	FVector TargetLoc = InstanceData.TargetActor->GetActorLocation();

	// 计算距离的平方 (DistSquared)。
	// 计算机算平方根 (Sqrt) 很慢，所以游戏开发中通常比较“距离的平方”和“半径的平方”，效果一样但性能更好。
	float DistSq = FVector::DistSquared(MyLoc, TargetLoc);

	// [4. 判断是否到达终点]
	// 如果当前距离 < 设定的停止距离 (AcceptanceRadius)，说明走到了。
	// 返回 Succeeded，StateTree 就会切到下一个节点 (比如开始攻击)。
	if (DistSq < FMath::Square(InstanceData.AcceptanceRadius))
	{
		return EStateTreeRunStatus::Succeeded;
	}

	// [5. 获取导航系统]
	// 导航系统 (NavSystem) 是负责计算 "怎么绕过墙壁走到目标" 的系统。
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(MyMutantCharacter->GetWorld());
	if (!NavSys)
	{
		// 如果地图里没有放 NavMeshBoundsVolume (没有导航网格)，就只能沿直线走过去 (可能会撞墙)。
		FVector Direction = (TargetLoc - MyLoc).GetSafeNormal();
		MyMutantCharacter->AddMovementInput(Direction, 1.0f);
		return EStateTreeRunStatus::Running;
	}

	// 降频更新同步寻路路径，减少 Listen Server 主线程阻塞开销
	InstanceData.RepathTimer -= DeltaTime;
	if (InstanceData.RepathTimer <= 0.f || InstanceData.CachedPathPoints.Num() < 2)
	{
		UNavigationPath* NavPath = NavSys->FindPathToActorSynchronously(MyMutantCharacter->GetWorld(), MyLoc, InstanceData.TargetActor);
		if (NavPath && NavPath->PathPoints.Num() > 1)
		{
			InstanceData.CachedPathPoints = NavPath->PathPoints;
			InstanceData.CurrentPathIndex = 1;
		}
		else
		{
			InstanceData.CachedPathPoints.Empty();
			InstanceData.CurrentPathIndex = 1;
		}
		InstanceData.RepathTimer = InstanceData.RepathInterval;
	}

	while (InstanceData.CurrentPathIndex < InstanceData.CachedPathPoints.Num() - 1
		&& FVector::DistSquared2D(MyLoc, InstanceData.CachedPathPoints[InstanceData.CurrentPathIndex]) < FMath::Square(60.f))
	{
		++InstanceData.CurrentPathIndex;
	}

	if (InstanceData.CachedPathPoints.IsValidIndex(InstanceData.CurrentPathIndex))
	{
		FVector NextPoint = InstanceData.CachedPathPoints[InstanceData.CurrentPathIndex]; // 获取下一个路点

		// 计算方向向量：(目的地 - 当前地).标准化
		FVector Direction = (NextPoint - MyLoc).GetSafeNormal();

		// [模拟按键]：相当于玩家按下了 W 键，向该方向移动
		MyMutantCharacter->AddMovementInput(Direction, 1.0f);

		// [8. 模拟鼠标转向]
		// 对于 PlayerController，光让角色移动是不够的，必须旋转 Controller (摄像机/准星)
		if (APlayerController* PC = Cast<APlayerController>(MyMutantCharacter->GetController()))
		{
			FRotator CurrentRot = PC->GetControlRotation();
			FRotator MoveDirRot = Direction.Rotation(); // 移动方向产生的旋转
			
			FRotator LookAtTargetRot = UKismetMathLibrary::FindLookAtRotation(MyLoc + FVector(0, 0, 60), TargetLoc + FVector(0, 0, 60));

			// 组合出最终的完美目标旋转：Yaw(左右)看移动方向，Pitch(上下)看敌人
			FRotator DesiredRot = FRotator(LookAtTargetRot.Pitch, MoveDirRot.Yaw, 0.f);

			// 统一使用 RInterpTo 处理整个 Rotator，它会自动算出最短的旋转路径，完美避开砸地问题
			FRotator NewRot = FMath::RInterpTo(CurrentRot, DesiredRot, DeltaTime, InstanceData.RotationInterpSpeed);

			PC->SetControlRotation(NewRot);
		}
	}
	else
	{
		// [9. 容错处理]
		// 如果寻路失败了 (比如敌人跳到了导航网格外面)，就死马当活马医，直接沿直线走。
		FVector Direction = (TargetLoc - MyLoc).GetSafeNormal();
		MyMutantCharacter->AddMovementInput(Direction, 1.0f);
	}

	// [10. 继续运行]
	// 因为还没到达终点 (DistSq check 在上面)，所以返回 Running，下一帧继续执行这个函数。
	return EStateTreeRunStatus::Running;
}

// 攻击目标
EStateTreeRunStatus FStateTreeTask_MutantAttack::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& InstanceData = Context.GetInstanceData<FInstanceDataType>(*this);
	if (InstanceData.TargetActor == nullptr) return EStateTreeRunStatus::Failed;
	
	AHumanCharacter* TargetHumanCharacter = Cast<AHumanCharacter>(InstanceData.TargetActor);
	AMutantCharacter* MyMutantCharacter = Cast<AMutantCharacter>(Context.GetOwner());
	
	if (TargetHumanCharacter == nullptr || TargetHumanCharacter->bIsDead
		|| MyMutantCharacter == nullptr || MyMutantCharacter->bIsDead) return EStateTreeRunStatus::Failed;
	
	ABasePlayerState* TargetBasePlayerState = TargetHumanCharacter->GetPlayerState<ABasePlayerState>();
	ABasePlayerState* MyBasePlayerState = MyMutantCharacter->GetPlayerState<ABasePlayerState>();
	if (TargetBasePlayerState && MyBasePlayerState)
	{
		if (TargetBasePlayerState->Team == MyBasePlayerState->Team)
		{
			return EStateTreeRunStatus::Failed;
		}
	}
	
	MyMutantCharacter->HeavyAttackButtonPressed(FInputActionValue());
	
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FStateTreeTask_MutantAttack::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& InstanceData = Context.GetInstanceData<FInstanceDataType>(*this);
	if (InstanceData.TargetActor == nullptr) return EStateTreeRunStatus::Failed;
	
	AHumanCharacter* TargetHumanCharacter = Cast<AHumanCharacter>(InstanceData.TargetActor);
	AMutantCharacter* MyMutantCharacter = Cast<AMutantCharacter>(Context.GetOwner());
	
	if (TargetHumanCharacter == nullptr || TargetHumanCharacter->bIsDead
		|| MyMutantCharacter == nullptr || MyMutantCharacter->bIsDead) return EStateTreeRunStatus::Failed;
	
	ABasePlayerState* TargetBasePlayerState = TargetHumanCharacter->GetPlayerState<ABasePlayerState>();
	ABasePlayerState* MyBasePlayerState = MyMutantCharacter->GetPlayerState<ABasePlayerState>();
	if (TargetBasePlayerState && MyBasePlayerState)
	{
		if (TargetBasePlayerState->Team == MyBasePlayerState->Team)
		{
			return EStateTreeRunStatus::Failed;
		}
	}

	// 如果有目标，进行瞄准
	if (APlayerController* PC = Cast<APlayerController>(MyMutantCharacter->GetController()))
	{
		FVector MyLoc = MyMutantCharacter->GetActorLocation();
		FVector TargetLoc = InstanceData.TargetActor->GetActorLocation();

		FRotator LookAtRot = UKismetMathLibrary::FindLookAtRotation(MyLoc + FVector(0, 0, 60), TargetLoc + FVector(0, 0, 60));

		FRotator CurrentRot = PC->GetControlRotation();
		FRotator NewRot = FMath::RInterpTo(CurrentRot, LookAtRot, DeltaTime, InstanceData.RotationInterpSpeed);

		PC->SetControlRotation(NewRot);
	}
	
	if (UAbilitySystemComponent* ASC = MyMutantCharacter->GetAbilitySystemComponent())
	{
		if (!ASC->HasMatchingGameplayTag(TAG_ABILITY_MUTANT_ATTACK))
		{
			return EStateTreeRunStatus::Succeeded;
		}
	}
	else
	{
		return EStateTreeRunStatus::Failed;
	}

	return EStateTreeRunStatus::Running;
}

void FStateTreeTask_MutantAttack::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (AMutantCharacter* MyMutantCharacter = Cast<AMutantCharacter>(Context.GetOwner()))
	{
		MyMutantCharacter->HeavyAttackButtonReleased(FInputActionValue());
	}
}

// 随机走动
EStateTreeRunStatus FStateTreeTask_MutantWander::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData<FInstanceDataType>(*this);
	AMutantCharacter* MyMutantCharacter = Cast<AMutantCharacter>(Context.GetOwner());
	
	if (MyMutantCharacter == nullptr || MyMutantCharacter->bIsDead) 
	{
		return EStateTreeRunStatus::Failed;
	}

	// 获取导航系统，在角色周围寻找一个随机可达点
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(MyMutantCharacter->GetWorld()))
	{
		FNavLocation RandomNavLocation;
		// 使用 GetRandomReachablePointInRadius 获取半径内的随机点
		if (NavSys->GetRandomReachablePointInRadius(MyMutantCharacter->GetActorLocation(), InstanceData.WanderRadius, RandomNavLocation))
		{
			InstanceData.TargetLocation = RandomNavLocation.Location;
			InstanceData.RepathTimer = 0.f;
			InstanceData.CachedPathPoints.Empty();
			InstanceData.CurrentPathIndex = 1;
			return EStateTreeRunStatus::Running;
		}
	}

	// 如果找不到导航点，直接失败
	return EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FStateTreeTask_MutantWander::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	// UE_LOG(LogTemp, Warning, TEXT("随机走动 Tick"));
	FInstanceDataType& InstanceData = Context.GetInstanceData<FInstanceDataType>(*this);
	AMutantCharacter* MyMutantCharacter = Cast<AMutantCharacter>(Context.GetOwner());
	
	if (MyMutantCharacter == nullptr || MyMutantCharacter->bIsDead) return EStateTreeRunStatus::Failed;

	FVector MyLoc = MyMutantCharacter->GetActorLocation();

	// 检查是否到达了目标点
	float DistSq = FVector::DistSquared(MyLoc, InstanceData.TargetLocation);
	if (DistSq < FMath::Square(InstanceData.AcceptanceRadius))
	{
		// 到达目标点，任务成功完成
		return EStateTreeRunStatus::Succeeded;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(MyMutantCharacter->GetWorld());
	if (!NavSys)
	{
		return EStateTreeRunStatus::Failed;
	}

	// 降频更新同步寻路路径，减少 Listen Server 主线程阻塞开销
	InstanceData.RepathTimer -= DeltaTime;
	if (InstanceData.RepathTimer <= 0.f || InstanceData.CachedPathPoints.Num() < 2)
	{
		UNavigationPath* NavPath = NavSys->FindPathToLocationSynchronously(MyMutantCharacter->GetWorld(), MyLoc, InstanceData.TargetLocation);
		if (NavPath && NavPath->PathPoints.Num() > 1)
		{
			InstanceData.CachedPathPoints = NavPath->PathPoints;
			InstanceData.CurrentPathIndex = 1;
		}
		else
		{
			InstanceData.CachedPathPoints.Empty();
			InstanceData.CurrentPathIndex = 1;
		}
		InstanceData.RepathTimer = InstanceData.RepathInterval;
	}

	while (InstanceData.CurrentPathIndex < InstanceData.CachedPathPoints.Num() - 1
		&& FVector::DistSquared2D(MyLoc, InstanceData.CachedPathPoints[InstanceData.CurrentPathIndex]) < FMath::Square(60.f))
	{
		++InstanceData.CurrentPathIndex;
	}

	if (InstanceData.CachedPathPoints.IsValidIndex(InstanceData.CurrentPathIndex))
	{
		FVector NextPoint = InstanceData.CachedPathPoints[InstanceData.CurrentPathIndex];
		FVector Direction = (NextPoint - MyLoc).GetSafeNormal();

		MyMutantCharacter->AddMovementInput(Direction, 0.5f); // 0.5f 让走动速度比追逐(1.0f)稍微慢一点，看起来更像闲逛

		if (APlayerController* PC = Cast<APlayerController>(MyMutantCharacter->GetController()))
		{
			FRotator CurrentRot = PC->GetControlRotation();
			FRotator MoveDirRot = Direction.Rotation(); 
			
			// 闲逛时，只要看向移动方向即可
			FRotator DesiredRot = FRotator(0.f, MoveDirRot.Yaw, 0.f);
			FRotator NewRot = FMath::RInterpTo(CurrentRot, DesiredRot, DeltaTime, InstanceData.RotationInterpSpeed);

			PC->SetControlRotation(NewRot);
		}
	}
	else
	{
		// 如果路径突然无效了(比如中途被动态障碍物堵死)，可以返回 Succeeded 让他提前结束走动进入发呆状态
		return EStateTreeRunStatus::Succeeded;
	}

	return EStateTreeRunStatus::Running;
}
