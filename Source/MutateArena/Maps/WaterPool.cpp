#include "WaterPool.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "MetaSoundSource.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Abilities/Characters/GE_InWater.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Equipments/Throwable.h"
#include "MutateArena/Equipments/Projectiles/Projectile.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Chemistry/ChemistryComponent.h"

AWaterPool::AWaterPool()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// 水面网格：纯渲染，不参与碰撞检测
	WaterSurfaceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WaterSurfaceMesh"));
	WaterSurfaceMesh->SetupAttachment(RootComponent);
	WaterSurfaceMesh->SetCastShadow(false);
	WaterSurfaceMesh->bAffectDistanceFieldLighting = false;
	WaterSurfaceMesh->bAffectDynamicIndirectLighting = false;
	WaterSurfaceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterSurfaceMesh->SetGenerateOverlapEvents(false);

	// 3D 水体交互体积：独立放置在 ECC::Chemistry 物体通道，与物理碰撞及近战射线隔离
	WaterVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("WaterVolume"));
	WaterVolume->SetupAttachment(RootComponent);
	WaterVolume->SetUsingAbsoluteScale(true);
	WaterVolume->SetCollisionObjectType(ECC::Chemistry);
	WaterVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	WaterVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	WaterVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	WaterVolume->SetCollisionResponseToChannel(ECC::Projectile, ECR_Overlap);
	WaterVolume->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	WaterVolume->SetCollisionResponseToChannel(ECC::Chemistry, ECR_Overlap);
	WaterVolume->SetGenerateOverlapEvents(true);
	WaterVolume->SetBoxExtent(FVector(50.f, 50.f, 50.f));

	// 默认为普通水元素，并附带涉水减速/潮湿 GE
	ElementTags.AddTag(TAG_CHEM_ELEMENT_WATER);
	ImmersionEffects.Add(UGE_InWater::StaticClass());

	ChemistryComp = CreateDefaultSubobject<UChemistryComponent>(TEXT("ChemistryComp"));
	ChemistryComp->ElementTags.AddTag(TAG_CHEM_ELEMENT_WATER);
}

void AWaterPool::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

#if WITH_EDITOR
	if (bAutoFitBottom && GetWorld() && !GetWorld()->IsGameWorld())
	{
		FitWaterVolumeToSurfaceAndBottom();
	}
#endif
}

void AWaterPool::BeginPlay()
{
	Super::BeginPlay();

	WaterVolume->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::OnWaterBeginOverlap);
	WaterVolume->OnComponentEndOverlap.AddUniqueDynamic(this, &ThisClass::OnWaterEndOverlap);

	// 同步蓝图配置的元素标签并绑定水体体积，接入统一化学系统
	if (ChemistryComp)
	{
		ChemistryComp->ElementTags = ElementTags;
		ChemistryComp->BindVolume(WaterVolume);
	}

	// 补扫 BeginPlay 时已经重叠在池内的角色（例如出生在水池里）
	TArray<AActor*> OverlappingCharacters;
	WaterVolume->GetOverlappingActors(OverlappingCharacters, ABaseCharacter::StaticClass());
	for (AActor* Actor : OverlappingCharacters)
	{
		if (ABaseCharacter* Character = Cast<ABaseCharacter>(Actor))
		{
			ApplyImmersionEffectsToCharacter(Character);
		}
	}
}

void AWaterPool::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 清理仍留在水池中的角色 GE Handle
	if (GetWorld() && GetWorld()->GetNetMode() != NM_Client)
	{
		for (auto& Pair : ActiveImmersionEffects)
		{
			if (UAbilitySystemComponent* ASC = Pair.Key.Get())
			{
				for (const FActiveGameplayEffectHandle& Handle : Pair.Value)
				{
					ASC->RemoveActiveGameplayEffect(Handle);
				}
			}
		}
	}
	ActiveImmersionEffects.Empty();

	Super::EndPlay(EndPlayReason);
}

float AWaterPool::GetWaterZ() const
{
	if (WaterSurfaceMesh)
	{
		if (const UStaticMesh* SurfaceStaticMesh = WaterSurfaceMesh->GetStaticMesh())
		{
			const FBox LocalBox = SurfaceStaticMesh->GetBoundingBox();
			const FVector LocalCenter = LocalBox.GetCenter();
			return WaterSurfaceMesh->GetComponentTransform().TransformPosition(FVector(LocalCenter.X, LocalCenter.Y, LocalBox.Max.Z)).Z;
		}
		return WaterSurfaceMesh->GetComponentLocation().Z;
	}
	return GetActorLocation().Z;
}

bool AWaterPool::HasElementTag(FGameplayTag Tag) const
{
	return ElementTags.HasTag(Tag);
}

