#include "AttributeSetBase.h"

#include "GameplayEffectExtension.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "MutateArena/Abilities/MAGameplayEffectContext.h"
#include "MutateArena/Equipments/Projectiles/Projectile.h"
#include "MutateArena/GameModes/BaseMode.h"
#include "MutateArena/Interfaces/CombatTarget.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/GameplayTags.h"
#include "Net/UnrealNetwork.h"

UAttributeSetBase::UAttributeSetBase()
{
	InitCharacterLevel(1.f);
	InitDamageReceivedMul(1.f);
	InitRepelReceivedMul(1.f);
}

void UAttributeSetBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, DamageReceivedMul, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, RepelReceivedMul, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, CharacterLevel, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, MaxWalkSpeed, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, JumpZVelocity, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, BodyResistance, COND_None, REPNOTIFY_Always);
}

void UAttributeSetBase::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);

	ClampAttr(Attribute, NewValue);
}

void UAttributeSetBase::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	ClampAttr(Attribute, NewValue);
}

void UAttributeSetBase::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);

	// if (Attribute == GetHealthAttribute())
	// {
	// 	UE_LOG(LogTemp, Warning, TEXT("Health OldValue %f NewValue %f"), OldValue, NewValue);
	// }

	// if (Attribute == GetMaxHealthAttribute())
	// {
	// 	UE_LOG(LogTemp, Warning, TEXT("MaxHealth OldValue %f NewValue %f"), OldValue, NewValue);
	// }
}

void UAttributeSetBase::ClampAttr(const FGameplayAttribute& Attribute, float& NewValue) const
{
	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
}

