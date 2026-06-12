// FightDemo — 角色動畫實例基底實作
#include "Animation/FightAnimInstance.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Characters/FightPlayerCharacter.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimNode_Inertialization.h"
#include "SequencePlayerLibrary.h"

namespace
{
	// 與引擎 UKismetAnimationLibrary::CalculateDirection 等價：
	// 回傳 Velocity 相對 BaseRotation 前向的夾角，範圍 -180~180 度（純數學，thread-safe）。
	float CalcDirectionDegrees(const FVector& Velocity, const FRotator& BaseRotation)
	{
		if (Velocity.IsNearlyZero())
		{
			return 0.f;
		}

		const FMatrix RotMatrix = FRotationMatrix(BaseRotation);
		const FVector ForwardVector = RotMatrix.GetScaledAxis(EAxis::X);
		const FVector RightVector = RotMatrix.GetScaledAxis(EAxis::Y);
		const FVector NormalizedVel = Velocity.GetSafeNormal2D();

		const float ForwardCosAngle = FMath::Clamp(static_cast<float>(FVector::DotProduct(ForwardVector, NormalizedVel)), -1.f, 1.f);
		const float ForwardDeltaDegree = FMath::RadiansToDegrees(FMath::Acos(ForwardCosAngle));

		const float RightCosAngle = FVector::DotProduct(RightVector, NormalizedVel);
		return (RightCosAngle < 0.f) ? -ForwardDeltaDegree : ForwardDeltaDegree;
	}

	bool IsStartGait(EFightGait G)
	{
		return G == EFightGait::WalkStart || G == EFightGait::RunStart || G == EFightGait::SprintStart;
	}
	bool IsStopGait(EFightGait G)
	{
		return G == EFightGait::WalkStop || G == EFightGait::RunStop || G == EFightGait::SprintStop;
	}
	// 空中狀態（跳躍起跳/滯空/落地）。
	bool IsAirGait(EFightGait G)
	{
		return G == EFightGait::JumpStart || G == EFightGait::JumpFall || G == EFightGait::JumpLand;
	}
	// 一次性 clip（起步/收尾 + 起跳/落地）；JumpFall 為循環不算。
	bool IsOneShotGait(EFightGait G)
	{
		return IsStartGait(G) || IsStopGait(G) || G == EFightGait::JumpStart || G == EFightGait::JumpLand;
	}
	// 過場狀態 → 其所屬的循環步態（Walk/Run/Sprint）；循環/Idle 則回傳自身。
	EFightGait BaseGaitOf(EFightGait G)
	{
		switch (G)
		{
		case EFightGait::WalkStart:   case EFightGait::WalkStop:   return EFightGait::Walk;
		case EFightGait::RunStart:    case EFightGait::RunStop:    return EFightGait::Run;
		case EFightGait::SprintStart: case EFightGait::SprintStop: return EFightGait::Sprint;
		default:                                                   return G;
		}
	}
	EFightGait StartGaitOf(EFightGait BaseGait)
	{
		switch (BaseGait)
		{
		case EFightGait::Walk:   return EFightGait::WalkStart;
		case EFightGait::Run:    return EFightGait::RunStart;
		case EFightGait::Sprint: return EFightGait::SprintStart;
		default:                 return BaseGait;
		}
	}
	EFightGait StopGaitOf(EFightGait BaseGait)
	{
		switch (BaseGait)
		{
		case EFightGait::Walk:   return EFightGait::WalkStop;
		case EFightGait::Run:    return EFightGait::RunStop;
		case EFightGait::Sprint: return EFightGait::SprintStop;
		default:                 return EFightGait::Idle;
		}
	}
	// 步態快慢排序（升檔判斷用）：Idle<Walk<Run<Sprint。
	int32 GaitRank(EFightGait BaseGait)
	{
		switch (BaseGait)
		{
		case EFightGait::Walk:   return 1;
		case EFightGait::Run:    return 2;
		case EFightGait::Sprint: return 3;
		default:                 return 0;
		}
	}
}

void UFightAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	OwningCharacter = Cast<ACharacter>(TryGetPawnOwner());
	if (OwningCharacter)
	{
		MovementComponent = OwningCharacter->GetCharacterMovement();
	}
}

void UFightAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	// owner 在 NativeInitializeAnimation 時可能尚未就緒 → 在 game thread 補抓一次
	//（thread-safe 更新只讀這兩個快取指標，不自行查 actor）。
	if (!OwningCharacter)
	{
		OwningCharacter = Cast<ACharacter>(TryGetPawnOwner());
	}
	if (OwningCharacter && !MovementComponent)
	{
		MovementComponent = OwningCharacter->GetCharacterMovement();
	}
	if (!OwningPlayer)
	{
		OwningPlayer = Cast<AFightPlayerCharacter>(OwningCharacter);
	}
	// 每幀讀衝刺鍵意圖（game thread 安全）；thread-safe 更新讀此 bool 決定 Sprint。
	bWantsToSprint = OwningPlayer ? OwningPlayer->IsSprintIntent() : false;
	// 每幀讀起跳前搖狀態（動畫起跳：地面播 JumpStart 等離地幀）。
	bJumpWindup = OwningPlayer ? OwningPlayer->IsJumpWindupActive() : false;
	// 每幀讀落地緩衝狀態（硬落地踩實窗：移動中落地仍播 JumpLand）。
	bLandingRecovery = OwningPlayer ? OwningPlayer->IsLandingRecovery() : false;
	// 每幀讀「鎖定 strafe」要求（鎖定中且非衝刺移動）；thread-safe 更新據此決定 bStrafing。
	bLockStrafeRequested = OwningPlayer ? OwningPlayer->IsLockStrafeActive() : false;
	// 每幀讀玩家移動輸入世界方向（strafe 的 Direction 用它算，不用速度避免 root motion 循環）。
	CachedMoveInputDir = OwningPlayer ? OwningPlayer->GetMoveInputWorldDir() : FVector::ZeroVector;
}

