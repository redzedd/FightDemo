// FightDemo — 近戰命中掃描 AnimNotifyState 實作
#include "Animation/AnimNotifyState_MeleeHitTrace.h"

#include "AbilitySystem/FightGameplayTags.h"
#include "AbilitySystem/FightAttackAbility.h"
#include "Characters/FightCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameplayEffect.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "CollisionShape.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"

void UAnimNotifyState_MeleeHitTrace::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	if (!MeshComp)
	{
		return;
	}
	// 本段開始：清空此 mesh 的「已命中」集合。
	HitActorsByMesh.FindOrAdd(MeshComp).Reset();
	// 清掉上一幀取樣點 → 本段第一幀沒有「上一幀」可連（等同原地點檢），之後才從上一幀掃過來。
	PrevSamplesByMesh.Remove(MeshComp);

	// 命中窗一開（動畫剛好到命中幀）＝攻擊預告「前搖慢速」的還原時機：通知進行中攻擊能力把速率還原回原速。
	// 用 notify 開始點當還原點（不靠計時器估算）→ 永遠對齊命中幀，不受 play rate / 慢動作影響。非慢速狀態＝no-op。
	if (AFightCharacterBase* AttackerChar = Cast<AFightCharacterBase>(MeshComp->GetOwner()))
	{
		if (UFightAttackAbility* Attack = AttackerChar->GetActiveAttackAbility())
		{
			Attack->OnWindupHitWindowReached();
		}
	}
}

void UAnimNotifyState_MeleeHitTrace::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	if (!MeshComp || !DamageEffect)
	{
		return;
	}

	AActor* OwnerActor = MeshComp->GetOwner();
	UWorld* World = MeshComp->GetWorld();
	if (!OwnerActor || !World)
	{
		return;
	}

	// 來源 ASC（攻擊者）。
	IAbilitySystemInterface* SourceASCInterface = Cast<IAbilitySystemInterface>(OwnerActor);
	UAbilitySystemComponent* SourceASC = SourceASCInterface ? SourceASCInterface->GetAbilitySystemComponent() : nullptr;
	if (!SourceASC)
	{
		return;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MeleeHitTrace), /*bTraceComplex=*/false, OwnerActor);
	Params.AddIgnoredActor(OwnerActor);

	TArray<FHitResult> Hits;
	if (TraceMode == EFightMeleeTraceMode::Line)
	{
		// 射線檢測（沿攻擊方向掃過）：沿刀身取 NumBladeSamples 個點，每點從「上一幀位置→這一幀位置」掃 →
		// 連成揮擊掃過的整個面，揮太快也不會穿過敵人漏判。TraceThickness 給射線一點粗度。
		TArray<FVector> Curr;
		ComputeBladeSamples(MeshComp, Curr);

		TArray<FVector>* PrevPtr = PrevSamplesByMesh.Find(MeshComp);
		const bool bHasThickness = TraceThickness > KINDA_SMALL_NUMBER;
		const FCollisionShape Sphere = FCollisionShape::MakeSphere(TraceThickness);

		for (int32 i = 0; i < Curr.Num(); ++i)
		{
			// 上一幀同一取樣點的位置（第一幀或剛開始＝沒有上一幀 → 用本幀位置，等同原地點檢）。
			const FVector From = (PrevPtr && PrevPtr->IsValidIndex(i)) ? (*PrevPtr)[i] : Curr[i];
			const FVector To = Curr[i];

			TArray<FHitResult> SampleHits;
			if (bHasThickness)
			{
				World->SweepMultiByChannel(SampleHits, From, To, FQuat::Identity, TraceChannel, Sphere, Params);
			}
			else
			{
				World->LineTraceMultiByChannel(SampleHits, From, To, TraceChannel, Params);
			}
			Hits.Append(SampleHits);

#if ENABLE_DRAW_DEBUG
			if (bDrawDebug)
			{
				DrawDebugLine(World, From, To, FColor::Red, false, 0.5f, 0, 1.5f);
				if (bHasThickness)
				{
					DrawDebugSphere(World, To, TraceThickness, 8, FColor::Orange, false, 0.5f);
				}
			}
#endif
		}

		// 存本幀取樣點當「上一幀」，供下一幀連起來掃。
		PrevSamplesByMesh.FindOrAdd(MeshComp) = MoveTemp(Curr);
	}
	else
	{
		// 球形掃描：沿「起點 socket → 終點 socket」做球形掃描（終點未設＝起點，等同原地球體）。
		const FVector Start = MeshComp->GetSocketLocation(StartSocket);
		const FVector End = (EndSocket != NAME_None) ? MeshComp->GetSocketLocation(EndSocket) : Start;
		const FCollisionShape Sphere = FCollisionShape::MakeSphere(TraceRadius);
		World->SweepMultiByChannel(Hits, Start, End, FQuat::Identity, TraceChannel, Sphere, Params);

#if ENABLE_DRAW_DEBUG
		if (bDrawDebug)
		{
			DrawDebugSphere(World, Start, TraceRadius, 12, FColor::Red, false, 0.5f);
			if (EndSocket != NAME_None)
			{
				DrawDebugSphere(World, End, TraceRadius, 12, FColor::Yellow, false, 0.5f);
				DrawDebugLine(World, Start, End, FColor::Red, false, 0.5f, 0, 1.f);
			}
		}
#endif
	}

	TSet<TWeakObjectPtr<AActor>>& AlreadyHit = HitActorsByMesh.FindOrAdd(MeshComp);

	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		if (!Target || Target == OwnerActor || AlreadyHit.Contains(Target))
		{
			continue;
		}

		IAbilitySystemInterface* TargetASCInterface = Cast<IAbilitySystemInterface>(Target);
		UAbilitySystemComponent* TargetASC = TargetASCInterface ? TargetASCInterface->GetAbilitySystemComponent() : nullptr;
		if (!TargetASC)
		{
			continue; // 沒有 ASC 的物件（場景道具等）不處理
		}

		// 無敵幀（閃避 i-frames）：目標持有 State.Invincible → 本段不造成傷害。
		// ⚠️ 刻意「不」加進 AlreadyHit：無敵幀(0.4s)可能比整段揮擊短，若加了，無敵中途結束、刀仍掃到時會被 AlreadyHit 永久略過＝整段免傷；
		//    不加 → 後續幀可在無敵結束後重新判傷（揮擊尾段照樣掃到），souls 手感正確。完美閃避通知本身已 idempotent（bPerfectDodgeConsumed）。
		if (TargetASC->HasMatchingGameplayTag(FightGameplayTags::State_Invincible))
		{
			// 完美閃避：這一下落在目標的「完美窗」(State.PerfectDodge)內＝完美閃避成功 → 通知它（殘影 + 慢動作 + 事件，每次閃避只觸發一次）。
			if (TargetASC->HasMatchingGameplayTag(FightGameplayTags::State_PerfectDodge))
			{
				if (AFightCharacterBase* TargetChar = Cast<AFightCharacterBase>(Target))
				{
					TargetChar->NotifyPerfectDodge(OwnerActor);
				}
			}
			continue; // 略過傷害與 hitstop（但不擋後續幀重新判傷）
		}

		FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
		Context.AddInstigator(OwnerActor, OwnerActor);
		Context.AddSourceObject(OwnerActor);
		Context.AddHitResult(Hit);

		const FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(DamageEffect, 1.f, Context);
		if (SpecHandle.IsValid())
		{
			// 傷害值以 SetByCaller(Data.Damage) 帶入；GE_DamageInstant 的 Modifier 用 SetByCaller 讀此值。
			SpecHandle.Data->SetSetByCallerMagnitude(FightGameplayTags::Data_Damage, Damage);
			// 受擊類型（輕/重）一起以 SetByCaller(Data.HitReact) 帶入：受擊方在 PostGameplayEffectExecute 讀出決定演出。
			// 不需 GE 有對應 Modifier，SetByCaller 值可純粹掛在 spec 上供讀取。
			SpecHandle.Data->SetSetByCallerMagnitude(FightGameplayTags::Data_HitReact, static_cast<float>(HitReactType));
			SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);
			AlreadyHit.Add(Target);

			AFightCharacterBase* AttackerChar = Cast<AFightCharacterBase>(OwnerActor);

			// 通知進行中的攻擊能力「本段已命中」→ 把揮空倍速降回原速（每段只生效一次，能力端去重）。
			if (AttackerChar)
			{
				if (UFightAttackAbility* Attack = AttackerChar->GetActiveAttackAbility())
				{
					Attack->NotifyHitLanded();
				}
			}

			// 命中頓挫（hitstop）：攻擊者與被擊中者各放慢一瞬間 → 打擊回饋。
			if (bHitStop && HitStopDuration > 0.f)
			{
				if (AttackerChar)
				{
					AttackerChar->ApplyHitStop(HitStopTimeDilation, HitStopDuration);
				}
				if (AFightCharacterBase* TargetChar = Cast<AFightCharacterBase>(Target))
				{
					{ if (!TargetChar->IsInKnockbackPhase()) { TargetChar->ApplyHitStop(HitStopTimeDilation, HitStopDuration); } } // ⚠️ 重受擊「被擊飛」的目標不套 hitstop：CustomTimeDilation 會凍結擊飛 root motion，但相位計時走世界時間 → 擊飛被截短/失準；被擊飛者本該乾淨飛出。攻擊者 hitstop 不受影響。
				}
			}
		}
	}
}

