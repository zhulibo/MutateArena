#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "VoxelSmokeMaterialBuilderCommandlet.generated.h"

/**
 * 编辑器 Commandlet：自动配置 /Game/Equipments/a4/Smoke/M_VoxelSmoke 的材质属性、节点连线并保存
 */
UCLASS()
class UVoxelSmokeMaterialBuilderCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UVoxelSmokeMaterialBuilderCommandlet();

	virtual int32 Main(const FString& Params) override;
};
