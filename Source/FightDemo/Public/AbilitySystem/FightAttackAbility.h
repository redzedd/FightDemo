// FightDemo — 近戰攻擊能力（GAS）：多支獨立 Montage 串成的連段（combo）
// 設計（三個獨立 AM 版本）：
//   - 連段每一擊是一支「獨立 Montage」（AM_Attack_Light_1 / _2 / _3…），依序放進 ComboMontages 清單，不需切 Section。
//   - 每段時間軸：揮擊committed段（鎖移動、不可取消）→ ANS_ComboWindow（可接下一段/可取消）→ 收尾段。
//   - 命中幀的 ANS_MeleeHitTrace 負責掃描+套傷害。
// 連段 / 取消規則：
//   - 連段窗內按攻擊 → 接下一段（到最後一段繞回第一段＝循環）；揮擊committed段先按 = 預輸入緩衝，窗一開就接。
//   - 收尾段（窗已關）按攻擊 → 重起連段（從第 1 段）。
//   - 可取消狀態（窗開起算）下偵測到移動 / 跳躍 / 閃避 → 立刻結束攻擊切到該動作（角色端呼叫 CancelInto）。
// 啟用方式（刻意「類別＋型別屬性」而非 AssetTag）：避免 dodge 踩過的「BP 重新實例化掉 AssetTags → 靜默失效」雷。
#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "AbilitySystem/FightGameplayAbility.h"
#include "FightAttackAbility.generated.h"

class UAnimMontage;

/** 此攻擊對應哪個攻擊鍵；輸入路由用它分流（之後加重擊：做一個 AttackInput=Heavy 的子類別即可，免改程式）。 */
UENUM(BlueprintType)
enum class EFightAttackInput : uint8
{
	Light UMETA(DisplayName = "Light 輕攻擊"),
	Heavy UMETA(DisplayName = "Heavy 重攻擊")
};

/** 逐段 AutoFace 模式：每段揮擊「要不要轉向面對目標」。Default＝沿用整體 bFaceTarget。 */
UENUM(BlueprintType)
enum class EFightSegmentFace : uint8
{
	Default UMETA(DisplayName = "Default 用整體 bFaceTarget"),
	Face    UMETA(DisplayName = "Face 這段轉向目標"),
	NoFace  UMETA(DisplayName = "NoFace 這段不轉向（如旋轉/固定方向招）")
};

UCLASS()
class FIGHTDEMO_API UFightAttackAbility : public UFightGameplayAbility
{
	GENERATED_BODY()

public:
	UFightAttackAbility();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 空中不可發動攻擊（下墜中拒絕）。之後要做空中攻擊再放開此限制。
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	// 由 ANS_ComboWindow 在動畫時間軸上呼叫：開 / 關「可接下一段」的輸入窗。
	// FromMontage = 該 notify 所屬的 Montage；與 CurrentMontage 不符代表是「已被新段取代的舊段」延遲回呼 → 忽略
	//（被取代的舊段 montage 進 blend-out 後，其 NotifyEnd 會延遲到新段播放中才觸發，會誤設 bWindowClosed → 砍掉連段）。
	void OpenComboWindow(const UAnimMontage* FromMontage);
	void CloseComboWindow(const UAnimMontage* FromMontage);

	// 由角色輸入路由（TriggerAttack）在「能力進行中又按了攻擊」時呼叫：
	//   連段窗開 → 立即接下一段；揮擊committed段 → 緩衝（預輸入，窗一開就接）；收尾段（窗已關）→ 重起連段。
	void NotifyComboInputPressed();

	// 是否處於「可取消」狀態（連段窗一開起算，含收尾段）。供跳躍 / 閃避等「刻意按鍵」判斷是否可取消攻擊。
	bool IsCancelable() const { return bCancelable; }

	// 是否可被「移動」取消：只在收尾段（連段窗結束後）。連段窗開啟中按住移動不取消 → 可安心連段。
	bool IsMovementCancelable() const { return bWindowClosed; }

	// 由角色端呼叫：可取消狀態下玩家做了別的動作（移動 / 跳躍）→ 立刻結束攻擊切過去。
	void CancelInto();

	// 由 ANS_MeleeHitTrace 命中時呼叫：本段一旦打到人，就把該段剩下的播放速度由「揮空倍速」降回原速（impact 感）。
	// 每段只生效一次（bSegmentHitLanded 去重）；換段會重置回倍速。
	void NotifyHitLanded();

