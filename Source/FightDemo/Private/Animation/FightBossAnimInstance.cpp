// FightDemo — Boss 動畫實例（root motion 驅動，單一 Sequence Player + 起步/收尾狀態機）實作
#include "Animation/FightBossAnimInstance.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimNode_Inertialization.h"
#include "SequencePlayerLibrary.h"

void UFightBossAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	// ★ root motion 驅動移動：讓本動畫實例從「所有來源（含 locomotion 序列）」抽取 root motion，
	//   而非預設的「僅 Montage」→ 走/跑動畫的 root 位移才會帶動 Boss。
	SetRootMotionMode(ERootMotionMode::RootMotionFromEverything);

	OwningCharacter = Cast<ACharacter>(TryGetPawnOwner());
	if (OwningCharacter)
	{
		MovementComponent = OwningCharacter->GetCharacterMovement();
	}
	OwningBoss = Cast<AFightBossCharacter>(OwningCharacter);
}

void UFightBossAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	// owner 在 NativeInitializeAnimation 時可能尚未就緒 → 在 game thread 補抓一次。
	if (!OwningCharacter)
	{
		OwningCharacter = Cast<ACharacter>(TryGetPawnOwner());
	}
	if (OwningCharacter && !MovementComponent)
	{
		MovementComponent = OwningCharacter->GetCharacterMovement();
	}
	if (!OwningBoss)
	{
		OwningBoss = Cast<AFightBossCharacter>(OwningCharacter);
	}

	// 讀 Boss 算好的「目標」locomotion 狀態 + 是否動作中（game thread；在 thread-safe 更新之前）。
	if (OwningBoss)
	{
		LocoState = OwningBoss->GetLocoState();
		bSuppressLocomotion = OwningBoss->IsActionBusy();
	}
}

void UFightBossAnimInstance::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);

	// 步態狀態機：把「目標 LocoState」轉成「實際要播的 clip」（含起步/收尾過場）。
	UpdateGaitStateMachine();

	bIsMoving = (LocoState != EFightBossLocoState::Idle);
	if (MovementComponent)
	{
		GroundSpeed = MovementComponent->Velocity.Size2D(); // 實速（root motion 帶出），除錯備用
		bIsFalling = MovementComponent->IsFalling();
	}
}

UAnimSequenceBase* UFightBossAnimInstance::GetLoopClip(EFightBossLocoState State) const
{
	switch (State)
	{
	case EFightBossLocoState::WalkForward:  return WalkForwardAnim;
	case EFightBossLocoState::WalkBackward: return WalkBackwardAnim;
	case EFightBossLocoState::Run:          return RunAnim;
	case EFightBossLocoState::Idle:
	default:                                return IdleAnim;
	}
}

UAnimSequenceBase* UFightBossAnimInstance::GetStartClip(EFightBossLocoState State) const
{
	switch (State)
	{
	case EFightBossLocoState::WalkForward:  return WalkForwardStartAnim;
	case EFightBossLocoState::WalkBackward: return WalkBackwardStartAnim;
	case EFightBossLocoState::Run:          return RunStartAnim;
	default:                                return nullptr;
	}
}

UAnimSequenceBase* UFightBossAnimInstance::GetStopClip(EFightBossLocoState State) const
{
	switch (State)
	{
	case EFightBossLocoState::WalkForward:  return WalkForwardStopAnim;
	case EFightBossLocoState::WalkBackward: return WalkBackwardStopAnim;
	case EFightBossLocoState::Run:          return RunStopAnim;
	default:                                return nullptr;
	}
}

