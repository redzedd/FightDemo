// FightDemo — 近戰攻擊能力（GAS）實作（多支獨立 Montage 串連段）
#include "AbilitySystem/FightAttackAbility.h"

#include "AbilitySystem/FightGameplayTags.h"
#include "Characters/FightCharacterBase.h"
#include "Characters/FightPlayerCharacter.h"
#include "Animation/AnimNotifyState_MeleeHitTrace.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "TimerManager.h"
#include "CollisionShape.h"
#include "CollisionQueryParams.h"

UFightAttackAbility::UFightAttackAbility()
{
	// 單機 Demo：本機執行。InstancingPolicy 由基底設為 InstancedPerActor（連段計數等狀態需保存）。
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;

	// 受擊硬直（State.Staggered）期間是否能發動攻擊，改由 bCanActivateWhileStaggered 在 CanActivateAbility 條件判斷
	//（不放進 ActivationBlockedTags，否則無法逐 GA 切換）：玩家預設擋住、Boss 設 true 可硬直中強行攻擊打斷受擊。
	// 死亡（State.Dead）的封鎖在基底已設。

	// 閃避「起步committed窗」(State.Dodging) 內不可用攻擊取消閃避 → 保住閃避位移。
	ActivationBlockedTags.AddTag(FightGameplayTags::State_Dodging);

	// 重受擊倒地序列中（State.KnockedDown）不可攻擊（飛出/躺地/起身都不能出招）。
	ActivationBlockedTags.AddTag(FightGameplayTags::State_KnockedDown);

	// 連段以「輸入路由 + 換播下一支 montage」處理，不用 GAS 的重觸發。
	bRetriggerInstancedAbility = false;
}

bool UFightAttackAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// 受擊硬直（State.Staggered）中是否可攻擊：預設不可（玩家照舊）；bCanActivateWhileStaggered=true（Boss）則可硬直中強行攻擊打斷受擊。
	if (!bCanActivateWhileStaggered && ActorInfo && ActorInfo->AbilitySystemComponent.IsValid()
		&& ActorInfo->AbilitySystemComponent->HasMatchingGameplayTag(FightGameplayTags::State_Staggered))
	{
		return false;
	}

	// 空中不可發動攻擊（之後做空中攻擊再放開）。
	if (ActorInfo)
	{
		if (const ACharacter* Character = Cast<ACharacter>(ActorInfo->AvatarActor.Get()))
		{
			if (const UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
			{
				if (MoveComp->IsFalling())
				{
					return false;
				}
			}
		}
	}

	return true;
}

void UFightAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	if (!Character || !ComboMontages.IsValidIndex(0) || !ComboMontages[0])
	{
		// 設計師若 reparent 了能力卻忘了填 ComboMontages（或第 0 段為 null）→ 攻擊無畫面、無傷害，但仍會「結束」讓 BT 起冷卻＝看起來像 BT 沒跑。
		// 出個明確警告（比照 IntroMontage 慣例），免得非程式的設計師對著靜默無作為瞎找。
		UE_LOG(LogTemp, Warning, TEXT("[FightAttack] %s 的 ComboMontages 為空或第 0 段是 null → 攻擊無畫面/無傷害。請在 GA_*（如 GA_Boss_LightCombo）的 ComboMontages 填入 Montage（Slot=DefaultSlot）。"),
			*GetNameSafe(GetAvatarActorFromActorInfo()));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ComboIndex = 0;
	bComboInputBuffered = false;
	bAdvancing = false;
	bTelegraphFiredThisActivation = false; // 新一次發動：允許再次預告（一次發動只預告一次，連段繞回不重複）。

	// 攻擊接管 → 清掉殘留的輕受擊硬直（Staggered/禁止窗/計時），避免攻擊結束後殘留 tag 讓 Boss TickChase 多停一下。
	// 玩家因 CanActivateAbility 擋住硬直中攻擊、不會走到這裡有殘留＝no-op；Boss(bCanActivateWhileStaggered) 才實際清掉。
	if (AFightCharacterBase* FightChar = Cast<AFightCharacterBase>(Character))
	{
		FightChar->CancelLightHitReactForAction();
	}

	// 標記「攻擊中」狀態（供之後暫停體力回復 / Boss 反應判斷使用）。Set 而非 Add：避免計數失衡殘留。
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->SetLooseGameplayTagCount(FightGameplayTags::State_Attacking, 1);
	}

	// 消耗體力（本里程碑預設 0 = 不耗）。
	if (StaminaCost > 0.f)
	{
		if (AFightPlayerCharacter* PlayerChar = Cast<AFightPlayerCharacter>(Character))
		{
			PlayerChar->SpendStamina(StaminaCost);
		}
	}

	PlayComboMontage();
}

