// FightDemo — Boss BTTask：啟用 GAS 能力並等它演完 實作
#include "AI/BTTask_ActivateBossAbility.h"

#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Abilities/GameplayAbility.h"
#include "Characters/FightCharacterBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

UBTTask_ActivateBossAbility::UBTTask_ActivateBossAbility()
{
	NodeName = TEXT("Activate Boss Ability");

	// 啟用後每 tick 輪詢能力是否結束（latent task）。
	bNotifyTick = true;

	// 用成員變數保存「冷卻時間 / 進行中 spec」跨次執行（單一 Boss 同時只有一個執行中）。
	bCreateNodeInstance = true;

	// 預設 key 名稱對齊 §8 契約（設計師在 BB_Boss 建同名 Object key 即自動對上）；過濾編輯器下拉只列 Object key。
	TargetKey.SelectedKeyName = TEXT("TargetActor");
	TargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTTask_ActivateBossAbility, TargetKey), AActor::StaticClass());
}

EBTNodeResult::Type UBTTask_ActivateBossAbility::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	UAbilitySystemComponent* ASC = GetASC(OwnerComp);
	AAIController* AICon = OwnerComp.GetAIOwner();
	APawn* Pawn = AICon ? AICon->GetPawn() : nullptr;
	if (!ASC || !Pawn)
	{
		return EBTNodeResult::Failed;
	}

	const TArray<FBossAttackOption> EffectiveAttacks = GetEffectiveAttacks();
	if (EffectiveAttacks.Num() == 0)
	{
		return EBTNodeResult::Failed; // 沒設任何招（Attacks 空 + 沒填 Legacy AbilityClass）
	}

	const UWorld* World = Pawn->GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;

	// 全域冷卻中 → 不發動（剛打完一招的反擊空檔；Selector 落空，Boss 繼續喬位）。
	if (Now < NextActivationTime)
	{
		return EBTNodeResult::Failed;
	}

	// 各招冷卻表 lazily 對齊有效清單長度。
	if (NextAttackTimes.Num() != EffectiveAttacks.Num())
	{
		NextAttackTimes.Init(0.f, EffectiveAttacks.Num());
	}

	// 算與目標距離（任何招有距離限制就需要；死亡 / 無目標 → 失敗）。
	const AActor* Target = ResolveTarget(OwnerComp);
	if (!Target)
	{
		return EBTNodeResult::Failed;
	}
	const float Distance = FVector::Dist(Pawn->GetActorLocation(), Target->GetActorLocation());

	// 篩出「距離在區間內、自己冷卻好、已授予」的招 → 加權隨機挑一招。
	float TotalWeight = 0.f;
	TArray<int32> Candidates;
	TArray<FGameplayAbilitySpecHandle> CandidateHandles;
	Candidates.Reserve(EffectiveAttacks.Num());
	CandidateHandles.Reserve(EffectiveAttacks.Num());

	for (int32 i = 0; i < EffectiveAttacks.Num(); ++i)
	{
		const FBossAttackOption& Opt = EffectiveAttacks[i];
		if (!Opt.AbilityClass || Opt.Weight <= 0.f)
		{
			continue;
		}
		if (Now < NextAttackTimes[i])
		{
			continue; // 這招冷卻中
		}
		if (Distance < Opt.MinRange || (Opt.MaxRange > 0.f && Distance > Opt.MaxRange))
		{
			continue; // 不在這招的距離區間
		}
		const FGameplayAbilitySpecHandle Handle = FindGrantedSpec(ASC, Opt.AbilityClass);
		if (!Handle.IsValid())
		{
			continue; // 這招沒授予（設計師忘了加進 DefaultAbilities）
		}
		Candidates.Add(i);
		CandidateHandles.Add(Handle);
		TotalWeight += Opt.Weight;
	}

	if (Candidates.Num() == 0 || TotalWeight <= 0.f)
	{
		return EBTNodeResult::Failed; // 此距離 / 冷卻狀態下沒招可用 → Boss 繼續喬位
	}

	// 加權隨機挑一招。
	float Roll = FMath::FRand() * TotalWeight;
	int32 PickedSlot = Candidates.Num() - 1; // 浮點誤差防呆：最後一個保底
	for (int32 c = 0; c < Candidates.Num(); ++c)
	{
		Roll -= EffectiveAttacks[Candidates[c]].Weight;
		if (Roll <= 0.f)
		{
			PickedSlot = c;
			break;
		}
	}
	const int32 PickedIndex = Candidates[PickedSlot];
	const FGameplayAbilitySpecHandle PickedHandle = CandidateHandles[PickedSlot];

	// 啟用失敗（受擊硬直 State.Staggered / 死亡 / 其他封鎖）→ 失敗，BT 下次再試（不起冷卻）。
	if (!ASC->TryActivateAbility(PickedHandle))
	{
		return EBTNodeResult::Failed;
	}

	ActiveSpecHandle = PickedHandle;
	ActiveAttackIndex = PickedIndex;
	ElapsedTime = 0.f;
	return EBTNodeResult::InProgress; // 進入 TickTask 等能力演完
}