void UFightAnimInstance::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);

	if (!OwningCharacter || !MovementComponent)
	{
		return;
	}

	Velocity = MovementComponent->Velocity;
	GroundSpeed = Velocity.Size2D();
	bIsFalling = MovementComponent->IsFalling();
	MoveInputAmount = OwningCharacter->GetLastMovementInputVector().Size();
	bIsMoving = MoveInputAmount > MoveInputDeadzone;

	// Root Motion 驅動 locomotion：步態用「玩家輸入意圖」決定，不能用實際速度
	// （否則 Idle 無 root motion → 速度 0 → 永遠卡 Idle 死結）。
	// 目標基礎步態：Idle=無輸入；Sprint=有輸入+衝刺鍵；Run=推到底；Walk=輕推。
	EFightGait TargetBase;
	if (MoveInputAmount < MoveInputDeadzone)           { TargetBase = EFightGait::Idle; }
	else if (bWantsToSprint)                           { TargetBase = EFightGait::Sprint; }
	else if (MoveInputAmount >= WalkRunInputThreshold) { TargetBase = EFightGait::Run; }
	else                                               { TargetBase = EFightGait::Walk; }

	// 鎖定 strafe：鎖定中、非衝刺移動、且在地面 → 走八向 strafe Blend Space。
	// ⚠️ 跳躍前搖(bJumpWindup) / 空中(bIsFalling) / 落地緩衝(bLandingRecovery) 期間一律走「正面 locomotion」路徑，
	//    讓 JumpStart/JumpFall/JumpLand 正常播。特別是前搖：strafe 路徑會蓋掉 JumpStart → 其上的 Jump Liftoff
	//    notify 永不觸發 → 起跳只能等 0.5s 後援計時器＝「鎖定時跳躍延遲很久」。排除前搖即修正。
	bStrafing = bLockStrafeRequested && !bIsFalling && !bJumpWindup && !bLandingRecovery;

	if (bStrafing)
	{
		// strafe 無起步/收尾：直接用基礎步態（Idle/Walk/Run）。Sprint 不會進此分支（衝刺移動會關掉 bStrafing）。
		SetGaitState(TargetBase);

		// 方向「直接跟隨」玩家輸入方向（相對角色朝向）＝ responsive、無延遲。過渡只靠 inertialization（姿勢空間）：
		//  - 輸入方向跳變（鍵盤每次換向 ≥45° / 起步 / 手把過中心反打）的「起始幀」→ 觸發一次 inertialization、不掃過中間樣本。
		//  - 連續輸入（手把繞圈）逐幀小變化（< 門檻）→ 不觸發、blend space 直接平順跟隨連續輸入。
		//  - 無輸入 → 保持上一幀方向（停步不轉回前方）。
		// ⚠️ 「有無輸入」用「移動 deadzone」判斷（與步態一致），不可用 IsNearlyZero(1e-4)：手把反向會經過搖桿中心，
		//    中心的微小類比值 > 1e-4 卻 < deadzone → 用 IsNearlyZero 會誤判「還有輸入」→ 方向從中心雜訊連續掃過前方
		//    （閃現前方、且不觸發 inert）。用 deadzone 才會把過中心正確判為「無輸入」→ 推到另一邊＝跳變→inert→不掃前方。
		const bool bHasDirInput = CachedMoveInputDir.SizeSquared2D() > (MoveInputDeadzone * MoveInputDeadzone);
		if (bHasDirInput)
		{
			// 逐幀輸入方向變化量（度）。上一幀無輸入（過中心 / 起步）→ 視為大跳變(180)。
			float InputAngleDelta = 180.f;
			if (!LastCachedInputDir.IsNearlyZero())
			{
				const FVector A = LastCachedInputDir.GetSafeNormal2D();
				const FVector B = CachedMoveInputDir.GetSafeNormal2D();
				InputAngleDelta = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(A, B)), -1.f, 1.f)));
			}

			const float TargetDir = CalcDirectionDegrees(CachedMoveInputDir, OwningCharacter->GetActorRotation());

			// 「離散跳變(snap+inert，乾淨混合不掃中間)」vs「連續旋轉(等速平滑跟隨)」——兩種情況算離散跳變：
			//  ① 從穩定突然大變：上一幀幾乎不動(< Stable 門檻) + 這一幀大變(> Snap 門檻)。鍵盤換鍵、搖桿從定住突然推。
			//  ② 近反向的大幅單幀翻轉（不管當下在不在動）：> Reversal 門檻。★這是搖桿「反向甩」的修正關鍵★——
			//     鍵盤的左右是同一條軸正負端，反向「必經中心 0」→ 自帶歸零重置→乾淨換向(這就是鍵盤的防呆，與速度無關)；
			//     搖桿反向不保證經過中心(快速甩跳過 deadzone / 繞邊緣滑過) → 沒歸零 → 原本被當「連續旋轉」掃過中間＝甩。
			//     改成：單幀翻轉 > 反向門檻就一律 snap，等於把鍵盤「經中心歸零→乾淨換向」的防呆補給搖桿。
			//     繞圈再快，單幀變化也 <35°（遠小於反向門檻 120）→ 不誤判 → 繞圈仍平滑等速旋轉。
			const bool bWasStable = (LastInputAngleDelta < StrafeInputStableThreshold);
			const bool bDiscreteJump = (bWasStable && InputAngleDelta > StrafeDirectionSnapThreshold)
				|| (InputAngleDelta > StrafeReversalSnapThreshold);

			if (bDiscreteJump)
			{
				Direction = TargetDir;            // 從穩定突然跳變：直接跳值 + inert（不掃中間／不掃前方）
				bRequestStrafeInert = true;
			}
			else
			{
				// 連續旋轉（繞圈，含快速）或同向小變化：等速平滑轉向跟隨目標 → 姿勢平順旋轉、不請求 inert。
				const float DeltaDir = FMath::FindDeltaAngleDegrees(Direction, TargetDir);
				const float MaxStep = StrafeDirectionTurnRate * DeltaSeconds;
				Direction = FRotator::NormalizeAxis(Direction + FMath::Clamp(DeltaDir, -MaxStep, MaxStep));
			}

			LastInputAngleDelta = InputAngleDelta;
			LastCachedInputDir = CachedMoveInputDir;
		}
		else
		{
			// 無輸入（搖桿過中心 / 放開）：保持方向。視為「上一幀穩定」→ 下次推桿大變＝離散跳變→snap（與鍵盤一致）。
			LastCachedInputDir = FVector::ZeroVector;
			LastInputAngleDelta = 0.f;
		}

		// Blend Space「速度」軸的目標列值（Walk / Run / Idle）。
		// ⚠️ 停步寬限：輸入剛歸零的 StrafeStopGraceTime 內「保持速度不往 Idle 收」→ 反向切換中間的無輸入幀不閃 Idle。
		const bool bHasMoveInput = MoveInputAmount >= MoveInputDeadzone;
		float TargetStrafeSpeed = StrafeSpeed;
		if (bHasMoveInput)
		{
			StrafeNoInputTime = 0.f;
			TargetStrafeSpeed = (TargetBase == EFightGait::Walk) ? StrafeWalkBlendSpeed : StrafeRunBlendSpeed;
		}
		else
		{
			StrafeNoInputTime += DeltaSeconds;
			if (StrafeNoInputTime >= StrafeStopGraceTime)
			{
				TargetStrafeSpeed = 0.f; // 真的停了才往 Idle 列
			}
		}
		// ★治「搖桿反向甩」的關鍵★：速度軸改用 C++ 平滑插值，「不」請求 inertialization。
		// 原因：搖桿反向後類比力道從 0 爬到滿，會跨過 Walk/Run 門檻；舊版「換列就請求 inert」→ 這個 inert 在快速反向時
		// 只比方向 snap 的 inert 晚 1~2 幀就觸發 → 打斷／重啟方向混合（0.15s 還沒混完）→ 方向 snap 看起來沒混合＝甩。
		// 鍵盤力道數位即滿、無爬升，故無此 inert、永遠順。改成平滑插值速度（不丟 inert）→ 力道爬升只是平順改速度列、
		// 不再打斷方向混合 → 反向方向混合得以完整播完＝乾淨（與鍵盤一致）。速度過渡的平順本身靠這個插值，不需 inert。
		StrafeSpeed = FMath::FInterpTo(StrafeSpeed, TargetStrafeSpeed, DeltaSeconds, StrafeSpeedInterpRate);
	}
	else
	{
		// 非 strafe：方向用速度算（面向移動方向時恆約 0；僅供除錯/備用，正面 locomotion 不靠它選 clip）。
		Direction = CalcDirectionDegrees(Velocity, OwningCharacter->GetActorRotation());
		StrafeSpeed = 0.f;
		// 起步/收尾狀態機：管「起步播完→循環」「停下→收尾→Idle」的時機。
		UpdateGaitStateMachine(DeltaSeconds, TargetBase);
	}

	// 依目前步態輸出要播的 clip 與循環旗標（給 AnimGraph 單一 Sequence Player）。
	// strafe 時 Gait 已被設為基礎循環步態，CurrentClip 仍指向正面 clip → 讓 blend-out 的正面分支保持「熱」，
	// 解除鎖定時可從正確的循環 clip 平順接回（不會誤播起步）。
	CurrentClip = GetClipForGait(Gait);
	bShouldLoop = !IsOneShotGait(Gait);
}