void UFightAttackAbility::PlayComboMontage()
{
	if (!ComboMontages.IsValidIndex(ComboIndex) || !ComboMontages[ComboIndex])
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		return;
	}

	// 換新一段：清掉上一段可能殘留的預告計時 / 慢速旗標（預告只屬第一段；之後段不該再被前一段的計時/旗標影響）。
	ClearTelegraphState();

	// 新一段＝揮擊committed段：鎖移動、不可取消、窗未開、尚未命中（先以揮空倍速播，命中再降回原速）。
	bComboWindowOpen = false;
	bWindowClosed = false;
	bCancelable = false;
	bSegmentHitLanded = false;
	SetMovementLocked(true);

	UAnimMontage* Montage = ComboMontages[ComboIndex];
	CurrentMontage = Montage; // 記住「最新請求的那支」，給 finish 回呼判斷舊段被取代

	// 攻擊吸附：找目標 → 面對它 → 算出要放大多少前衝衝過去（無目標回 1）。
	float RootMotionScale = 1.f;
	if (ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		RootMotionScale = ApplyAttackSnap(Character);
	}

	// 揮空時以「PlayRate × MissPlayRateMultiplier」倍速播；NotifyHitLanded 命中後會把速率降回 PlayRate（原速）。
	const float SegmentRate = PlayRate * FMath::Max(0.1f, MissPlayRateMultiplier);

	// 第 7 參數 AnimRootMotionTranslationScale = RootMotionScale → 依與敵距離放大前衝（衝向敵人）。EndAbility 會重設回 1。
	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, SegmentRate, NAME_None, /*bStopWhenAbilityEnds=*/true, RootMotionScale);
	if (!Task)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	Task->OnCompleted.AddDynamic(this, &UFightAttackAbility::OnAttackMontageFinished);
	Task->OnBlendOut.AddDynamic(this, &UFightAttackAbility::OnAttackMontageFinished);
	Task->OnInterrupted.AddDynamic(this, &UFightAttackAbility::OnAttackMontageFinished);
	Task->OnCancelled.AddDynamic(this, &UFightAttackAbility::OnAttackMontageFinished);
	Task->ReadyForActivation();

	// 第一段：設定攻擊預告（命中前 LeadTime 觸發）＋ 前搖最短時間保證（不足就放慢）。內部只在第一段 / 開啟 / 有命中幀時動作。
	SetupTelegraphAndWindup();
}

float UFightAttackAbility::FindFirstMeleeHitTraceTime(const UAnimMontage* Montage) const
{
	if (!Montage)
	{
		return -1.f;
	}
	// Notifies 依時間排序（引擎保證），取第一個 ANS_MeleeHitTrace 的開始時間；用 Min 不依賴排序，最穩。
	float Earliest = -1.f;
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		if (Event.NotifyStateClass && Event.NotifyStateClass->IsA<UAnimNotifyState_MeleeHitTrace>())
		{
			const float T = Event.GetTriggerTime();
			if (Earliest < 0.f || T < Earliest)
			{
				Earliest = T;
			}
		}
	}
	return Earliest;
}