void UBTTask_ActivateBossAbility::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	ElapsedTime += DeltaSeconds;

	UAbilitySystemComponent* ASC = GetASC(OwnerComp);
	const FGameplayAbilitySpec* Spec = ASC ? ASC->FindAbilitySpecFromHandle(ActiveSpecHandle) : nullptr;

	// 能力已自然結束（montage 演完 / 被打斷 / 死亡取消）→ spec 不在或 ActiveCount=0。
	bool bFinished = (!ASC || !Spec || !Spec->IsActive());

	// 安全上限：能力卡住沒正常結束（仍 active）→ 主動取消它。
	// ⚠️ 一定要 Cancel（不能只放掉等待）：State.Attacking 只在 EndAbility 清，不取消 → tag 殘留 → Boss TickChase 永久被 bActionBusy 擋住、凍結不追擊。
	if (!bFinished && MaxAttackDuration > 0.f && ElapsedTime >= MaxAttackDuration)
	{
		if (ASC && ActiveSpecHandle.IsValid())
		{
			ASC->CancelAbilityHandle(ActiveSpecHandle); // → UFightAttackAbility::EndAbility 清 State.Attacking
		}
		bFinished = true;
	}

	if (bFinished)
	{
		// 起冷卻：全域 PostAttackCooldown + 剛用那招自己的 Cooldown。
		if (const AAIController* AICon = OwnerComp.GetAIOwner())
		{
			if (const APawn* Pawn = AICon->GetPawn())
			{
				if (const UWorld* World = Pawn->GetWorld())
				{
					const float Now = World->GetTimeSeconds();
					NextActivationTime = Now + PostAttackCooldown;
					if (NextAttackTimes.IsValidIndex(ActiveAttackIndex))
					{
						const TArray<FBossAttackOption> Eff = GetEffectiveAttacks();
						if (Eff.IsValidIndex(ActiveAttackIndex))
						{
							NextAttackTimes[ActiveAttackIndex] = Now + Eff[ActiveAttackIndex].Cooldown;
						}
					}
				}
			}
		}
		ActiveSpecHandle = FGameplayAbilitySpecHandle();
		ActiveAttackIndex = -1;
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}

EBTNodeResult::Type UBTTask_ActivateBossAbility::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	// 中止（之後 Phase2 等高優先分支搶占此攻擊時會走到，例：血量跌破 50% 的階段切換 decorator）。
	// 取消進行中的攻擊 → EndAbility 清 State.Attacking（否則 Boss 會被 bActionBusy 擋住、凍結不追擊到 montage 自然播完）；
	// 並起冷卻，避免搶占後下一幀立刻又發動、吃掉 souls 反擊空檔。
	if (ActiveSpecHandle.IsValid())
	{
		if (UAbilitySystemComponent* ASC = GetASC(OwnerComp))
		{
			ASC->CancelAbilityHandle(ActiveSpecHandle);
		}
		if (const AAIController* AICon = OwnerComp.GetAIOwner())
		{
			if (const APawn* Pawn = AICon->GetPawn())
			{
				if (const UWorld* World = Pawn->GetWorld())
				{
					const float Now = World->GetTimeSeconds();
					NextActivationTime = Now + PostAttackCooldown;
					if (NextAttackTimes.IsValidIndex(ActiveAttackIndex))
					{
						const TArray<FBossAttackOption> Eff = GetEffectiveAttacks();
						if (Eff.IsValidIndex(ActiveAttackIndex))
						{
							NextAttackTimes[ActiveAttackIndex] = Now + Eff[ActiveAttackIndex].Cooldown;
						}
					}
				}
			}
		}
	}
	ActiveSpecHandle = FGameplayAbilitySpecHandle();
	ActiveAttackIndex = -1;
	return EBTNodeResult::Aborted;
}

