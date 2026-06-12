// FightDemo — 角色基底實作
#include "Characters/FightCharacterBase.h"

#include "AbilitySystem/FightAbilitySystemComponent.h"
#include "AbilitySystem/CombatAttributeSet.h"
#include "AbilitySystem/FightAttackAbility.h"
#include "AbilitySystem/FightDodgeAbility.h"
#include "AbilitySystem/FightGameplayTags.h"
#include "Characters/FightCharacterMovementComponent.h"
#include "Characters/FightAfterImageComponent.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "DrawDebugHelpers.h"

AFightCharacterBase::AFightCharacterBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UFightCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = false;

	AbilitySystemComponent = CreateDefaultSubobject<UFightAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	// 作為 Character 的預設子物件建立，ASC 在 InitAbilityActorInfo 時會自動登錄此屬性集。
	AttributeSet = CreateDefaultSubobject<UCombatAttributeSet>(TEXT("AttributeSet"));

	// 殘影元件（完美閃避成功時觸發；參數在 BP 的 AfterImageComponent Details）。所有角色都有、可重用。
	AfterImageComponent = CreateDefaultSubobject<UFightAfterImageComponent>(TEXT("AfterImageComponent"));
}

UAbilitySystemComponent* AFightCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AFightCharacterBase::BeginPlay()
{
	Super::BeginPlay();

	InitAbilityActorInfo();
	BindAttributeDelegates();

	// 相機不要因為「其他角色」擋住而被拉近：讓所有角色的膠囊 / Mesh 忽略相機探測通道(ECC_Camera)。
	// SpringArm 的碰撞探測預設用 ECC_Camera；玩家自己是 SpringArm 的 owner、本就被探測忽略，
	// 但 Boss 等其他角色會擋住探測 → 玩家貼近 Boss 時相機被拉到兩者中間造成閃爍。設為 Ignore 即根除（牆壁等場景仍會擋相機）。
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

	// 單機（standalone）即為 authority，可直接授予能力與初始化數值。
	if (HasAuthority())
	{
		ApplyDefaultEffects();
		GrantDefaultAbilities();
	}

	// 廣播一次初始值，讓已綁定的 UI 立即顯示正確數值。
	OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());
	OnStaminaChanged.Broadcast(GetStamina(), GetMaxStamina());
	OnPoiseChanged.Broadcast(GetPoise(), GetMaxPoise());
}

void AFightCharacterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 安全網：若本角色觸發的慢動作還在進行就被銷毀（計時器會隨之失效、不會復原）→ 這裡手動把全域時間倍率復原為 1，
	// 避免整場遊戲永遠卡在慢動作（嚴重無聲 bug）。
	if (bSlowMoActive)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(SlowMoTimerHandle);
			UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
		}
		bSlowMoActive = false;
	}

	Super::EndPlay(EndPlayReason);
}

void AFightCharacterBase::InitAbilityActorInfo()
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}
}

void AFightCharacterBase::GrantDefaultAbilities()
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : DefaultAbilities)
	{
		if (AbilityClass)
		{
			AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
		}
	}
}

void AFightCharacterBase::ApplyDefaultEffects()
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	for (const TSubclassOf<UGameplayEffect>& EffectClass : DefaultEffects)
	{
		if (!EffectClass)
		{
			continue;
		}

		FGameplayEffectContextHandle ContextHandle = AbilitySystemComponent->MakeEffectContext();
		ContextHandle.AddSourceObject(this);

		const FGameplayEffectSpecHandle SpecHandle = AbilitySystemComponent->MakeOutgoingSpec(EffectClass, 1.f, ContextHandle);
		if (SpecHandle.IsValid())
		{
			AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
		}
	}
}

void AFightCharacterBase::BindAttributeDelegates()
{
	if (!AbilitySystemComponent || !AttributeSet)
	{
		return;
	}

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AttributeSet->GetHealthAttribute())
		.AddUObject(this, &AFightCharacterBase::HandleHealthChanged);
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AttributeSet->GetMaxHealthAttribute())
		.AddUObject(this, &AFightCharacterBase::HandleMaxHealthChanged);

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AttributeSet->GetStaminaAttribute())
		.AddUObject(this, &AFightCharacterBase::HandleStaminaChanged);
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AttributeSet->GetMaxStaminaAttribute())
		.AddUObject(this, &AFightCharacterBase::HandleMaxStaminaChanged);

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AttributeSet->GetPoiseAttribute())
		.AddUObject(this, &AFightCharacterBase::HandlePoiseChanged);
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AttributeSet->GetMaxPoiseAttribute())
		.AddUObject(this, &AFightCharacterBase::HandleMaxPoiseChanged);
}

void AFightCharacterBase::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());

	// 血量歸零 → 死亡（涵蓋 GE 傷害與 Debug 直接扣血兩條路徑）。攻擊者用扣血前快取的 PendingDamageInstigator（GE 路徑會帶；Debug 路徑為 null＝不面對）。
	if (!bIsDead && GetHealth() <= 0.f)
	{
		HandleDeath(PendingDamageInstigator.Get());
	}
}