void UFightAttackAbility::SetupTelegraphAndWindup()
{
	// 只第一段、開啟功能、且本次發動尚未預告過才做（預告＝開場提示；連段繞回第一段不重複閃、也不重複放慢前搖）。
	if (!bAttackTelegraph || ComboIndex != 0 || bTelegraphFiredThisActivation)
	{
		return;
	}

	UAnimMontage* Montage = CurrentMontage.Get();
	if (!Montage)
	{
		return;
	}

	// 第一個命中幀的動畫時間（秒）。沒有命中幀 → 無法定位預告時機，略過並提示設計師。
	const float HitTimeAnim = FindFirstMeleeHitTraceTime(Montage);
	if (HitTimeAnim <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("[FightAttack] %s 第一段 montage（%s）找不到 ANS_MeleeHitTrace → 攻擊預告 / 前搖慢速略過。請在第一段揮擊的命中幀放上 Melee Hit Trace。"),
			*GetNameSafe(GetAvatarActorFromActorInfo()), *GetNameSafe(Montage));
		return;
	}

	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	UWorld* World = Character ? Character->GetWorld() : nullptr;
	if (!Character || !World)
	{
		return;
	}

	// 本段基礎播放速率（含揮空倍速）：到命中幀後會還原成此值。
	const float SegmentRate = PlayRate * FMath::Max(0.1f, MissPlayRateMultiplier);

	// 前搖（起手→命中）的「真實秒數」＝動畫時間 / 速率。
	const float NaturalWindupReal = HitTimeAnim / FMath::Max(0.1f, SegmentRate);

	// 預設：照天生時間到命中。需放慢時改成 TelegraphLeadTime。
	float TimeToHitReal = NaturalWindupReal;

	// 前搖不足 → 放慢前搖到剛好 TelegraphLeadTime（讓預告有足夠時間播）。
	if (bStretchWindupToLead && TelegraphLeadTime > KINDA_SMALL_NUMBER && NaturalWindupReal < TelegraphLeadTime)
	{
		// 要讓「到 HitTimeAnim」恰好花 TelegraphLeadTime 真實秒 → 速率 = 動畫時間 / 目標真實時間（< SegmentRate＝放慢）。
		const float SlowRate = HitTimeAnim / TelegraphLeadTime;
		if (USkeletalMeshComponent* MeshComp = Character->GetMesh())
		{
			if (UAnimInstance* Anim = MeshComp->GetAnimInstance())
			{
				if (Anim->Montage_IsPlaying(Montage))
				{
					Anim->Montage_SetPlayRate(Montage, SlowRate);
					bWindupSlowActive = true; // 由第一個命中幀的 NotifyBegin → OnWindupHitWindowReached 還原成 SegmentRate
				}
			}
		}
		TimeToHitReal = TelegraphLeadTime;
	}

	// 本次發動已決定要預告 → 上鎖（連段繞回第一段就不再重觸發；只有下一次全新發動 ActivateAbility 才解鎖）。
	bTelegraphFiredThisActivation = true;

	// 預告在「命中前 TelegraphLeadTime」觸發。放慢情形 TimeToHitReal == TelegraphLeadTime → 延遲 0（起手即預告，已對齊命中、無漂移）。
	const float TelegraphDelay = FMath::Max(0.f, TimeToHitReal - TelegraphLeadTime);
	if (TelegraphDelay <= KINDA_SMALL_NUMBER)
	{
		FireTelegraph();
	}
	else
	{
		// 天生夠長（未放慢）：不用世界計時器估算（會被 hitstop/CustomTimeDilation 拉偏，與命中幀脫鉤），
		// 改逐幀檢查「動畫實際位置」是否到預告點 → 與命中幀同一個動畫時鐘，永遠對齊（同 OnWindupHitWindowReached 的哲學）。
		// 預告點動畫位置 = 命中幀動畫時間 - LeadTime 折算成的動畫秒數（未放慢故用 SegmentRate 折算）。
		TelegraphFireAnimTime = HitTimeAnim - TelegraphLeadTime * SegmentRate;
		World->GetTimerManager().SetTimer(TelegraphTimerHandle, this, &UFightAttackAbility::PollTelegraph, 0.008f, /*bLoop=*/true);
	}
}

