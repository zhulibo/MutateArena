#include "MAMovementComponent.h"

#include "AbilitySystemComponent.h"
#include "FootstepComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerState.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/Utils/LibraryCombat.h"

UMAMovementComponent::UMAMovementComponent()
{
}

void UMAMovementComponent::BeginPlay()
{
	Super::BeginPlay();

	if (CharacterOwner)
	{
		CharacterOwner->GetCapsuleComponent()->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnLadderBeginOverlap);
		CharacterOwner->GetCapsuleComponent()->OnComponentEndOverlap.AddDynamic(this, &ThisClass::OnLadderEndOverlap);
	}
}

bool UMAMovementComponent::CanAttemptJump() const
{
   // 移除引擎源码中的 !bWantsToCrouch 限制，允许蹲跳
   return IsJumpAllowed() && (IsMovingOnGround() || IsFalling());
}

void UMAMovementComponent::ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations)
{
   // 记录落地时间并打开 bCanTriggerBHop
   LastLandedTime = GetWorld()->GetTimeSeconds();
   bCanTriggerBHop = true;

   Super::ProcessLanded(Hit, remainingTime, Iterations);
}

bool UMAMovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
   if (ABaseCharacter* BaseCharacter = Cast<ABaseCharacter>(CharacterOwner))
   {
      const double CurrentTime = GetWorld()->GetTimeSeconds();

      // 无论是“落地前 BHopPreLandBufferTime 预输入(在Landed里触发Jump)”还是“落地后 BHopPostLandGraceTime 内按键”，
      // 最终走到 DoJump 时，距离 ProcessLanded 的时间差都在 BHopPostLandGraceTime 以内！
      // 服务端放宽 0.02s 容差以吸收网络帧切片误差
      const float PostLandWindow = (BaseCharacter->HasAuthority() && !BaseCharacter->IsLocallyControlled()) ? BHopPostLandGraceTime + 0.02f : BHopPostLandGraceTime;
      const bool bIsBHop = bCanTriggerBHop && ((CurrentTime - LastLandedTime) <= PostLandWindow);

      if (bIsBHop)
      {
         JumpZVelocity = BaseCharacter->GetJumpZVelocity() * 1.2f;
      }
      else
      {
         JumpZVelocity = BaseCharacter->GetJumpZVelocity();
      }

      // 消耗掉连跳状态，防止单次落地多次触发
      bCanTriggerBHop = false;
   }

   return Super::DoJump(bReplayingMoves, DeltaTime);
}

float UMAMovementComponent::GetCurrentMaxWalkSpeed() const
{
	float Speed = MaxWalkSpeed;
	if (const ABaseCharacter* BaseChar = Cast<ABaseCharacter>(CharacterOwner))
	{
		const float AttrSpeed = BaseChar->GetMaxWalkSpeed();
		if (AttrSpeed > 0.f)
		{
			Speed = AttrSpeed * BaseChar->GetMoveSpeedMultiplier();
		}
	}
	return Speed;
}

float UMAMovementComponent::GetMaxSpeed() const
{
	switch (MovementMode)
	{
	case MOVE_Walking:
	case MOVE_NavWalking:
	{
		const float EffectiveWalkSpeed = GetCurrentMaxWalkSpeed();
		if (IsCrouching())
		{
			// 落地瞬间如果处于鬼跳宽限期内，返回站立速度上限，防止 CalcVelocity 把动量 Clamp 到蹲伏速度
			if (GetWorld() && GetWorld()->GetTimeSeconds() - LastLandedTime <= BHopPostLandGraceTime)
			{
				return EffectiveWalkSpeed;
			}
			return EffectiveWalkSpeed * 0.5f;
		}
		return EffectiveWalkSpeed;
	}
	case MOVE_Falling:
		// 空中（含空中蹲跳）按站立有效速度上限计算，避免 AirControl 被蹲伏速度截断
		return GetCurrentMaxWalkSpeed();
	case MOVE_Custom:
		if (CustomMovementMode == CMOVE_Ladder)
		{
			return GetCurrentMaxWalkSpeed() * LadderSpeedMultiplier;
		}
		return MaxCustomMovementSpeed;
	default:
		return Super::GetMaxSpeed();
	}
}

// 临时提高 MaxStepHeight 为45.f（ABaseCharacter 中设为了 MaxStepHeight = 20.f）。允许角色跨上较高障碍物，同时保证从较低边缘走下时能脱离地面进入 Falling 状态并触发 Landed 事件
bool UMAMovementComponent::StepUp(const FVector& GravDir, const FVector& Delta, const FHitResult& InHit, FStepDownResult* OutStepDownResult)
{
	TGuardValue<float> StepHeightGuard(MaxStepHeight, 45.f);

	return Super::StepUp(GravDir, Delta, InHit, OutStepDownResult);
}

