// FightDemo — Boss 動畫實例（root motion 驅動，玩家相對保持間距 locomotion + 起步/收尾狀態機）。
// C++ 全控：AFightBossCharacter 算「目標」LocoState（Idle/前走/後走/跑）→ 本實例跑步態狀態機
//   （Idle→起步→循環→收尾→Idle，起步/收尾選填）→ 輸出 CurrentClip + bShouldLoop。
// AnimGraph 只用「單一 Sequence Player」（On Update Function 綁 ApplyLocomotionClip，clip 由 C++ SetSequence 切）。
//   ⚠️ RootMotionMode 在 NativeInitializeAnimation 設 RootMotionFromEverything（屬 AnimInstance，非 CMC/Mesh）。
//   ⚠️ Idle 來源序列 Enable Root Motion 要關（否則 root 飄移會讓 Boss 黏上玩家）；會動的 clip 才開。
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimExecutionContext.h"
#include "Animation/AnimNodeReference.h"
#include "Characters/FightBossCharacter.h" // EFightBossLocoState
#include "FightBossAnimInstance.generated.h"

class ACharacter;
class UCharacterMovementComponent;
class UAnimSequenceBase;

UCLASS()
class FIGHTDEMO_API UFightBossAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

	// 綁到 AnimGraph 單一 Sequence Player 的 On Update Function：切換序列、reset 一次性 clip 播放位置、
	// 請求 inertialization 平滑過渡，並回報一次性 clip（起步/收尾）是否快播完（給狀態機推進）。
	UFUNCTION(BlueprintCallable, Category = "Locomotion", meta = (BlueprintThreadSafe))
	void ApplyLocomotionClip(const FAnimUpdateContext& Context, const FAnimNodeReference& Node);

protected:
	// 目前 locomotion「目標」狀態（由 AFightBossCharacter 算）。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	EFightBossLocoState LocoState = EFightBossLocoState::Idle;

	// 目前要播的 clip（狀態機算）。On Update Function 會把它套到 Sequence Player。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	TObjectPtr<UAnimSequenceBase> CurrentClip;

	// 目前 clip 是否循環（循環步態=true；起步/收尾一次性=false）。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bShouldLoop = true;

	// 是否在移動（狀態非 Idle）。備用。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bIsMoving = false;

	// 實速 / 空中（除錯備用）。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float GroundSpeed = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bIsFalling = false;

	// --- locomotion 循環 clips（ABP_Boss Class Defaults 指定）---
	// ⚠️ 走/跑要 Enable Root Motion=ON（位移靠 root motion）；Idle 要 OFF（否則 root 飄移黏上玩家）。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> IdleAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkForwardAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkBackwardAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> RunAnim;

	// --- 起步 / 收尾 clips（選填；每個方向各一組，留空＝該過場略過、直接切循環/Idle）---
	// Idle→該方向 播該方向的 Start；該方向→Idle 播該方向的 Stop。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> RunStartAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> RunStopAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkForwardStartAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkForwardStopAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkBackwardStartAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkBackwardStopAnim;

	// clip 切換的 inertialization 平滑時間（秒）；0=硬切。需下游有 Inertialization 節點才生效。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion", meta = (ClampMin = "0.0"))
	float ClipBlendTime = 0.15f;

	// Boss 正在攻擊 / 受擊硬直（讀 AFightBossCharacter::IsActionBusy）→ 底層 locomotion 強制 Idle、跳過收尾 Stop clip，
	// 避免 Stop clip 的 root motion（Enable Root Motion=ON）在攻擊起手與 DefaultSlot 的攻擊 montage root motion 疊加＝多餘位移。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bSuppressLocomotion = false;

private:
	// 步態狀態機的「階段」（內部用）。
	enum class EAnimPhase : uint8 { Idle, Start, Move, Stop };

	UAnimSequenceBase* GetLoopClip(EFightBossLocoState State) const;
	UAnimSequenceBase* GetStartClip(EFightBossLocoState State) const; // 該方向的起步 clip（無回 null）
	UAnimSequenceBase* GetStopClip(EFightBossLocoState State) const;  // 該方向的收尾 clip（無回 null）
	void UpdateGaitStateMachine();

	EAnimPhase AnimPhase = EAnimPhase::Idle;
	// 進入 Start 時鎖定「起步進入哪個方向」；Move→Stop 時鎖定「剛剛在哪個方向」→ 決定起步/收尾選哪支 clip。
	EFightBossLocoState StartedState = EFightBossLocoState::Idle;
	EFightBossLocoState MovingState = EFightBossLocoState::Idle;
	// 一次性 clip（起步/收尾）是否快播到結尾（由 ApplyLocomotionClip 依實際播放位置設，狀態機據此推進）。
	bool bTransitionClipNearEnd = false;

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwningCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent> MovementComponent;

	UPROPERTY(Transient)
	TObjectPtr<AFightBossCharacter> OwningBoss;

	// 上一次套到 Sequence Player 的 clip（偵測 CurrentClip 是否改變）。
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> LastAppliedClip;
};