void UFightAttackAbility::PollTelegraph()
{
	// 動畫位置到達預告點 → 觸發一次並停止輪詢。位置走動畫時鐘（受 hitstop/慢動作影響與命中幀一致）→ 提前量精準。
	const ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	USkeletalMeshComponent* MeshComp = Character ? Character->GetMesh() : nullptr;
	UAnimInstance* Anim = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = CurrentMontage.Get();
	if (!Anim || !Montage || !Anim->Montage_IsPlaying(Montage))
	{
		ClearTelegraphState(); // montage 沒了（被打斷/換段）→ 收掉輪詢
		return;
	}
	if (Anim->Montage_GetPosition(Montage) >= TelegraphFireAnimTime)
	{
		FireTelegraph();
		if (UWorld* World = Character->GetWorld())
		{
			World->GetTimerManager().ClearTimer(TelegraphTimerHandle); // 觸發後停止輪詢（保留慢速旗標等狀態交給後續流程）
		}
		TelegraphFireAnimTime = -1.f;
	}
}

void UFightAttackAbility::FireTelegraph()
{
	if (AFightCharacterBase* FightChar = Cast<AFightCharacterBase>(GetAvatarActorFromActorInfo()))
	{
		FightChar->NotifyAttackTelegraph(TelegraphLeadTime);
	}
}

void UFightAttackAbility::OnWindupHitWindowReached()
{
	// 不在「預告慢速」中＝no-op（任何段的命中窗都會呼叫，靠此旗標確保只有第一段被放慢時才還原）。
	if (!bWindupSlowActive)
	{
		return;
	}
	bWindupSlowActive = false;

	// 命中窗一開（動畫剛好到命中幀）→ 前搖慢速結束，回到本段基礎速率（命中後 NotifyHitLanded 會再降回 PlayRate）。
	const float SegmentRate = PlayRate * FMath::Max(0.1f, MissPlayRateMultiplier);
	if (const ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		if (USkeletalMeshComponent* MeshComp = Character->GetMesh())
		{
			if (UAnimInstance* Anim = MeshComp->GetAnimInstance())
			{
				if (CurrentMontage.IsValid() && Anim->Montage_IsPlaying(CurrentMontage.Get()))
				{
					Anim->Montage_SetPlayRate(CurrentMontage.Get(), SegmentRate);
				}
			}
		}
	}
}

void UFightAttackAbility::ClearTelegraphState()
{
	if (const ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		if (UWorld* World = Character->GetWorld())
		{
			World->GetTimerManager().ClearTimer(TelegraphTimerHandle);
		}

		// 若在「前搖放慢中」被打斷（dodge / 受擊 / 死亡 / 換段，命中幀 NotifyBegin 還沒還原速率就結束）→ 主動還原速率，
		// 避免那支 montage 在 blend-out 期間仍以慢速播（會看到慢動作收尾）。換段硬切的常見情形這是無害的 no-op。
		if (bWindupSlowActive && CurrentMontage.IsValid())
		{
			if (USkeletalMeshComponent* MeshComp = Character->GetMesh())
			{
				if (UAnimInstance* Anim = MeshComp->GetAnimInstance())
				{
					if (Anim->Montage_IsPlaying(CurrentMontage.Get()))
					{
						const float SegmentRate = PlayRate * FMath::Max(0.1f, MissPlayRateMultiplier);
						Anim->Montage_SetPlayRate(CurrentMontage.Get(), SegmentRate);
					}
				}
			}
		}
	}
	bWindupSlowActive = false;
	TelegraphFireAnimTime = -1.f;
}