	// 由 ANS_MeleeHitTrace 的 NotifyBegin（命中窗一開）呼叫：若前搖正被「預告慢速」放慢中，於此刻精準還原回本段基礎速率。
	// 用 notify 的開始點（＝動畫剛好到命中幀）當還原時機，不靠計時器估算 → 不受 play rate / 全域慢動作影響、永遠對齊命中。
	// 非「預告慢速」狀態（bWindupSlowActive=false）＝no-op，故任何段的命中窗呼叫都安全。
	void OnWindupHitWindowReached();

	EFightAttackInput GetAttackInput() const { return AttackInput; }

protected:
	// 此能力對應的攻擊鍵。輸入路由依此找到要啟用的能力。
	UPROPERTY(EditDefaultsOnly, Category = "Attack")
	EFightAttackInput AttackInput = EFightAttackInput::Light;

	// 連段 Montage 清單：每一擊一支獨立 Montage，依序排（第1擊 / 第2擊 / 第3擊…）。
	// ⚠️ 每支 Montage 的 Slot 名稱務必是 DefaultSlot（與 ABP_Hero AnimGraph 的 Slot 節點一致），否則「無畫面、無位移」(靜默失效)。
	// ⚠️ 每支都要放 ANS_ComboWindow（含最後一支，才能循環接回第一段）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack")
	TArray<TObjectPtr<UAnimMontage>> ComboMontages;

	// Montage 基礎播放速率（>1 更俐落、<1 更慢）。打到人時的「原速」＝這個值。
	UPROPERTY(EditDefaultsOnly, Category = "Attack", meta = (ClampMin = "0.1"))
	float PlayRate = 1.f;

	// 揮空（還沒打到人）時的播放速率倍率：每段攻擊以 PlayRate × 此值播放，一旦命中就降回 PlayRate（原速）。
	// 1.0 = 關閉此功能（揮空與命中同速，預設；打擊頓挫改用命中 notify 的 hitstop）；>1 = 揮空倍速。
	UPROPERTY(EditDefaultsOnly, Category = "Attack", meta = (ClampMin = "0.1"))
	float MissPlayRateMultiplier = 1.f;

	// 【受擊硬直中可否發動攻擊】開啟後：即使正持有 State.Staggered（輕受擊硬直中）也能發動攻擊 → 攻擊立刻接管、打斷受擊動畫。
	// 用在 Boss：「只要要攻擊就馬上切到攻擊」，不會被連續受擊鎖死。預設 false → 玩家照舊「硬直中不能攻擊」（要反擊先過硬直 / 用閃避取消）。
	// ⚠️ 重受擊倒地（State.KnockedDown）仍一律擋住攻擊，不受此影響。
	UPROPERTY(EditDefaultsOnly, Category = "Attack")
	bool bCanActivateWhileStaggered = false;

	// --- 攻擊預告（telegraph）+ 前搖最短時間保證 ---
	// 開關：開啟後，**第一段攻擊**在「第一個 ANS_MeleeHitTrace（命中幀）」之前 TelegraphLeadTime 秒會廣播 OnAttackTelegraph
	//（設計師接全螢幕十字光等預告 VFX）；並保證「起手→命中」至少有 TelegraphLeadTime 秒（不足會放慢前搖補足）。
	// 預設關 → 玩家攻擊不受影響；要 Boss 出招有預告就在 GA_Boss_LightCombo 開啟。⚠️ 第一段 montage 必須有 ANS_MeleeHitTrace，否則此功能略過（會出 log）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Telegraph")
	bool bAttackTelegraph = false;

	// 【預告提前秒數】＝命中前多久出現預告（也＝前搖最短秒數，照需求兩者同一個值）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Telegraph", meta = (ClampMin = "0.0", EditCondition = "bAttackTelegraph"))
	float TelegraphLeadTime = 0.6f;

	// 前搖天生不足 TelegraphLeadTime 時，是否放慢前搖動畫補足到剛好 TelegraphLeadTime（命中幀回原速）。
	// true（預設，符合需求）＝動畫太快也保證有足夠預告時間；false＝只在前搖天生夠長時提前出預告、絕不放慢動畫。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Telegraph", meta = (EditCondition = "bAttackTelegraph"))
	bool bStretchWindupToLead = true;

	// 每段攻擊消耗體力（由 C++ 直接扣，與閃避同一套疲勞系統；不走 GAS Cost GE）。0 = 不耗（本里程碑預設）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float StaminaCost = 0.f;