void AFightCharacterBase::HandleMaxHealthChanged(const FOnAttributeChangeData& Data)
{
	OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());
}

float AFightCharacterBase::GetHealth() const
{
	return AttributeSet ? AttributeSet->GetHealth() : 0.f;
}

float AFightCharacterBase::GetMaxHealth() const
{
	return AttributeSet ? AttributeSet->GetMaxHealth() : 0.f;
}

float AFightCharacterBase::GetHealthPercent() const
{
	const float Max = GetMaxHealth();
	return Max > 0.f ? GetHealth() / Max : 0.f;
}

void AFightCharacterBase::DebugApplyHealthDelta(float Delta)
{
	if (AttributeSet)
	{
		const float NewHealth = FMath::Clamp(AttributeSet->GetHealth() + Delta, 0.f, AttributeSet->GetMaxHealth());
		AttributeSet->SetHealth(NewHealth);
	}
}

// --- 體力 Stamina ---

void AFightCharacterBase::HandleStaminaChanged(const FOnAttributeChangeData& Data)
{
	OnStaminaChanged.Broadcast(GetStamina(), GetMaxStamina());
}

void AFightCharacterBase::HandleMaxStaminaChanged(const FOnAttributeChangeData& Data)
{
	OnStaminaChanged.Broadcast(GetStamina(), GetMaxStamina());
}

float AFightCharacterBase::GetStamina() const
{
	return AttributeSet ? AttributeSet->GetStamina() : 0.f;
}

float AFightCharacterBase::GetMaxStamina() const
{
	return AttributeSet ? AttributeSet->GetMaxStamina() : 0.f;
}

float AFightCharacterBase::GetStaminaPercent() const
{
	const float Max = GetMaxStamina();
	return Max > 0.f ? GetStamina() / Max : 0.f;
}

void AFightCharacterBase::DebugApplyStaminaDelta(float Delta)
{
	if (AttributeSet)
	{
		const float NewStamina = FMath::Clamp(AttributeSet->GetStamina() + Delta, 0.f, AttributeSet->GetMaxStamina());
		AttributeSet->SetStamina(NewStamina);
	}
}

// --- 架勢 Poise ---

void AFightCharacterBase::HandlePoiseChanged(const FOnAttributeChangeData& Data)
{
	OnPoiseChanged.Broadcast(GetPoise(), GetMaxPoise());
}

void AFightCharacterBase::HandleMaxPoiseChanged(const FOnAttributeChangeData& Data)
{
	OnPoiseChanged.Broadcast(GetPoise(), GetMaxPoise());
}

float AFightCharacterBase::GetPoise() const
{
	return AttributeSet ? AttributeSet->GetPoise() : 0.f;
}

float AFightCharacterBase::GetMaxPoise() const
{
	return AttributeSet ? AttributeSet->GetMaxPoise() : 0.f;
}

float AFightCharacterBase::GetPoisePercent() const
{
	const float Max = GetMaxPoise();
	return Max > 0.f ? GetPoise() / Max : 0.f;
}

void AFightCharacterBase::DebugApplyPoiseDelta(float Delta)
{
	if (AttributeSet)
	{
		const float NewPoise = FMath::Clamp(AttributeSet->GetPoise() + Delta, 0.f, AttributeSet->GetMaxPoise());
		AttributeSet->SetPoise(NewPoise);
	}
}

// --- 攻擊 / 受擊 / 死亡 ---

UFightAttackAbility* AFightCharacterBase::GetActiveAttackAbility() const
{
	if (!AbilitySystemComponent)
	{
		return nullptr;
	}
	for (const FGameplayAbilitySpec& Spec : AbilitySystemComponent->GetActivatableAbilities())
	{
		if (UGameplayAbility* Instance = Spec.GetPrimaryInstance())
		{
			if (UFightAttackAbility* Attack = Cast<UFightAttackAbility>(Instance))
			{
				if (Attack->IsActive())
				{
					return Attack;
				}
			}
		}
	}
	return nullptr;
}

UFightDodgeAbility* AFightCharacterBase::GetActiveDodgeAbility() const
{
	if (!AbilitySystemComponent)
	{
		return nullptr;
	}
	for (const FGameplayAbilitySpec& Spec : AbilitySystemComponent->GetActivatableAbilities())
	{
		if (UGameplayAbility* Instance = Spec.GetPrimaryInstance())
		{
			if (UFightDodgeAbility* Dodge = Cast<UFightDodgeAbility>(Instance))
			{
				if (Dodge->IsActive())
				{
					return Dodge;
				}
			}
		}
	}
	return nullptr;
}

void AFightCharacterBase::NotifyPerfectDodge(AActor* Attacker)
{
	// 找進行中的閃避能力 → 嘗試消費本次閃避的完美機會（每次閃避只成功一次；不在完美窗內會回 false）。
	UFightDodgeAbility* Dodge = GetActiveDodgeAbility();
	if (!Dodge || !Dodge->TryConsumePerfectDodge())
	{
		return;
	}
	TriggerPerfectDodgeReward(Attacker);
}