void UFightAnimInstance::ApplyLocomotionClip(const FAnimUpdateContext& Context, const FAnimNodeReference& Node)
{
	FSequencePlayerReference SeqPlayer;
	bool bValid = false;
	USequencePlayerLibrary::ConvertToSequencePlayerPure(Node, SeqPlayer, bValid);
	if (!bValid)
	{
		return;
	}

	// clip 改變 → 重置播放位置到 0（讓起步/收尾一次性 clip 從第一格播）+ 請求 inertialization 平滑切換
	//（需下游接 Inertialization 節點）。clip 沒變則不動，讓它正常往下播 / 循環。
	if (CurrentClip != LastAppliedClip)
	{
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

	// 依「實際播放位置」判斷一次性 clip（起步/收尾）是否快播完 → 給狀態機推進。
	// 用真實的 GetAccumulatedTime（含 RateScale 等）而非 StateTime 估算，避免脫節卡在最後一幀。
	if (!bShouldLoop)
	{
		const UAnimSequenceBase* PlayingSeq = USequencePlayerLibrary::GetSequencePure(SeqPlayer);
		const float Len = PlayingSeq ? PlayingSeq->GetPlayLength() : 0.f;
		const float Acc = USequencePlayerLibrary::GetAccumulatedTime(SeqPlayer);
		// 提前一點點切（讓往循環的混合蓋住結尾），並處理極短 clip。
		const float Lead = FMath::Min(0.05f, Len * 0.2f);
		bTransitionClipNearEnd = (Len > 0.f) && (Acc >= Len - Lead);
	}
	else
	{
		bTransitionClipNearEnd = false;
	}
}

void UFightAnimInstance::ApplyStrafeBlendSpace(const FAnimUpdateContext& Context, const FAnimNodeReference& Node)
{
	// thread-safe 更新在「方向反向跳變 / 起步 / 速度換列」時設了 bRequestStrafeInert。
	// 這裡（在 anim graph update context 內、可請求 inertialization）消費它 → 姿勢空間直接從舊 pose 混到新 pose、
	// 不掃過中間取樣（右↔左不經過前方、Idle→Run 不經過 Walk）。連續小幅轉向不會設旗標 → Blend Space 連續跟隨。
	if (bRequestStrafeInert && StrafeBlendTime > 0.f)
	{
		if (const FAnimationUpdateContext* AnimCtx = Context.GetContext())
		{
			if (UE::Anim::IInertializationRequester* Requester = AnimCtx->GetMessage<UE::Anim::IInertializationRequester>())
			{
				FInertializationRequest Request;
				Request.Duration = StrafeBlendTime;
				Requester->RequestInertialization(Request);
			}
		}
	}
	bRequestStrafeInert = false;
}

void UFightAnimInstance::SetGaitState(EFightGait NewGait)
{
	if (Gait != NewGait)
	{
		Gait = NewGait;
		StateTime = 0.f;
		DownShiftTimer = 0.f;
		// 進入新狀態時清掉「快播完」旗標，待節點函式依實際播放位置重新判斷。
		bTransitionClipNearEnd = false;
	}
}

UAnimSequenceBase* UFightAnimInstance::GetClipForGait(EFightGait G) const
{
	switch (G)
	{
	case EFightGait::Idle:        return IdleAnim;
	case EFightGait::Walk:        return WalkAnim;
	case EFightGait::Run:         return RunAnim;
	case EFightGait::Sprint:      return SprintAnim;
	case EFightGait::WalkStart:   return WalkStartAnim;
	case EFightGait::WalkStop:    return WalkStopAnim;
	case EFightGait::RunStart:    return RunStartAnim;
	case EFightGait::RunStop:     return RunStopAnim;
	case EFightGait::SprintStart: return SprintStartAnim;
	case EFightGait::SprintStop:  return SprintStopAnim;
	case EFightGait::JumpStart:   return JumpStartAnim;
	case EFightGait::JumpFall:    return JumpFallAnim;
	case EFightGait::JumpLand:    return JumpLandAnim;
	default:                      return IdleAnim;
	}
}

// 起步時長＝起步 clip 的長度（無 clip → 0 → 略過起步、直接進循環）。只對 Walk/Run/Sprint 有意義。
float UFightAnimInstance::GetStartDuration(EFightGait BaseGait) const
{
	if (BaseGait != EFightGait::Walk && BaseGait != EFightGait::Run && BaseGait != EFightGait::Sprint)
	{
		return 0.f;
	}
	const UAnimSequenceBase* Anim = GetClipForGait(StartGaitOf(BaseGait));
	return Anim ? Anim->GetPlayLength() : 0.f;
}

// 收尾時長＝收尾 clip 的長度（無 clip → 0 → 略過收尾、直接 Idle）。
float UFightAnimInstance::GetStopDuration(EFightGait BaseGait) const
{
	if (BaseGait != EFightGait::Walk && BaseGait != EFightGait::Run && BaseGait != EFightGait::Sprint)
	{
		return 0.f;
	}
	const UAnimSequenceBase* Anim = GetClipForGait(StopGaitOf(BaseGait));
	return Anim ? Anim->GetPlayLength() : 0.f;
}

void UFightAnimInstance::UpdateGaitStateMachine(float DeltaSeconds, EFightGait TargetBase)
{
	StateTime += DeltaSeconds;

	// --- 空中（跳躍/墜落）優先：蓋過所有地面步態邏輯 ---
	if (IsAirGait(Gait))
	{
		UpdateAirStateMachine(TargetBase);
		return;
	}
	// 動畫起跳：起跳前搖（玩家在地面播 JumpStart，等動畫離地幀的 Liftoff notify 才真正施力）。
	if (bJumpWindup && !bIsFalling && JumpStartAnim)
	{
		SetGaitState(EFightGait::JumpStart);
		return;
	}
	// 地面步態中偵測「離地」→ 進入空中：主動跳躍=播起跳(JumpStart)、走下平台=直接滯空(JumpFall)。
	// 兩支空中 clip 都沒指定時不進空中狀態（維持地面 pose，不會卡死、不會無畫面）。
	if (bIsFalling)
	{
		// 用 JumpCurrentCount>0 判斷「是主動跳躍」最可靠（不受讀取速度的時序影響）；Velocity.Z 為備援。
		const bool bActiveJump = (OwningCharacter && OwningCharacter->JumpCurrentCount > 0)
			|| Velocity.Z > JumpRiseSpeedThreshold;
		if (bActiveJump && JumpStartAnim)
		{
			SetGaitState(EFightGait::JumpStart);
			return;
		}
		if (JumpFallAnim)
		{
			SetGaitState(EFightGait::JumpFall);
			return;
		}
	}

	if (IsStartGait(Gait))
	{
		// 正在播起步：放開→收尾；改步態→換新起步；播完→循環。
		const EFightGait Base = BaseGaitOf(Gait);
		if (TargetBase == EFightGait::Idle)
		{
			SetGaitState(GetStopDuration(Base) > 0.f ? StopGaitOf(Base) : EFightGait::Idle);
		}
		else if (TargetBase != Base)
		{
			SetGaitState(GetStartDuration(TargetBase) > 0.f ? StartGaitOf(TargetBase) : TargetBase);
		}
		else if (bTransitionClipNearEnd)
		{
			// 起步動畫實際快播完 → 進循環。
			SetGaitState(Base);
		}
	}
	else if (IsStopGait(Gait))
	{
		// 正在播收尾：又開始動→改去對應起步/循環；播完→Idle。
		const EFightGait Base = BaseGaitOf(Gait);
		if (TargetBase != EFightGait::Idle)
		{
			SetGaitState(GetStartDuration(TargetBase) > 0.f ? StartGaitOf(TargetBase) : TargetBase);
		}
		else if (bTransitionClipNearEnd)
		{
			// 收尾動畫實際快播完 → Idle。
			SetGaitState(EFightGait::Idle);
		}
	}
	else if (Gait == EFightGait::Idle)
	{
		// 站著：開始移動→起步（無起步時長則直接循環）。
		if (TargetBase != EFightGait::Idle)
		{
			SetGaitState(GetStartDuration(TargetBase) > 0.f ? StartGaitOf(TargetBase) : TargetBase);
		}
	}
	else
	{
		// 穩定循環（Walk/Run/Sprint）。
		if (TargetBase == EFightGait::Idle)
		{
			// 停下 → 收尾。用目前實際步態（下面 Walk 降檔 debounce 確保快速放開時仍是 Run → RunStop）。
			DownShiftTimer = 0.f;
			SetGaitState(GetStopDuration(Gait) > 0.f ? StopGaitOf(Gait) : EFightGait::Idle);
		}
		else if (TargetBase == Gait)
		{
			DownShiftTimer = 0.f;
		}
		else if (GaitRank(TargetBase) > GaitRank(Gait))
		{
			// 升檔：立即。Run→Sprint 不播起步（已在跑，避免起步從零造成原地頓挫）；其餘升檔有起步就播。
			DownShiftTimer = 0.f;
			const bool bRunToSprint = (Gait == EFightGait::Run && TargetBase == EFightGait::Sprint);
			if (!bRunToSprint && GetStartDuration(TargetBase) > 0.f)
			{
				SetGaitState(StartGaitOf(TargetBase));
			}
			else
			{
				SetGaitState(TargetBase);
			}
		}
		else if (TargetBase == EFightGait::Walk)
		{
			// 降到 Walk：debounce。Walk 是搖桿幅度中間帶，快速放開會瞬間掠過 →
			// 要在 Walk 帶停留超過 DownShiftDelay 才真的降到 Walk（否則維持 Run，放到底走 RunStop）。
			DownShiftTimer += DeltaSeconds;
			if (DownShiftTimer >= DownShiftDelay)
			{
				SetGaitState(TargetBase);
			}
		}
		else
		{
			// 其他降檔（如放開衝刺鍵 Sprint→Run）：立即。
			DownShiftTimer = 0.f;
			SetGaitState(TargetBase);
		}
	}
}

void UFightAnimInstance::UpdateAirStateMachine(EFightGait TargetBase)
{
	// 落地 / 在地面（不在墜落）：
	if (!bIsFalling)
	{
		if (Gait == EFightGait::JumpStart)
		{
			// 前搖中：等離地幀施力，維持 JumpStart。
			if (bJumpWindup)
			{
				return;
			}
			// 已施力（或非動畫跳）：正常會在 1~2 幀內離地。保險：若起跳動畫都快播完仍在地面
			//（＝施力失敗/被擋），直接回地面循環步態，避免「卡在地上貼地維持起跳/下墜動作」。
			if (bTransitionClipNearEnd)
			{
				SetGaitState(TargetBase);
			}
			return;
		}
		if (Gait == EFightGait::JumpLand)
		{
			// 落地恢復中又按跳 → 進起跳前搖（修「落地動畫中跳躍沒起跳動畫」）。
			if (bJumpWindup && JumpStartAnim)
			{
				SetGaitState(EFightGait::JumpStart);
				return;
			}
			// 落地緩衝（踩實窗）期間維持 JumpLand，即使在移動 → 角色被降速踩實、不會保持落地姿勢滑步。
			if (bLandingRecovery)
			{
				return;
			}
			// 緩衝結束：移動中→切循環步態（接跑）；站著→等恢復動畫播完→Idle。
			if (TargetBase != EFightGait::Idle)
			{
				SetGaitState(TargetBase);
				return;
			}
			if (bTransitionClipNearEnd)
			{
				SetGaitState(TargetBase);
			}
			return;
		}
		// 從 JumpFall 落地：硬落地(踩實窗)或站著落地 → 播 JumpLand 緩衝；軟落地(小落差)且移動 → 直接接循環步態(俐落不滑步)。
		if (JumpLandAnim && (bLandingRecovery || TargetBase == EFightGait::Idle))
		{
			SetGaitState(EFightGait::JumpLand);
		}
		else
		{
			SetGaitState(TargetBase);
		}
		return;
	}

	// 仍在空中：
	if (Gait == EFightGait::JumpStart)
	{
		// 起跳動畫快播完 → 進滯空循環（沒有滯空 clip 就維持，等落地）。
		if (bTransitionClipNearEnd && JumpFallAnim)
		{
			SetGaitState(EFightGait::JumpFall);
		}
	}
	else if (Gait == EFightGait::JumpLand)
	{
		// 落地恢復途中又離地：是「主動跳」就重播起跳(JumpStart)，修「落地動畫中跳躍沒有起跳動畫」；
		// 被彈飛/走下邊緣才直接滯空(JumpFall)。
		const bool bActiveJump = (OwningCharacter && OwningCharacter->JumpCurrentCount > 0)
			|| Velocity.Z > JumpRiseSpeedThreshold;
		if (bActiveJump && JumpStartAnim)
		{
			SetGaitState(EFightGait::JumpStart);
		}
		else if (JumpFallAnim)
		{
			SetGaitState(EFightGait::JumpFall);
		}
	}
	// JumpFall：滯空循環，持續到落地。
}