AActor* UFightAttackAbility::FindSnapTarget(const ACharacter* Character) const
{
	if (!bAttackSnap || !Character)
	{
		return nullptr;
	}
	const UWorld* World = Character->GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const FVector Origin = Character->GetActorLocation();
	const FVector Forward = Character->GetActorForwardVector().GetSafeNormal2D();
	const float FrontCos = FMath::Cos(FMath::DegreesToRadians(SnapFrontAngleDeg)); // 正面 cone 門檻

	// 以最大吸附距離做球形偵測，找帶 ASC 的敵對角色。
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AttackSnap), /*bTraceComplex=*/false, Character);
	World->OverlapMultiByChannel(Overlaps, Origin, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(FMath::Max(SnapMinRange, SnapMaxRange)), Params);

	AActor* Best = nullptr;
	float BestDot = -2.f;
	float BestDistSq = TNumericLimits<float>::Max();

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		if (!Actor || Actor == Character)
		{
			continue;
		}
		const AFightCharacterBase* Enemy = Cast<AFightCharacterBase>(Actor);
		if (!Enemy || Enemy->IsDead())
		{
			continue;
		}

		FVector To = Enemy->GetActorLocation() - Origin;
		To.Z = 0.f;
		const float Dist = To.Size();
		const FVector Dir = (Dist > KINDA_SMALL_NUMBER) ? (To / Dist) : Forward;
		const float Dot = FVector::DotProduct(Forward, Dir); // 1=正前、0=側、-1=後

		// 360° 偵測：SnapMinRange 內任何方向都可吸；超過則需在正面 cone 內且 ≤ SnapMaxRange（正向面對鎖更遠）。
		const bool bValid = (Dist <= SnapMinRange) || (Dist <= SnapMaxRange && Dot >= FrontCos);
		if (!bValid)
		{
			continue;
		}

		// 取「最正對」者；同等正對取最近（→ 正面敵人優先，背後只在 Min 範圍內才會被選）。
		if (Dot > BestDot + 0.01f || (FMath::IsNearlyEqual(Dot, BestDot, 0.01f) && Dist * Dist < BestDistSq))
		{
			Best = Actor;
			BestDot = Dot;
			BestDistSq = Dist * Dist;
		}
	}
	return Best;
}

