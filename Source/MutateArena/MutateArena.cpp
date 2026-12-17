// Copyright Epic Games, Inc. All Rights Reserved.

#include "MutateArena.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ShaderCore.h"

class FMutateArenaModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FDefaultGameModuleImpl::StartupModule();

		// 将项目根目录 Shaders 映射为虚拟路径 /MutateArena，供材质 Custom 节点引用
		const FString ShaderDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("Shaders")));
		if (!AllShaderSourceDirectoryMappings().Contains(TEXT("/MutateArena")))
		{
			AddShaderSourceDirectoryMapping(TEXT("/MutateArena"), ShaderDir);
		}
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FMutateArenaModule, MutateArena, "MutateArena");
