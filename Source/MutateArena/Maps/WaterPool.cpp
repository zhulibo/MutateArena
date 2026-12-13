#include "WaterPool.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "MetaSoundSource.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"

AWaterPool::AWaterPool()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// 水面网格：仅查询，检测角色和投掷物穿水
	WaterSurfaceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WaterSurfaceMesh"));
	WaterSurfaceMesh->SetupAttachment(RootComponent);
	WaterSurfaceMesh->SetCastShadow(false);

	WaterSurfaceMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	WaterSurfaceMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	WaterSurfaceMesh->SetCollisionResponseToChannel(ECC::Projectile, ECR_Overlap);
	WaterSurfaceMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	WaterSurfaceMesh->SetGenerateOverlapEvents(true);
}

void AWaterPool::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateWaterZToMPC();
}

void AWaterPool::BeginPlay()
{
	Super::BeginPlay();
	UpdateWaterZToMPC();

	WaterSurfaceMesh->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::OnWaterBeginOverlap);
	WaterSurfaceMesh->OnComponentEndOverlap.AddUniqueDynamic(this, &ThisClass::OnWaterEndOverlap);
}

float AWaterPool::GetWaterZ() const
{
	return WaterSurfaceMesh ? WaterSurfaceMesh->GetComponentLocation().Z : GetActorLocation().Z;
}

void AWaterPool::SpawnWaterSplash(const FVector& WorldLocation, float SplashScale)
{
	if (!WaterSplashEffect || !GetWorld()) return;

	// 强制锁定在水面高度，避免池底射线位置导致水花沉底
	FVector SplashLoc(WorldLocation.X, WorldLocation.Y, GetWaterZ());
	if (UNiagaraComponent* SplashComp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), WaterSplashEffect, SplashLoc))
	{
		SplashComp->SetVariableFloat(FName("User.SplashScale"), SplashScale);
	}
}

void AWaterPool::OnWaterBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
                                     const FHitResult& SweepResult)
{
	UE_LOG(LogTemp, Warning, TEXT("OnWaterBeginOverlap OtherActor: %s"), *OtherActor->GetName());
	if (!OtherActor) return;

	if (ABaseCharacter* Character = Cast<ABaseCharacter>(OtherActor))
	{
		Character->CurrentWaterPool = this;
		return;
	}

	// 投掷物/子弹穿水：沿速度方向与水面平面求交，避免高速子弹位置偏移
	FVector Pos = OtherActor->GetActorLocation();
	FVector Vel = OtherActor->GetVelocity();
	float WaterZ = GetWaterZ();
	FVector SplashLoc(Pos.X, Pos.Y, WaterZ);
	if (!FMath::IsNearlyZero(Vel.Z))
	{
		float T = (WaterZ - Pos.Z) / Vel.Z;
		SplashLoc = Pos + Vel * T;
	}

	SpawnWaterSplash(SplashLoc, ProjectileSplashScale);
	if (ProjectileSplashSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ProjectileSplashSound, SplashLoc);
	}
}

void AWaterPool::OnWaterEndOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (ABaseCharacter* Character = Cast<ABaseCharacter>(OtherActor))
	{
		if (Character->CurrentWaterPool == this)
		{
			Character->CurrentWaterPool = nullptr;
		}
	}
}

void AWaterPool::UpdateWaterZToMPC()
{
	if (WaterMPC && GetWorld())
	{
		// 自动将当前水面高度写入 MPC_Water 的 WaterZ 参数
		UKismetMaterialLibrary::SetScalarParameterValue(GetWorld(), WaterMPC, FName("WaterZ"), GetWaterZ());
	}
}
