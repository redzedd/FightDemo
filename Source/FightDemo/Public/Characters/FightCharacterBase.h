// FightDemo — 角色基底（玩家與 Boss 共用）：持有 ASC + AttributeSet，授予預設能力與初始化效果
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "Engine/TimerHandle.h"
#include "AbilitySystem/FightCombatTypes.h"
#include "FightCharacterBase.generated.h"

class UFightAbilitySystemComponent;
class UCombatAttributeSet;
class UFightAttackAbility;
class UFightDodgeAbility;
class UFightAfterImageComponent;
class UGameplayAbility;
class UGameplayEffect;
class UAnimMontage;
struct FOnAttributeChangeData;

// 屬性變動事件：傳出新值與最大值，UI 可直接綁定。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFightOnAttributeChanged, float, NewValue, float, MaxValue);

// 受擊事件：傳出本次傷害值與攻擊者（UI 可做傷害數字 / 受擊提示）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFightOnDamaged, float, DamageAmount, AActor*, DamageInstigator);

// 死亡事件：傳出擊殺者（可能為 null）。設計師可在 BP 綁定做勝負流程。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FFightOnDeath, AActor*, Killer);

// 完美閃避成功事件：傳出被閃掉的攻擊者。設計師可在 BP 綁定接音效 / 特效 / UI 提示（殘影與慢動作 C++ 已自動處理）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FFightOnPerfectDodge, AActor*, Attacker);

// 死亡演出「完成」事件（死亡 montage 定格 / ragdoll 後援延遲到時）。與 OnDeath（死亡「當下」即廣播）不同：此事件等死亡動畫播完才觸發。
// Boss 的 EncounterComponent 綁這個來「等死亡動畫播完再淡入勝利畫面」。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FFightOnDeathAnimFinished);

// 攻擊預告事件：第一段攻擊「命中前 LeadTime 秒」觸發一次。設計師在 BP 綁定接「全螢幕十字光」等預告 VFX。
//   Attacker = 出招者（自己）；LeadTime = 距離命中還有幾秒（讓 VFX 可在命中當下到達高潮）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFightOnAttackTelegraph, AActor*, Attacker, float, LeadTime);

/** 受擊方向（攻擊者相對「受擊者朝向」的方位）：用來選四向受擊動畫。 */
UENUM(BlueprintType)
enum class EFightHitDir : uint8
{
	Front UMETA(DisplayName = "Front 前（從前方被打）"),
	Back  UMETA(DisplayName = "Back 後"),
	Left  UMETA(DisplayName = "Left 左"),
	Right UMETA(DisplayName = "Right 右")
};

/** 重受擊倒地序列的階段（純 C++ timer 狀態機；非 UENUM）。 */
enum class EFightHeavyHitPhase : uint8
{
	None,       // 不在重受擊中
	Knockback,  // 飛出倒地（位移＝飛出 montage 的 root motion × HeavyKnockbackScale）
	GroundLoop, // 倒地 Loop（躺地、可選無敵）
	Getup       // 起身（必無敵）
};

/**
 * 角色基底。單機 Demo，ASC 直接掛在 Character 上（非 PlayerState）。
 * DefaultAbilities / DefaultEffects 由設計師在 Blueprint 子類別的 Class Defaults 填寫。
 */
