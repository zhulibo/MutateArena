#include "MutationMode.h"

#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/Characters/MutantCharacter.h"
#include "MutateArena/Characters/Components/MAMovementComponent.h"
#include "MutateArena/PlayerControllers/MutationController.h"
#include "MutateArena/PlayerStates/MutationPlayerState.h"
#include "MutateArena/GameStates/MutationGameState.h"
#include "MutateArena/Equipments/Pickups/Pickup.h"
#include "MutateArena/Equipments/Projectiles/ProjectileBullet.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/DataAssetManager.h"
#include "MutateArena/System/DevSetting.h"
#include "MutateArena/Utils/LibraryCommon.h"
#include "GameFramework/PlayerStart.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/Equipments/Herbs/HerbRage.h"
#include "MutateArena/Equipments/Herbs/HerbRepelReceived.h"
#include "MutateArena/Equipments/Pickups/ItemSpawnPoint.h"
#include "MutateArena/Maps/Environment/EnvironmentAsset.h"
#include "MutateArena/Maps/Environment/EnvironmentManager.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/EOSSubsystem.h"
#include "MutateArena/System/GameplayTags.h"

namespace MatchState
{
	const FName PostRound = TEXT("PostRound");
}

void AMutationMode::BeginPlay()
{
	Super::BeginPlay();

	if (UEOSSubsystem* EOSSubsystem = GetGameInstance()->GetSubsystem<UEOSSubsystem>())
	{
		if (EOSSubsystem->GetLobbyMatchRound() > 0)
		{
			TotalRound = EOSSubsystem->GetLobbyMatchRound();
		}
	}

#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::PIE)
	{
		if (GetDefault<UDevSetting>()->bUseMutationSettings)
		{
			TotalRound = GetDefault<UDevSetting>()->TotalRound;
			WarmupTime = GetDefault<UDevSetting>()->WarmupTime;
			RoundTime = GetDefault<UDevSetting>()->RoundTime;
			MutateTime = GetDefault<UDevSetting>()->MutateTime;
			PostRoundTime = GetDefault<UDevSetting>()->PostRoundTime;
			CooldownTime = GetDefault<UDevSetting>()->CooldownTime;
		}

		// 使用反射获取PIE设置中的玩家数量，避免Runtime模块强依赖UnrealEd导致打包失败
		int32 PIEPlayerCount = 1;
		if (UClass* PlaySettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/UnrealEd.LevelEditorPlaySettings")))
		{
			if (UObject* PlaySettings = PlaySettingsClass->GetDefaultObject())
			{
				if (FIntProperty* NumClientsProp = FindFProperty<FIntProperty>(PlaySettingsClass, TEXT("PlayNumberOfClients")))
				{
					PIEPlayerCount = NumClientsProp->GetPropertyValue_InContainer(PlaySettings);
				}
			}
		}

		WarmupTime += PIEPlayerCount * 0.5f;
	}
#endif

	MutationGameState = GetGameState<AMutationGameState>();
}

void AMutationMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 比赛前
	if (MatchState == MatchState::WaitingToStart)
	{
		CountdownTime = LevelStartTime + WarmupTime - GetWorld()->GetTimeSeconds();
		if (CountdownTime <= 0.f)
		{
			StartMatch();
		}
	}
	// 对局中（一场比赛有多局）
	else if (MatchState == MatchState::InProgress)
	{
		CountdownTime = RoundStartTime + RoundTime - GetWorld()->GetTimeSeconds();
		if (CountdownTime <= 0.f)
		{
			EndRound();
		}
	}
	// 对局后
	else if (MatchState == MatchState::PostRound)
	{
		CountdownTime = RoundEndTime + PostRoundTime - GetWorld()->GetTimeSeconds();
		if (CountdownTime <= 0.f)
		{
			if (CurRound < TotalRound)
			{
				StartNextRound();
			}
			else
			{
				EndMatch();
			}
		}
	}
	// 比赛后
	else if (MatchState == MatchState::WaitingPostMatch)
	{
		CountdownTime = MatchEndTime + CooldownTime - GetWorld()->GetTimeSeconds();
		if (CountdownTime <= 0.f)
		{
			StartToLeaveMap();
		}
	}
}

