// FightDemo — 八向閃避能力（GAS）實作
#include "AbilitySystem/FightDodgeAbility.h"

#include "AbilitySystem/FightGameplayTags.h"
#include "Characters/FightPlayerCharacter.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimMontage.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"

UFightDodgeAbility::UFightDodgeAbility()
{
	// 單機 Demo：本機執行（避免不必要的網路預測/複寫路徑）。InstancingPolicy 由基底設為 InstancedPerActor。
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;

	// 用 Ability.Dodge 標籤啟用（OnDodge → TryActivateAbilitiesByTag）。在 C++ 設定，避免設計師漏填 AssetTags 造成靜默失效。
	// UE5.6：AbilityTags 已 deprecated，須用 SetAssetTags（僅可在建構子呼叫）。
	FGameplayTagContainer Tags;
	Tags.AddTag(FightGameplayTags::Ability_Dodge);
	SetAssetTags(Tags);

	// 重受擊倒地序列中（State.KnockedDown）不可閃避（躺地/起身不能翻滾脫離）。死亡封鎖在基底已設。
	// ⚠️ 刻意「不」加 State.Staggered：輕受擊只上 Staggered → 過了「禁止打斷窗」後閃避仍可隨時打斷輕受擊。
	ActivationBlockedTags.AddTag(FightGameplayTags::State_KnockedDown);

	// 輕受擊起手的「短暫禁止打斷窗」(State.HitReactCommitted)：此窗內連閃避都不能取消受擊（窗過後才可閃避打斷）。
	// 窗長＝受擊方的 HitReactUninterruptibleTime；由 AFightCharacterBase 在受擊時上 tag、計時解除。
	ActivationBlockedTags.AddTag(FightGameplayTags::State_HitReactCommitted);

	// Roll-cancel：閃避進行中再次按閃避 → 引擎先 EndAbility 舊實例、再以同一實例重新 ActivateAbility（播新方向）。
	// 取消的時機由 CancelWindowStart 在 CanActivateAbility 控制。
	bRetriggerInstancedAbility = true;
}

void UFightDodgeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// 記錄本次閃避啟用時間（給 CanActivateAbility 的取消鎖窗用）。
	if (const UWorld* World = GetWorld())
	{
		ActivationTimeSeconds = World->GetTimeSeconds();
	}

	// 套用 cost / cooldown：目前 GA_Dodge 未指定 Cost/Cooldown GE → 直接成功（免費）。
	// 之後在 GA_Dodge 指定 GE_CostStamina / Cooldown.Dodge 後，本呼叫會自動扣體力 + 進冷卻，無需改 C++。
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	if (!Character)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 空中不可閃避：root motion 會在墜落時覆蓋水平速度並關掉空中操控，導致角色被甩飛 → 直接拒絕。
	if (const UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
	{
		if (MoveComp->IsFalling())
		{
			EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
			return;
		}
	}

	// 選方向 → 取對應 Montage（找不到該方向先退回後撤步 Back，再不行才結束）。
	const EFightDodgeDir Dir = ComputeDodgeDirection(Character);
	UAnimMontage* Montage = nullptr;
	if (const TObjectPtr<UAnimMontage>* Found = DirectionMontages.Find(Dir))
	{
		Montage = *Found;
	}
	if (!Montage)
	{
		if (const TObjectPtr<UAnimMontage>* Back = DirectionMontages.Find(EFightDodgeDir::Back))
		{
			Montage = *Back;
		}
	}
	if (!Montage)
	{
#if !UE_BUILD_SHIPPING
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Red,
				FString::Printf(TEXT("[Dodge] GA_Dodge 的 DirectionMontages 缺方向 %d 的 Montage（請補上）"), static_cast<int32>(Dir)));
		}