void AFightCharacterBase::NotifyAttackTelegraph(float LeadTime)
{
	// 攻擊預告時機到（命中前 LeadTime 秒）→ 廣播給設計師的 BP（接全螢幕十字光等 VFX）。Attacker = 自己。
	OnAttackTelegraph.Broadcast(this, LeadTime);
}

void AFightCharacterBase::TriggerPerfectDodgeReward(AActor* Attacker)
{
	// 殘影。
	if (AfterImageComponent)
	{
		AfterImageComponent->TriggerAfterImage();
	}

	// 全域慢動作：設時間倍率，計時復原。
	// ⚠️ 計時器走「遊戲時間」(受 dilation 影響)，故乘上 Scale，使其在「真實時間」恰好持續 PerfectDodgeSlowMoDuration 秒。
	if (bPerfectDodgeSlowMo && PerfectDodgeSlowMoDuration > 0.f)
	{
		if (UWorld* World = GetWorld())
		{
			UGameplayStatics::SetGlobalTimeDilation(World, PerfectDodgeSlowMoScale);
			bSlowMoActive = true;
			const float TimerSeconds = FMath::Max(0.01f, PerfectDodgeSlowMoDuration * PerfectDodgeSlowMoScale);
			World->GetTimerManager().SetTimer(SlowMoTimerHandle, this, &AFightCharacterBase::ClearSlowMotion, TimerSeconds, false);
		}
	}

	// 廣播事件（設計師接音效 / 特效 / UI）。
	OnPerfectDodge.Broadcast(Attacker);
}

void AFightCharacterBase::ClearSlowMotion()
{
	bSlowMoActive = false;
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
	}
}

void AFightCharacterBase::DrawDodgeWindowDebug() const
{
#if ENABLE_DRAW_DEBUG
	if (!bDebugDodgeWindows || !AbilitySystemComponent)
	{
		return;
	}
	const bool bPerfect = AbilitySystemComponent->HasMatchingGameplayTag(FightGameplayTags::State_PerfectDodge);
	const bool bInvincible = AbilitySystemComponent->HasMatchingGameplayTag(FightGameplayTags::State_Invincible);
	if (!bPerfect && !bInvincible)
	{
		return; // 沒在任何窗內 → 不畫
	}

	UWorld* World = GetWorld();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!World || !Capsule)
	{
		return;
	}

	// 完美窗（金色，優先）⊃ 無敵幀（青色）。畫一圈比膠囊略大的膠囊框 + 螢幕文字。
	const FColor Color = bPerfect ? FColor(255, 215, 0) : FColor::Cyan;
	const TCHAR* Label = bPerfect ? TEXT("PERFECT DODGE WINDOW") : TEXT("INVINCIBLE (i-frames)");

	DrawDebugCapsule(World, GetActorLocation(),
		Capsule->GetScaledCapsuleHalfHeight(), Capsule->GetScaledCapsuleRadius() + 6.f,
		FQuat::Identity, Color, /*bPersistent=*/false, /*LifeTime=*/-1.f, /*DepthPriority=*/0, /*Thickness=*/2.5f);

	if (GEngine)
	{
		// 用 actor 唯一 key，讓同一行每幀刷新而非狂洗螢幕。
		GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID() + 9001, 0.f, Color,
			FString::Printf(TEXT("%s  %s"), *GetName(), Label));
	}
#endif
}