bool AMutationMode::IsMatchInProgress() const
{
	if (GetMatchState() == MatchState::PostRound)
	{
		return true;
	}

	return Super::IsMatchInProgress();
}

// 开始游戏（开始第一回合）
void AMutationMode::StartMatch()
{
	RoundStartTime = GetWorld()->GetTimeSeconds();

	Super::StartMatch();
}

// 结束回合
void AMutationMode::EndRound()
{
	// 存活
	if (MutationGameState == nullptr) MutationGameState = GetGameState<AMutationGameState>();
	if (MutationGameState)
	{
		TArray<ABasePlayerState*> PlayerStates;
		BaseGameState->GetPlayerStates(ETeam::Team1, PlayerStates);
		for (ABasePlayerState* BasePlayerState : PlayerStates)
		{
			if (ABaseCharacter* BaseCharacter = Cast<ABaseCharacter>(BasePlayerState->GetPawn()))
			{
				if (!BaseCharacter->bIsDead)
				{
					BasePlayerState->AddSurvive(1);
				}
			}
		}
	}

	// 对局时间结束时结束监视对局状态
	bWatchRoundState = false;

	// 清除生成补给箱定时器
	GetWorldTimerManager().ClearTimer(SpawnPickupTimerHandle);
	GetWorldTimerManager().ClearTimer(SpawnHerbRageTimerHandle);
	GetWorldTimerManager().ClearTimer(SpawnHerbRepelReceivedTimerHandle);

	RoundEndTime = GetWorld()->GetTimeSeconds();
	SetMatchState(MatchState::PostRound);

	HandleRoundHasEnded();
}

// 开启下一回合
void AMutationMode::StartNextRound()
{
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::PIE)
	{
		if (GetDefault<UDevSetting>()->bUseMutationSettings)
		{
			if (GetDefault<UDevSetting>()->bKeepInMap && MutationGameState->Team1PlayerStates.Num() + MutationGameState->Team2PlayerStates.Num() == 1)
			{
				return;
			}
		}
	}
#endif

	CurRound++;
	RoundStartTime = GetWorld()->GetTimeSeconds();
	SetMatchState(MatchState::InProgress);

	ChangeLobbyStatus(CurRound);
}

// 结束比赛
void AMutationMode::EndMatch()
{
	if (bIsEndingMatch) return;
	bIsEndingMatch = true;

	// 比赛结束时结束监视对局和比赛状态
	bWatchRoundState = false;
	bWatchMatchState = false;

	// 清除生成补给箱定时器
	GetWorldTimerManager().ClearTimer(SpawnPickupTimerHandle);
	GetWorldTimerManager().ClearTimer(SpawnHerbRageTimerHandle);
	GetWorldTimerManager().ClearTimer(SpawnHerbRepelReceivedTimerHandle);

	MatchEndTime = GetWorld()->GetTimeSeconds();

	Super::EndMatch();
}

// MatchState变化时通知所有Controller
void AMutationMode::OnMatchStateSet()
{
	Super::OnMatchStateSet();

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMutationController* MutationController = Cast<AMutationController>(*It))
		{
			MutationController->OnMatchStateSet(MatchState, CurRound);
		}
	}
}

