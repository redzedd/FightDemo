// FightDemo — Boss 角色基底（雙階段戰鬥）。
// 追擊行為：root motion 驅動的「玩家相對保持間距」locomotion —— 永遠面向玩家、靠距離選走/跑、近距離前後喬位。
//   ⚠️ 刻意不走 NavMesh/MoveTo：MoveTo 無法「面向玩家同時後退」。移動全是相對玩家算（不繞障礙；開闊競技場適用）。
#pragma once

#include "CoreMinimal.h"
#include "Characters/FightCharacterBase.h"
#include "FightBossCharacter.generated.h"

class UFightBossEncounterComponent;

/** Boss locomotion 狀態（root motion 方向 clip）：對應 ABP_Boss 的 Blend Poses by Enum。 */
UENUM(BlueprintType)
enum class EFightBossLocoState : uint8
{
	Idle         UMETA(DisplayName = "Idle 待機"),
	WalkForward  UMETA(DisplayName = "Walk Forward 向前走"),
	WalkBackward UMETA(DisplayName = "Walk Backward 向後走"),
	Run          UMETA(DisplayName = "Run 向前跑")
};

UCLASS()
class FIGHTDEMO_API AFightBossCharacter : public AFightCharacterBase
{
	GENERATED_BODY()

public:
	AFightBossCharacter(const FObjectInitializer& ObjectInitializer);

	// 開場演出元件（建構子自動建立；參數在 BP_BossCharacter 的 EncounterComponent Details 調）。
	UFightBossEncounterComponent* GetEncounterComponent() const { return EncounterComponent; }

	// 目前 locomotion 狀態（root motion 方向 clip）。供 UFightBossAnimInstance / ABP_Boss 的 Blend Poses by Enum。
	UFUNCTION(BlueprintPure, Category = "AI")
	EFightBossLocoState GetLocoState() const { return LocoState; }

	// 是否在移動（狀態非 Idle）。需要單一 bool 的場合用。
	UFUNCTION(BlueprintPure, Category = "AI")
	bool IsChaseMoving() const { return LocoState != EFightBossLocoState::Idle; }

	// 是否正在「動作中」（攻擊 / 受擊硬直）→ 追擊暫停、交給該 montage 主宰。
	// 供 UFightBossAnimInstance 在攻擊中強制 Idle 底層 locomotion（避免收尾 Stop clip 的 root motion 與攻擊 montage 疊加）。
	UFUNCTION(BlueprintPure, Category = "AI")
	bool IsActionBusy() const { return bActionBusy; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// 開場演出 / 戰鬥流程：被關卡的 EncounterTrigger 觸發後跑整段開場。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<UFightBossEncounterComponent> EncounterComponent;

	// --- 追擊行為參數（玩家相對保持間距；Details 可調）---
	// 距離 > 此值 → 跑步逼近；< WalkStartRange → 切走路（兩者之間遲滯保持現步態，不走跑亂跳）。≈「中距離」。
	UPROPERTY(EditAnywhere, Category = "AI|Chase", meta = (ClampMin = "0.0"))
	float RunStartRange = 500.f;

	// 距離 < 此值 → 從跑步切成走路。≈「近距離」。須 < RunStartRange 才有遲滯。
	UPROPERTY(EditAnywhere, Category = "AI|Chase", meta = (ClampMin = "0.0"))
	float WalkStartRange = 350.f;

	// 走路保持間距：距離 > 此值 → 向前走（逼近）。
	UPROPERTY(EditAnywhere, Category = "AI|Chase", meta = (ClampMin = "0.0"))
	float AdvanceRange = 230.f;

	// 走路保持間距：距離 < 此值 → 向後走（拉開）。[RetreatRange, AdvanceRange] 之間＝甜蜜區(Idle)；做窄一點就幾乎不 Idle。
	UPROPERTY(EditAnywhere, Category = "AI|Chase", meta = (ClampMin = "0.0"))
	float RetreatRange = 170.f;

	// 轉向玩家速率（度/秒，Yaw）。越大轉越快、越小越「重」。0 = 瞬轉。
	UPROPERTY(EditAnywhere, Category = "AI|Chase", meta = (ClampMin = "0.0"))
	float RotationRateYaw = 360.f;

	// debug：略過開場演出、一進遊戲就開始追（單獨測追擊用）。正式走開場觸發請設 false。
	UPROPERTY(EditAnywhere, Category = "AI|Chase")
	bool bDebugChaseImmediately = false;

	// debug：PIE 時在 Boss 腳下畫四個距離環（紅=Run / 橙=Walk切換 / 綠=前進 / 藍=後退）+ 螢幕顯示距離與狀態，方便調距離。
	UPROPERTY(EditAnywhere, Category = "AI|Chase")
	bool bDrawChaseDebug = false;

private:
	// 綁到自身 EncounterComponent 的 OnCombatStart：開場結束 → 開始追擊。
	UFUNCTION()
	void OnCombatStarted();

	// 每幀追擊：面向玩家 + 依距離決定 locomotion 狀態（root motion 帶位移）。
	void TickChase(float DeltaSeconds);

	// 追擊目標＝Player 0（死亡 / 不存在回 null）。
	AActor* GetChaseTarget() const;

	// PIE 內畫距離環 + 當前狀態（bDrawChaseDebug 開時，由 TickChase 呼叫）。
	void DrawChaseDebug(const AActor* Target, float Distance) const;

	EFightBossLocoState LocoState = EFightBossLocoState::Idle;

	// 是否已進入戰鬥（開場演出結束 / debug 立即）。未進入＝Idle 不動。
	bool bCombatEngaged = false;

	// 走 / 跑 遲滯狀態：true＝目前在跑（避免 WalkStartRange~RunStartRange 之間走跑亂跳）。
	bool bRunning = false;

	// 動作中（攻擊 State.Attacking / 受擊 State.Staggered）：追擊本幀不轉不走，交給該 montage 主宰。每幀於 TickChase 更新。
	bool bActionBusy = false;
};