void AWaterPool::SpawnWaterSplash(const FVector& WorldLocation, float SplashScale)
{
	if (!WaterSplashEffect || !GetWorld()) return;

	// 强制锁定在水面高度，避免池底射线位置导致水花沉底
	FVector SplashLoc(WorldLocation.X, WorldLocation.Y, GetWaterZ());
	if (UNiagaraComponent* SplashComp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), WaterSplashEffect, SplashLoc))
	{
		SplashComp->SetVariableFloat(FName("User.SplashScale"), SplashScale);
		SplashComp->SetVariableLinearColor(FName("User.WaterColor"), WaterSplashColor);
	}
}

void AWaterPool::FitWaterVolumeToSurfaceAndBottom()
{
	if (!WaterSurfaceMesh || !WaterVolume || !GetWorld()) return;

	UStaticMesh* SurfaceStaticMesh = WaterSurfaceMesh->GetStaticMesh();
	if (!SurfaceStaticMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("AWaterPool [%s]: WaterSurfaceMesh has no StaticMesh, cannot auto-fit WaterVolume."), *GetName());
		return;
	}

	const FBox LocalBox = SurfaceStaticMesh->GetBoundingBox();
	const FVector LocalCenter = LocalBox.GetCenter();
	const FVector LocalExtent = LocalBox.GetExtent();
	const FTransform MeshWorldTransform = WaterSurfaceMesh->GetComponentTransform();
	const FVector MeshWorldScale = MeshWorldTransform.GetScale3D();

	const FVector SurfaceCenterWorld = MeshWorldTransform.TransformPosition(FVector(LocalCenter.X, LocalCenter.Y, LocalBox.Max.Z));
	const float WaterZ = SurfaceCenterWorld.Z;

	// N x N 网格向下探测静态池底，取最低命中点防止斜坡/石头测浅
	const int32 GridCount = FMath::Max(1, ProbeGridCount);
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);
	FCollisionObjectQueryParams ObjectQueryParams(ECC_WorldStatic);

	bool bHitAny = false;
	float MinBottomZ = TNumericLimits<float>::Max();

	for (int32 i = 0; i < GridCount; ++i)
	{
		const float AlphaX = (GridCount == 1) ? 0.5f : static_cast<float>(i) / static_cast<float>(GridCount - 1);
		const float LocalX = FMath::Lerp(LocalBox.Min.X, LocalBox.Max.X, AlphaX);

		for (int32 j = 0; j < GridCount; ++j)
		{
			const float AlphaY = (GridCount == 1) ? 0.5f : static_cast<float>(j) / static_cast<float>(GridCount - 1);
			const float LocalY = FMath::Lerp(LocalBox.Min.Y, LocalBox.Max.Y, AlphaY);

			const FVector WorldSample = MeshWorldTransform.TransformPosition(FVector(LocalX, LocalY, LocalBox.Max.Z));
			const FVector TraceStart = WorldSample + FVector(0.f, 0.f, 5.f);
			const FVector TraceEnd = WorldSample - FVector(0.f, 0.f, MaxProbeDepth);

			FHitResult HitResult;
			if (GetWorld()->LineTraceSingleByObjectType(HitResult, TraceStart, TraceEnd, ObjectQueryParams, QueryParams))
			{
				bHitAny = true;
				MinBottomZ = FMath::Min(MinBottomZ, HitResult.ImpactPoint.Z);
			}
		}
	}

	float WorldDepth = DefaultWaterDepth;
	if (bHitAny)
	{
		if (WaterZ > MinBottomZ)
		{
			WorldDepth = (WaterZ - MinBottomZ) + BottomPadding;
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("AWaterPool [%s]: Probed bottom Z (%.1f) >= WaterZ (%.1f), falling back to DefaultWaterDepth (%.1f)."),
			       *GetName(), MinBottomZ, WaterZ, DefaultWaterDepth);
		}
	}
	else if (GetWorld()->WorldType == EWorldType::Editor)
	{
		UE_LOG(LogTemp, Warning, TEXT("AWaterPool [%s]: No static pool bottom detected within %.1f cm, using DefaultWaterDepth (%.1f)."),
		       *GetName(), MaxProbeDepth, DefaultWaterDepth);
	}

	const float WorldHalfX = LocalExtent.X * FMath::Abs(MeshWorldScale.X);
	const float WorldHalfY = LocalExtent.Y * FMath::Abs(MeshWorldScale.Y);
	const float WorldHalfZ = WorldDepth * 0.5f;

	WaterVolume->SetWorldLocation(SurfaceCenterWorld - FVector(0.f, 0.f, WorldHalfZ));
	WaterVolume->SetWorldRotation(FRotator(0.f, WaterSurfaceMesh->GetComponentRotation().Yaw, 0.f));
	WaterVolume->SetBoxExtent(FVector(WorldHalfX, WorldHalfY, WorldHalfZ));
}

