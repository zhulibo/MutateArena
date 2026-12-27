#include "ProjectileBullet.h"

#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Chemistry/ChemistryComponent.h"
#include "MutateArena/System/Chemistry/ChemistrySubsystem.h"
#include "MutateArena/Utils/LibraryCombat.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "MetaSoundSource.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "MutateArena/Equipments/Data/EquipmentAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/Utils/LibraryCommon.h"
#include "MutateArena/Maps/TeleportPortal.h"

AProjectileBullet::AProjectileBullet()
{
	CollisionBox->SetBoxExtent(FVector(4.f, 2.f, 2.f));
	CollisionBox->bReturnMaterialOnMove = true;

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->SetUpdatedComponent(CollisionBox);
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->InitialSpeed = InitialSpeed;
	ProjectileMovement->MaxSpeed = InitialSpeed;
}

void AProjectileBullet::BeginPlay()
{
	Super::BeginPlay();

	SetLifeSpan(LifeTime);

	PrevLocation = GetActorLocation();
	CurrentPenetrationPower = InitialPenetrationPower;
	InstigatorController = GetInstigatorController();

	// 对场景物体是碰撞
	CollisionBox->OnComponentHit.AddUniqueDynamic(this, &ThisClass::OnHit);
	// 对角色是重叠，比较方便处理穿透
	CollisionBox->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::OnBeginOverlap);
	CollisionBox->OnComponentEndOverlap.AddUniqueDynamic(this, &ThisClass::OnEndOverlap);
}

void AProjectileBullet::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	PrevLocation = GetActorLocation();
}

