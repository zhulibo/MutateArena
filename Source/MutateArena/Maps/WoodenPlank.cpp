#include "WoodenPlank.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Field/FieldSystemObjects.h"
#include "Net/UnrealNetwork.h"

AWoodenPlank::AWoodenPlank()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	DefaultSceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DefaultSceneRoot"));
	RootComponent = DefaultSceneRoot;

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(DefaultSceneRoot);
	HitBox->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	HitBox->bReturnMaterialOnMove = true;
	
	GeometryComp = CreateDefaultSubobject<UGeometryCollectionComponent>(TEXT("GeometryComp"));
	GeometryComp->SetupAttachment(DefaultSceneRoot);
	// 碎片仅与场景静态/动态物体碰撞，忽略角色和其他通道
	GeometryComp->SetCollisionProfileName(UCollisionProfile::CustomCollisionProfileName);
	GeometryComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	GeometryComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	GeometryComp->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	GeometryComp->CanCharacterStepUpOn = ECB_No;
	GeometryComp->SetCanEverAffectNavigation(false);
	// 初始状态下关闭物理模拟和碰撞
	GeometryComp->SetSimulatePhysics(false);
	GeometryComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AWoodenPlank::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		CurrentHealth = MaxHealth;
	}
}

void AWoodenPlank::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(AWoodenPlank, bIsBroken);
}

void AWoodenPlank::OnRep_IsBroken()
{
	// 错过了 Multicast RPC（如中途加入或超出相关性后走近）的客户端直接隐藏
	if (bIsBroken && !bHasBrokenLocally)
	{
		bHasBrokenLocally = true;
		HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GeometryComp->SetVisibility(false, true);
		GeometryComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

float AWoodenPlank::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	float ActualDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);

	if (!HasAuthority() || bIsBroken || ActualDamage <= 0.f)
	{
		return 0.f;
	}

	CurrentHealth -= ActualDamage;

	if (CurrentHealth <= 0.f)
	{
		bIsBroken = true;

		FVector HitLoc = GetActorLocation();
		FVector HitDir = FVector::DownVector;

		if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
		{
			const FPointDamageEvent* PointDamageEvent = static_cast<const FPointDamageEvent*>(&DamageEvent);
			HitLoc = PointDamageEvent->HitInfo.ImpactPoint;
			HitDir = PointDamageEvent->ShotDirection;
		}
		else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
		{
			const FRadialDamageEvent* RadialDamageEvent = static_cast<const FRadialDamageEvent*>(&DamageEvent);
			HitLoc = RadialDamageEvent->Origin;
			HitDir = (GetActorLocation() - HitLoc).GetSafeNormal();
		}

		Multicast_TriggerBreak(HitLoc, HitDir);
		SetLifeSpan(10.f); // 注意和 Chaos 里的移除时长匹配
	}

	return ActualDamage;
}

void AWoodenPlank::Multicast_TriggerBreak_Implementation(FVector HitLocation, FVector HitDirection)
{
	if (bHasBrokenLocally) return;
	bHasBrokenLocally = true;

	// 关闭外部的 HitBox 碰撞
	HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 仅开启物理模拟碰撞（关闭 Query 避免角色移动 Sweep 踩踏抽搐），并重建物理状态使 Chaos 过滤规则生效
	GeometryComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	GeometryComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	GeometryComp->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	GeometryComp->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	GeometryComp->SetSimulatePhysics(true);
	GeometryComp->RecreatePhysicsState();

	// 使用均匀场直接击碎整块木板（避免球形场打边缘覆盖不到大木板质心的问题）
	UUniformScalar* UniformStrainField = NewObject<UUniformScalar>(this);
	UniformStrainField->SetUniformScalar(1000000.f); // 大于资产 DamageThreshold (500000)
	GeometryComp->ApplyPhysicsField(true, EGeometryCollectionPhysicsTypeEnum::Chaos_ExternalClusterStrain, nullptr, UniformStrainField);

	// 沿受击反方向偏移爆心，让碎片顺着攻击方向飞散
	const FVector ImpulseOrigin = HitLocation - HitDirection * 20.f;
	const float ImpulseRadius = FMath::Max(100.f, GeometryComp->Bounds.SphereRadius);
	GeometryComp->AddRadialImpulse(ImpulseOrigin, ImpulseRadius, ImpulseStrength, ERadialImpulseFalloff::RIF_Constant, true);
}