UCLASS(Abstract)
class FIGHTDEMO_API AFightCharacterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AFightCharacterBase(const FObjectInitializer& ObjectInitializer);

	//~ IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UCombatAttributeSet* GetCombatAttributeSet() const { return AttributeSet; }

	// 目前「進行中」的近戰攻擊能力（沒有則回 null）。供攻擊輸入路由（接連段）與 ANS_ComboWindow 取用。
	UFightAttackAbility* GetActiveAttackAbility() const;

	// 目前「進行中」的閃避能力（沒有則回 null）。供完美閃避偵測。
	UFightDodgeAbility* GetActiveDodgeAbility() const;

	// 由 ANS_MeleeHitTrace 在「攻擊命中一個處於完美閃避窗的目標」時呼叫：若本次閃避尚未觸發過 → 觸發完美閃避獎勵
	//（殘影 + 慢動作 + OnPerfectDodge 廣播）。Attacker = 被閃掉的攻擊者。
	void NotifyPerfectDodge(AActor* Attacker);

	// debug：把目前的無敵幀 / 完美閃避窗畫在場景（bDebugDodgeWindows 開時）。由子類別在 Tick 呼叫（玩家已接）。
	void DrawDodgeWindowDebug() const;

	// 完美閃避成功事件（接音效 / 特效 / UI）。殘影與慢動作 C++ 已自動處理。
	UPROPERTY(BlueprintAssignable, Category = "Combat")
	FFightOnPerfectDodge OnPerfectDodge;

	// 攻擊預告事件（接「全螢幕十字光」等預告 VFX）。由 UFightAttackAbility 在命中前 LeadTime 秒呼叫 NotifyAttackTelegraph 廣播。
	UPROPERTY(BlueprintAssignable, Category = "Combat")
	FFightOnAttackTelegraph OnAttackTelegraph;

	// 由 UFightAttackAbility 在預告時機呼叫：廣播 OnAttackTelegraph（Attacker = 自己）。
	void NotifyAttackTelegraph(float LeadTime);

	// 攻擊期間鎖住移動輸入（避免被平移帶走 / 因朝向移動而轉向）。基底為 no-op；玩家角色覆寫實作。
	virtual void SetActionMovementLocked(bool bLocked) {}

	// 受擊演出「開始」時呼叫一次（輕/重受擊皆會）。基底為 no-op；玩家覆寫以取消進行中的跳躍前搖（避免前搖中被打斷仍起跳）。
	virtual void OnHitReactBegin() {}

	// 受擊（重受擊倒地序列）期間是否鎖移動輸入。玩家 Move() 讀此值＝不 AddMovementInput。
	// ⚠️ 刻意與攻擊的 SetActionMovementLocked 分開兩個獨立旗標：攻擊被受擊打斷時，攻擊 EndAbility 的延遲回呼會把
	//    攻擊那條鎖解開（SetActionMovementLocked(false)）；若共用同一旗標會誤解掉受擊的鎖（巢狀解鎖競態）。獨立旗標免疫。
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsHitReactMovementLocked() const { return bHitReactLockMovement; }

	// 是否正處於重受擊「飛出」階段。供 ANS_MeleeHitTrace 命中時判斷「被擊飛的目標不套 hitstop」。
	bool IsInKnockbackPhase() const { return HeavyHitPhase == EFightHeavyHitPhase::Knockback; }

	// 是否正在受擊中（輕受擊 State.Staggered 或 重受擊倒地序列）。供玩家輸入端擋住「受擊時跳躍」等動作。
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsInHitReact() const;

	// 由攻擊能力在「攻擊發動」時呼叫：清掉殘留的輕受擊硬直（Staggered + 禁止打斷窗 + 計時），讓攻擊乾淨接管（攻擊 montage 也會蓋掉受擊 montage）。
	// 只清「輕受擊」；重受擊倒地(State.KnockedDown)不在此清（攻擊本來就被 KnockedDown 擋住、不會在倒地時發動）。
	void CancelLightHitReactForAction();

	// 是否已死亡。
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsDead() const { return bIsDead; }

	// 測試用：直接對自己觸發一次受擊演出（不扣血），方便調輕/重受擊手感而不必真的被 Boss 打。
	// Instigator 留空＝以「自己後方」當來向（飛出方向＝正前方反向）。
	UFUNCTION(BlueprintCallable, Category = "Debug")
	void DebugApplyHitReact(EFightHitReactType ReactType, AActor* FakeInstigator = nullptr);

	// 命中頓挫（hitstop）：把「自己」的 CustomTimeDilation 壓到 TimeDilation 一瞬間（Duration 秒），時間到自動復原。
	// 由 ANS_MeleeHitTrace 命中時對攻擊者與被擊中者各呼叫一次 → 雙方同時定格一下＝打擊頓挫感。可重用（Boss 之後也能用）。
	void ApplyHitStop(float TimeDilation, float Duration);

	// 受擊處理：依 ReactType 播「輕受擊（小硬直）」或「重受擊（擊飛倒地序列）」。由 AttributeSet 在實際扣血後呼叫。
	// ReactType 由攻擊 notify 帶入；重受擊需受擊方有填 HeavyHitReactMontage，否則自動退回輕受擊。
	virtual void HandleDamaged(float DamageAmount, AActor* DamageInstigator, EFightHitReactType ReactType = EFightHitReactType::Light);

	// 死亡處理：取消能力、停止移動、關碰撞、播死亡動畫或 ragdoll。由血量歸零時觸發。
	virtual void HandleDeath(AActor* Killer);

	// 由 CombatAttributeSet 在「扣血之前」快取本次傷害的攻擊者：因為 SetHealth 會同步觸發 HandleHealthChanged → 偵測歸零 →
	// HandleDeath，而該路徑拿不到攻擊者；先快取在此，HandleDeath 就能用它「面對攻擊者」播死亡動畫。
	void SetPendingDamageInstigator(AActor* InInstigator) { PendingDamageInstigator = InInstigator; }

	// 死亡演出結束（死亡 montage 定格 / ragdoll 後援延遲到時）時呼叫一次。基底 no-op；玩家覆寫以淡入 Game Over UI。
	virtual void OnDeathAnimComplete() {}

	// 受擊事件（UI / 表演可綁定）。
	UPROPERTY(BlueprintAssignable, Category = "Combat")
	FFightOnDamaged OnDamaged;

	// 死亡事件（死亡「當下」即廣播；勝負流程 / Boss 血條淡出綁這裡）。
	UPROPERTY(BlueprintAssignable, Category = "Combat")
	FFightOnDeath OnDeath;

	// 死亡演出「完成」事件（死亡動畫定格 / ragdoll 延遲後）。要「等死亡動畫播完」才做的事綁這裡（如 Boss 勝利畫面）。
	UPROPERTY(BlueprintAssignable, Category = "Combat")
	FFightOnDeathAnimFinished OnDeathAnimFinished;

	// --- UI 用：屬性存取與事件 ---
	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetHealth() const;

	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetMaxHealth() const;

	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetHealthPercent() const;

	// 血量變動事件（UI 可綁定；目前 HUD 也可用輪詢式 Percent 綁定）
	UPROPERTY(BlueprintAssignable, Category = "Attributes")
	FFightOnAttributeChanged OnHealthChanged;

	// 測試用：直接增減血量（正=回血、負=扣血），方便還沒有戰鬥時驗證 UI
	UFUNCTION(BlueprintCallable, Category = "Debug")
	void DebugApplyHealthDelta(float Delta);

	// --- 體力 Stamina ---
	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetStamina() const;

	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetMaxStamina() const;

	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetStaminaPercent() const;

	UPROPERTY(BlueprintAssignable, Category = "Attributes")
	FFightOnAttributeChanged OnStaminaChanged;

	UFUNCTION(BlueprintCallable, Category = "Debug")
	void DebugApplyStaminaDelta(float Delta);

	// --- 架勢 Poise ---
	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetPoise() const;

	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetMaxPoise() const;

	UFUNCTION(BlueprintPure, Category = "Attributes")
	float GetPoisePercent() const;

	UPROPERTY(BlueprintAssignable, Category = "Attributes")
	FFightOnAttributeChanged OnPoiseChanged;

	UFUNCTION(BlueprintCallable, Category = "Debug")
	void DebugApplyPoiseDelta(float Delta);