void AFightCharacterBase::HandleDamaged(float DamageAmount, AActor* DamageInstigator, EFightHitReactType ReactType)
{
	if (bIsDead)
	{
		return; // 致命一擊改走死亡演出，不再播受擊
	}

	OnDamaged.Broadcast(DamageAmount, DamageInstigator);

	// 重受擊倒地序列進行中：不再播任何新受擊（含再次被輕/重擊）。傷害仍已套用（若倒地 Loop 非無敵）。
	if (HeavyHitPhase != EFightHeavyHitPhase::None)
	{
		return;
	}

	// 攻擊中超級霸體：正在攻擊（State.Attacking）期間被打到 → 照樣受傷（已套用），但不播受擊、不硬直、不打斷攻擊。
	// 用在 Boss：被連續攻擊也能把招式演完，不卡在受擊循環。移動/待機（無 State.Attacking）時被打到仍正常受擊。
	if (bHyperArmorWhileAttacking && AbilitySystemComponent
		&& AbilitySystemComponent->HasMatchingGameplayTag(FightGameplayTags::State_Attacking))
	{
		return;
	}

	// 即將播受擊演出 → 通知子類別（玩家用來取消進行中的跳躍前搖，避免前搖中被打斷卻仍起跳）。
	OnHitReactBegin();

	// 重受擊：需受擊方有填飛出 montage，且在地面（空中不做擊飛——擊飛靠 SetActorLocation 鎖 Z 會與重力打架/懸空滑行，
	// 與閃避/攻擊「空中不發動」同慣例）。不符任一條件＝退回輕受擊（Boss 未填 montage＝行為不變）。
	const bool bGrounded = !(GetCharacterMovement() && GetCharacterMovement()->IsFalling());
	if (ReactType == EFightHitReactType::Heavy && HeavyHitReactMontage && bGrounded)
	{
		StartHeavyHitReact(DamageInstigator);
		return;
	}

	// --- 輕受擊（小硬直）：四向受擊動畫，依攻擊者方位選；播在 DefaultSlot，若自己正在攻擊會打斷該 Montage → 攻擊能力結束 ---
	float StaggerTime = DefaultStaggerTime;
	if (UAnimMontage* ReactMontage = SelectHitReactMontage(DamageInstigator))
	{
		const float PlayedLength = PlayAnimMontage(ReactMontage, HitReactPlayRate);
		if (PlayedLength > 0.f)
		{
			// 硬直＝動畫長度 × 可調比例：到比例點就解 State.Staggered＝可再操作（動畫尾段仍播但攻擊可打斷它）。
			StaggerTime = PlayedLength * FMath::Clamp(LightStaggerRatio, 0.05f, 1.f);
		}
	}

	// 硬直：上 State.Staggered（擋住新攻擊）。Set 而非 Add：連續挨打只刷新、不計數殘留。
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Staggered, 1);

		// 禁止打斷窗：起手 HitReactUninterruptibleTime 秒內上 State.HitReactCommitted → 連閃避都不能取消受擊（dodge 的 ActivationBlockedTags 有此 tag）。
		// 窗過後解除 → 閃避才可打斷輕受擊（Staggered 仍在、但 dodge 不檢查 Staggered）。0 = 不上 tag（閃避隨時可打斷，舊行為）。
		if (HitReactUninterruptibleTime > 0.f)
		{
			AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_HitReactCommitted, 1);
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StaggerTimerHandle, this, &AFightCharacterBase::ClearStagger, FMath::Max(0.01f, StaggerTime), false);

		if (HitReactUninterruptibleTime > 0.f)
		{
			World->GetTimerManager().SetTimer(HitReactCommitTimerHandle, this, &AFightCharacterBase::ClearHitReactCommit, HitReactUninterruptibleTime, false);
		}
	}
}

bool AFightCharacterBase::IsInHitReact() const
{
	// 重受擊倒地序列中，或輕受擊硬直中（State.Staggered）＝正在受擊。
	if (HeavyHitPhase != EFightHeavyHitPhase::None)
	{
		return true;
	}
	return AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(FightGameplayTags::State_Staggered);
}

void AFightCharacterBase::ClearHitReactCommit()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitReactCommitTimerHandle);
	}
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_HitReactCommitted, 0);
	}
}

void AFightCharacterBase::CancelLightHitReactForAction()
{
	// 攻擊發動 → 清掉殘留的輕受擊硬直，讓攻擊乾淨接管（攻擊 montage 在 DefaultSlot 會自動蓋掉受擊 montage，這裡只收 tag/計時）。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StaggerTimerHandle);
	}
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Staggered, 0);
	}
	ClearHitReactCommit();
}

// ---------------------------------------------------------------------------
// 重受擊倒地序列：飛出倒地 → 倒地Loop → 起身（純 C++ timer 狀態機）
// ---------------------------------------------------------------------------

