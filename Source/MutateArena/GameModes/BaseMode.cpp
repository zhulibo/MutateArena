#include "BaseMode.h"

#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/Equipments/Equipment.h"
#include "MutateArena/Equipments/Projectiles/Projectile.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/System/EOSSubsystem.h"
#include "MutateArena/Utils/LibraryCommon.h"
#include "GameFramework/PlayerStart.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/Equipments/Data/EquipmentAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/DataAssetManager.h"
#include "MutateArena/System/DevSetting.h"
#include "Online/SchemaTypes.h"

#define LOCTEXT_NAMESPACE "ABaseMode"

ABaseMode::ABaseMode()
{
	bDelayedStart = true;
}

void ABaseMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// 强制覆盖当前加载地图的 KillZ
	if (UWorld* World = GetWorld())
	{
		if (AWorldSettings* WorldSettings = World->GetWorldSettings())
		{
			WorldSettings->KillZ = -10000.0f;
		}
	}
}

void ABaseMode::BeginPlay()
{
	Super::BeginPlay();

	LevelStartTime = GetWorld()->GetTimeSeconds();
}

void ABaseMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
}

void ABaseMode::OnPostLogin(AController* NewPlayer)
{
	Super::OnPostLogin(NewPlayer);

	UE_LOG(LogTemp, Warning, TEXT("OnPostLogin ------------------------------------------"));
}

void ABaseMode::BroadcastChatMessage(EMsgType MsgType, const ABasePlayerState* SubjectPlayerState, EChatChannel Channel, const FString& Msg)
{
	if (!SubjectPlayerState || !GetWorld()) return;

	FChatMessage OutMessage;
	OutMessage.MsgType = MsgType;
	OutMessage.SenderTeam = SubjectPlayerState->Team;
	OutMessage.Channel = Channel;
	OutMessage.SenderName = SubjectPlayerState->GetPlayerName();
	OutMessage.RawMsg = Msg;

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ABaseController* TargetPC = Cast<ABaseController>(It->Get());
		if (!TargetPC) continue;

		if (Channel == EChatChannel::Team)
		{
			const ABasePlayerState* TargetPS = TargetPC->GetPlayerState<ABasePlayerState>();
			if (!TargetPS || TargetPS->Team != SubjectPlayerState->Team) continue;
		}

		TargetPC->ClientReceiveMsg(OutMessage);
	}
}

void ABaseMode::BroadcastPlayerJoinMsg(AController* NewPlayer)
{
	if (NewPlayer == nullptr) return;

	if (ABasePlayerState* BasePlayerState = Cast<ABasePlayerState>(NewPlayer->PlayerState))
	{
		BroadcastChatMessage(EMsgType::Join, BasePlayerState);
	}
}

void ABaseMode::HandleMatchHasEnded()
{
	Super::HandleMatchHasEnded();

	// 游戏结束修改大厅状态
	ChangeLobbyStatus(0);
}

void ABaseMode::Logout(AController* Exiting)
{
	UE_LOG(LogTemp, Warning, TEXT("Logout ------------------------------------------"));

	if (Exiting && MatchState != MatchState::LeavingMap)
	{
		if (ABasePlayerState* BasePlayerState = Cast<ABasePlayerState>(Exiting->PlayerState))
		{
			BroadcastChatMessage(EMsgType::Left, BasePlayerState);
		}
	}

#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::PIE)
	{
		if (GetDefault<UDevSetting>()->bUseMutationSettings)
		{
			if (GetDefault<UDevSetting>()->bKeepInMap) return;
		}
	}
#endif

	// 所有客户端退出后，再让服务端退出。
	if (MatchState == MatchState::LeavingMap && GetWorld()->GetNumPlayerControllers() == 2)
	{
		if (APlayerController* PlayerController = GetWorld()->GetFirstPlayerController())
		{
			UE_LOG(LogTemp, Warning, TEXT("HandleLeavingMap ------------------------------------------"));
			PlayerController->ClientTravel(MapPaths::Menu, ETravelType::TRAVEL_Absolute);
		}
	}

	Super::Logout(Exiting);
}

void ABaseMode::EndMatch()
{
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::PIE)
	{
		if (GetDefault<UDevSetting>()->bUseMutationSettings)
		{
			if (GetDefault<UDevSetting>()->bKeepInMap) return;
		}
	}
#endif

	Super::EndMatch();
}