void UMAMovementComponent::PhysCustom(float deltaTime, int32 Iterations)
{
    Super::PhysCustom(deltaTime, Iterations);

    // 根据当前的自定义模式路由到不同的逻辑
    switch (CustomMovementMode)
    {
    case CMOVE_Ladder:
       PhysLadder(deltaTime, Iterations);
       break;
    default:
       break;
    }
}

void UMAMovementComponent::PhysLadder(float deltaTime, int32 Iterations)
{
    if (deltaTime < MIN_TICK_TIME) return;

    // 【动态计算梯子速度】：实时读取当前有效行走速度，加减速/持枪/机瞄状态自动同步变化
    float CurrentLadderSpeed = GetCurrentMaxWalkSpeed() * LadderSpeedMultiplier;

    // 1. 获取输入并计算目标速度
    FVector InputAcceleration = GetCurrentAcceleration();
    
    // 提取垂直方向意图 (+1 向上, -1 向下, 0 不动)
    float ZDirection = FMath::Sign(InputAcceleration.Z);

    // 提取水平方向意图，并应用动态速度和横向灵敏度倍率
    FVector HorizontalVelocity = InputAcceleration;
    HorizontalVelocity.Z = 0.0f; 
    HorizontalVelocity = HorizontalVelocity.GetSafeNormal() * (CurrentLadderSpeed * LadderLateralSpeedMultiplier); 

    // 组合出当前帧在梯子上的期望速度
    Velocity = FVector(HorizontalVelocity.X, HorizontalVelocity.Y, ZDirection * CurrentLadderSpeed);

    // 【核心分离物理运算：先算上下，再算左右】
    
    // --- 第一步：处理垂直移动 (Z轴) ---
    if (Velocity.Z != 0.0f)
    {
       FVector ZDelta = FVector(0.0f, 0.0f, Velocity.Z) * deltaTime;
       FHitResult ZHit(1.f);
       SafeMoveUpdatedComponent(ZDelta, UpdatedComponent->GetComponentQuat(), true, ZHit);

       // 如果头顶或脚底撞到东西
       if (ZHit.IsValidBlockingHit())
       {
          // 检查我们踩到的东西是不是另一个玩家 (Pawn)
          bool bHitOtherPlayer = ZHit.GetActor() && ZHit.GetActor()->IsA<APawn>();

          // 【退到底部检测】：只有往下退，且撞到平地（符合行走坡度），且【不是踩在别人头上】时，才退出梯子
          if (Velocity.Z < 0.0f && ZHit.ImpactNormal.Z >= GetWalkableFloorZ() && !bHitOtherPlayer) 
          {
             // 确实踩到真正的地面了，退出梯子模式
             SetMovementMode(MOVE_Falling); 
             
             // 将速度清零，避免引擎将残留的向下速度计算为掉落伤害
             Velocity = FVector::ZeroVector; 
             
             return; // 已经脱离梯子，直接结束本帧的梯子物理计算
          }

          // 其他所有阻挡情况：撞到天花板、撞到下方/上方玩家的胶囊体、或者踩到不可站立的陡峭岩石
          // 仅仅停住垂直移动，保留在梯子上
          Velocity.Z = 0.0f; 
       }
    }

    // --- 第二步：处理水平移动 (XY轴) ---
    if (Velocity.SizeSquared2D() > 0.0f)
    {
       FVector XYDelta = FVector(Velocity.X, Velocity.Y, 0.0f) * deltaTime;
       FHitResult XYHit(1.f);
       SafeMoveUpdatedComponent(XYDelta, UpdatedComponent->GetComponentQuat(), true, XYHit);

       // 如果左右平移撞到了墙壁或旁边的玩家
       if (XYHit.IsValidBlockingHit())
       {
          // 使用引擎原生的滑动函数，这样在梯子上左右平移撞墙时会贴着墙壁顺滑移动
          SlideAlongSurface(XYDelta, 1.f - XYHit.Time, XYHit.Normal, XYHit, true);
       }
    }
}

void UMAMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
   // 1. 空中阶段：执行 Quake/Source 风格的空速投影加速
   if (MovementMode == MOVE_Falling && CustomMovementMode == CMOVE_None && !HasAnimRootMotion() && !CurrentRootMotion.HasActiveRootMotionSources())
   {
      const float OriginalZ = Velocity.Z;
      const FVector WishDir = Acceleration.GetSafeNormal2D();
      const float WishSpeed = WishDir.IsNearlyZero() ? 0.0f : MaxAirSpeed;

      ApplyQuakeAirAccelerate(DeltaTime, WishDir, WishSpeed);

      Velocity.Z = OriginalZ;
      return; // 绕过引擎默认的空气阻力和截断
   }

   // 2. 地面蹲伏阶段：如果处于鬼跳落地宽限期内，将摩擦力与制动减速度清零
   if (IsCrouching() && IsMovingOnGround() && GetWorld())
   {
      if (GetWorld()->GetTimeSeconds() - LastLandedTime <= BHopPostLandGraceTime)
      {
         Friction = 0.f;
         BrakingDeceleration = 0.f;
      }
   }

   // 3. 地面及其他常规移动状态（走原生的摩擦力、制动及爬坡结算）
   Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
}