// 对局开始
void AMutationMode::HandleMatchHasStarted()
{
	Super::HandleMatchHasStarted();

	// 重新开始回合时，重置状态
	if (CurRound > 1)
	{
		// 重置关卡
		ResetLevel();

		// 销毁所有装备
		TArray<AActor*> EquipmentsToDestroy = MutationGameState->AllEquipments; // 复制一份数组进行遍历，避免因为 Destroy() 触发 RemoveEquipment 导致遍历崩溃或遗漏
		for (AActor* Equipment : EquipmentsToDestroy)
		{
			if (IsValid(Equipment))
			{
				Equipment->Destroy();
			}
		}

		// 重置GameState中的回合专属状态与玩家阵营
		if (MutationGameState == nullptr) MutationGameState = GetGameState<AMutationGameState>();
		if (MutationGameState)
		{
			MutationGameState->ResetRoundDamageModifiers();
			MutationGameState->ClearAllTeamStates();
		}
	}

	// 生成角色
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMutationController* MutationController = Cast<AMutationController>(*It))
		{
			MutationController->SetPlayerPlay();

			AssignTeam(MutationController, ETeam::Team1);

			SpawnHumanCharacter(MutationController);
		}
	}

	// 第一回合角色生成后开始监视比赛状态
	if (CurRound == 1)
	{
		bWatchMatchState = true;
	}

	// 倒计时结束，选择人类突变
	FTimerHandle TimerHandle;
	GetWorldTimerManager().SetTimer(TimerHandle, this, &ThisClass::RandomMutate, MutateTime);

	// 对局开始时有1/10概率启用一个随机环境
	if (MutationGameState == nullptr) MutationGameState = GetGameState<AMutationGameState>();
	if (MutationGameState)
	{
		if (AEnvironmentManager* EnvManager = MutationGameState->EnvironmentManager)
		{
			if (FMath::RandRange(1, 10) == 1)
			{
				if (UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>())
				{
					TArray<FGameplayTag> AvailableEnvTags;
					AssetSubsystem->CachedEnvironmentAssets.GetKeys(AvailableEnvTags);

					if (AvailableEnvTags.Num() > 0)
					{
						int32 RandomIndex = FMath::RandRange(0, AvailableEnvTags.Num() - 1);
						EnvManager->ActivateEnvironment(AvailableEnvTags[RandomIndex]);
					}
				}
			}
		}
	}
}

// 对局结束
void AMutationMode::HandleRoundHasEnded()
{
	if (AMutationGameState* MutateGameState = GetGameState<AMutationGameState>())
	{
		if (AEnvironmentManager* EnvManager = MutateGameState->EnvironmentManager)
		{
			int32 ActiveEnvCount = EnvManager->ActiveEnvironments.Num();

			// 如果至少有一个环境是生效状态，则 1/3 概率结束其中一个
			if (ActiveEnvCount > 0 && FMath::RandRange(1, 3) == 1)
			{
				int32 RandomIndex = FMath::RandRange(0, ActiveEnvCount - 1);

				if (UEnvironmentAsset* TargetAsset = EnvManager->ActiveEnvironments[RandomIndex].EnvAsset)
				{
					EnvManager->DeactivateEnvironment(TargetAsset->EnvironmentTag);
				}
			}
		}
	}
}

// 中途加入
void AMutationMode::OnPostLogin(AController* Controller)
{
	Super::OnPostLogin(Controller);

	if (MatchState == MatchState::InProgress || MatchState == MatchState::PostRound || MatchState == MatchState::WaitingPostMatch)
	{
		// 突变倒计时未结束生成人类
		if (GetWorld()->GetTimeSeconds() < RoundStartTime + MutateTime)
		{
			AssignTeam(Controller, ETeam::Team1);
			SpawnHumanCharacter(Controller);
		}
		// 突变倒计时已结束生成突变体
		else
		{
			AssignTeam(Controller, ETeam::Team2);
			SpawnMutantCharacter(Controller, ESpawnMutantReason::FirstJoinGame);
		}
	}

	BroadcastPlayerJoinMsg(Controller);
}