void AFightCharacterBase::StartHeavyHitReact(AActor* DamageInstigator)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 取消進行中能力（攻擊/閃避/格擋）：其 EndAbility 同步先跑（解掉「攻擊那條」移動鎖、停 warp/face），
	// 之後才上重受擊鎖 → 攻擊的延遲解鎖只動 bActionMovementLocked、不會碰 bHitReactLockMovement，無巢狀解鎖競態。
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->CancelAllAbilities();
		// 統一用 State.KnockedDown 鎖（擋攻擊+閃避）；清掉可能殘留的輕受擊 Staggered。
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Staggered, 0);
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_KnockedDown, 1);
	}
	World->GetTimerManager().ClearTimer(StaggerTimerHandle);
	ClearHitReactCommit(); // 升級成重受擊 → 輕受擊的禁止打斷窗收掉（改由 KnockedDown 全程擋閃避）。

	// 面向攻擊者（受擊方向）：之後飛出 montage 的 root motion 往「角色後方」位移＝往攻擊者反方向飛。
	FVector ToAttacker = DamageInstigator ? (DamageInstigator->GetActorLocation() - GetActorLocation()) : FVector::ZeroVector;
	ToAttacker.Z = 0.f;
	ToAttacker = ToAttacker.GetSafeNormal();
	if (!ToAttacker.IsNearlyZero())
	{
		SetActorRotation(FRotator(0.f, ToAttacker.Rotation().Yaw, 0.f)); // 面對來向
	}

	// 鎖移動 + 停當前移動 + 關「面向移動方向」：root motion 往後飛時 velocity 朝後，若 bOrientRotationToMovement=true 角色會轉去
	// 背對攻擊者。快取原值、結束還原（bDidCacheHeavyOrient 保證被中斷/死亡也還原）。
	bHitReactLockMovement = true;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		if (!bDidCacheHeavyOrient)
		{
			bCachedHeavyOrient = MoveComp->bOrientRotationToMovement;
			bDidCacheHeavyOrient = true;
		}
		MoveComp->bOrientRotationToMovement = false;

		if (UFightCharacterMovementComponent* FightCMC = Cast<UFightCharacterMovementComponent>(MoveComp))
		{
			// 飛出只取水平位移：把飛出 root motion 的垂直(Z)分量吃掉（clip 無垂直 / 想純水平擊退用）。
			FightCMC->bZeroVerticalRootMotion = bKnockbackHorizontalOnly;
			// 飛出距離倍率「只放大水平(X/Y)、不動高度(Z)」＝放大飛多遠、不改飛多高（CMC 端套用，避免 uniform scale 連高度放大）。
			FightCMC->HorizontalRootMotionScale = FMath::Max(0.f, HeavyKnockbackScale);
		}

		// 帶垂直弧線的飛出（bKnockbackHorizontalOnly=false，例「飛天再落地」）：切 Flying 模式 → root motion 完整帶上下位移、
		// sweep 卡在地板不穿地。⚠️ 用 Walking 模式套垂直 root motion 會把角色壓進地板（這就是「插進地板」的根因）。
		// 飛出結束（EnterHeavyGroundLoop / ClearHitReactState）還原 Walking。
		if (!bKnockbackHorizontalOnly)
		{
			MoveComp->SetMovementMode(MOVE_Flying);
		}
	}

	// uniform root motion 倍率維持 1（飛出距離改由 CMC 的 HorizontalRootMotionScale 只縮放水平；防呆清掉攻擊/閃避殘留）。
	SetAnimRootMotionTranslationScale(1.f);

	// 進入飛出階段並播飛出 montage（位移＝該 montage 的 root motion × Scale；Slot=DefaultSlot，來源序列 Enable Root Motion 須 ON）。
	HeavyHitPhase = EFightHeavyHitPhase::Knockback;
	const float PlayedLen = PlayAnimMontage(HeavyHitReactMontage, HeavyHitReactPlayRate);
	if (PlayedLen <= 0.f)
	{
		// 飛出 montage 播不出來（Slot 名稱錯 / Anim Class 未指定）→ 出警告，仍按極短時間推進，不卡死。
		UE_LOG(LogTemp, Warning, TEXT("[FightHitReact] %s 的 HeavyHitReactMontage 播放失敗（檢查 Slot=DefaultSlot 與 Mesh 的 Anim Class）。"),
			*GetName());
	}
	// 切倒地 Loop 的時機（修「飛出→倒地閃一下站姿 Idle」的關鍵）：
	// ⚠️ 必須趁飛出 montage **還在滿權重**時就讓倒地 Loop 接手 → montage 直接 A→B crossfade、不會先混回 locomotion 站姿露餡。
	// 早期作法「等飛出開始混出（BlendingOut 委派）才接」會差一步：那一刻飛出已開始淡向「站姿(source pose)」，crossfade 會露出 Idle。
	// 改用 timer 在「飛出結束前 max(CrossfadeLead, 飛出BlendOut) 秒」觸發＝飛出仍滿權重時接手。EnterHeavyGroundLoop 只從 Knockback 階段生效 → 重複呼叫安全。
	const float Rate = FMath::Max(0.1f, HeavyHitReactPlayRate);
	const float PlayDuration = HeavyHitReactMontage->GetPlayLength() / Rate;
	const float BlendOutReal = HeavyHitReactMontage->BlendOut.GetBlendTime() / Rate; // montage 的 Blend Out 折算成真實秒
	const float CrossfadeLead = FMath::Max(HeavyKnockbackCrossfadeLead, BlendOutReal);
	const float TriggerTime = FMath::Max(0.05f, PlayDuration - CrossfadeLead);
	World->GetTimerManager().SetTimer(HeavyPhaseTimerHandle, this, &AFightCharacterBase::EnterHeavyGroundLoop, TriggerTime, false);

	// 後援：萬一上面 timer 因故沒推進（理論上不會），飛出 montage 自然混出時也推一把（EnterHeavyGroundLoop 已 guard、重複呼叫安全）。
	if (UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		FOnMontageBlendingOutStarted BlendOutDelegate;
		BlendOutDelegate.BindUObject(this, &AFightCharacterBase::OnKnockbackBlendingOut);
		Anim->Montage_SetBlendingOutDelegate(BlendOutDelegate, HeavyHitReactMontage);
	}
}

void AFightCharacterBase::OnKnockbackBlendingOut(UAnimMontage* Montage, bool /*bInterrupted*/)
{
	// 飛出 montage 一開始混出就進倒地 Loop（此刻飛出 weight 還滿 → 倒地 Loop 接手＝混出導向倒地、不露站姿）。
	// 只從 Knockback 階段生效（死亡/已推進由 EnterHeavyGroundLoop 內部 guard 擋）。
	EnterHeavyGroundLoop();
}