void UAnimNotifyState_MeleeHitTrace::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	if (MeshComp)
	{
		HitActorsByMesh.Remove(MeshComp);
		PrevSamplesByMesh.Remove(MeshComp);
	}
}

void UAnimNotifyState_MeleeHitTrace::ComputeBladeSamples(const USkeletalMeshComponent* MeshComp, TArray<FVector>& OutSamples) const
{
	OutSamples.Reset();
	if (!MeshComp)
	{
		return;
	}

	const FVector Start = MeshComp->GetSocketLocation(StartSocket);
	FVector End;
	if (EndSocket != NAME_None)
	{
		End = MeshComp->GetSocketLocation(EndSocket);
	}
	else
	{
		// 未設刀尖 socket 的退路：從 StartSocket 沿其本地 X 軸延伸 LineLength（方向不一定貼刀刃）。
		const FVector BladeDir = MeshComp->GetSocketTransform(StartSocket).GetUnitAxis(EAxis::X);
		End = Start + BladeDir * LineLength;
	}

	const int32 N = FMath::Max(1, NumBladeSamples);
	if (N == 1)
	{
		OutSamples.Add(End); // 單點＝只看刀尖
		return;
	}
	// N 個點均勻分布在刀身上（含刀柄端 i=0、刀尖端 i=N-1）。
	for (int32 i = 0; i < N; ++i)
	{
		const float T = static_cast<float>(i) / static_cast<float>(N - 1);
		OutSamples.Add(FMath::Lerp(Start, End, T));
	}
}

FString UAnimNotifyState_MeleeHitTrace::GetNotifyName_Implementation() const
{
	return TEXT("MeleeHitTrace");
}