// 离开地图
void ABaseMode::HandleLeavingMap()
{
	Super::HandleLeavingMap();

	// 游戏结束服务端退出，或ABaseMode::Logout 中服务端退出失败，强制服务端退出。
	FTimerHandle TimerHandle;
	FTimerDelegate TimerDelegate;
	TimerDelegate.BindWeakLambda(this, [this]()
	{
		if (APlayerController* PlayerController = GetWorld()->GetFirstPlayerController())
		{
			UE_LOG(LogTemp, Warning, TEXT("HandleLeavingMap ------------------------------------------"));
			PlayerController->ClientTravel(MapPaths::Menu, ETravelType::TRAVEL_Absolute);
		}
	});
	GetWorldTimerManager().SetTimer(TimerHandle, TimerDelegate, 1.f, false);
}

// 生成人类角色
void ABaseMode::SpawnHumanCharacter(AController* Controller)
{
	if (Controller == nullptr) return;

	UWorld* World = GetWorld();
	if (!World) return;

	ABasePlayerState* BasePlayerState = Cast<ABasePlayerState>(Controller->PlayerState);
	if (!BasePlayerState) return;
	
	// 获取角色类
	TSubclassOf<AHumanCharacter> CharacterClass;
	if (UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>())
	{
		if (UHumanAsset* HumanAsset = AssetSubsystem->GetHumanAssetByName(BasePlayerState->HumanName))
		{
			CharacterClass = UDataAssetManager::Get().GetSubclass(HumanAsset->CharacterClass);
		}
	}
	if (CharacterClass == nullptr) return;
	
	// 获取出生点
	AActor* StartSpot = FindCharacterPlayerStart(BasePlayerState->Team);
	if (StartSpot == nullptr) return;
	
	FTransform SpawnTransform(StartSpot->GetActorRotation(), StartSpot->GetActorLocation());

	// 延迟生成角色
	AHumanCharacter* HumanCharacter = World->SpawnActorDeferred<AHumanCharacter>(
		CharacterClass,
		SpawnTransform,
		Controller,
		 nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn
	);

	if (HumanCharacter)
	{
		HumanCharacter->HumanName = BasePlayerState->HumanName;

		HumanCharacter->FinishSpawning(SpawnTransform);

		Controller->Possess(HumanCharacter);
		
		// 重置俯仰
		Controller->SetControlRotation(HumanCharacter->GetActorRotation());
		Controller->ClientSetRotation(HumanCharacter->GetActorRotation());
	}
}

// 寻找角色出生点
AActor* ABaseMode::FindCharacterPlayerStart(ETeam Team)
{
	APlayerStart* PlayerStart = nullptr;

	if (Team == ETeam::Team1)
	{
		if (Team1PlayerStarts.IsEmpty())
		{
			for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
			{
				if (It->PlayerStartTag == TEXT("Team1"))
				{
					Team1PlayerStarts.Add(*It);
				}
			}
		}

		PlayerStart = Team1PlayerStarts[FMath::RandRange(0, Team1PlayerStarts.Num() - 1)];
	}
	else if (Team == ETeam::Team2)
	{
		if (Team2PlayerStarts.IsEmpty())
		{
			for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
			{
				if (It->PlayerStartTag == TEXT("Team2"))
				{
					Team2PlayerStarts.Add(*It);
				}
			}
		}

		PlayerStart = Team2PlayerStarts[FMath::RandRange(0, Team2PlayerStarts.Num() - 1)];
	}

	return PlayerStart;
}

// 分配队伍
void ABaseMode::AssignTeam(AController* Controller, ETeam Team)
{
	if (Controller == nullptr) return;

	if (BaseGameState == nullptr) BaseGameState = GetGameState<ABaseGameState>();
	if (BaseGameState == nullptr) return;

	if (ABasePlayerState* BasePlayerState = Controller->GetPlayerState<ABasePlayerState>())
	{
		BaseGameState->AddToPlayerStates(BasePlayerState, Team);
		BasePlayerState->SetTeam(Team);

		BaseGameState->RemoveFromPlayerStates(BasePlayerState, Team == ETeam::Team1 ? ETeam::Team2 : ETeam::Team1);
	}
}

void ABaseMode::OnCharacterDamaged(AActor* DamagedActor, ABasePlayerState* DamagedState, ABasePlayerState* AttackerState,
	float RawDamage, float TakenDamage, const FGameplayTagContainer& DamageTags, AActor* DamageCauser)
{
	if (AttackerState && AttackerState != DamagedState)
	{
		AttackerState->AddDamage(TakenDamage);
	}
}