void UMAMovementComponent::ApplyQuakeAirAccelerate(float DeltaTime, FVector WishDir, float WishSpeed)
{
   // 如果玩家在空中松开了键盘，不提供额外加速（保留现有动量）
   if (WishSpeed == 0.0f) 
   {
      return;
   }

   // 1. 获取当前速度的平面向量 (忽略 Z 轴)
   FVector Velocity2D = FVector(Velocity.X, Velocity.Y, 0.0f);

   // 2. 【核心：基于向量点乘的投影】计算当前平面速度在玩家期望方向 (WishDir) 上的投影大小
   float CurrentSpeed = FVector::DotProduct(Velocity2D, WishDir);

   // 3. 计算加速余量 (期望速度 - 投影速度)
   float AddSpeed = WishSpeed - CurrentSpeed;

   // 如果投影方向上的速度已经达到或超过了期望速度，停止在该方向施加加速度
   // 这就是为什么鼠标转动能突破速度限制：只要鼠标转得够快，投影速度 CurrentSpeed 就会很小甚至为负！
   if (AddSpeed <= 0.0f) 
   {
      return;
   }

   // 4. 计算当前帧理论上能提供的加速度
   float AccelSpeed = AirAcceleration * DeltaTime;

   // 5. 截断加速量，防止加速过猛超过了加成余量
   AccelSpeed = FMath::Min(AccelSpeed, AddSpeed);

   // 6. 将计算得出的纯净加速量应用到总速度上
   Velocity += AccelSpeed * WishDir;
}

void UMAMovementComponent::AddLadderMovementInput(const FVector2D& AxisVector)
{
	// 【梯子移动】：将 Y 轴的输入（W和S键）转换为世界坐标的 Z 轴 (UpVector)
	CharacterOwner->AddMovementInput(FVector::UpVector, AxisVector.Y);

	// 利用梯子自身的右方向，而不是玩家的右方向
	if (CurrentLadder)
	{
		FVector PlayerRight = CharacterOwner->GetActorRightVector();
		FVector LadderRight = CurrentLadder->GetActorRightVector();

		// 点乘判断：如果梯子的右方向和玩家视角的右边相反（夹角大于90度），就把向量反转
		// 这保证了无论梯子怎么摆放，你按 D 键永远是往你屏幕的右边走
		if (FVector::DotProduct(PlayerRight, LadderRight) < 0.0f)
		{
			LadderRight = -LadderRight;
		}

		CharacterOwner->AddMovementInput(LadderRight, AxisVector.X);
	}
}

void UMAMovementComponent::JumpOffLadder()
{
	ExitLadderAndJump();
	if (!CharacterOwner->HasAuthority())
	{
		Server_JumpOffLadder();
	}
}

void UMAMovementComponent::OnLadderBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
                                                bool bFromSweep, const FHitResult& SweepResult)
{
	if (OtherActor && OtherActor->ActorHasTag(ActorTags::Ladder))
	{
		// 如果在冷却期内（刚跳下梯子），拒绝吸附
		if (GetWorld()->GetTimeSeconds() < LadderGrabCooldown)
		{
			return;
		}

		// 防止顶部退后时被吸附的逻辑
		float TriggerTopZ = OtherComp->Bounds.Origin.Z + OtherComp->Bounds.BoxExtent.Z;
		float PlayerBottomZ = CharacterOwner->GetActorLocation().Z - CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (PlayerBottomZ >= TriggerTopZ - 10.0f) return;

		if (CharacterOwner->HasAuthority() || CharacterOwner->IsLocallyControlled())
		{
			// 【45度掉落修复 1】：记录当前梯子
			CurrentLadder = OtherActor;

			SetMovementMode(MOVE_Custom, CMOVE_Ladder);
			Velocity = FVector::ZeroVector;
		}
	}
}

void UMAMovementComponent::OnLadderEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (OtherActor && OtherActor->ActorHasTag(ActorTags::Ladder))
	{
		if (OtherActor == CurrentLadder)
		{
			CurrentLadder = nullptr;
		}

		if (CharacterOwner->HasAuthority() || CharacterOwner->IsLocallyControlled())
		{
			SetMovementMode(MOVE_Falling);
			if (Velocity.Z > 0)
			{
				FVector PushForward = CharacterOwner->GetActorForwardVector() * 300.0f;
				Velocity += PushForward;
			}
		}
	}
}