// 开局随机选择人类突变
void AMutationMode::RandomMutate()
{
	if (MutationGameState == nullptr) MutationGameState = GetGameState<AMutationGameState>();
	if (MutationGameState == nullptr || BaseGameState == nullptr) return;

	TArray<ABasePlayerState*> PlayerStates;
	BaseGameState->GetPlayerStates(ETeam::Team1, PlayerStates);

	if (PlayerStates.IsEmpty()) return;

	// 1/3 的概率变为突变体（向上取整）
	int32 MutateNum = FMath::DivideAndRoundUp(PlayerStates.Num(), 3);

	for (int32 i = 0; i < MutateNum; ++i)
	{
		if (PlayerStates.IsEmpty()) break;

		int32 RandomIndex = FMath::RandRange(0, PlayerStates.Num() - 1);

#if WITH_EDITOR
		if (GetWorld()->WorldType == EWorldType::PIE)
		{
			// 第一个突变名额优先使用 DevSetting 指定的玩家索引
			if (i == 0)
			{
				int32 MutateClientIndex = GetDefault<UDevSetting>()->MutateClientIndex;
				if (MutateClientIndex >= 0)
				{
					RandomIndex = FMath::Min(MutateClientIndex, PlayerStates.Num() - 1);
				}
			}
		}
#endif

		if (ABasePlayerState* BasePlayerState = PlayerStates[RandomIndex])
		{
			// 初始突变体拥有最高等级
			if (BasePlayerState->GetAttributeSetBase())
			{
				BasePlayerState->GetAttributeSetBase()->SetCharacterLevel(3.f);
			}

			if (AController* Controller = Cast<AController>(BasePlayerState->GetOwner()))
			{
				Mutate(Controller->GetCharacter(), Controller, ESpawnMutantReason::RoundStartMutate);
			}

			// 初始突变体拥有满怒气
			if (AMutationPlayerState* MutationPlayerState = Cast<AMutationPlayerState>(BasePlayerState))
			{
				MutationPlayerState->AddRage(MutationPlayerState->RageLevel3);
			}
		}

		// 从待选池中移除已被抽中的玩家，防止后续循环重复抽中
		PlayerStates.RemoveAtSwap(RandomIndex);
	}

	// 突变后开始监视对局状态
	bWatchRoundState = true;

	// 定时生成补给箱
	GetWorldTimerManager().SetTimer(SpawnPickupTimerHandle, this, &ThisClass::SpawnPickups, 40.f, true, 35.f);
	// 定时生成草药
	GetWorldTimerManager().SetTimer(SpawnHerbRageTimerHandle, this, &ThisClass::SpawnHerbRages, FMath::FRandRange(10.f, 20.f));
	GetWorldTimerManager().SetTimer(SpawnHerbRepelReceivedTimerHandle, this, &ThisClass::SpawnHerbRepelReceived, 100.f);
}

float AMutationMode::ModifyDamage(AActor* DamagedActor, float InDamage, const FGameplayTagContainer& DamageTags) const
{
	// 跌落伤害不吃突变模式的士气/近战伤害倍率
	if (DamageTags.HasTag(TAG_DAMAGE_FALL))
	{
		return InDamage;
	}

	if (Cast<AMutantCharacter>(DamagedActor))
	{
		AMutationGameState* MutGS = MutationGameState ? MutationGameState : GetGameState<AMutationGameState>();
		if (MutGS)
		{
			InDamage *= MutGS->DamageMul;
			if (DamageTags.HasTag(TAG_DAMAGE_MELEE))
			{
				InDamage *= MutGS->MeleeDamageMul;
			}
		}
	}

	return InDamage;
}

void AMutationMode::OnCharacterDamaged(AActor* DamagedActor, ABasePlayerState* DamagedState, ABasePlayerState* AttackerState,
	float RawDamage, float TakenDamage, const FGameplayTagContainer& DamageTags, AActor* DamageCauser)
{
	Super::OnCharacterDamaged(DamagedActor, DamagedState, AttackerState, RawDamage, TakenDamage, DamageTags, DamageCauser);

	if (AHumanCharacter* HumanChar = Cast<AHumanCharacter>(DamagedActor))
	{
		if (AMutationPlayerState* MutAttacker = Cast<AMutationPlayerState>(AttackerState); MutAttacker && MutAttacker != DamagedState)
		{
			MutAttacker->AddRage(RawDamage * 10.f);
		}

		// 若存活非免疫人类被突变体近战命中且未直接打死，则在伤害结算管线内统一触发感染（打死则走随后的 OnCharacterKilled）
		if (DamageTags.HasTag(TAG_DAMAGE_MUTANT_ATTACK) && HumanChar->GetHealth() > 0.f && !HumanChar->bIsDead && !HumanChar->IsImmune())
		{
			GetInfect(HumanChar, DamagedState, AttackerState, DamageCauser);
		}
	}
	else if (AMutantCharacter* MutantChar = Cast<AMutantCharacter>(DamagedActor))
	{
		if (AProjectileBullet* ProjectileBullet = Cast<AProjectileBullet>(DamageCauser))
		{
			const FVector ImpulseDirection = ProjectileBullet->GetActorForwardVector();
			const float ForceMagnitude = ProjectileBullet->GetImpulse(RawDamage) * MutantChar->GetRepelReceivedMul();
			MutantChar->MovementComp->ApplySuppressionForce(ImpulseDirection, ForceMagnitude);
		}

		if (AMutationPlayerState* MutDamaged = Cast<AMutationPlayerState>(DamagedState))
		{
			MutDamaged->AddRage(TakenDamage);
		}
	}
}