void AWaterPool::ApplyImmersionEffectsToCharacter(ABaseCharacter* Character)
{
	if (!Character || !Character->HasAuthority() || Character->bIsDead) return;

	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character);
	if (!ASC) return;

	if (TArray<FActiveGameplayEffectHandle>* ExistingHandles = ActiveImmersionEffects.Find(ASC))
	{
		bool bHasActiveHandle = false;
		for (const FActiveGameplayEffectHandle& Handle : *ExistingHandles)
		{
			if (ASC->GetActiveGameplayEffect(Handle) != nullptr)
			{
				bHasActiveHandle = true;
				break;
			}
		}

		if (bHasActiveHandle)
		{
			return;
		}

		// 原 Handle 已被外部清理（如 PossessedBy RemoveActiveEffects），移除陈旧记录后重挂
		ActiveImmersionEffects.Remove(ASC);
	}

	TArray<FActiveGameplayEffectHandle> Handles;
	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddInstigator(this, this);

	for (const TSubclassOf<UGameplayEffect>& GEClass : ImmersionEffects)
	{
		if (!GEClass) continue;
		FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(GEClass, 1.0f, Context);
		if (SpecHandle.IsValid())
		{
			FActiveGameplayEffectHandle ActiveHandle = ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
			if (ActiveHandle.WasSuccessfullyApplied())
			{
				Handles.Add(ActiveHandle);
			}
		}
	}

	if (Handles.Num() > 0)
	{
		ActiveImmersionEffects.Add(ASC, MoveTemp(Handles));
	}
}

void AWaterPool::OnWaterBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
                                     const FHitResult& SweepResult)
{
	if (!OtherActor) return;

	// 1. 角色进水：AWaterPool 不复制，使用 Character->HasAuthority() 判断服务端权威
	if (ABaseCharacter* Character = Cast<ABaseCharacter>(OtherActor))
	{
		if (OtherComp != Character->GetCapsuleComponent()) return;

		ApplyImmersionEffectsToCharacter(Character);
		return;
	}

	// 2. 投掷物入水（忽略手持与掉落未投出状态）
	if (AThrowable* Throwable = Cast<AThrowable>(OtherActor))
	{
		if (!Throwable->IsThrown()) return;

		SpawnProjectileSplashEffects(Throwable, bFromSweep, SweepResult);
		Throwable->OnEnterWaterPool(this);
		return;
	}

	// 3. 子弹等投射物穿水（过滤相邻水池及其他无关动态物体）
	if (AProjectile* Projectile = Cast<AProjectile>(OtherActor))
	{
		SpawnProjectileSplashEffects(Projectile, bFromSweep, SweepResult);
	}
}

void AWaterPool::OnWaterEndOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (ABaseCharacter* Character = Cast<ABaseCharacter>(OtherActor))
	{
		if (OtherComp != Character->GetCapsuleComponent()) return;

		if (Character->HasAuthority())
		{
			UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character);
			// 避免旧 Pawn 销毁/解除控制时误移除新 Pawn 在 PlayerState ASC 上的浸泡 GE
			if (!ASC || ASC->GetAvatarActor() != Character) return;

			if (TArray<FActiveGameplayEffectHandle>* Handles = ActiveImmersionEffects.Find(ASC))
			{
				TArray<AActor*> OverlappingPools;
				Character->GetCapsuleComponent()->GetOverlappingActors(OverlappingPools, AWaterPool::StaticClass());

				for (const FActiveGameplayEffectHandle& Handle : *Handles)
				{
					bool bStillOwnedByOtherPool = false;
					for (AActor* PoolActor : OverlappingPools)
					{
						AWaterPool* OtherPool = Cast<AWaterPool>(PoolActor);
						if (!OtherPool || OtherPool == this) continue;

						if (const TArray<FActiveGameplayEffectHandle>* OtherHandles = OtherPool->ActiveImmersionEffects.Find(ASC))
						{
							if (OtherHandles->Contains(Handle))
							{
								bStillOwnedByOtherPool = true;
								break;
							}
						}
					}

					if (!bStillOwnedByOtherPool)
					{
						ASC->RemoveActiveGameplayEffect(Handle);
					}
				}
				ActiveImmersionEffects.Remove(ASC);
			}
		}
	}
}

void AWaterPool::SpawnProjectileSplashEffects(AActor* OtherActor, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!OtherActor) return;

	const float WaterZ = GetWaterZ();
	FVector SplashLoc;
	if (bFromSweep && !SweepResult.bStartPenetrating && !SweepResult.ImpactPoint.IsNearlyZero())
	{
		SplashLoc = FVector(SweepResult.ImpactPoint.X, SweepResult.ImpactPoint.Y, WaterZ);
	}
	else
	{
		const FVector Pos = OtherActor->GetActorLocation();
		SplashLoc = FVector(Pos.X, Pos.Y, WaterZ);
	}

	SpawnWaterSplash(SplashLoc, ProjectileSplashScale);
	if (ProjectileSplashSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ProjectileSplashSound, SplashLoc);
	}
}