protected:
	virtual void BeginPlay() override;
	// 安全網：角色在慢動作期間被銷毀時，復原全域時間倍率（否則整場遊戲卡在慢動作）。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void InitAbilityActorInfo();
	void GrantDefaultAbilities();
	void ApplyDefaultEffects();

	// 死亡 montage 接近結尾時把它「定格在最後一幀」：Pause 凍結位置 + SetPosition 到末端 + bPauseAnims 硬定格 mesh，
	// 持住死亡姿勢不混回站姿（DeathFreezeTimerHandle 到時呼叫）。最後呼叫 FinishDeathSequence()。
	void FreezeDeathPose();

	// 死亡演出完成的統一出口：呼叫 virtual OnDeathAnimComplete()（玩家→Game Over UI）+ 廣播 OnDeathAnimFinished（Boss→勝利畫面）。
	// 由 FreezeDeathPose（有死亡 montage）與 ragdoll 後援計時器共用。
	void FinishDeathSequence();

	// 解除受擊硬直（StaggerTimerHandle 到時呼叫）。
	void ClearStagger();

	// 解除輕受擊「禁止打斷窗」(State.HitReactCommitted)（HitReactCommitTimerHandle 到時 / 受擊結束 / 升級重受擊 / 死亡時呼叫）。
	void ClearHitReactCommit();

	// --- 重受擊倒地序列（純 C++ timer 狀態機：飛出→倒地Loop→起身）---
	// 開始重受擊：取消進行中能力、面向攻擊者、算好擊飛方向、播飛出 montage、鎖移動上 State.KnockedDown，並排程下一階段。
	void StartHeavyHitReact(AActor* DamageInstigator);
	// 飛出 montage「開始混出」時觸發（Montage_SetBlendingOutDelegate）：在飛出 weight 還滿的那一刻播倒地 Loop →
	// 把飛出的混出目標從站姿(locomotion source)導向倒地 Loop＝乾淨 cross-fade、不露站姿（精準同步、不靠 timer 估算差一幀）。
	void OnKnockbackBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	// 進入倒地 Loop（HeavyPhaseTimer 從飛出階段到時呼叫）。
	void EnterHeavyGroundLoop();
	// 進入起身（HeavyPhaseTimer 從倒地階段到時呼叫）。
	void EnterHeavyGetup();
	// 結束重受擊：清 tag / 解移動鎖 / 收計時，玩家恢復操作（起身 montage 播完呼叫）。
	void FinishHeavyHitReact();
	// 清掉所有受擊（含重受擊）狀態：tag、移動鎖、計時。死亡 / 結束時呼叫，避免殘留卡死。
	void ClearHitReactState();
	// 設定無敵幀 tag（重受擊倒地/起身用）：bInvincible 決定上(1)或下(0)。
	void SetInvincible(bool bInvincible);

	// 命中頓挫結束 → 把 CustomTimeDilation 復原為 1（HitStopTimerHandle 到時呼叫）。
	void ClearHitStop();

	// 完美閃避獎勵：觸發殘影 + 慢動作 + 廣播 OnPerfectDodge。由 NotifyPerfectDodge 在確認消費成功後呼叫。
	void TriggerPerfectDodgeReward(AActor* Attacker);

	// 慢動作結束 → 全域時間倍率復原為 1（SlowMoTimerHandle 到時呼叫）。
	void ClearSlowMotion();

	// 依攻擊者方位選四向受擊 montage（找不到精準方向退回 Front，再退回任一個）。
	UAnimMontage* SelectHitReactMontage(AActor* DamageInstigator) const;

	// --- 受擊 / 死亡演出（設計師在 BP 子類別指定）---
	// 四向受擊動畫：依「攻擊者相對受擊者朝向」的方位選播（前/後/左/右）。播在 DefaultSlot，會打斷自己正在攻擊的 Montage。
	// 設計師填 4 筆（Key 選方向、Value 指定對應受擊 montage）。可留空 = 不播、只給短硬直；只填 Front 也會被其他方向當後援。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact")
	TMap<EFightHitDir, TObjectPtr<UAnimMontage>> HitReactMontages;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact", meta = (ClampMin = "0.1"))
	float HitReactPlayRate = 1.f;

	// 沒有受擊動畫時的預設硬直時間（秒）。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact", meta = (ClampMin = "0.0"))
	float DefaultStaggerTime = 0.25f;

	// 【輕受擊硬直時間】動畫「播放到此比例」就解除硬直（State.Staggered）＝可再操作（攻擊/取消移動）。
	// 1.0 = 播完才可操作（舊行為）；0.6 ≈ 動畫播六成就能反擊。閃避只在「禁止打斷窗」過後才能打斷輕受擊（見下）。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float LightStaggerRatio = 0.7f;

	// 【受擊禁止打斷窗（秒）】輕受擊起手這段時間內「連閃避都不能取消受擊」(State.HitReactCommitted)；窗過後閃避才可打斷受擊。
	// 0 = 沒有禁止窗（閃避隨時可打斷，舊行為）；0.1~0.2 給受擊一點「定身感」、避免一挨打就瞬間閃掉。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact", meta = (ClampMin = "0.0"))
	float HitReactUninterruptibleTime = 0.15f;

	// 【攻擊中超級霸體】開啟後：角色「正在攻擊」(State.Attacking)期間被打到 → 照樣受傷，但**不播受擊動畫、不硬直、不打斷攻擊**（攻擊霸體）。
	// 用在 Boss：連續挨打不會卡在受擊循環無法出手；移動/待機時被打到仍正常受擊（霸體只在攻擊中生效）。預設 false → 玩家不受影響。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact")
	bool bHyperArmorWhileAttacking = false;

	// --- 重受擊（擊飛倒地序列）：飛出倒地 → 倒地Loop → 起身。設計師在 BP 子類別填 3 支 montage ---
	// ⚠️ 留空 HeavyHitReactMontage ＝此角色「不做重受擊」，重受擊攻擊會自動退回輕受擊（Boss 預設即如此，行為不變）。
	// 飛出倒地（一次性）。⚠️ Slot 必為 DefaultSlot；來源序列 Enable Root Motion 須 = ON（位移＝其 root motion × HeavyKnockbackScale）。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy")
	TObjectPtr<UAnimMontage> HeavyHitReactMontage;

	// 倒地 Loop（躺地）。⚠️ 此 montage 要在 Montage 編輯器把它的 Section 設成「循環到自己」才會躺滿整個 HeavyGroundLoopDuration。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy")
	TObjectPtr<UAnimMontage> HeavyGroundLoopMontage;

	// 起身（一次性）。播完玩家恢復操作。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy")
	TObjectPtr<UAnimMontage> HeavyGetupMontage;

	// 重受擊三支 montage 的播放速率。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy", meta = (ClampMin = "0.1"))
	float HeavyHitReactPlayRate = 1.f;

	// 【飛出距離倍率】重受擊飛出的「水平距離」＝飛出 montage 的 root motion 水平位移 × 此倍率（1=動畫原樣、>1 更遠、<1 更近）。
	// ⚠️ 只放大「距離(水平 X/Y)」、**不放大「高度(Z)」**（飛多高維持動畫原值）——由 UFightCharacterMovementComponent 只縮放水平分量。
	// ⚠️ 飛出 montage 來源序列的 Enable Root Motion 須 = ON。角色起手先面對攻擊者，故 clip 若是「往後仰倒」就往攻擊者反方向飛。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy", meta = (ClampMin = "0.0"))
	float HeavyKnockbackScale = 1.5f;

	// 飛出垂直處理：
	//  true  = 只取「水平」位移：把飛出 root motion 的垂直(Z)分量吃掉 → 角色貼地往後滑、不會浮空（飛出 clip 無垂直 / 想要純水平擊退用）。
	//  false = 保留完整 root motion，且飛出期間切「Flying」移動模式 → 「飛天再落地」的上下弧線完整播放、capsule sweep 卡在地板不穿地
	//          （⚠️ 帶垂直弧線的飛出 clip 一定要設 false；用 Walking 模式套垂直 root motion 會把角色壓進地板）。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy")
	bool bKnockbackHorizontalOnly = true;

	// 【飛出→倒地 Loop 交棒提前秒數】倒地 Loop 在「飛出 montage 結束前這麼久」就接手播放。
	// ⚠️ 這是修「飛出→倒地之間閃一下站姿(Idle)」的關鍵：趁飛出 montage **還在滿權重**時就讓倒地 Loop 接手 →
	//   montage 直接 A→B crossfade、不會先混回 locomotion 站姿露餡（等飛出自然混出才接＝已開始淡向站姿就來不及）。
	//   實際提前量＝max(此值, 飛出 montage 的 Blend Out 時間)。0.1~0.15 通常剛好；太大會把飛出尾段切掉、飛出距離變短。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy", meta = (ClampMin = "0.0"))
	float HeavyKnockbackCrossfadeLead = 0.12f;

	// 【倒地 Loop 秒數】躺在地上播倒地 Loop 的時間（秒）；到時自動起身。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy", meta = (ClampMin = "0.0"))
	float HeavyGroundLoopDuration = 2.f;

	// 倒地 Loop 期間是否無敵（方便調整：開＝躺地時安全、關＝躺地可被追打）。起身階段一律無敵（不受此影響）。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact|Heavy")
	bool bGroundLoopInvincible = true;

	// 死亡動畫（留空 = 改用 ragdoll 物理倒地，需 mesh 有 Physics Asset）。
	// ⚠️ 想要死亡有位移（往後仰倒滑）→ 來源序列 Enable Root Motion=ON、Slot=DefaultSlot；最後一幀＝想定格的姿勢。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Death")
	TObjectPtr<UAnimMontage> DeathMontage;

	// 死亡時「瞬間面對攻擊者」再播死亡動畫（無 Duration 的瞬轉，同擊飛）。死亡 montage 的 root motion 即沿此朝向（往後仰倒＝往攻擊者反方向滑）。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Death")
	bool bDeathFacesAttacker = true;

	// 死亡 montage 的垂直 root motion 處理（同擊飛的 bKnockbackHorizontalOnly）：
	//  true（預設）＝只取水平位移、貼地滑（不沉入地板）；false＝飛出期間切 Flying 完整帶「往上再落地」弧線。
	// ⚠️ 死亡會「保持移動啟用」讓 root motion 帶位移（不像舊版 DisableMovement）；來源序列須 Enable Root Motion=ON。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Death")
	bool bDeathHorizontalOnly = true;

	// --- 完美閃避獎勵（慢動作；殘影參數在 AfterImageComponent 的 Details）---
	// 完美閃避成功是否觸發全域慢動作。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|PerfectDodge")
	bool bPerfectDodgeSlowMo = true;

	// 慢動作的全域時間倍率（0~1）：越小越慢。0.3 ≈ 明顯子彈時間；0.6 ≈ 輕微。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|PerfectDodge", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float PerfectDodgeSlowMoScale = 0.35f;

	// 慢動作持續時間（真實秒數）。內部計時已換算成「遊戲時間」抵銷 dilation，使實際持續這麼久。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|PerfectDodge", meta = (ClampMin = "0.0"))
	float PerfectDodgeSlowMoDuration = 0.35f;

	// 殘影元件：完美閃避成功時 TriggerAfterImage()。所有角色都有（玩家會閃避；Boss 等之後可重用）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|PerfectDodge")
	TObjectPtr<UFightAfterImageComponent> AfterImageComponent;

	// debug：PIE 中把「無敵幀 / 完美閃避窗」畫在角色身上 —— 有 State.PerfectDodge＝金色膠囊「PERFECT WINDOW」、
	// 只有 State.Invincible＝青色膠囊「INVINCIBLE」+ 螢幕文字。方便調 IFrameDuration / PerfectDodgeWindow 的 timing。
	UPROPERTY(EditAnywhere, Category = "Combat|PerfectDodge")
	bool bDebugDodgeWindows = false;

	void BindAttributeDelegates();
	void HandleHealthChanged(const FOnAttributeChangeData& Data);
	void HandleMaxHealthChanged(const FOnAttributeChangeData& Data);
	void HandleStaminaChanged(const FOnAttributeChangeData& Data);
	void HandleMaxStaminaChanged(const FOnAttributeChangeData& Data);
	void HandlePoiseChanged(const FOnAttributeChangeData& Data);
	void HandleMaxPoiseChanged(const FOnAttributeChangeData& Data);

	UPROPERTY(VisibleAnywhere, Category = "GAS")
	TObjectPtr<UFightAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, Category = "GAS")
	TObjectPtr<UCombatAttributeSet> AttributeSet;

	// 角色生成時授予的能力（設計師填：GA_Attack_Light、GA_Dodge…）
	UPROPERTY(EditDefaultsOnly, Category = "GAS")
	TArray<TSubclassOf<UGameplayAbility>> DefaultAbilities;

	// 角色生成時套用一次的效果（設計師填：GE_InitStats 初始化數值）
	UPROPERTY(EditDefaultsOnly, Category = "GAS")
	TArray<TSubclassOf<UGameplayEffect>> DefaultEffects;