// 击杀日志
void ABaseMode::AddKillLog(ABasePlayerState* AttackerState, UObject* SourceObject, AActor* DamageCauser, const FGameplayTagContainer& DamageTags, ABasePlayerState* DamagedState)
{
	FText CauserName = FText::FromString(TEXT("-1"));
	bool bIsMelee = false;

	UAssetSubsystem* AssetSubsystem = nullptr;
	if (UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		AssetSubsystem = GameInstance->GetSubsystem<UAssetSubsystem>();
	}

	auto ResolveEquipmentName = [SourceObject, DamageCauser]() -> EEquipmentName
	{
		if (const AEquipment* Equip = Cast<AEquipment>(SourceObject))
		{
			return Equip->EquipmentName;
		}
		if (const AEquipment* Equip = Cast<AEquipment>(DamageCauser))
		{
			return Equip->EquipmentName;
		}
		if (DamageCauser)
		{
			if (const AEquipment* OwnerEquip = Cast<AEquipment>(DamageCauser->GetOwner()))
			{
				return OwnerEquip->EquipmentName;
			}
			if (const AProjectile* Projectile = Cast<AProjectile>(DamageCauser))
			{
				return Projectile->ParentEquipmentName;
			}
		}
		return EEquipmentName::None;
	};

	if (DamageTags.HasTag(TAG_DAMAGE_MELEE))
	{
		const EEquipmentName EquipName = ResolveEquipmentName();
		if (AssetSubsystem && EquipName != EEquipmentName::None)
		{
			if (UEquipmentAsset* Asset = AssetSubsystem->GetEquipmentAssetByName(EquipName))
			{
				CauserName = Asset->ShowName;
				bIsMelee = true;
			}
		}
	}
	else if (DamageTags.HasTag(TAG_DAMAGE_EQUIPMENT))
	{
		const EEquipmentName EquipName = ResolveEquipmentName();
		if (AssetSubsystem && EquipName != EEquipmentName::None)
		{
			if (UEquipmentAsset* Asset = AssetSubsystem->GetEquipmentAssetByName(EquipName))
			{
				CauserName = Asset->ShowName;
			}
		}
	}
	else if (DamageTags.HasTag(TAG_DAMAGE_MUTANT_INFECT))
	{
		CauserName = LOCTEXT("Infect", "Infect");
	}
	else if (DamageTags.HasTag(TAG_DAMAGE_MUTANT_ATTACK))
	{
		CauserName = LOCTEXT("Damage", "Damage");
	}
	else if (DamageTags.HasTag(TAG_DAMAGE_BLEED))
	{
		CauserName = LOCTEXT("Bleed", "Bleed");
	}
	else if (DamageTags.HasTag(TAG_DAMAGE_ACIDRAIN))
	{
		CauserName = LOCTEXT("AcidRain", "Acid Rain");
	}
	else if (DamageTags.HasTag(TAG_DAMAGE_ACIDPOOL))
	{
		CauserName = LOCTEXT("AcidPool", "Acid Pool");
	}
	else if (DamageTags.HasTag(TAG_DAMAGE_FALL))
	{
		CauserName = LOCTEXT("Fall", "Fall");
	}

	if (BaseGameState == nullptr) BaseGameState = GetGameState<ABaseGameState>();
	if (BaseGameState)
	{
		BaseGameState->MulticastAddKillLog(AttackerState, CauserName, DamagedState);

		if (bIsMelee && BaseGameState->ActorHasTag(ActorTags::GameStateMutation))
		{
			FText AttackerName = AttackerState ? FText::FromString(AttackerState->GetPlayerName()) : FText::GetEmpty();
			FText DamagedName = DamagedState ? FText::FromString(DamagedState->GetPlayerName()) : FText::GetEmpty();

			BaseGameState->MulticastMeleeLog(AttackerName, CauserName, DamagedName);
		}
	}
}

// 修改大厅状态
void ABaseMode::ChangeLobbyStatus(int64 Status)
{
	if (UEOSSubsystem* EOSSubsystem = GetGameInstance()->GetSubsystem<UEOSSubsystem>())
	{
		EOSSubsystem->ModifyLobbyAttr(TMap<UE::Online::FSchemaAttributeId, UE::Online::FSchemaVariant>{
			{LobbyAttrs::Status, Status},
		});
	}
}

#undef LOCTEXT_NAMESPACE