#endif
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 消耗體力（確定會閃了才扣）。即使不足也扣到 0；疲勞已在 CanActivateAbility 擋下、不會走到這。
	// roll-cancel 每次接續都會再呼叫 ActivateAbility → 各扣一次 → 扣到不夠就進疲勞、接不下去。
	if (StaminaCost > 0.f)
	{
		if (AFightPlayerCharacter* PlayerChar = Cast<AFightPlayerCharacter>(Character))
		{
			PlayerChar->SpendStamina(StaminaCost);
		}
	}

	// 鎖朝向：閃避期間關閉「面向移動方向」，避免方向性 clip 的朝向被殘留移動輸入扭歪。
	// ⚠️ 本專案建構子設了 bAllowPhysicsRotationDuringAnimRootMotion=true，root motion 期間仍會轉向，所以這步是「必須」非多餘。
	//    復原放在 EndAbility（用 bDidCacheOrient 保證被打斷時也復原）。
	if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
	{
		bCachedOrientToMovement = MoveComp->bOrientRotationToMovement;
		bDidCacheOrient = true;
		MoveComp->bOrientRotationToMovement = false;
	}

	// 無敵幀 + 完美閃避窗（在播 montage 前就上，確保起手第一幀即生效）。每次閃避（含 roll-cancel 重觸發）都重置。
	bPerfectDodgeConsumed = false;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (UWorld* World = GetWorld())
		{
			// 無敵幀：上 State.Invincible，IFrameDuration 秒後解除（ANS_MeleeHitTrace 命中時檢查此 tag → 略過傷害）。
			if (IFrameDuration > 0.f)
			{
				ASC->SetLooseGameplayTagCount(FightGameplayTags::State_Invincible, 1);
				World->GetTimerManager().SetTimer(IFrameTimerHandle, this, &UFightDodgeAbility::ClearInvincibleTag, IFrameDuration, false);
			}
			// 完美閃避窗：上 State.PerfectDodge，min(PerfectDodgeWindow, IFrameDuration) 秒後解除（窗須是無敵幀的子集）。
			if (PerfectDodgeWindow > 0.f)
			{
				const float WindowLen = (IFrameDuration > 0.f) ? FMath::Min(PerfectDodgeWindow, IFrameDuration) : PerfectDodgeWindow;
				ASC->SetLooseGameplayTagCount(FightGameplayTags::State_PerfectDodge, 1);
				World->GetTimerManager().SetTimer(PerfectWindowTimerHandle, this, &UFightDodgeAbility::ClearPerfectDodgeTag, WindowLen, false);
			}
		}
	}

	// 起步committed窗：CancelWindowStart 秒內上 State.Dodging → 攻擊能力被擋（ActivationBlockedTags 有 State.Dodging），
	// 此窗內不能用攻擊取消閃避（否則閃避 montage 剛起步就被打斷、幾乎沒位移）。窗過 / 閃避結束就解除。
	// CancelWindowStart = 0 時不上 tag（攻擊可隨時取消閃避，維持原行為）。
	if (CancelWindowStart > 0.f)
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->SetLooseGameplayTagCount(FightGameplayTags::State_Dodging, 1);
		}
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(DodgeCommitTimerHandle, this,
				&UFightDodgeAbility::ClearDodgingTag, CancelWindowStart, false);
		}
	}

	// 播放閃避 Montage（疊在 DefaultSlot 蓋過 locomotion；root motion 帶位移）。四個結束事件都導向結束能力。
	// 第 7 參數 AnimRootMotionTranslationScale = DodgeDistanceScale → 放大/縮小位移（純 root motion、可調數值）。
	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, PlayRate, NAME_None, /*bStopWhenAbilityEnds=*/true, DodgeDistanceScale);
	if (!Task)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	Task->OnCompleted.AddDynamic(this, &UFightDodgeAbility::OnDodgeMontageFinished);
	Task->OnBlendOut.AddDynamic(this, &UFightDodgeAbility::OnDodgeMontageFinished);
	Task->OnInterrupted.AddDynamic(this, &UFightDodgeAbility::OnDodgeMontageFinished);
	Task->OnCancelled.AddDynamic(this, &UFightDodgeAbility::OnDodgeMontageFinished);
	Task->ReadyForActivation();
}

void UFightDodgeAbility::OnDodgeMontageFinished()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UFightDodgeAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 起步committed窗總是收掉（它只擋「攻擊取消閃避」，閃避一結束就該放開）。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DodgeCommitTimerHandle);
	}
	ClearDodgingTag();

	// 無敵幀 / 完美窗：**只在被中斷 / 取消 / 死亡（bWasCancelled）時**才強制清，避免被打斷後無敵殘留＝永久無敵。
	// ⚠️ 正常結束（含 montage「開始混出」OnBlendOut，會早於 montage 真正播完、也可能早於 IFrameDuration）**不清**，
	//    讓計時器自走完 → 無敵幀/完美窗持續到設計師設定的時長，不被 montage 長度 / PlayRate 砍短（審查抓到的耦合 bug）。
	//    計時器是世界計時、綁在本能力(InstancedPerActor 持久)，即使能力已 End 仍會在時間到時自行清掉 tag，不會殘留。
	if (bWasCancelled)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(IFrameTimerHandle);
			World->GetTimerManager().ClearTimer(PerfectWindowTimerHandle);
		}
		ClearInvincibleTag();
		ClearPerfectDodgeTag();
	}

	// 無論正常結束、被打斷、外部 CancelAbility（硬直/死亡）都會經過這裡，防止殘留狀態卡住角色。
	if (ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		// 復原朝向設定（避免永久卡住不能轉向）。
		if (bDidCacheOrient)
		{
			if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
			{
				MoveComp->bOrientRotationToMovement = bCachedOrientToMovement;
			}
		}
		// 復原 root motion 位移倍率（PlayMontageAndWait 正常會自動重設為 1，這裡再保險一次：
		// 若殘留會放大之後 locomotion 的 root motion 位移＝整個移動變快，無聲難查）。
		Character->SetAnimRootMotionTranslationScale(1.f);
	}
	bDidCacheOrient = false;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UFightDodgeAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// 疲勞（無法衝刺）時不可閃避。即使體力不足但「未疲勞」仍可閃（扣到 0、之後才進疲勞）= 需求 1+2。
	if (StaminaCost > 0.f && ActorInfo)
	{
		if (const AFightPlayerCharacter* PlayerChar = Cast<AFightPlayerCharacter>(ActorInfo->AvatarActor.Get()))
		{
			if (!PlayerChar->CanSpendStamina())
			{
				return false;
			}
		}
	}

	// Roll-cancel 鎖窗：閃避進行中（IsActive）且還沒過 CancelWindowStart → 拒絕重觸發（讓目前這次閃避繼續）。
	// 全新閃避（未在進行中）不受影響；CancelWindowStart=0 則隨時可取消接續。
	if (IsActive() && CancelWindowStart > 0.f)
	{
		if (const UWorld* World = GetWorld())
		{
			if ((World->GetTimeSeconds() - ActivationTimeSeconds) < CancelWindowStart)
			{
				return false;
			}
		}
	}

	return true;
}

