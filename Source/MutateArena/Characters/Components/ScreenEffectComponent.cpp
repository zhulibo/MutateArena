#include "ScreenEffectComponent.h"

#include "TimerManager.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/System/AssetSubsystem.h"

UScreenEffectComponent::UScreenEffectComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// ClientNotifyHurt 需要组件复制
	SetIsReplicatedByDefault(true);
}

// OnASCInit 可能早于 BeginPlay 绑定标签回调，在注册时缓存 Owner
void UScreenEffectComponent::OnRegister()
{
	Super::OnRegister();

	BaseChar = Cast<ABaseCharacter>(GetOwner());
}

void UScreenEffectComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UpdateHurtEffect(DeltaTime);
}

void UScreenEffectComponent::NotifyHurt(float TakenDamage, const FVector& CauserLocation)
{
	if (BaseChar->IsLocallyControlled())
	{
		ApplyHurtEffect(TakenDamage, CauserLocation);
	}
	else
	{
		ClientNotifyHurt(TakenDamage, CauserLocation);
	}
}

void UScreenEffectComponent::ClientNotifyHurt_Implementation(float TakenDamage, FVector_NetQuantize CauserLocation)
{
	ApplyHurtEffect(TakenDamage, CauserLocation);
}

// TODO 改进：血液屏幕方向对应攻击者方向 血液距屏幕边缘距离对应攻击者距离 血液多少对应伤害大小
void UScreenEffectComponent::ApplyHurtEffect(float TakenDamage, const FVector& CauserLocation)
{
	if (!MID_Hurt)
	{
		if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset && AssetSubsystem->CharacterCommonAsset->MI_Hurt)
		{
			MID_Hurt = UMaterialInstanceDynamic::Create(AssetSubsystem->CharacterCommonAsset->MI_Hurt, this);
			MID_Hurt->SetVectorParameterValue(FName("BloodColor"), BaseChar->BloodColor);
		}
	}
	if (!MID_Hurt) return;

	if (TakenDamage > 0.f)
	{
		// 如果当前没有血迹（从无到有），则随机生成 UV 偏移量
		if (CurrentBloodIntensity <= 0.f)
		{
			// 生成 0.0 到 1.0 之间的随机偏移值
			float RandomOffsetX = FMath::RandRange(0.0f, 1.0f);
			float RandomOffsetY = FMath::RandRange(0.0f, 1.0f);
			MID_Hurt->SetScalarParameterValue(FName("OffsetX"), RandomOffsetX);
			MID_Hurt->SetScalarParameterValue(FName("OffsetY"), RandomOffsetY);
		}

		// 根据伤害比例增加血迹强度
		const float MaxHP = BaseChar->GetMaxHealth();
		const float DamageRatio = MaxHP > 0.f ? (TakenDamage / MaxHP) : 1.f;
		float AddedBlood = FMath::Clamp(DamageRatio * 4.f, 0.3f, 1.0f);

		CurrentBloodIntensity = FMath::Clamp(CurrentBloodIntensity + AddedBlood, 0.0f, 1.0f);

		BloodRecoveryDelayTimer = 3.0f;
	}
}

void UScreenEffectComponent::UpdateHurtEffect(float DeltaSeconds)
{
	if (!BaseChar->IsLocallyControlled() || !MID_Hurt) return;

	if (BloodRecoveryDelayTimer > 0.f)
	{
		BloodRecoveryDelayTimer -= DeltaSeconds;
	}
	else if (CurrentBloodIntensity > 0.f && !BaseChar->bIsDead)
	{
		// 计时器归零后，才开始随着时间衰减血迹
		CurrentBloodIntensity -= BloodRecoveryRate * DeltaSeconds;
		CurrentBloodIntensity = FMath::Max(CurrentBloodIntensity, 0.0f);
	}

	// 褪色
	const float MaxHP = BaseChar->GetMaxHealth();
	float HealthRatio = MaxHP > 0.f ? (BaseChar->GetHealth() / MaxHP) : 0.f;
	float DesaturationIntensity = 0.f;

	if (HealthRatio <= 0.2f)
	{
		// 基础衰减比例：血量从 20% 降到 0% 时，BaseRatio 从 0 增加到 1
		float BaseRatio = 1.0f - (HealthRatio / 0.2f);
		BaseRatio = FMath::Clamp(BaseRatio, 0.0f, 1.0f);
		// 乘以 0.4，将最大失色程度限制在 40%
		DesaturationIntensity = BaseRatio * 0.4f;
	}

	MID_Hurt->SetScalarParameterValue(FName("BloodIntensity"), CurrentBloodIntensity);
	MID_Hurt->SetScalarParameterValue(FName("DesaturationIntensity"), DesaturationIntensity);

	if (CurrentBloodIntensity <= 0.f && DesaturationIntensity <= 0.f)
	{
		BaseChar->Camera->AddOrUpdateBlendable(MID_Hurt, 0.f);
	}
	else
	{
		BaseChar->Camera->AddOrUpdateBlendable(MID_Hurt, 1.f);
	}
}

