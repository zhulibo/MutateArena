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

	// 由服务端 SpawnActorDeferred 后、FinishSpawning 前调用（仅写入运行时动态参数；材质与颜色统一在蓝图子类里配置）
	void InitSmokeParams(float InDuration, float InSpawnServerTime, int32 InRandomSeed);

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

	// ===== 外观与材质参数（VoxelSmoke|Appearance）=====

	// Raymarching 材质（选 M_VoxelSmoke）；留空时自动开启调试体素框
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VoxelSmoke|Appearance")
	TObjectPtr<UMaterialInterface> SmokeMaterial = nullptr;

	// 烟雾颜色（线性色；着色器已归一化到 ~[0.22, 1.0] * SmokeColor，避免 Unlit 过曝发白）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VoxelSmoke|Appearance")
	FLinearColor SmokeColor = FLinearColor(0.28f, 0.30f, 0.32f, 1.f);

	// 3D 云团噪声缩放（传入 M_VoxelSmoke 的 NoiseScale）：越小越蓬松大朵，越大越细碎
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VoxelSmoke|Appearance", meta = (ClampMin = "0.001"))
	float NoiseScale = 0.02f;

	// 烟雾浓密/消光系数（传入 M_VoxelSmoke 的 DensityMul）：越大越厚实不透光，越小越稀薄透明
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VoxelSmoke|Appearance", meta = (ClampMin = "0.001"))
	float DensityMul = 0.045f;

	// ===== 网格密度与体积/半径（VoxelSmoke|Grid）=====

	// 单个体素边长（cm）：越小越精细、穿门缝和弹孔越细腻；增大则在相同预算下覆盖范围更大
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid", meta = (ClampMin = "10.0"))
	float VoxelSize = 40.f;

	// 激活体素总预算，【直接决定烟雾整体体积与半径】
	// 球形等效半径估算：R ≈ VoxelSize * cbrt(3 * MaxVoxelBudget / 4π)
	// 默认 40cm + 1800 格 ≈ 半径 3.0m（网格包络 24*40=9.6m x 9.6m x 6.4m）
	// 参考组合：
	//   - VoxelSize=35, Budget=900  ≈ 半径 2.1m（标准手雷烟）
	//   - VoxelSize=40, Budget=1800 ≈ 半径 3.0m（默认大范围烟/突变体烟）
	// 窄走廊里两侧撞墙后，省下的预算会自动沿走廊延伸得更长
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid", meta = (ClampMin = "1"))
	int32 MaxVoxelBudget = 1800;

	// 3D 网格最大格数，决定烟雾单边最大延伸包络（GridDim * VoxelSize）
	// 默认 32x32x16 * 40cm = 12.8m x 12.8m x 6.4m（靠墙单侧延伸也不易顶边；最外圈预留 1 格零密度安全壳防止平切）
	// 约束：GridDim.Z 必须 <= AtlasTiles.X * AtlasTiles.Y
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid")
	FIntVector GridDim = FIntVector(32, 32, 16);

	// 伪 3D 密度图集（UTexture2D）的切片排布，需满足 X * Y >= GridDim.Z
	// 例如：GridDim.Z = 16 配 (4, 4)；GridDim.Z = 25 配 (5, 5)；图集分辨率 = GridDim.XY * AtlasTiles
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid")
	FIntPoint AtlasTiles = FIntPoint(4, 4);

	// 起烟点在网格 Z 轴中的高度占比 [0, 1]：0.35 表示下方留 35% 供高台下淌，上方留 65% 向上膨胀
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VerticalOriginRatio = 0.35f;

	// 向下扩散代价倍率：< 1 越容易往低处/楼梯流淌（推荐 0.6 ~ 0.9）
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid", meta = (ClampMin = "0.1"))
	float DownwardCostMultiplier = 0.72f;

	// 向上扩散代价倍率：> 1 越贴地扁平，< 1 越高耸（推荐 1.1 ~ 1.6）
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Grid", meta = (ClampMin = "0.1"))
	float UpwardCostMultiplier = 1.25f;

	// ===== 生命周期与展开节奏（VoxelSmoke|Timing）=====

	// 总持续时长（秒）；由 DA_Smoke 或 GE_MutantSmokerSkill 等级曲线传入 > 0 时会被覆写
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category = "VoxelSmoke|Timing", meta = (ClampMin = "0.5"))
	float Duration = 12.f;

	// 从起烟到完全铺满的展开时间（秒）：越小炸开越迅猛
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Timing", meta = (ClampMin = "0.1"))
	float ExpandDuration = 0.8f;

	// 生命末尾平滑淡出耗时（秒），从 Duration - FadeOutDuration 开始渐隐
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Timing", meta = (ClampMin = "0.1"))
	float FadeOutDuration = 2.f;

	// ===== 交互挖洞（VoxelSmoke|Interaction）=====

	// 手雷炸洞半径倍率（乘以手雷 DamageOuterRadius）
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Interaction", meta = (ClampMin = "0.1"))
	float BlastCarveRadiusScale = 0.9f;

	// 手雷炸洞每秒愈合密度：0.28 约 3.5 秒合拢；填 0 表示永不合拢
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Interaction", meta = (ClampMin = "0.0"))
	float BlastCarveHealRate = 0.28f;

	// 剩余寿命小于该值（秒）且手雷在烟心附近爆炸时，直接加速吹散残烟
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Interaction", meta = (ClampMin = "0.0"))
	float BlastEarlyDissipateRemainingTime = 3.5f;

	// 判定手雷是否炸在烟雾核心的距离阈值（cm）
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Interaction", meta = (ClampMin = "0.0"))
	float BlastEarlyDissipateCoreRadius = 260.f;

	// 子弹穿烟最小孔径（cm）
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Interaction", meta = (ClampMin = "5.0"))
	float BulletHoleMinRadius = 32.f;

	// 子弹穿烟孔径倍率（乘以子弹传入的刺激半径）
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Interaction", meta = (ClampMin = "0.1"))
	float BulletHoleRadiusMultiplier = 2.5f;

	// 子弹孔每秒愈合密度：0.9 约 1.1 秒闭合
	UPROPERTY(EditDefaultsOnly, Category = "VoxelSmoke|Interaction", meta = (ClampMin = "0.0"))
	float BulletCarveHealRate = 0.9f;

	// ===== 同步只读与调试（VoxelSmoke|Debug）=====

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "VoxelSmoke|Debug")
	float SpawnServerTime = 0.f;

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "VoxelSmoke|Debug")
	int32 RandomSeed = 0;

	// 勾选后每帧绘制激活体素调试框，方便检查不穿墙、扩散形状与挖洞范围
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