void AMutationMode::OnCharacterKilled(AActor* DamagedActor, AController* DamagedController, ABasePlayerState* DamagedState,
	ABasePlayerState* AttackerState, const FGameplayTagContainer& DamageTags, AActor* DamageCauser, UObject* SourceObject)
{
	if (AttackerState && AttackerState != DamagedState)
	{
		AttackerState->AddKillStreak();
	}

	AddKillLog(AttackerState, SourceObject, DamageCauser, DamageTags, DamagedState);

	if (AHumanCharacter* HumanChar = Cast<AHumanCharacter>(DamagedActor))
	{
		if (DamageTags.HasTag(TAG_DAMAGE_MUTANT_ATTACK))
		{
			Mutate(HumanChar, DamagedController, ESpawnMutantReason::Damaged);
		}
		else
		{
			TWeakObjectPtr<AHumanCharacter> WeakHuman(HumanChar);
			TWeakObjectPtr<AController> WeakController(DamagedController);
			FTimerHandle RespawnTimerHandle;
			GetWorldTimerManager().SetTimer(RespawnTimerHandle, [this, WeakHuman, WeakController]()
			{
				// 校验控制器仍指向该死亡角色，避免回合重置后旧定时器误触发突变
				if (WeakHuman.IsValid() && WeakController.IsValid() && WeakController->GetPawn() == WeakHuman.Get())
				{
					Mutate(WeakHuman.Get(), WeakController.Get(), ESpawnMutantReason::Fall);
				}
			}, 3.f, false);
		}
	}
	else if (AMutantCharacter* MutantChar = Cast<AMutantCharacter>(DamagedActor))
	{
		const bool bKilledByMelee = DamageTags.HasTag(TAG_DAMAGE_MELEE);
		if (bKilledByMelee)
		{
			MutantChar->bKilledByMelee = true;
			if (AMutationPlayerState* MutDamaged = Cast<AMutationPlayerState>(DamagedState))
			{
				MutDamaged->bKilledByMelee = true;
			}

			if (MutationGameState == nullptr) MutationGameState = GetGameState<AMutationGameState>();
			if (MutationGameState)
			{
				MutationGameState->EndRoundIfAllBeKilledByMelee();
			}
		}

		TWeakObjectPtr<AMutantCharacter> WeakMutant(MutantChar);
		TWeakObjectPtr<ABaseController> WeakController(Cast<ABaseController>(DamagedController));
		FTimerHandle RespawnTimerHandle;
		GetWorldTimerManager().SetTimer(RespawnTimerHandle, [this, WeakMutant, WeakController, bKilledByMelee]()
		{
			if (WeakMutant.IsValid() && WeakController.IsValid() && WeakController->GetPawn() == WeakMutant.Get())
			{
				MutantRespawn(WeakMutant.Get(), WeakController.Get(), bKilledByMelee);
			}
		}, 3.f, false);
	}
}

// 人类受到感染
void AMutationMode::GetInfect(AHumanCharacter* DamagedCharacter, ABasePlayerState* DamagedState, ABasePlayerState* AttackerState, AActor* DamageCauser)
{
	AController* DamagedController = DamagedCharacter ? DamagedCharacter->GetController() : nullptr;
	if (DamagedCharacter == nullptr || DamagedController == nullptr) return;

	AMutationPlayerState* MutDamagedState = Cast<AMutationPlayerState>(DamagedState);
	AMutationPlayerState* MutAttackerState = Cast<AMutationPlayerState>(AttackerState);
	if (MutDamagedState == nullptr || MutAttackerState == nullptr) return;

	// 增加攻击者感染数
	MutAttackerState->AddInfect(1);
	// 增加攻击者连杀
	MutAttackerState->AddKillStreak();
	// 增加攻击者怒气值
	MutAttackerState->AddRage(2000.f);

	// 击杀日志
	AddKillLog(MutAttackerState, nullptr, DamageCauser, FGameplayTagContainer(TAG_DAMAGE_MUTANT_INFECT), MutDamagedState);

	// 人类感染后突变
	Mutate(DamagedCharacter, DamagedController, ESpawnMutantReason::Infected);
}