UAbilitySystemComponent* UBTTask_ActivateBossAbility::GetASC(UBehaviorTreeComponent& OwnerComp) const
{
	const AAIController* AICon = OwnerComp.GetAIOwner();
	APawn* Pawn = AICon ? AICon->GetPawn() : nullptr;
	if (IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(Pawn))
	{
		return ASI->GetAbilitySystemComponent();
	}
	return nullptr;
}

AActor* UBTTask_ActivateBossAbility::ResolveTarget(UBehaviorTreeComponent& OwnerComp) const
{
	// 依名稱讀 blackboard（免 ResolveSelectedKey；與 BTService_UpdateTargetAndDistance 同模式）。
	AActor* Target = nullptr;
	if (const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent())
	{
		if (TargetKey.SelectedKeyName != NAME_None)
		{
			Target = Cast<AActor>(BB->GetValueAsObject(TargetKey.SelectedKeyName));
		}
	}
	// 沒有 blackboard 目標 → 退回 Player 0（單機單人）。
	if (!Target)
	{
		Target = UGameplayStatics::GetPlayerCharacter(OwnerComp.GetAIOwner(), 0);
	}
	// 死亡目標不打（與 GetChaseTarget / FindSnapTarget 一致；否則 Boss 會對屍體揮刀）。
	if (const AFightCharacterBase* AsFight = Cast<AFightCharacterBase>(Target))
	{
		if (AsFight->IsDead())
		{
			return nullptr;
		}
	}
	return Target;
}

TArray<FBossAttackOption> UBTTask_ActivateBossAbility::GetEffectiveAttacks() const
{
	if (Attacks.Num() > 0)
	{
		return Attacks;
	}
	// 相容舊設定：Attacks 留空 → 用 Legacy 欄位合成一招。
	TArray<FBossAttackOption> Synth;
	if (AbilityClass)
	{
		FBossAttackOption Opt;
		Opt.AbilityClass = AbilityClass;
		Opt.MinRange = 0.f;
		Opt.MaxRange = AcceptableRange; // 0 = 無上限（與舊行為一致）
		Opt.Weight = 1.f;
		Opt.Cooldown = 0.f;             // 舊行為只靠全域 PostAttackCooldown
		Synth.Add(Opt);
	}
	return Synth;
}

FGameplayAbilitySpecHandle UBTTask_ActivateBossAbility::FindGrantedSpec(UAbilitySystemComponent* ASC, TSubclassOf<UGameplayAbility> Class) const
{
	if (!ASC || !Class)
	{
		return FGameplayAbilitySpecHandle();
	}
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->IsA(Class))
		{
			return Spec.Handle;
		}
	}
	return FGameplayAbilitySpecHandle();
}

FString UBTTask_ActivateBossAbility::GetStaticDescription() const
{
	const TArray<FBossAttackOption> Eff = GetEffectiveAttacks();
	if (Eff.Num() == 0)
	{
		return TEXT("Activate Boss Attack\n(未設任何招)");
	}
	FString Desc = FString::Printf(TEXT("Boss Attack: 隨機 %d 招 (全域冷卻 %.1fs)"), Eff.Num(), PostAttackCooldown);
	for (const FBossAttackOption& Opt : Eff)
	{
		const FString Name = Opt.AbilityClass ? Opt.AbilityClass->GetName() : TEXT("None");
		Desc += FString::Printf(TEXT("\n• %s  dist[%.0f~%.0f] w%.1f cd%.1fs"), *Name, Opt.MinRange, Opt.MaxRange, Opt.Weight, Opt.Cooldown);
	}
	return Desc;
}