void AFightCharacterBase::EnterHeavyGroundLoop()
{
	UWorld* World = GetWorld();
	// 只從「飛出」階段推進一次：委派與後援 timer 可能都觸發、死亡後也可能 timer 漏觸發 → 非 Knockback 階段一律忽略。
	if (!World || HeavyHitPhase != EFightHeavyHitPhase::Knockback)
	{
		return;
	}
	HeavyHitPhase = EFightHeavyHitPhase::GroundLoop;

	// 飛出結束 → 還原 root motion 倍率（uniform 與水平）、「吃掉垂直分量」與 Flying 模式（倒地/起身/之後 locomotion 不被影響）。
	SetAnimRootMotionTranslationScale(1.f);
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (UFightCharacterMovementComponent* FightCMC = Cast<UFightCharacterMovementComponent>(MoveComp))
		{
			FightCMC->bZeroVerticalRootMotion = false;
			FightCMC->HorizontalRootMotionScale = 1.f;
			FightCMC->ExtraKnockbackSpeed = 0.f; // 防呆：notify 的 NotifyEnd 若漏觸發也清掉額外推進
		}
		// 飛出若切過 Flying → 還原成 Falling（不是直接 Walking）：
		//  ① Walking 進入時的 FindFloor 會把角色「瞬間吸到地面」造成抖動 → 用 Falling 自然落地（落地後 CMC 自動轉 Walking）。
		//  ② ⚠️ 刻意「不」StopMovementImmediately：飛出常在角色還在空中時就推進階段，歸零速度＝弧線運動「急停一下再被重力拉下」＝頓挫；
		//     保留當下速度讓動量帶著繼續（momentum + 重力）＝連續的下墜落地、無頓挫。落地後 Walking 的 braking 自然煞停殘餘水平速度。
		if (!bKnockbackHorizontalOnly && MoveComp->MovementMode == MOVE_Flying)
		{
			MoveComp->SetMovementMode(MOVE_Falling);
		}
	}

	// 倒地 Loop 期間是否無敵（可調）。
	if (bGroundLoopInvincible)
	{
		SetInvincible(true);
	}

	// 倒地 Loop montage。
	if (HeavyGroundLoopMontage)
	{
		PlayAnimMontage(HeavyGroundLoopMontage, HeavyHitReactPlayRate);
		// ⚠️ 強制循環：讓倒地 Loop 的 section 接回自己 → 躺滿整個 HeavyGroundLoopDuration（免設計師在 Montage 編輯器設循環）。
		// 否則 montage 一播完就回站姿 source pose（DefaultSlot + Always Update Source Pose）→ 接起身時「先站起一瞬間」才播起身。
		if (UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
		{
			const FName Section = Anim->Montage_GetCurrentSection(HeavyGroundLoopMontage);
			if (Section != NAME_None)
			{
				Anim->Montage_SetNextSection(Section, Section, HeavyGroundLoopMontage);
			}
		}
	}

	World->GetTimerManager().SetTimer(HeavyPhaseTimerHandle, this, &AFightCharacterBase::EnterHeavyGetup,
		FMath::Max(0.05f, HeavyGroundLoopDuration), false);
}

void AFightCharacterBase::EnterHeavyGetup()
{
	UWorld* World = GetWorld();
	if (!World || HeavyHitPhase == EFightHeavyHitPhase::None)
	{
		return;
	}
	HeavyHitPhase = EFightHeavyHitPhase::Getup;

	// 起身一律無敵（確保安全起身）。
	SetInvincible(true);

	float Len = 0.f;
	if (HeavyGetupMontage)
	{
		Len = PlayAnimMontage(HeavyGetupMontage, HeavyHitReactPlayRate);
	}

	// 起身整段播完才恢復操作（不提前；起身全程無敵）。無 montage＝極短後直接結束。
	const float PhaseTime = (Len > 0.f) ? FMath::Max(0.05f, Len) : 0.05f;
	World->GetTimerManager().SetTimer(HeavyPhaseTimerHandle, this, &AFightCharacterBase::FinishHeavyHitReact, PhaseTime, false);
}

void AFightCharacterBase::FinishHeavyHitReact()
{
	ClearHitReactState();
}

void AFightCharacterBase::ClearHitReactState()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HeavyPhaseTimerHandle);
	}
	ClearHitReactCommit(); // 收掉禁止打斷窗（死亡 / 重受擊結束 / 被中斷都保證清掉，避免殘留擋住閃避）。
	HeavyHitPhase = EFightHeavyHitPhase::None;
	bHitReactLockMovement = false;

	// 還原 root motion 倍率、垂直吃除、Flying 模式、與「面向移動方向」（被中斷/死亡也保證還原，避免殘留影響之後移動/朝向）。
	SetAnimRootMotionTranslationScale(1.f);
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (UFightCharacterMovementComponent* FightCMC = Cast<UFightCharacterMovementComponent>(MoveComp))
		{
			FightCMC->bZeroVerticalRootMotion = false;
			FightCMC->HorizontalRootMotionScale = 1.f;
			FightCMC->ExtraKnockbackSpeed = 0.f; // 防呆：被中斷/死亡也清掉額外推進
		}
		// 飛出若切過 Flying（!bKnockbackHorizontalOnly）→ 還原走路（被中斷/死亡也保證還原，避免卡在 Flying）。
		if (!bKnockbackHorizontalOnly && MoveComp->MovementMode == MOVE_Flying)
		{
			MoveComp->SetMovementMode(MOVE_Walking);
		}
		if (bDidCacheHeavyOrient)
		{
			MoveComp->bOrientRotationToMovement = bCachedHeavyOrient;
		}
	}
	bDidCacheHeavyOrient = false;

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_KnockedDown, 0);
	}
	SetInvincible(false);
}