// 人类突变为突变体
void AMutationMode::Mutate(ACharacter* Character, AController* Controller, ESpawnMutantReason SpawnMutantReason)
{
	if (AHumanCharacter* HumanCharacter = Cast<AHumanCharacter>(Character))
	{
		// 记录当前角色的位置和旋转
		FVector Location = HumanCharacter->GetActorLocation();
		FRotator ActorRotation = Character->GetActorRotation();
		FRotator ViewRotation = Character->GetViewRotation();

		// 人类死亡（确保丢弃主武器并清理 ASC 状态）
		HumanCharacter->Die();
		HumanCharacter->Destroy();

		// 重生为突变体
		AssignTeam(Controller, ETeam::Team2);
		SpawnMutantCharacter(Controller, SpawnMutantReason, Location, ActorRotation, ViewRotation);
	}
}

// 突变体选择角色重生
void AMutationMode::SelectMutant(ACharacter* Character, AController* Controller)
{
	if (Character && Controller)
	{
		// 记录当前角色的位置和旋转
		FVector Location = Character->GetActorLocation();
		FRotator ActorRotation = Character->GetActorRotation();
		FRotator ViewRotation = Character->GetViewRotation();

		// 销毁旧角色
		Character->Destroy();

		// 生成新角色
		SpawnMutantCharacter(Controller, ESpawnMutantReason::SelectMutant, Location, ActorRotation, ViewRotation);
	}
}

// 突变体重生
void AMutationMode::MutantRespawn(ACharacter* Character, ABaseController* BaseController, bool bKilledByMelee)
{
	if (Character == nullptr || BaseController == nullptr) return;

	if (!bKilledByMelee)
	{
		Character->Destroy();
		SpawnMutantCharacter(BaseController, ESpawnMutantReason::Respawn);
	}
	// 被刀死不能复活，进入观察视角
	else
	{
		BaseController->SetPlayerSpectate();
	}
}

// 生成突变体角色
void AMutationMode::SpawnMutantCharacter(AController* Controller, ESpawnMutantReason SpawnMutantReason, FVector Location, FRotator ActorRotation, FRotator ViewRotation)
{
	if (Controller == nullptr) return;

	UWorld* World = GetWorld();
	if (!World) return;
	
	ABasePlayerState* BasePlayerState = Cast<ABasePlayerState>(Controller->PlayerState);
	if (!BasePlayerState) return;

	// 获取角色类
	TSubclassOf<AMutantCharacter> CharacterClass;
	if (UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>())
	{
		if (UMutantAsset* MutantAsset = AssetSubsystem->GetMutantAssetByName(BasePlayerState->MutantName))
		{
			CharacterClass = UDataAssetManager::Get().GetSubclass(MutantAsset->CharacterClass);
		}
	}
	if (CharacterClass == nullptr) return;
	
	// 如果是突变体重生，或摔死的，使用出生点的位置和旋转
	if (SpawnMutantReason == ESpawnMutantReason::Respawn || SpawnMutantReason == ESpawnMutantReason::Fall)
	{
		if (AActor* StartSpot = FindCharacterPlayerStart(ETeam::Team2))
		{
			Location = StartSpot->GetActorLocation();
			ActorRotation = StartSpot->GetActorRotation();
		}
	}

	FTransform SpawnTransform(ActorRotation, Location);

	// 延迟生成角色
	AMutantCharacter* MutantCharacter = World->SpawnActorDeferred<AMutantCharacter>(
		CharacterClass,
		SpawnTransform,
		Controller,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn
	);

	if (MutantCharacter)
	{
		MutantCharacter->MutantName = BasePlayerState->MutantName;
		MutantCharacter->SpawnMutantReason = SpawnMutantReason;

		MutantCharacter->FinishSpawning(SpawnTransform);

		Controller->Possess(MutantCharacter);

		// 如果是突变体重生，或摔死后重生，重置俯仰
		if (SpawnMutantReason == ESpawnMutantReason::Respawn || SpawnMutantReason == ESpawnMutantReason::Fall)
		{
			Controller->SetControlRotation(MutantCharacter->GetActorRotation());
			Controller->ClientSetRotation(MutantCharacter->GetActorRotation());
		}
		// 瞬时切换角色，维持俯仰
		if (SpawnMutantReason == ESpawnMutantReason::RoundStartMutate
			|| SpawnMutantReason == ESpawnMutantReason::Infected
			|| SpawnMutantReason == ESpawnMutantReason::Damaged
			|| SpawnMutantReason == ESpawnMutantReason::SelectMutant
		)
		{
			Controller->SetControlRotation(ViewRotation);
			Controller->ClientSetRotation(ViewRotation);
		}
	}
}