	// AI 自動串連段：每段的連段窗一開就自動接下一段，不必靠輸入推進（給 Boss 等 AI 用；播完整套後停在最後一段）。
	// true → 一次啟用＝演完整套 ComboMontages（多段連擊）；false（預設）→ 玩家行為：靠 NotifyComboInputPressed 才接段。
	// ⚠️ 自動串接「不循環」（到最後一段就停、不繞回第一段），避免 AI 永遠揮不停。
	UPROPERTY(EditDefaultsOnly, Category = "Attack")
	bool bAutoAdvanceCombo = false;

	// --- 攻擊吸附（自動面對 + 衝向敵人）---
	// 開關：每段攻擊起手在範圍內找最佳敵人 → 面對它、依距離放大攻擊 montage 的前衝 root motion 衝過去。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap")
	bool bAttackSnap = true;

	// 是否轉向面對目標（AutoFace）的「整體預設」，每段揮擊都會做。逐段想個別開/關 → 用下面的 SegmentFaceModes 覆寫。
	//  - 玩家：只面對「貼身 snap 目標」（在 SnapMinRange 360° 或正面 cone 內）；沒 snap 目標就照玩家瞄準揮、不強制轉向（手動瞄準）。
	//  - 非玩家（Boss）：與 snap 解耦——即使 bAttackSnap 關 / 目標不在 cone 內，只要這段要 face 就會找最近敵人轉身面對（FindFaceTarget），確保每段可靠面對。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap")
	bool bFaceTarget = true;

	// 逐段 AutoFace 覆寫（index 對齊 ComboMontages）。留空＝每段都用 bFaceTarget。
	// 填了就逐段覆寫：Default＝用 bFaceTarget、Face＝這段一定轉向、NoFace＝這段不轉向（旋轉/固定方向招用）。
	// 範例：3 段、想第 1 段不轉、其餘照預設 → 填 [NoFace]（後面沒填的段自動 Default）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap")
	TArray<EFightSegmentFace> SegmentFaceModes;

	// AutoFace 平滑轉向速率（度/秒，僅玩家）。連段中敵人左右偏移時用此速率平滑轉向、不瞬間 snap。
	// 越大越快、越小越「重」；0 = 瞬間朝向（舊行為）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap", meta = (ClampMin = "0.0"))
	float SnapFaceTurnRate = 720.f;

	// AutoFace 追面時間窗（秒，僅玩家）。每段揮擊**只在開頭這段時間內**平滑追面，之後就停、不再追整段動畫。
	// 0 = 每段開頭瞬間朝向一次即停。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap", meta = (ClampMin = "0.0"))
	float SnapFaceDuration = 0.2f;

	// 只有「第一段」揮擊才貼身 warp 衝到敵人身旁；後續段只 AutoFace 面對敵人、用 montage 自身 root motion 位移（不再貼上）。
	// false = 舊行為（每段都會貼身）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap")
	bool bSnapFirstHitOnly = true;

	// 360° 偵測半徑（cm）：在此距離內、**任何方向**的敵人都會被吸附（自動轉向面對 + 貼上）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap", meta = (ClampMin = "0.0"))
	float SnapMinRange = 250.f;

	// 正面延伸偵測半徑（cm）：**前方（SnapFrontAngleDeg 內）**的敵人可吸附到此較遠距離——「正向面對會鎖定到更遠」。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap", meta = (ClampMin = "0.0"))
	float SnapMaxRange = 600.f;

	// 「正面」半角（度）：與角色正前方夾角 ≤ 此值才算正面、才享有 SnapMaxRange 的延伸距離。90 = 前方半圈都算正面。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float SnapFrontAngleDeg = 90.f;

	// 貼上後與敵人保持的距離（cm）。貼身終點 = 敵人位置往「我這側」退此距離（建議 ≥ 兩膠囊半徑和，避免重疊）。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap", meta = (ClampMin = "0.0"))
	float SnapStopDistance = 120.f;

	// 貼上所花時間（秒）：0.0~0.05 ≈ 瞬間貼上；0.1 左右像快速突進。位移期間以 sweep 碰撞、不穿過障礙/敵人。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap", meta = (ClampMin = "0.0"))
	float SnapWarpDuration = 0.08f;

	// 重新貼上的容差（cm）：與敵距離超過「SnapStopDistance + 此值」才會 warp。
	// 連段中小幅擊退不會每段重貼（避免一段段往前蹭）；只有真的被拉開才補貼。
	UPROPERTY(EditDefaultsOnly, Category = "Attack|Snap", meta = (ClampMin = "0.0"))
	float SnapReWarpSlack = 120.f;

private:
	// PlayMontageAndWait 的四個結束事件（完成 / 混出 / 被打斷 / 被取消）全部導向這裡。
	UFUNCTION()
	void OnAttackMontageFinished();