void UScreenEffectComponent::ApplyFlashbangEffect(float InRadius, float InMaxFlashTime, float InMaxCapTime, float InFlashTime, float InDistance, float InAngle)
{
	if (!MID_Flashbang)
	{
		if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset && AssetSubsystem->CharacterCommonAsset->MI_Flashbang)
		{
			MID_Flashbang = UMaterialInstanceDynamic::Create(AssetSubsystem->CharacterCommonAsset->MI_Flashbang, this);
		}
	}

	if (!MID_Flashbang) return;

	// 更新材质参数
	MID_Flashbang->SetScalarParameterValue(FName("Radius"), InRadius);
	MID_Flashbang->SetScalarParameterValue(FName("MaxFlashTime"), InMaxFlashTime);
	MID_Flashbang->SetScalarParameterValue(FName("MaxCapTime"), InMaxCapTime);
	MID_Flashbang->SetScalarParameterValue(FName("FlashTime"), InFlashTime);
	MID_Flashbang->SetScalarParameterValue(FName("Distance"), InDistance);
	MID_Flashbang->SetScalarParameterValue(FName("Angle"), InAngle);

	// 权重设为 1.0f，激活后处理渲染
	BaseChar->Camera->AddOrUpdateBlendable(MID_Flashbang, 1.f);

	// 修复多重闪光弹覆盖 Bug 的核心计算逻辑
	float CurrentTime = GetWorld()->GetTimeSeconds();
	float TotalDuration = InMaxFlashTime + InMaxCapTime; // 取相加适当延长时间，避免效果为执行完就关掉了后处理材质
	float ProposedEndTime = CurrentTime + TotalDuration; // 计算这颗新闪光弹理论上的结束时间

	// 只有当新闪光弹的结束时间 > 当前记录的结束时间时，才去刷新定时器
	if (ProposedEndTime > FlashbangEndTime)
	{
		FlashbangEndTime = ProposedEndTime;

		// 重新设定定时器，剩余等待时间 = 绝对结束时间 - 当前时间
		GetWorld()->GetTimerManager().SetTimer(
			TimerHandle_FlashbangEnd,
			this,
			&ThisClass::ClearFlashbangEffect,
			FlashbangEndTime - CurrentTime,
			false
		);
	}
}

void UScreenEffectComponent::ClearFlashbangEffect()
{
	if (MID_Flashbang)
	{
		BaseChar->Camera->AddOrUpdateBlendable(MID_Flashbang, 0.f);
	}

	FlashbangEndTime = 0.f;
}

void UScreenEffectComponent::OnEnhancedVisionTagChanged(FGameplayTag GameplayTag, int NewCount)
{
	if (!BaseChar->IsLocallyControlled()) return;

	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset && AssetSubsystem->CharacterCommonAsset->MPC_EnhancedVision)
	{
		if (UMaterialParameterCollectionInstance* MPCI = GetWorld()->GetParameterCollectionInstance(AssetSubsystem->CharacterCommonAsset->MPC_EnhancedVision))
		{
			MPCI->SetScalarParameterValue(TEXT("OpacityMul"), NewCount > 0 ? 0.9f : 1.0f);
		}
	}
}