void AFightCharacterBase::SetInvincible(bool bInvincible)
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Invincible, bInvincible ? 1 : 0);
	}
}

void AFightCharacterBase::DebugApplyHitReact(EFightHitReactType ReactType, AActor* FakeInstigator)
{
	if (bIsDead)
	{
		return;
	}
	HandleDamaged(0.f, FakeInstigator, ReactType);
}

void AFightCharacterBase::ClearStagger()
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Staggered, 0);
	}
	// 硬直結束 → 一併確保禁止打斷窗也收掉（避免 commit 時間 > 硬直時間時，硬直已結束卻還擋著閃避）。
	ClearHitReactCommit();
}

void AFightCharacterBase::ApplyHitStop(float TimeDilation, float Duration)
{
	UWorld* World = GetWorld();
	if (!World || Duration <= 0.f)
	{
		return;
	}

	// 壓低自己的時間流速一瞬間（CustomTimeDilation 只影響本 actor：動畫/移動/Tick 同步變慢）。
	CustomTimeDilation = FMath::Max(0.f, TimeDilation);
	// 計時器走世界時間（不受本 actor CustomTimeDilation 影響）→ Duration 秒後可靠復原。重複命中會重置計時。
	World->GetTimerManager().SetTimer(HitStopTimerHandle, this, &AFightCharacterBase::ClearHitStop, Duration, false);
}

void AFightCharacterBase::ClearHitStop()
{
	CustomTimeDilation = 1.f;
}

UAnimMontage* AFightCharacterBase::SelectHitReactMontage(AActor* DamageInstigator) const
{
	if (HitReactMontages.Num() == 0)
	{
		return nullptr;
	}

	// 依攻擊者相對「受擊者朝向」分前/後/左/右（攻擊者在前方＝Front）。無攻擊者時預設 Front。
	EFightHitDir Dir = EFightHitDir::Front;
	if (DamageInstigator)
	{
		FVector ToAttacker = DamageInstigator->GetActorLocation() - GetActorLocation();
		ToAttacker.Z = 0.f;
		if (!ToAttacker.IsNearlyZero())
		{
			ToAttacker.Normalize();
			const float FwdDot = FVector::DotProduct(GetActorForwardVector(), ToAttacker);
			const float RightDot = FVector::DotProduct(GetActorRightVector(), ToAttacker);
			if (FMath::Abs(FwdDot) >= FMath::Abs(RightDot))
			{
				Dir = (FwdDot >= 0.f) ? EFightHitDir::Front : EFightHitDir::Back;
			}
			else
			{
				Dir = (RightDot >= 0.f) ? EFightHitDir::Right : EFightHitDir::Left;
			}
		}
	}

	// 對應方向 → 退回 Front → 再退回任一個有填的。
	if (const TObjectPtr<UAnimMontage>* Found = HitReactMontages.Find(Dir))
	{
		if (*Found) { return *Found; }
	}
	if (const TObjectPtr<UAnimMontage>* Front = HitReactMontages.Find(EFightHitDir::Front))
	{
		if (*Front) { return *Front; }
	}
	for (const TPair<EFightHitDir, TObjectPtr<UAnimMontage>>& Pair : HitReactMontages)
	{
		if (Pair.Value) { return Pair.Value; }
	}
	return nullptr;
}

