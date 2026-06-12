// FightDemo — 八向閃避能力（GAS）
// 依玩家「當下按住」的移動輸入方向，就近吸附到 8 向之一，播放對應的 root-motion 閃避 Montage（位移由 root motion 帶）。
// 無方向輸入時預設「後撤步」(Back)。設計師在 GA_Dodge 子類別的 Class Defaults 指定 8 個方向的 Montage。
#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "AbilitySystem/FightGameplayAbility.h"
#include "FightDodgeAbility.generated.h"

class UAnimMontage;
class ACharacter;

/** 八向（相對「角色朝向」）。順序固定 F=0 起順時針，與 ActivateAbility 內的角度吸附一一對應，勿改順序。 */
UENUM(BlueprintType)
enum class EFightDodgeDir : uint8
{
	Forward      UMETA(DisplayName = "Forward 前"),
	ForwardRight UMETA(DisplayName = "ForwardRight 前右"),
	Right        UMETA(DisplayName = "Right 右"),
	BackRight    UMETA(DisplayName = "BackRight 後右"),
	Back         UMETA(DisplayName = "Back 後（後撤步預設）"),
	BackLeft     UMETA(DisplayName = "BackLeft 後左"),
	Left         UMETA(DisplayName = "Left 左"),
	ForwardLeft  UMETA(DisplayName = "ForwardLeft 前左")
};

/**
 * 八向閃避。輸入路徑已存在：AFightPlayerCharacter::OnDodge → TryActivateAbilitiesByTag(Ability.Dodge)。
 * 本能力的 AssetTags 已在建構子設為 Ability.Dodge（避免設計師漏填造成靜默失效）。
 * i-frame（State.Invincible）/ 耗體力 / 冷卻屬里程碑 4：之後在 GA_Dodge 指定 Cost / Cooldown GE 即自動生效（本能力已呼叫 CommitAbility）。
 */
UCLASS()
class FIGHTDEMO_API UFightDodgeAbility : public UFightGameplayAbility
{
	GENERATED_BODY()

public:
	UFightDodgeAbility();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// Roll-cancel：能力進行中再次按閃避會「重觸發」（引擎先 EndAbility 舊實例再 ActivateAbility）。
	// 這裡擋住「鎖窗內」的重觸發 —— 閃避起手 CancelWindowStart 秒內不可被新閃避取消（0=隨時可接）。
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
		FGameplayTagContainer* OptionalRelevantTags) const override;

	// 閃避體力完全由 C++（StaminaCost + AFightPlayerCharacter::SpendStamina）管，刻意「無視任何 GAS Cost GE」：
	// 防呆——即使設計師誤把 GE_CostStamina 指定到 GA_Dodge 的 Cost，也不會擋住「不足也能閃」(需求1) 或雙重扣體力。
	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo) const override;

	// 由 ANS_MeleeHitTrace 經角色（AFightCharacterBase::NotifyPerfectDodge）呼叫：嘗試「消費」本次閃避的完美閃避機會。
	// 回傳 true＝這次閃避第一次判定完美成功（之後同一次閃避再呼叫都回 false，避免一次閃避觸發多次獎勵）。
	bool TryConsumePerfectDodge();