void AProjectileBullet::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// 先根据本帧已移动的距离刷新一次视觉偏移，确保高速子弹在首帧撞墙时 VisualRootComp 已精确合拢到弹孔中心
	UpdateVisualOffset();
	
	// 如果是传送门，直接在此处理并拦截，以防后续打到墙
	if (ATeleportPortal* Portal = Cast<ATeleportPortal>(OtherActor))
	{
		// 穿过传送门后强制完成视觉合并，保证从出口飞出时处于中心位置
		CompleteVisualBlend();

		// 抢救可能因撞击瞬间被底层归零的速度，用于传送后的动能维持
		if (ProjectileMovement->Velocity.IsNearlyZero())
		{
			ProjectileMovement->Velocity = GetActorForwardVector() * ProjectileMovement->InitialSpeed;
		}

		// 调用传送门封装完善的公共冷却与数学转换核心
		if (Portal->TryTeleportActor(this))
		{
			PrevLocation = GetActorLocation();
			// 规避飞出时由于极近距离发生相互卡死和无限套娃
			CollisionBox->IgnoreActorWhenMoving(Portal, true);
			CollisionBox->IgnoreActorWhenMoving(Portal->TargetPortal, true);

			// 复用木板穿透机制相同的 NextTick 唤醒神技，绕过物理阻挡停滞
			GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::RestoreVelocity, ProjectileMovement->Velocity));
		}
		
		// 只要撞击的是传送门，绝不向下进行打墙、生成弹孔和特效的计算
		return;
	}

	LifeTime = FMath::FRandRange(4.f, 5.f);

	// 子弹碰撞盒从摄像机中心发出，穿透后的弹道与准星严格对齐，无视差
	FVector ShotDirection = ProjectileMovement->Velocity.GetSafeNormal();
	if (ShotDirection.IsNearlyZero()) ShotDirection = GetActorForwardVector();

	EPhysicalSurface SurfaceType = Hit.PhysMaterial.IsValid() ? Hit.PhysMaterial->SurfaceType.GetValue() : SurfaceType_Default;

	// 生成环境受击特效和正面弹孔（池底水面材质跳过，水花和入水声由 AWaterPool 水面 Overlap 触发）
	if (SurfaceType != EPhysicalSurface::SurfaceType5)
	{
		if (ImpactEffect) UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ImpactEffect, Hit.ImpactPoint, GetActorRotation());
		if (ImpactDecal && OtherComp)
		{
			auto DecalComponent = UGameplayStatics::SpawnDecalAttached(
				ImpactDecal,
				FVector(5.f, 5.f, 5.f),
				OtherComp, NAME_None,
				Hit.ImpactPoint,
				Hit.ImpactNormal.Rotation(),
				EAttachLocation::KeepWorldPosition,
				LifeTime
			);
			if (DecalComponent)
			{
				DecalComponent->SetSortOrder(999);
				DecalComponent->SetFadeOut(LifeTime - 1.f, 1.f, false);
				DecalComponent->SetFadeScreenSize(0.002f);
			}
		}
	}

	// 播放音效与材质判断
	bool bIsWood = false;
	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->EquipmentCommonAsset && Hit.PhysMaterial.IsValid())
	{
		UMetaSoundSource* ImpactSound = nullptr;
		switch (SurfaceType)
		{
		case EPhysicalSurface::SurfaceType1:
			ImpactSound = AssetSubsystem->EquipmentCommonAsset->ImpactSound_Concrete;
			break;
		case EPhysicalSurface::SurfaceType2:
			ImpactSound = AssetSubsystem->EquipmentCommonAsset->ImpactSound_Dirt;
			break;
		case EPhysicalSurface::SurfaceType3:
			ImpactSound = AssetSubsystem->EquipmentCommonAsset->ImpactSound_Metal;
			break;
		case EPhysicalSurface::SurfaceType4:
			ImpactSound = AssetSubsystem->EquipmentCommonAsset->ImpactSound_Wood;
			bIsWood = true;
			break;
		}
		if (ImpactSound) UGameplayStatics::PlaySoundAtLocation(this, ImpactSound, Hit.ImpactPoint);
	}

	// 先测厚度（此时木板碰撞还在）
	bool bPenetrationSuccess = false;
	FHitResult ExitHit;

	if (bIsWood && CurrentPenetrationPower > 0.f && OtherComp)
	{
		FVector TraceStart = Hit.ImpactPoint + (ShotDirection * 200.f); // 为避免打到中空箱子内壁，从背后向前打射线
		FCollisionQueryParams QueryParams;
		QueryParams.bTraceComplex = true;
		
		if (OtherComp->LineTraceComponent(ExitHit, TraceStart, Hit.ImpactPoint, QueryParams)) // 组件局部射线检测，避免打到其他物体
		{
			float PenetrationDistance = FVector::Distance(Hit.ImpactPoint, ExitHit.ImpactPoint);
			float Cost = PenetrationDistance * Resistance1cm;
			// UE_LOG(LogTemp, Warning, TEXT("PenetrationDistance %f Cost %f"), PenetrationDistance, Cost);

			if (CurrentPenetrationPower > Cost)
			{
				CurrentPenetrationPower -= Cost;
				bPenetrationSuccess = true;
			}
		}
	}

	// 后施加伤害（如果木板碎了，碰撞在这瞬间才会消失）
	if (HasAuthority() && OtherActor)
	{
		float FlightDistance = FVector::Distance(SpawnLocation, GetActorLocation());
		float FinalDamage = GetDamage(FlightDistance) * CurrentPenetrationPower / InitialPenetrationPower; // TODO 伤害衰减临时方案
		ULibraryCombat::ApplyPointDamage(
			OtherActor,
			FinalDamage,
			ShotDirection,
			Hit,
			InstigatorController.Get(),
			this,
			TAG_DAMAGE_EQUIPMENT_WEAPON,
			GetOwner()
		);
	}

	// 执行穿透或停滞
	if (bPenetrationSuccess)
	{
		// 生成背面出口弹孔
		if (ImpactDecal && ExitHit.GetComponent())
		{
			auto ExitDecalComp = UGameplayStatics::SpawnDecalAttached(
				ImpactDecalExit,
				FVector(5.f, 6.f, 6.f),
				ExitHit.GetComponent(),
				NAME_None,
				ExitHit.ImpactPoint,
				ExitHit.ImpactNormal.Rotation(),
				EAttachLocation::KeepWorldPosition,
				LifeTime
			);

			if (ExitDecalComp)
			{
				ExitDecalComp->SetSortOrder(999);
				ExitDecalComp->SetFadeOut(LifeTime - 1.f, 1.f, false);
				ExitDecalComp->SetFadeScreenSize(0.002f);
			}
		}

		CollisionBox->IgnoreActorWhenMoving(OtherActor, true);
		float SpeedModifier = FMath::Clamp(CurrentPenetrationPower / InitialPenetrationPower, 0.3f, 1.0f);
		FVector NewVelocity = ShotDirection * (ProjectileMovement->InitialSpeed * SpeedModifier);
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::RestoreVelocity, NewVelocity));
		return;
	}

	// 无法穿透，物理停滞
	CompleteVisualBlend();
	SetLifeSpan(LifeTime);
	if (TracerEffectComponent) TracerEffectComponent->DestroyComponent();
	if (ProjectileMovement) ProjectileMovement->StopMovementImmediately();
	if (CollisionBox) CollisionBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AProjectileBullet::RestoreVelocity(FVector NewVelocity)
{
	if (IsValid(this) && ProjectileMovement && CollisionBox)
	{
		// 由于之前的 Blocking Hit，引擎底层已经把 UpdatedComponent 设为 Null 了 把它重新绑定，否则子弹不会动
		ProjectileMovement->SetUpdatedComponent(CollisionBox);

		// 强行把子弹沿着射击方向挪动 2 厘米，让它彻底进入“穿透状态”。
		FVector SafeAdvance = NewVelocity.GetSafeNormal() * 2.0f;
		SetActorLocation(GetActorLocation() + SafeAdvance);
		PrevLocation = GetActorLocation();

		// 强制对齐旋转，保证穿透后视觉轨迹绝对笔直
		SetActorRotation(NewVelocity.Rotation());

		// 赋予新速度并重新激活物理模拟
		ProjectileMovement->Velocity = NewVelocity;
		ProjectileMovement->Activate();
	}
}