void UMAMovementComponent::Server_JumpOffLadder_Implementation()
{
	ExitLadderAndJump();
}

void UMAMovementComponent::ExitLadderAndJump()
{
	ABaseCharacter* BaseChar = Cast<ABaseCharacter>(CharacterOwner);
	SetMovementMode(MOVE_Falling);
	// 给一个脱离梯子的初速度
	FVector JumpVelocity = FVector::UpVector * BaseChar->GetJumpZVelocity() + BaseChar->GetActorForwardVector() * -400.f;
	Velocity = JumpVelocity;

	// 设置 0.3 秒的梯子吸附冷却期，这样身体在被弹开的瞬间，即使还在 TriggerBox 里，也不会再次触发重叠吸附
	LadderGrabCooldown = GetWorld()->GetTimeSeconds() + 0.3f;
}

void UMAMovementComponent::HandleFallDamage()
{
	float DamageRate = CalcFallDamageRate();
	if (DamageRate <= 0.f) return;

	ABaseCharacter* BaseChar = Cast<ABaseCharacter>(CharacterOwner);
	if (BaseChar->HasAuthority())
	{
		if (UAbilitySystemComponent* ASC = BaseChar->GetAbilitySystemComponent())
		{
			FGameplayCueParameters CueParams;
			CueParams.Location = BaseChar->GetActorLocation();
			ASC->ExecuteGameplayCue(TAG_GC_CHARACTER_OUCH, CueParams);
		}
		ULibraryCombat::ApplyDamage(BaseChar, BaseChar->GetMaxHealth() * DamageRate, BaseChar->GetController(), BaseChar, TAG_DAMAGE_FALL);
	}
	else if (BaseChar->IsLocallyControlled())
	{
		BaseChar->FootstepComp->PlayOuchSound();
	}
}

// 计算跌落伤害比例
float UMAMovementComponent::CalcFallDamageRate() const
{
	// 获取落地瞬间的绝对速度与重力
	float VelocityZ = FMath::Abs(Velocity.Z);
	float Gravity = FMath::Abs(GetGravityZ());

	// 根据物理公式 h = v^2 / 2g 计算等效掉落高度
	float FallHeightCm = (VelocityZ * VelocityZ) / (2.f * Gravity);
	// 将高度转换为米
	float DiffHighMeter = FallHeightCm / 100.f;

	float DamageRate = 0.f;

	// 只有当高度大于等于 4.4 米时才计算伤害
	if (DiffHighMeter >= 4.4f)
	{
		FVector2D HeightRange(4.4f, 8.0f);
		FVector2D DamageRange(0.05f, 0.15f);

		DamageRate = FMath::GetMappedRangeValueClamped(HeightRange, DamageRange, DiffHighMeter);
	}

	return DamageRate;
}

void UMAMovementComponent::ApplySuppressionForce(FVector HitDirection, float PushStrength)
{
	if (!CharacterOwner->HasAuthority() || IsOnLadder()) return;

	float CurrentTime = GetWorld()->GetTimeSeconds();
	if (CurrentTime - LastRepelTime < RepelCooldown) return;
	LastRepelTime = CurrentTime;

	float BaseDuration = 0.16f;
	ExecuteRootMotionPush(HitDirection, PushStrength, BaseDuration);

	if (!CharacterOwner->IsLocallyControlled())
	{
		Client_PredictSuppressionForce(HitDirection, PushStrength);
	}
}

void UMAMovementComponent::Client_PredictSuppressionForce_Implementation(FVector HitDirection, float PushStrength)
{
	LastRepelTime = GetWorld()->GetTimeSeconds();

	// 计算单程网络延迟 (Ping)
	float PingSeconds = 0.05f;
	if (APlayerState* PS = CharacterOwner->GetPlayerState())
	{
		PingSeconds = PS->GetPingInMilliseconds() / 1000.f;
	}

	// 将原本的 0.2 秒扣除掉延迟时间，避免客户端本地被击退又拉回
	float AdjustedDuration = FMath::Max(0.01f, 0.2f - PingSeconds);

	ExecuteRootMotionPush(HitDirection, PushStrength, AdjustedDuration);
}

void UMAMovementComponent::ExecuteRootMotionPush(FVector HitDirection, float PushStrength, float Duration)
{
	FVector PushDir = HitDirection;
	if (!PushDir.Normalize()) return;

	TSharedPtr<FRootMotionSource_ConstantForce> SmoothPush = MakeShared<FRootMotionSource_ConstantForce>();

	SmoothPush->InstanceName = FName("HitSuppression");
	SmoothPush->Force = PushDir * PushStrength;
	SmoothPush->Duration = Duration;
	SmoothPush->AccumulateMode = ERootMotionAccumulateMode::Additive;
	SmoothPush->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);

	ApplyRootMotionSource(SmoothPush);
}