float UFightAttackAbility::ApplyAttackSnap(ACharacter* Character)
{
	AActor* SnapTarget = FindSnapTarget(Character); // 貼身 warp 用（受 bAttackSnap + 正面 cone 限制）

	// --- AutoFace（與貼身 warp 解耦；逐段可設）---
	// 這段要不要 face 由 ResolveSegmentFace 決定；要 face 就找目標轉向 —— 優先用 snap 目標，
	// 沒有（bAttackSnap 關 / 目標不在 cone）就用較寬鬆的 FindFaceTarget（最近敵人、不限方向）→ 可轉身面對。
	if (ResolveSegmentFace(ComboIndex))
	{
		AFightPlayerCharacter* PlayerChar = Cast<AFightPlayerCharacter>(Character);

		// 面對目標的選取：
		//  - 玩家：只面對 snap 目標（沿用出貨行為——沒 snap 目標就照玩家瞄準揮、不強制轉向；玩家是手動瞄準的）。
		//  - 非玩家（Boss）：沒 snap 目標時用較寬鬆搜尋 FindFaceTarget（不限 cone、不受 bAttackSnap）→ 確保每個 Face 段都能轉身面對玩家。
		AActor* FaceTarget = SnapTarget;
		if (!FaceTarget && !PlayerChar)
		{
			FaceTarget = FindFaceTarget(Character);
		}

		if (FaceTarget)
		{
			FVector ToFace = FaceTarget->GetActorLocation() - Character->GetActorLocation();
			ToFace.Z = 0.f;
			if (ToFace.SizeSquared() > KINDA_SMALL_NUMBER)
			{
				// 玩家：交給 Tick 平滑等速轉向（連段中敵人左右偏移不瞬跳）；非玩家（Boss）：瞬間轉向。
				if (PlayerChar)
				{
					PlayerChar->StartAttackFace(FaceTarget, SnapFaceTurnRate, SnapFaceDuration);
				}
				else
				{
					Character->SetActorRotation(FRotator(0.f, ToFace.Rotation().Yaw, 0.f));
				}
			}
		}
	}

	// --- 貼身 warp（只在有 snap 目標時；與 face 各自獨立）---
	if (!SnapTarget)
	{
		return 1.f; // 無 snap 目標：不貼身，montage 維持自身 root motion
	}
	// 只有「第一段」才貼身 warp 衝過去；後續段用 montage 自身 root motion 位移（回傳 1、不貼上）。
	if (bSnapFirstHitOnly && ComboIndex > 0)
	{
		return 1.f;
	}

	FVector To = SnapTarget->GetActorLocation() - Character->GetActorLocation();
	To.Z = 0.f;
	const float Dist = To.Size();

	// 貼身：以 C++ 在 SnapWarpDuration 秒內位移到「敵人往我這側退 StopDistance」的點（保證貼上、不靠估算）。
	// 只有玩家支援貼身（用其 Tick 驅動）；貼身期間回傳 root motion 倍率 0，關掉 montage 位移避免雙重位移 / 用身體推怪。
	if (AFightPlayerCharacter* PlayerChar = Cast<AFightPlayerCharacter>(Character))
	{
		// 貼身終點距離至少要 = 兩膠囊半徑和 + buffer，否則終點落在怪體內 → SetActorLocation 解穿透會把怪「撞飛」。
		float StopDist = SnapStopDistance;
		const float MyR = Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleRadius() : 34.f;
		if (const ACharacter* TargetChar = Cast<ACharacter>(SnapTarget))
		{
			const float TgtR = TargetChar->GetCapsuleComponent() ? TargetChar->GetCapsuleComponent()->GetScaledCapsuleRadius() : 34.f;
			StopDist = FMath::Max(StopDist, MyR + TgtR + 10.f);
		}

		// 只有距離超過「StopDist + 容差」才補貼 → 連段中小擊退不會每段往前蹭（修「一段段貼近」）。
		if (Dist > StopDist + SnapReWarpSlack)
		{
			const FVector Dir = (Dist > KINDA_SMALL_NUMBER) ? (To / Dist) : Character->GetActorForwardVector(); // 指向敵人
			FVector Dest = SnapTarget->GetActorLocation() - Dir * StopDist;
			Dest.Z = Character->GetActorLocation().Z; // 維持高度
			PlayerChar->StartAttackWarp(Dest, SnapWarpDuration);
		}
		return 0.f; // 有目標：原地揮 / 貼身，不靠 montage 位移（避免身體推怪）
	}

	return 1.f; // 非玩家（Boss 之後自理）
}

AActor* UFightAttackAbility::FindFaceTarget(const ACharacter* Character) const
{
	if (!Character)
	{
		return nullptr;
	}
	const UWorld* World = Character->GetWorld();
	if (!World)
	{
		return nullptr;
	}

	// 不限方向、不受 bAttackSnap 限制：範圍內最近的活著敵對角色（轉向本來就可能要轉身去面對）。範圍沿用吸附偵測半徑。
	const FVector Origin = Character->GetActorLocation();
	const float Radius = FMath::Max(SnapMinRange, SnapMaxRange);

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AttackFace), /*bTraceComplex=*/false, Character);
	World->OverlapMultiByChannel(Overlaps, Origin, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(Radius), Params);

	AActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		if (!Actor || Actor == Character)
		{
			continue;
		}
		const AFightCharacterBase* Enemy = Cast<AFightCharacterBase>(Actor);
		if (!Enemy || Enemy->IsDead())
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(Enemy->GetActorLocation(), Origin);
		if (DistSq < BestDistSq)
		{
			Best = Actor;
			BestDistSq = DistSq;
		}
	}
	return Best;
}