void AProjectileBullet::OnBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
                                       bool bFromSweep, const FHitResult& SweepResult)
{
	// 打印被击中者的名字
	// UE_LOG(LogTemp, Warning, TEXT("Hit Actor: %s"), *OtherActor->GetName());
	
	if (!OtherActor || OtherActor == this || OtherActor == GetInstigator()) return;

	// 化学体积穿透（如子弹穿烟打洞，各端本地触发零 RPC，不干扰角色命中流程）
	if (OtherComp && OtherComp->GetCollisionObjectType() == ECC::Chemistry)
	{
		if (UChemistryComponent* TargetChem = OtherActor->FindComponentByClass<UChemistryComponent>())
		{
			if (UChemistrySubsystem* ChemSys = GetWorld()->GetSubsystem<UChemistrySubsystem>())
			{
				FVector ShotDir = ProjectileMovement->Velocity.GetSafeNormal();
				if (ShotDir.IsNearlyZero()) ShotDir = GetActorForwardVector();
				const FVector ImpactLoc = (bFromSweep && !SweepResult.bStartPenetrating && !SweepResult.ImpactPoint.IsNearlyZero())
					? FVector(SweepResult.ImpactPoint)
					: GetActorLocation();

				ChemSys->TriggerDirectStimulus(TAG_CHEM_ELEMENT_KINETIC, this, TargetChem, ImpactLoc, ShotDir, 15.f, CurrentPenetrationPower);
			}
		}
		return;
	}

	ABaseCharacter* DamagedActor = Cast<ABaseCharacter>(OtherActor);

	if (DamagedActor && !DamagedActors.Contains(DamagedActor))
	{
		DamagedActors.Add(DamagedActor);

		FVector ShotDirection = ProjectileMovement->Velocity.GetSafeNormal();
		if (ShotDirection.IsNearlyZero()) ShotDirection = GetActorForwardVector();

		// 如果 GetActor() 为空，或者 ImpactPoint 是完美的 (0,0,0)，说明这是非扫掠造成的重叠
		FHitResult ValidHit = SweepResult;
		if (OtherComp)
		{
			FHitResult BoneHit;
			FCollisionQueryParams BoneTraceParams(SCENE_QUERY_STAT(BulletBoneTrace), false, this);
			if (OtherComp->LineTraceComponent(BoneHit, PrevLocation, GetActorLocation() + ShotDirection * 100.f, BoneTraceParams))
			{
				ValidHit = BoneHit;
			}
		}
		if (ValidHit.GetActor() == nullptr || ValidHit.ImpactPoint.IsNearlyZero())
		{
			ValidHit.ImpactPoint = GetActorLocation();
			ValidHit.ImpactNormal = -ShotDirection;
			ValidHit.HitObjectHandle = FActorInstanceHandle(DamagedActor);
		}

		// 计算最终伤害（命中头部骨骼时乘算装备配置的爆头倍率）
		float FlightDistance = FVector::Distance(SpawnLocation, GetActorLocation());
		float FinalDamage = GetDamage(FlightDistance) * (CurrentPenetrationPower / InitialPenetrationPower);
		if (DamagedActor->IsHeadBone(ValidHit.BoneName))
		{
			FinalDamage *= GetHeadshotDamageMul();
		}

		// 服务端应用伤害
		if (HasAuthority())
		{
			ULibraryCombat::ApplyPointDamage(
				OtherActor,
				FinalDamage,
				ShotDirection,
				ValidHit,
				InstigatorController.Get(),
				this,
				TAG_DAMAGE_EQUIPMENT_WEAPON,
				GetOwner()
			);
		}

		FRotator HitRotation = ValidHit.ImpactNormal.Rotation();
		if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		UCharacterCommonAsset* CharacterCommonAsset = AssetSubsystem->CharacterCommonAsset;

		// 血液特效
		auto BloodEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			CharacterCommonAsset->BloodEffect,
			ValidHit.ImpactPoint,
			HitRotation
		);
		if (BloodEffectComponent)
		{
			BloodEffectComponent->SetVariableInt(TEXT("Count"), ULibraryCommon::GetBloodParticleCount(FinalDamage));
			BloodEffectComponent->SetVariableLinearColor(TEXT("Color"), DamagedActor->BloodColor);
		}

		// 播放击中肉体音效
		if (AssetSubsystem && AssetSubsystem->EquipmentCommonAsset && AssetSubsystem->EquipmentCommonAsset->ImpactSound_Body)
		{
			UGameplayStatics::PlaySoundAtLocation(this, AssetSubsystem->EquipmentCommonAsset->ImpactSound_Body, GetActorLocation());
		}

		// 穿透力结算与销毁
		CurrentPenetrationPower -= DamagedActor->GetBodyResistance();
		if (CurrentPenetrationPower <= 0.f)
		{
			if (TracerEffectComponent) TracerEffectComponent->DestroyComponent();
			Destroy();
		}
	}
}

void AProjectileBullet::OnEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	// UE_LOG(LogTemp, Warning, TEXT("OnEndOverlap"));
}