	// 換播到指定段（接段 / 重起共用）：重置該段狀態旗標、鎖移動、播該段 Montage。
	void GoToSegment(int32 Index);

	// 播放目前 ComboIndex 指到的那支連段 Montage（並重置該段的 window/cancelable 旗標、鎖移動）。
	void PlayComboMontage();

	// 接下一段：到最後一段會繞回第一段（連段循環）。
	void AdvanceCombo();

	// 鎖 / 解鎖角色移動輸入。
	void SetMovementLocked(bool bLocked);

	// 攻擊起手找最佳吸附目標（範圍內、視野內、最正對者；越正對吸附距離越遠）。無則回 nullptr。
	AActor* FindSnapTarget(const ACharacter* Character) const;

	// AutoFace 專用目標搜尋：範圍內最近的活著敵人，**不受 bAttackSnap / 正面 cone 限制**（轉向本來就可能要轉身）。無則回 nullptr。
	AActor* FindFaceTarget(const ACharacter* Character) const;

	// 解析「這段（ComboIndex）要不要 AutoFace」：SegmentFaceModes 有覆寫用它，否則用 bFaceTarget。
	bool ResolveSegmentFace(int32 Index) const;

	// 對目標做「自動面對 + 依距離放大前衝」，回傳要套到 montage 的 root motion 位移倍率（無目標回 1）。
	float ApplyAttackSnap(ACharacter* Character);

	// --- 攻擊預告 + 前搖慢速 ---
	// 在第一段播放後設定：找第一個命中幀時間 → 排程預告 + （必要時）放慢前搖。非第一段 / 未開啟 / 無命中幀 / 本次發動已預告過 → 不做事。
	void SetupTelegraphAndWindup();
	// 廣播預告事件（放慢情形起手即呼叫；天生夠長情形由 PollTelegraph 在動畫到達預告點時呼叫）。
	void FireTelegraph();
	// 天生夠長（未放慢）情形的預告輪詢：用「動畫實際位置」判斷是否到預告點（不靠世界計時器估算）→ 不受 hitstop / 慢動作影響。
	void PollTelegraph();
	// 清掉預告計時、重置慢速旗標（換段 / 結束時呼叫，避免殘留）。若中途被打斷時仍在放慢中，順手把速率還原。
	void ClearTelegraphState();
	// 掃描 Montage 的 Notifies，回傳「第一個 ANS_MeleeHitTrace」的開始時間（動畫秒數）；沒有則回 -1。
	float FindFirstMeleeHitTraceTime(const UAnimMontage* Montage) const;

	int32 ComboIndex = 0;
	bool bComboWindowOpen = false;   // 連段窗開啟中（窗內按攻擊＝接段）
	bool bComboInputBuffered = false; // 揮擊committed段的預輸入緩衝（窗一開消化）
	bool bWindowClosed = false;       // 本段連段窗已關閉（進入收尾段；此時按攻擊＝重起）
	bool bCancelable = false;         // 可取消狀態（窗開起算，含收尾段）：可被移動/跳躍/閃避取消
	bool bAdvancing = false;          // 換段同步空窗：忽略舊段被取代觸發的 finish / 窗關閉回呼
	bool bSegmentHitLanded = false;   // 本段是否已命中（命中後降回原速，每段重置；揮空倍速→命中原速用）

	// 最近一次請求播放的連段 Montage：finish 回呼用它判斷「是不是被新段取代的舊段」（被取代就忽略、不結束能力）。
	TWeakObjectPtr<UAnimMontage> CurrentMontage;

	// 預告輪詢計時（前搖天生夠長時，逐幀檢查動畫位置是否到預告點；放慢情形不用、起手即觸發）。
	FTimerHandle TelegraphTimerHandle;

	// 預告觸發的「動畫位置」門檻（秒）。PollTelegraph 在 CurrentMontage 位置 ≥ 此值時觸發預告。-1 = 未排程。
	float TelegraphFireAnimTime = -1.f;

	// 本次能力發動是否已觸發過預告：預告＝一次攻擊發動的「開場提示」，連段繞回第一段不重複閃。
	// 只在 ActivateAbility / EndAbility 重置（不在換段的 PlayComboMontage/ClearTelegraphState 重置，否則繞回會重觸發）。
	bool bTelegraphFiredThisActivation = false;

	// 前搖正被「預告慢速」放慢中：第一個命中幀的 NotifyBegin（OnWindupHitWindowReached）會把速率還原並清此旗標。
	bool bWindupSlowActive = false;
};