private:
	bool bIsDead = false;

	// 本次傷害的攻擊者快取（扣血前由 CombatAttributeSet 設）：供「血量歸零→HandleDeath」面對攻擊者用（死亡路徑拿不到攻擊者）。
	TWeakObjectPtr<AActor> PendingDamageInstigator;

	// 受擊硬直解除計時。
	FTimerHandle StaggerTimerHandle;

	// 輕受擊「禁止打斷窗」解除計時（State.HitReactCommitted）。
	FTimerHandle HitReactCommitTimerHandle;

	// 死亡演出計時：死亡 montage 接近結尾→定格最後一幀（FreezeDeathPose）；ragdoll 則後援延遲後直接觸發完成事件。
	FTimerHandle DeathFreezeTimerHandle;

	// --- 重受擊倒地序列狀態 ---
	// 目前階段（None=不在重受擊）。
	EFightHeavyHitPhase HeavyHitPhase = EFightHeavyHitPhase::None;
	// 階段推進計時（飛出→倒地→起身→結束）。
	FTimerHandle HeavyPhaseTimerHandle;
	// 受擊（重受擊序列）期間鎖移動（玩家 Move() 讀；與攻擊的鎖分開、免巢狀解鎖競態）。
	bool bHitReactLockMovement = false;
	// 重受擊期間關閉「面向移動方向」（否則 root motion 往後飛時角色會轉去面向後方、背對攻擊者）；快取原值、結束還原。
	// bDidCacheHeavyOrient 確保被中斷/死亡時也還原（同 dodge 的防呆）。
	bool bCachedHeavyOrient = true;
	bool bDidCacheHeavyOrient = false;

	// 命中頓挫（hitstop）復原計時。
	FTimerHandle HitStopTimerHandle;

	// 完美閃避慢動作復原計時。
	FTimerHandle SlowMoTimerHandle;

	// 是否由本角色觸發的慢動作仍在進行（EndPlay 安全網用：被銷毀時才知道要不要復原全域時間倍率）。
	bool bSlowMoActive = false;
};