void UAttributeSetBase::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	// 统一伤害结算入口：仅拦截瞬时/周期 GE 写入的 Damage 元属性
	if (Data.EvaluatedData.Attribute == GetDamageAttribute())
	{
		// 1. 取出已由 Execution 计算好的最终伤害并立即清零（对 Modifier 类周期性 GE 同样保持整数扣血）
		const float FinalDamage = FMath::RoundToFloat(GetDamage());
		SetDamage(0.f);
		if (FinalDamage <= 0.f) return;

		// 仅在服务端权威执行，且拦截已死亡目标（防同帧多发弹丸/持续伤害重复触发死亡与计分）
		UAbilitySystemComponent* TargetASC = GetOwningAbilitySystemComponent();
		AActor* TargetActor = TargetASC ? TargetASC->GetAvatarActor() : nullptr;
		ICombatTarget* CombatTarget = Cast<ICombatTarget>(TargetActor);
		if (!TargetActor || !CombatTarget || !TargetActor->HasAuthority()) return;
		if (CombatTarget->IsCombatTargetDead() || TargetASC->HasMatchingGameplayTag(TAG_STATE_DEAD)) return;

		// 2. 提取攻击上下文与归属
		const FGameplayEffectContextHandle& Context = Data.EffectSpec.GetContext();
		AActor* InstigatorActor = Context.GetOriginalInstigator(); // 伤害发起者（可能是 PlayerState、Pawn 或环境 Actor）
		AActor* DamageCauser = Context.GetEffectCauser();          // 直接致伤载体（子弹、手雷、刀、突变体等）
		UObject* SourceObject = Context.GetSourceObject();         // 源武器/装备对象（供击杀日志查询显示名称）

		ABasePlayerState* DamagedState = nullptr;
		if (const APawn* TargetPawn = Cast<APawn>(TargetActor))
		{
			DamagedState = TargetPawn->GetPlayerState<ABasePlayerState>();
		}
		if (!DamagedState)
		{
			DamagedState = Cast<ABasePlayerState>(TargetASC->GetOwnerActor());
		}

		// 优先直接转 PlayerState（ULibraryCombat 传入，防攻击者死亡或换角色后归属丢失），再兜底 Pawn 与 Controller；环境伤害为 nullptr
		ABasePlayerState* AttackerState = Cast<ABasePlayerState>(InstigatorActor);
		if (!AttackerState && InstigatorActor)
		{
			if (const APawn* InstigatorPawn = Cast<APawn>(InstigatorActor))
			{
				AttackerState = InstigatorPawn->GetPlayerState<ABasePlayerState>();
			}
			else if (const AController* InstigatorCtrl = InstigatorActor->GetInstigatorController())
			{
				AttackerState = InstigatorCtrl->GetPlayerState<ABasePlayerState>();
			}
		}

		// 读取伤害类型标签（如 Damage.Equipment.Weapon / Damage.Melee / Damage.Fall 等）
		FGameplayTagContainer DamageTags;
		Data.EffectSpec.GetAllAssetTags(DamageTags);

		// 读取未乘模式/抗性倍率的原始基础伤害，供击退冲量与怒气计算使用
		const float RawDamage = Data.EffectSpec.GetSetByCallerMagnitude(TAG_DATA_DAMAGE, false, FinalDamage);

		// 3. 扣减血量并立即推送网络更新（TakenDamage 为实际扣血量，用于伤害统计）
		const float OldHealth = GetHealth();
		const float TakenDamage = FMath::Clamp(FinalDamage, 0.f, OldHealth);
		const float NewHealth = OldHealth - TakenDamage;
		SetHealth(NewHealth);

		if (DamagedState)
		{
			DamagedState->ForceNetUpdate();
		}

		// 在 OnCharacterDamaged / HandleCombatDeath 可能销毁或解除控制前先缓存 Controller
		AController* DamagedController = nullptr;
		if (const APawn* TargetPawn = Cast<APawn>(TargetActor))
		{
			DamagedController = TargetPawn->GetController();
		}

		// 4. 触发受击者 1P 屏幕血迹与游戏模式受伤逻辑（加分、加怒气、击退、感染等）
		// 子弹命中时自身坐标已位于受击者体内，需取其发射起点；挂载在角色手上的近战武器取持有者位置；投掷爆炸物取自身爆炸中心
		FVector HurtSourceLoc = TargetActor->GetActorLocation();
		if (const AProjectile* Projectile = Cast<AProjectile>(DamageCauser))
		{
			HurtSourceLoc = Projectile->SpawnLocation;
		}
		else if (DamageCauser)
		{
			const AActor* AttachParent = DamageCauser->GetAttachParentActor();
			HurtSourceLoc = AttachParent ? AttachParent->GetActorLocation() : DamageCauser->GetActorLocation();
		}
		else if (AttackerState && AttackerState->GetPawn())
		{
			HurtSourceLoc = AttackerState->GetPawn()->GetActorLocation();
		}

		FGameplayTag PrimaryDamageTag;
		if (DamageTags.HasTag(TAG_DAMAGE_MUTANT_ATTACK)) PrimaryDamageTag = TAG_DAMAGE_MUTANT_ATTACK;
		else if (DamageTags.HasTag(TAG_DAMAGE_MELEE)) PrimaryDamageTag = TAG_DAMAGE_MELEE;
		else if (DamageTags.HasTag(TAG_DAMAGE_EQUIPMENT_THROWABLE)) PrimaryDamageTag = TAG_DAMAGE_EQUIPMENT_THROWABLE;
		else if (DamageTags.HasTag(TAG_DAMAGE_EQUIPMENT_WEAPON)) PrimaryDamageTag = TAG_DAMAGE_EQUIPMENT_WEAPON;
		else if (DamageTags.HasTag(TAG_DAMAGE_FALL)) PrimaryDamageTag = TAG_DAMAGE_FALL;
		else if (DamageTags.HasTag(TAG_DAMAGE_ACIDRAIN)) PrimaryDamageTag = TAG_DAMAGE_ACIDRAIN;
		else if (DamageTags.HasTag(TAG_DAMAGE_ACIDPOOL)) PrimaryDamageTag = TAG_DAMAGE_ACIDPOOL;
		else if (DamageTags.HasTag(TAG_DAMAGE_BLEED)) PrimaryDamageTag = TAG_DAMAGE_BLEED;

		// 屏幕血滴按未钳制的实际命中伤害计算，避免残血致死一枪血滴过小
		CombatTarget->NotifyCombatHurt(FinalDamage, HurtSourceLoc, PrimaryDamageTag);

		ABaseMode* BaseMode = TargetActor->GetWorld()->GetAuthGameMode<ABaseMode>();
		if (BaseMode)
		{
			BaseMode->OnCharacterDamaged(TargetActor, DamagedState, AttackerState, RawDamage, TakenDamage, DamageTags, DamageCauser);
		}

		// 5. 血量归零且未被 OnCharacterDamaged（如感染突变）处理死亡时，触发死亡与模式击杀结算
		if (NewHealth <= 0.f && !CombatTarget->IsCombatTargetDead())
		{
			FVector HitLocation = FVector::ZeroVector;
			FVector HitDirection = FVector::ZeroVector;
			if (const FHitResult* HitResult = Context.GetHitResult())
			{
				HitLocation = HitResult->ImpactPoint;
			}
			if (const FMAGameplayEffectContext* MAContext = FMAGameplayEffectContext::ExtractEffectContext(Context))
			{
				HitDirection = MAContext->GetShotDirection();
			}

			AActor* KillerActor = nullptr;
			FVector KillerLocation = FVector::ZeroVector;
			if (AttackerState && AttackerState != DamagedState)
			{
				KillerActor = AttackerState->GetPawn();
				KillerLocation = KillerActor ? KillerActor->GetActorLocation() : HurtSourceLoc;
			}

			CombatTarget->HandleCombatDeath(HitLocation, HitDirection, KillerActor, KillerLocation);

			if (BaseMode)
			{
				BaseMode->OnCharacterKilled(TargetActor, DamagedController, DamagedState, AttackerState, DamageTags, DamageCauser, SourceObject);
			}
		}
	}
}

void UAttributeSetBase::OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, MaxHealth, OldMaxHealth);
}

void UAttributeSetBase::OnRep_Health(const FGameplayAttributeData& OldHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, Health, OldHealth);
}

void UAttributeSetBase::OnRep_DamageReceivedMul(const FGameplayAttributeData& OldDamageReceivedMul)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, DamageReceivedMul, OldDamageReceivedMul);
}

void UAttributeSetBase::OnRep_RepelReceivedMul(const FGameplayAttributeData& OldRepelReceivedMul)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, RepelReceivedMul, OldRepelReceivedMul);
}

void UAttributeSetBase::OnRep_CharacterLevel(const FGameplayAttributeData& OldCharacterLevel)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, CharacterLevel, OldCharacterLevel);
}

void UAttributeSetBase::OnRep_MaxWalkSpeed(const FGameplayAttributeData& OldMaxWalkSpeed)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, MaxWalkSpeed, OldMaxWalkSpeed);
}

void UAttributeSetBase::OnRep_JumpZVelocity(const FGameplayAttributeData& OldJumpZVelocity)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, JumpZVelocity, OldJumpZVelocity);
}

void UAttributeSetBase::OnRep_BodyResistance(const FGameplayAttributeData& OldBodyResistance)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, BodyResistance, OldBodyResistance);
}