protected:
	// --- 無敵幀（i-frames）---
	// 閃避起手後這段時間內持有 State.Invincible → 期間敵人攻擊命中不造成傷害（ANS_MeleeHitTrace 會檢查並略過）。
	// 由 C++ 直接管（不依賴 GE_Dodge_Invuln）；0 = 不給無敵幀。一般閃避動畫的無敵窗約 0.3~0.5s。
	UPROPERTY(EditDefaultsOnly, Category = "Dodge|PerfectDodge", meta = (ClampMin = "0.0"))
	float IFrameDuration = 0.4f;

	// --- 完美閃避窗 ---
	// 閃避起手後這段「更短」的時間內持有 State.PerfectDodge。若敵人攻擊在此窗內被無敵幀擋掉 → 判定完美閃避成功
	// （觸發殘影 + 慢動作 + OnPerfectDodge 事件）。應 ≤ IFrameDuration；越短越考驗 timing。0 = 不做完美閃避判定。
	UPROPERTY(EditDefaultsOnly, Category = "Dodge|PerfectDodge", meta = (ClampMin = "0.0"))
	float PerfectDodgeWindow = 0.2f;
	// 八向閃避 Montage：設計師在 GA_Dodge 的 Class Defaults 填 8 筆（Key 選方向、Value 指定對應 AM_Dodge_*）。
	// ⚠️ 每支 Montage 的 Slot 名稱務必是 DefaultSlot（與 ABP_Hero AnimGraph 的 Slot 節點一致），否則該方向會「無畫面也不位移」(靜默失效)。
	UPROPERTY(EditDefaultsOnly, Category = "Dodge")
	TMap<EFightDodgeDir, TObjectPtr<UAnimMontage>> DirectionMontages;

	// 移動輸入量低於此值視為「無方向輸入」→ 後撤步(Back)。
	UPROPERTY(EditDefaultsOnly, Category = "Dodge", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InputDeadzone = 0.1f;

	// 閃避 Montage 播放速率（>1 更俐落、<1 更慢）。
	UPROPERTY(EditDefaultsOnly, Category = "Dodge", meta = (ClampMin = "0.1"))
	float PlayRate = 1.f;

	// 閃避位移倍率：直接放大 montage 的 root motion 位移（1=動畫原樣、>1 更遠、<1 更近）。
	// 仍是「純 root motion 帶位移」，只是乘上倍率 → 你要的「RootMotion + 設定數值」。要明顯一點先試 1.5~2.0。
	UPROPERTY(EditDefaultsOnly, Category = "Dodge", meta = (ClampMin = "0.1"))
	float DodgeDistanceScale = 1.f;

	// Roll-cancel 取消鎖窗（秒）：閃避起手後這段時間內「不可」被下一次閃避取消接續。
	// 0 = 隨時可接（最靈活、但快速連點會頻繁重起看起來較亂）；想要更有節奏感／更耐看就設 0.15~0.3。
	UPROPERTY(EditDefaultsOnly, Category = "Dodge", meta = (ClampMin = "0.0"))
	float CancelWindowStart = 0.f;

	// 閃避消耗體力（由 C++ 直接扣，不用 GAS Cost GE）：即使體力不足也能閃（扣到 0、之後進疲勞）；
	// 疲勞（無法衝刺）時則無法閃避。0 = 不耗體力。⚠️ 別再給 GA_Dodge 指定 Cost GE，會雙重扣 + 擋住部分消耗。
	UPROPERTY(EditDefaultsOnly, Category = "Dodge", meta = (ClampMin = "0.0"))
	float StaminaCost = 20.f;

private:
	// PlayMontageAndWait 的四個結束事件（完成/混出/被打斷/被取消）全部導向結束能力。
	UFUNCTION()
	void OnDodgeMontageFinished();

	// 依輸入方向（相對角色朝向）就近吸附到 8 向；無輸入回 Back。
	EFightDodgeDir ComputeDodgeDirection(const ACharacter* Character) const;

	// 解除 State.Dodging（起步committed窗結束 / 閃避結束時呼叫）。
	void ClearDodgingTag();

	// 解除無敵幀 State.Invincible（IFrameTimer 到時 / EndAbility）。
	void ClearInvincibleTag();

	// 解除完美閃避窗 State.PerfectDodge（PerfectWindowTimer 到時 / EndAbility）。
	void ClearPerfectDodgeTag();

	// 起步committed窗計時：CancelWindowStart 秒內持有 State.Dodging（攻擊被擋、不可取消閃避 → 保住位移）。
	FTimerHandle DodgeCommitTimerHandle;

	// 無敵幀 / 完美閃避窗 的解除計時。
	FTimerHandle IFrameTimerHandle;
	FTimerHandle PerfectWindowTimerHandle;

	// 本次閃避的完美閃避是否已被消費（每次閃避只觸發一次獎勵）。ActivateAbility 重置為 false。
	bool bPerfectDodgeConsumed = false;

	// 閃避期間鎖朝向：暫存原始 bOrientRotationToMovement，於 EndAbility 復原。
	// ⚠️ bDidCacheOrient 旗標確保「被外部取消/硬直/死亡」時也會復原，否則角色會永久卡住無法轉向（無聲、無解）。
	bool bCachedOrientToMovement = false;
	bool bDidCacheOrient = false;

	// 本次閃避啟用時的世界時間（秒）；CanActivateAbility 用來判斷是否還在取消鎖窗內。
	float ActivationTimeSeconds = 0.f;
};