bool UFightAttackAbility::ResolveSegmentFace(int32 Index) const
{
	if (SegmentFaceModes.IsValidIndex(Index))
	{
		switch (SegmentFaceModes[Index])
		{
		case EFightSegmentFace::Face:   return true;
		case EFightSegmentFace::NoFace: return false;
		default: break; // Default → 用整體 bFaceTarget
		}
	}
	return bFaceTarget;
}

void UFightAttackAbility::NotifyComboInputPressed()
{
	if (bComboWindowOpen)
	{
		AdvanceCombo();                 // 窗內：接下一段（循環）
	}
	else if (!bCancelable)
	{
		bComboInputBuffered = true;     // 揮擊committed段：預輸入緩衝（窗一開消化）
	}
	else
	{
		GoToSegment(0);                 // 收尾段（窗已關）：重起連段（從第 1 段）
	}
}

void UFightAttackAbility::OpenComboWindow(const UAnimMontage* FromMontage)
{
	// 被取代的舊段 montage 的延遲回呼 → 忽略（FromMontage 與當前段不符）。
	if (FromMontage && FromMontage != CurrentMontage)
	{
		return;
	}
	bComboWindowOpen = true;
	bCancelable = true; // 窗一開即可被跳躍/閃避取消（移動取消僅在收尾段，見 IsMovementCancelable）

	// ⚠️ AI 自動串連段「不在這裡」接段：窗一開就換段會跳過本段的命中幀（ANS_MeleeHitTrace），
	//    導致只有最後一段造成傷害。改在 CloseComboWindow（窗關＝命中幀已過）才接段。

	if (bComboInputBuffered)
	{
		AdvanceCombo(); // 消化預輸入（玩家路徑；AI 不會緩衝）
	}
}

void UFightAttackAbility::CloseComboWindow(const UAnimMontage* FromMontage)
{
	// 被取代的舊段 montage 進 blend-out 後其 NotifyEnd 會延遲到新段播放中才觸發 → FromMontage 與當前段不符就忽略，
	// 否則會把新段（committed 揮擊中）誤設成 bWindowClosed → 按住移動時被收尾移動取消砍掉連段。
	if (FromMontage && FromMontage != CurrentMontage)
	{
		return;
	}
	// 換段同步造成的「舊段窗關閉」也忽略（雙保險）。
	if (bAdvancing)
	{
		return;
	}
	bComboWindowOpen = false;
	bComboInputBuffered = false;
	bWindowClosed = true; // 進入收尾段：仍可取消（移動/跳躍）；按攻擊＝重起連段

	// AI 自動串連段：窗關（本段命中幀已過）才接下一段 → 保證每段的 ANS_MeleeHitTrace 都打完才換段。
	// 非循環：到最後一段就停、不繞回第一段（避免 AI 揮不停），讓它自然收尾後 EndAbility。
	if (bAutoAdvanceCombo && ComboIndex + 1 < ComboMontages.Num())
	{
		GoToSegment(ComboIndex + 1);
	}
}

void UFightAttackAbility::AdvanceCombo()
{
	if (ComboMontages.Num() == 0)
	{
		return;
	}
	// 到最後一段再按 → 繞回第一段（連段循環）。
	int32 Next = ComboIndex + 1;
	if (Next >= ComboMontages.Num())
	{
		Next = 0;
	}
	GoToSegment(Next);
}

void UFightAttackAbility::GoToSegment(int32 Index)
{
	if (!ComboMontages.IsValidIndex(Index) || !ComboMontages[Index])
	{
		return;
	}

	ComboIndex = Index;
	bComboInputBuffered = false;

	if (StaminaCost > 0.f)
	{
		if (AFightPlayerCharacter* PlayerChar = Cast<AFightPlayerCharacter>(GetAvatarActorFromActorInfo()))
		{
			PlayerChar->SpendStamina(StaminaCost);
		}
	}

	// 換播下一支會打斷目前這支 → 舊段的 finish / 窗關閉回呼會同步觸發；用 bAdvancing 讓那些回呼被忽略（不是真結束）。
	bAdvancing = true;
	PlayComboMontage();
	bAdvancing = false;
}