void UFightBossAnimInstance::UpdateGaitStateMachine()
{
	// 攻擊 / 受擊中：底層 locomotion 立刻定在 Idle（Idle 來源序列 Root Motion=OFF）、跳過 Move→Stop 收尾過場，
	// 確保攻擊起手時只有 DefaultSlot 的攻擊 montage 在帶 root motion，不會與收尾 Stop clip 的位移疊加。
	if (bSuppressLocomotion)
	{
		AnimPhase = EAnimPhase::Idle;
		MovingState = EFightBossLocoState::Idle;
		StartedState = EFightBossLocoState::Idle;
		CurrentClip = IdleAnim;
		bShouldLoop = true;
		bTransitionClipNearEnd = false;
		return;
	}

	const bool bTargetMoving = (LocoState != EFightBossLocoState::Idle);

	switch (AnimPhase)
	{
	case EAnimPhase::Idle:
		// 站著：開始移動 → 有「該方向」起步 clip 就播起步，否則直接進循環。
		if (bTargetMoving)
		{
			StartedState = LocoState;
			if (GetStartClip(StartedState))
			{
				AnimPhase = EAnimPhase::Start;
			}
			else
			{
				AnimPhase = EAnimPhase::Move;
				MovingState = LocoState;
			}
		}
		break;

	case EAnimPhase::Start:
		// 播起步中：
		//  - 停止意圖（玩家離開）→ 播「起步進入方向」的收尾再回 Idle（先前直接跳 Idle、收尾不播＝這次修的）。
		//  - 起步快播完 → 進循環。
		if (!bTargetMoving)
		{
			MovingState = StartedState; // 起步進入的方向＝要收尾的方向
			AnimPhase = GetStopClip(MovingState) ? EAnimPhase::Stop : EAnimPhase::Idle;
		}
		else if (bTransitionClipNearEnd)
		{
			AnimPhase = EAnimPhase::Move;
			MovingState = LocoState;
		}
		break;

	case EAnimPhase::Move:
		// 循環中：只在「還在移動」時更新方向 —— 收尾要用「最後的移動方向」，停下那幀 LocoState 已是 Idle，
		// 若這時覆寫 MovingState=Idle → GetStopClip(Idle)=null → 收尾永遠不播（先前的 bug）。
		if (bTargetMoving)
		{
			MovingState = LocoState;
		}
		else
		{
			AnimPhase = GetStopClip(MovingState) ? EAnimPhase::Stop : EAnimPhase::Idle;
		}
		break;

	case EAnimPhase::Stop:
		// 播收尾中：又要動 → 重新起步/循環；收尾快播完 → 回 Idle。
		if (bTargetMoving)
		{
			StartedState = LocoState;
			if (GetStartClip(StartedState))
			{
				AnimPhase = EAnimPhase::Start;
			}
			else
			{
				AnimPhase = EAnimPhase::Move;
				MovingState = LocoState;
			}
		}
		else if (bTransitionClipNearEnd)
		{
			AnimPhase = EAnimPhase::Idle;
		}
		break;
	}

	// 依階段輸出 clip + 循環旗標。
	switch (AnimPhase)
	{
	case EAnimPhase::Start:
		CurrentClip = GetStartClip(StartedState);
		bShouldLoop = false;
		break;
	case EAnimPhase::Stop:
		CurrentClip = GetStopClip(MovingState);
		bShouldLoop = false;
		break;
	case EAnimPhase::Move:
		CurrentClip = GetLoopClip(LocoState); // 方向（前/後/跑）直接切，靠 inertialization 平順
		bShouldLoop = true;
		break;
	case EAnimPhase::Idle:
	default:
		CurrentClip = IdleAnim;
		bShouldLoop = true;
		break;
	}
}

void UFightBossAnimInstance::ApplyLocomotionClip(const FAnimUpdateContext& Context, const FAnimNodeReference& Node)
{
	FSequencePlayerReference SeqPlayer;
	bool bValid = false;
	USequencePlayerLibrary::ConvertToSequencePlayerPure(Node, SeqPlayer, bValid);
	if (!bValid)
	{
		return;
	}

	// clip 改變 → 重置播放位置（讓起步/收尾從頭播）+ 請求 inertialization 平滑切換（需下游有 Inertialization 節點）。
	if (CurrentClip != LastAppliedClip)
	{
		USequencePlayerLibrary::SetSequence(SeqPlayer, CurrentClip);
		USequencePlayerLibrary::SetAccumulatedTime(SeqPlayer, 0.f);

		if (ClipBlendTime > 0.f)
		{
			if (const FAnimationUpdateContext* AnimCtx = Context.GetContext())
			{
				if (UE::Anim::IInertializationRequester* Requester = AnimCtx->GetMessage<UE::Anim::IInertializationRequester>())
				{
					FInertializationRequest Request;
					Request.Duration = ClipBlendTime;
					Requester->RequestInertialization(Request);
				}
			}
		}

		LastAppliedClip = CurrentClip;
	}

	// 一次性 clip（起步/收尾）依「實際播放位置」判斷是否快播完 → 給狀態機推進（用真實 GetAccumulatedTime，不估算）。
	if (!bShouldLoop)
	{
		const UAnimSequenceBase* PlayingSeq = USequencePlayerLibrary::GetSequencePure(SeqPlayer);
		const float Len = PlayingSeq ? PlayingSeq->GetPlayLength() : 0.f;
		const float Acc = USequencePlayerLibrary::GetAccumulatedTime(SeqPlayer);
		const float Lead = FMath::Min(0.05f, Len * 0.2f); // 提前一點切，讓往循環/Idle 的混合蓋住結尾
		bTransitionClipNearEnd = (Len > 0.f) && (Acc >= Len - Lead);
	}
	else
	{
		bTransitionClipNearEnd = false;
	}
}