bool UFightDodgeAbility::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	// 體力由 C++（CanActivateAbility 的疲勞擋 + SpendStamina）管 → 不讓 GAS Cost GE 介入擋啟用。
	return true;
}

void UFightDodgeAbility::ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo) const
{
	// 體力由 C++ SpendStamina 扣 → 不套用任何 GAS Cost GE（避免雙重扣）。
}

EFightDodgeDir UFightDodgeAbility::ComputeDodgeDirection(const ACharacter* Character) const
{
	// 取「當下按住」的移動輸入（相機相對的世界向量）。
	// ⚠️ 攻擊揮擊段會鎖移動 → 此時 GetPending/LastMovementInputVector 會是 0（Move 沒呼叫 AddMovementInput），
	//    會害「攻擊中閃避」永遠判成後撤。改優先讀玩家「即使鎖移動仍記錄」的 MoveInputWorldDir。
	FVector Desired = FVector::ZeroVector;
	if (const AFightPlayerCharacter* PlayerChar = Cast<AFightPlayerCharacter>(Character))
	{
		Desired = PlayerChar->GetMoveInputWorldDir();
	}
	if (Desired.SizeSquared2D() < InputDeadzone * InputDeadzone)
	{
		Desired = Character->GetPendingMovementInputVector(); // 後援（非玩家 / 未鎖時）
	}
	if (Desired.SizeSquared2D() < InputDeadzone * InputDeadzone)
	{
		Desired = Character->GetLastMovementInputVector();
	}
	if (Desired.SizeSquared2D() < InputDeadzone * InputDeadzone)
	{
		return EFightDodgeDir::Back; // 無方向輸入 → 後撤步
	}

	const FVector DesiredDir = Desired.GetSafeNormal2D();
	const FVector Forward = Character->GetActorForwardVector();
	const FVector Right = Character->GetActorRightVector();
	const float FwdDot = FVector::DotProduct(Forward, DesiredDir);
	const float RightDot = FVector::DotProduct(Right, DesiredDir);

	// 0=前、+90=右、±180=後、-90=左。每 45° 一格，四捨五入吸附到 8 向。
	const float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(RightDot, FwdDot));
	int32 Index = FMath::RoundToInt(AngleDeg / 45.f); // -4..4
	Index = ((Index % 8) + 8) % 8;                    // 正規化到 0..7

	switch (Index)
	{
	case 0: return EFightDodgeDir::Forward;
	case 1: return EFightDodgeDir::ForwardRight;
	case 2: return EFightDodgeDir::Right;
	case 3: return EFightDodgeDir::BackRight;
	case 4: return EFightDodgeDir::Back;
	case 5: return EFightDodgeDir::BackLeft;
	case 6: return EFightDodgeDir::Left;
	case 7: return EFightDodgeDir::ForwardLeft;
	default: return EFightDodgeDir::Back;
	}
}

void UFightDodgeAbility::ClearDodgingTag()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->SetLooseGameplayTagCount(FightGameplayTags::State_Dodging, 0);
	}
}

void UFightDodgeAbility::ClearInvincibleTag()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->SetLooseGameplayTagCount(FightGameplayTags::State_Invincible, 0);
	}
}

void UFightDodgeAbility::ClearPerfectDodgeTag()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->SetLooseGameplayTagCount(FightGameplayTags::State_PerfectDodge, 0);
	}
}

bool UFightDodgeAbility::TryConsumePerfectDodge()
{
	if (bPerfectDodgeConsumed)
	{
		return false; // 本次閃避已觸發過完美閃避獎勵
	}
	// 防禦性再確認仍在完美窗內（trace 端已查過 tag，這裡雙保險）。
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC || !ASC->HasMatchingGameplayTag(FightGameplayTags::State_PerfectDodge))
	{
		return false;
	}
	bPerfectDodgeConsumed = true;
	return true;
}