void AFightCharacterBase::HandleDeath(AActor* Killer)
{
	if (bIsDead)
	{
		return;
	}
	bIsDead = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StaggerTimerHandle);
	}

	// 清掉重受擊倒地序列（計時 / KnockedDown / 無敵 / 移動鎖），避免死亡時序列殘留卡住屍體狀態。
	ClearHitReactState();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Dead, 1);
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Staggered, 0);
		AbilitySystemComponent->SetLooseGameplayTagCount(FightGameplayTags::State_Attacking, 0);
		AbilitySystemComponent->CancelAllAbilities();
	}

	// 動作鎖解除（移動/碰撞細節依「死亡有無 montage（用 root motion 位移）」分兩路處理）。
	SetActionMovementLocked(false);

	// 演出：有死亡動畫就播（可帶 root motion 位移），否則 ragdoll（需 mesh 有 Physics Asset）。
	if (DeathMontage)
	{
		// --- root motion 死亡：瞬間面對攻擊者 + 保持移動讓死亡 montage 的 root motion 帶位移（同擊飛邏輯）---
		// 瞬間面對攻擊者（SetActorRotation，無 Duration）：死亡 montage 的 root motion 即沿此朝向（往後仰倒＝往攻擊者反方向滑）。
		if (bDeathFacesAttacker && Killer)
		{
			FVector ToAttacker = Killer->GetActorLocation() - GetActorLocation();
			ToAttacker.Z = 0.f;
			if (!ToAttacker.IsNearlyZero())
			{
				SetActorRotation(FRotator(0.f, ToAttacker.Rotation().Yaw, 0.f));
			}
		}

		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->StopMovementImmediately();          // 清殘留速度，位移交給 root motion
			MoveComp->bOrientRotationToMovement = false;  // root motion 往後滑時別轉去面向移動方向（否則會背對攻擊者）；死亡不還原（重生重建）

			if (UFightCharacterMovementComponent* FightCMC = Cast<UFightCharacterMovementComponent>(MoveComp))
			{
				// 垂直處理同擊飛：true=只取水平位移、貼地滑（不沉地）；false=Flying 完整帶上下弧線。
				FightCMC->bZeroVerticalRootMotion = bDeathHorizontalOnly;
			}
			if (!bDeathHorizontalOnly)
			{
				MoveComp->SetMovementMode(MOVE_Flying);   // 帶垂直弧線的死亡 clip 用（Walking 套垂直 root motion 會壓進地板）
			}
			// ⚠️ 刻意「不」DisableMovement → root motion 才會生效帶位移（需求：死亡動畫有位移）。
		}

		// 屍體不擋 Boss：膠囊忽略 Pawn 通道，但仍與世界/地板碰撞（root motion 才能貼地滑、不穿地）。
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		}

		PlayAnimMontage(DeathMontage);

		// 排程「定格最後一幀」：在 montage 自然 blend-out 開始「之前」觸發（此時死亡 montage 仍滿權重）→ Pause + SetPosition 到末端
		//  → 持住死亡姿勢、不會混回站姿。觸發點扣掉 BlendOut 故與 montage 的 Blend Out 設定無關。FreezeDeathPose 定格後會 settle 移動。
		if (UWorld* World = GetWorld())
		{
			const float Len = DeathMontage->GetPlayLength();                  // rate 1 播放，montage 秒＝真實秒
			const float BlendOut = DeathMontage->BlendOut.GetBlendTime();     // 自然混出時間（秒）
			const float FreezeAt = FMath::Max(0.05f, Len - FMath::Max(0.08f, BlendOut + 0.03f));
			World->GetTimerManager().SetTimer(DeathFreezeTimerHandle, this, &AFightCharacterBase::FreezeDeathPose, FreezeAt, false);
		}
	}
	else if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		// --- ragdoll 死亡：關移動 + 膠囊關碰撞 + 物理倒地 ---
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->StopMovementImmediately();
			MoveComp->DisableMovement();
		}
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		MeshComp->SetCollisionProfileName(TEXT("Ragdoll"));
		MeshComp->SetSimulatePhysics(true);

		// ragdoll 沒有「動畫播完」的時點 → 用固定後援延遲直接觸發完成事件（給 Game Over / 勝利 UI）。
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(DeathFreezeTimerHandle, this, &AFightCharacterBase::FinishDeathSequence, 2.0f, false);
		}
	}

	OnDeath.Broadcast(Killer);
}

void AFightCharacterBase::FreezeDeathPose()
{
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (UAnimInstance* Anim = MeshComp->GetAnimInstance())
		{
			if (DeathMontage && Anim->Montage_IsPlaying(DeathMontage))
			{
				// 先暫停（停在滿權重，不再前進→不會觸發 blend-out 混回站姿），再把位置釘到末端＝定格最後一幀。
				Anim->Montage_Pause(DeathMontage);
				Anim->Montage_SetPosition(DeathMontage, FMath::Max(0.f, DeathMontage->GetPlayLength() - 0.001f));
			}
		}

		// ⚠️ 硬定格：直接暫停整個 mesh 的動畫評估，凍結在當下這幀（此刻死亡 montage 仍滿權重＝死亡姿勢）。
		//   這是「保證不回 Idle」的關鍵——Boss 的 locomotion 是 root-motion 驅動的獨立 AnimInstance（TickChase 每幀設 LocoState=Idle），
		//   光靠 montage pause 在某些 ABP 接法下底層 Idle 仍可能露出；bPauseAnims 直接停掉整個 mesh 評估＝任何角色都鐵定凍住死亡姿勢。
		MeshComp->bPauseAnims = true;
	}

	// 定格後 settle：root motion 滑行已停（montage 暫停），把移動關掉讓屍體停在原地、不因殘留速度/重力漂移。
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->DisableMovement();
	}

	// 死亡動畫播完 → 統一出口（玩家淡入 Game Over UI / Boss 淡入勝利畫面）。
	FinishDeathSequence();
}

void AFightCharacterBase::FinishDeathSequence()
{
	OnDeathAnimComplete();          // virtual：玩家覆寫 → 淡入 Game Over UI
	OnDeathAnimFinished.Broadcast(); // BlueprintAssignable：Boss 的 EncounterComponent 綁此 → 等死亡動畫播完才淡入勝利畫面
}