void UFightAttackAbility::CancelInto()
{
	// 可取消狀態下玩家做了別的動作（移動 / 跳躍）→ 結束攻擊，讓 locomotion / 該動作接手。
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UFightAttackAbility::NotifyHitLanded()
{
	// 本段已命中過就不重複處理（每段只降速一次）。
	if (bSegmentHitLanded)
	{
		return;
	}
	bSegmentHitLanded = true;

	// 打到人 → 把當前這支 montage 剩下的播放速度由「揮空倍速」降回原速（PlayRate），給命中一點重量感。
	if (const ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		if (USkeletalMeshComponent* MeshComp = Character->GetMesh())
		{
			if (UAnimInstance* Anim = MeshComp->GetAnimInstance())
			{
				if (CurrentMontage.IsValid() && Anim->Montage_IsPlaying(CurrentMontage.Get()))
				{
					Anim->Montage_SetPlayRate(CurrentMontage.Get(), PlayRate);
				}
			}
		}
	}
}

void UFightAttackAbility::SetMovementLocked(bool bLocked)
{
	if (AFightCharacterBase* FightChar = Cast<AFightCharacterBase>(GetAvatarActorFromActorInfo()))
	{
		FightChar->SetActionMovementLocked(bLocked);
	}
}

void UFightAttackAbility::OnAttackMontageFinished()
{
	// 換段同步空窗：忽略「被新段取代的舊段」回呼。
	if (bAdvancing)
	{
		return;
	}

	// 保險（涵蓋非同步觸發）：若「最新請求的那支」還在播，代表這次 finish 是舊段被取代 → 忽略。
	if (ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		if (USkeletalMeshComponent* MeshComp = Character->GetMesh())
		{
			if (UAnimInstance* Anim = MeshComp->GetAnimInstance())
			{
				if (CurrentMontage.IsValid() && Anim->Montage_IsPlaying(CurrentMontage.Get()))
				{
					return;
				}
			}
		}
	}

	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UFightAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 無論正常結束 / 被打斷 / 外部 Cancel（受擊 / 死亡）都會經過這裡，確保狀態與移動鎖被清掉。
	if (ActorInfo && ActorInfo->AbilitySystemComponent.IsValid())
	{
		ActorInfo->AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Attacking, 0);
	}
	if (AFightCharacterBase* FightChar = Cast<AFightCharacterBase>(GetAvatarActorFromActorInfo()))
	{
		FightChar->SetActionMovementLocked(false);
		// 復原 root motion 位移倍率（攻擊吸附貼身時設成 0；殘留會讓之後 locomotion/閃避不位移，無聲難查）。
		FightChar->SetAnimRootMotionTranslationScale(1.f);
	}
	// 停止可能進行中的貼身位移 / AutoFace 追面（被取消 / 打斷時）。
	if (AFightPlayerCharacter* PlayerChar = Cast<AFightPlayerCharacter>(GetAvatarActorFromActorInfo()))
	{
		PlayerChar->StopAttackWarp();
		PlayerChar->StopAttackFace();
	}

	// 清掉預告計時 / 慢速旗標（被打斷時 montage 由 task 停止，play rate 無殘留問題）。
	ClearTelegraphState();

	ComboIndex = 0;
	bComboWindowOpen = false;
	bComboInputBuffered = false;
	bWindowClosed = false;
	bCancelable = false;
	bAdvancing = false;
	bSegmentHitLanded = false;
	bTelegraphFiredThisActivation = false; // 整個攻擊結束 → 下一次發動可再預告（連段中的換段不重置，故繞回不重觸發）。
	CurrentMontage = nullptr;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