// 生成补给箱
void AMutationMode::SpawnPickups()
{
	// 寻找补给箱重生点
	if (SpawnPoints_Pickup.IsEmpty())
	{
		for (TActorIterator<AItemSpawnPoint> It(GetWorld()); It; ++It)
		{
			if (It->ItemType == ESpawnItemType::Pickup)
			{
				SpawnPoints_Pickup.Add(*It);
			}
		}
	}

	// 随机选3个重生点
	auto SelectedStartPoints = SpawnPoints_Pickup;
	while (SelectedStartPoints.Num() > 3)
	{
		int32 RandomIndex = FMath::RandRange(0, SelectedStartPoints.Num() - 1);
		SelectedStartPoints.RemoveAt(RandomIndex);
	}

	for (int i = 0; i < SelectedStartPoints.Num(); ++i)
	{
		if (SelectedStartPoints[i] == nullptr) continue;
		// 生成
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
		GetWorld()->SpawnActor<APickup>(
			PickupClasses[FMath::RandRange(0, PickupClasses.Num() - 1)],
			SelectedStartPoints[i]->GetActorLocation(),
			SelectedStartPoints[i]->GetActorRotation(),
			SpawnParams
		);
	}

	// 播放补给箱抵达音效
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMutationController* MutationController = Cast<AMutationController>(*It))
		{
			MutationController->MulticastPlaySpawnPickupSound();
		}
	}
}

// 生成加怒气草药
void AMutationMode::SpawnHerbRages()
{
	// 寻找重生点
	if (SpawnPoints_HerbRage.IsEmpty())
	{
		for (TActorIterator<AItemSpawnPoint> It(GetWorld()); It; ++It)
		{
			if (It->ItemType == ESpawnItemType::HerbRage)
			{
				SpawnPoints_HerbRage.Add(*It);
			}
		}
	}

	// 随机选3个重生点
	auto SelectedStartPoints = SpawnPoints_HerbRage;
	while (SelectedStartPoints.Num() > 3)
	{
		int32 RandomIndex = FMath::RandRange(0, SelectedStartPoints.Num() - 1);
		SelectedStartPoints.RemoveAt(RandomIndex);
	}

	for (int i = 0; i < SelectedStartPoints.Num(); ++i)
	{
		if (SelectedStartPoints[i] == nullptr) continue;
		// 生成
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
		GetWorld()->SpawnActor<AHerbRage>(
			HerbRageClasses[FMath::RandRange(0, HerbRageClasses.Num() - 1)],
			SelectedStartPoints[i]->GetActorLocation(),
			SelectedStartPoints[i]->GetActorRotation(),
			SpawnParams
		);
	}
}

// 生成抗击退草药
void AMutationMode::SpawnHerbRepelReceived()
{
	// 寻找重生点
	if (SpawnPoints_HerbRepelReceived.IsEmpty())
	{
		for (TActorIterator<AItemSpawnPoint> It(GetWorld()); It; ++It)
		{
			if (It->ItemType == ESpawnItemType::HerbRepelReceived)
			{
				SpawnPoints_HerbRepelReceived.Add(*It);
			}
		}
	}

	// 随机选3个重生点
	auto SelectedStartPoints = SpawnPoints_HerbRepelReceived;
	while (SelectedStartPoints.Num() > 3)
	{
		int32 RandomIndex = FMath::RandRange(0, SelectedStartPoints.Num() - 1);
		SelectedStartPoints.RemoveAt(RandomIndex);
	}

	for (int i = 0; i < SelectedStartPoints.Num(); ++i)
	{
		if (SelectedStartPoints[i] == nullptr) continue;
		// 生成
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
		GetWorld()->SpawnActor<AHerbRepelReceived>(
			HerbRepelReceivedClasses[FMath::RandRange(0, HerbRepelReceivedClasses.Num() - 1)],
			SelectedStartPoints[i]->GetActorLocation(),
			SelectedStartPoints[i]->GetActorRotation(),
			SpawnParams
		);
	}
}
