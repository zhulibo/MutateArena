#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VoxelSmokeVolume.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UChemistryComponent;
class UTexture2D;
class UMaterialInterface;
class UMaterialInstanceDynamic;
struct FChemistryReactionContext;

/**
 * CS2 风格体素烟雾 Actor：
 * - CPU 确定性加权 Dijkstra 扩散（不穿墙、填走廊、重力偏置下淌）
 * - 写入 96x96 PF_G8 Pseudo-Volume UTexture2D，配合 /MutateArena/VoxelSmokeRaymarch.ush 渲染
 * - 通过 UChemistryComponent 无缝接入烟灭火、手雷炸洞/吹散、子弹零 RPC 穿烟打洞
 * - 提供极速体素视线遮挡查询 IsLineBlockedBySmoke（供头顶血条 / AI 视线使用）
 */
UCLASS()
class MUTATEARENA_API AVoxelSmokeVolume : public AActor
{
	GENERATED_BODY()

public:
	AVoxelSmokeVolume();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaTime) override;

	// 由服务端 SpawnActorDeferred 后、FinishSpawning 前调用
	void InitSmokeParams(float InDuration, float InSpawnServerTime, int32 InRandomSeed, const FLinearColor& InSmokeColor, UMaterialInterface* InSmokeMaterial);

	// 精筛某世界点是否真正被烟雾体素覆盖（防止隔墙灭火）
	bool IsWorldPointInSmoke(const FVector& WorldPos, float DensityThreshold = 0.2f) const;

	// 三线性采样某世界点的当前有效烟雾密度 [0, 1]
	float SampleDensityAtWorldPoint(const FVector& WorldPos) const;

	// 球形挖洞（手雷爆炸）
	UFUNCTION(NetMulticast, Reliable)
	void MulticastCarveSphere(const FVector& WorldCenter, float Radius, float Strength = 1.0f, float HealRate = 0.28f);

	// 射线穿孔（子弹穿烟，各端本地零 RPC 调用）
	void CarveRay(const FVector& Origin, const FVector& Direction, float HoleRadius = 45.f, float Strength = 1.0f, float HealRate = 0.9f);

	// 静态全局视线遮挡查询（对同 World 下所有活跃体素烟雾做 Ray-AABB + 步进密度累加）
	static bool IsLineBlockedBySmoke(const UWorld* World, const FVector& Start, const FVector& End, float OpticalDepthThreshold = 0.55f);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnChemistryReaction(const FChemistryReactionContext& Context);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VoxelSmoke")
	TObjectPtr<USceneComponent> SceneRoot;

	// 贴合激活体素 AABB 的化学交互盒（ECC::Chemistry，不阻挡 ECC_Visibility）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VoxelSmoke")
	TObjectPtr<UBoxComponent> BoundsVolume;

	// Raymarching 渲染代理立方体（关闭碰撞与阴影）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VoxelSmoke")
	TObjectPtr<UStaticMeshComponent> RenderProxyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VoxelSmoke")
	TObjectPtr<UChemistryComponent> ChemistryComp;

	// 仅初始复制的确定性生成参数
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category = "VoxelSmoke")
	float Duration = 12.f;

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "VoxelSmoke")
	float SpawnServerTime = 0.f;

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "VoxelSmoke")
	int32 RandomSeed = 0;

	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category = "VoxelSmoke")
	FLinearColor SmokeColor = FLinearColor(0.62f, 0.65f, 0.68f, 1.f);

	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category = "VoxelSmoke")
	TObjectPtr<UMaterialInterface> SmokeMaterial = nullptr;

	// 体素网格配置：24x24x16 = 9216 格，按 4x4 Tile 排布为 96x96 PF_G8 图集
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid")
	FIntVector GridDim = FIntVector(24, 24, 16);

	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid")
	FIntPoint AtlasTiles = FIntPoint(4, 4);

	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid")
	float VoxelSize = 35.f;

	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid")
	int32 MaxVoxelBudget = 900;

	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Timing")
	float ExpandDuration = 0.85f;

	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Timing")
	float FadeOutDuration = 2.5f;

	UPROPERTY(EditAnywhere, Category = "VoxelSmoke|Debug")
	bool bDebugDrawVoxels = false;

private:
	FORCEINLINE int32 GetVoxelIndex(int32 X, int32 Y, int32 Z) const
	{
		return X + Y * GridDim.X + Z * GridDim.X * GridDim.Y;
	}

	FORCEINLINE bool IsValidCoord(int32 X, int32 Y, int32 Z) const
	{
		return X >= 0 && X < GridDim.X && Y >= 0 && Y < GridDim.Y && Z >= 0 && Z < GridDim.Z;
	}

	FVector VoxelCoordToWorldCenter(int32 X, int32 Y, int32 Z) const;
	FIntVector WorldPosToVoxelCoord(const FVector& WorldPos) const;
	bool IsVoxelBlocked(int32 X, int32 Y, int32 Z);

	void BuildExpansionField();
	void CreateDensityAtlas();
	void UploadDensityAtlas();
	void UpdateVoxels(float DeltaTime, float ElapsedTime);
	void CarveSphereInternal(const FVector& WorldCenter, float Radius, float Strength, float HealRate);
	float GetElapsedTime() const;
	float GetEffectiveDensityAtIndex(int32 Index) const;
	FVector FindSunDirection() const;

	// 体素状态数组
	TArray<uint8> BlockedState;        // 0=未探测, 1=可通行, 2=实心墙
	TArray<float> ArrivalTime;         // Dijkstra 扩散到达时间
	TArray<float> BaseTargetDensity;   // 目标基础密度
	TArray<float> CurrentDensity;      // 当前展开密度
	TArray<float> CarveAmount;         // 挖洞削减值 [0, 1]
	TArray<float> CarveHealRate;       // 对应格挖洞愈合速度 (每秒衰减)
	TArray<int32> ActiveVoxelIndices;  // 仅遍历被预算激活的体素（<= MaxVoxelBudget）

	// 图集像素缓存（PF_G8，96*96 = 9216 字节）
	TArray<uint8> DensityPixels;
	int32 AtlasWidth = 0;
	int32 AtlasHeight = 0;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DensityAtlas;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SmokeMID;

	FVector GridMinWorld = FVector::ZeroVector;
	FVector GridSizeWorld = FVector::ZeroVector;
	float LocalStartTime = 0.f;
	float NextExpandOverlapEvalTime = 0.f;
	float EffectiveDuration = 12.f;
	bool bDensityDirty = false;
	bool bIsInitialized = false;

	static TArray<TWeakObjectPtr<AVoxelSmokeVolume>> ActiveSmokeVolumes;
};
