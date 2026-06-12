// FightDemo — 角色動畫實例基底（玩家與 Boss 共用）
// C++ 全控離散步態 locomotion：狀態機算出 Gait → 輸出 CurrentClip + bShouldLoop，
// AnimGraph 只用「單一 Sequence Player」播 CurrentClip（Sequence/Loop pin 綁這兩個變數）。
// 起步/收尾時長自動讀 clip 長度（GetPlayLength），不用手填。clip 在 ABP_Hero Class Defaults 指定。
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimExecutionContext.h"
#include "Animation/AnimNodeReference.h"
#include "FightAnimInstance.generated.h"

class ACharacter;
class UCharacterMovementComponent;
class AFightPlayerCharacter;
class UAnimSequenceBase;

/** 離散步態：任一時刻只對應一支完整 clip。給 AnimGraph 的 Blend Poses by Enum 用。
 *  前 4 個是穩定循環；後 6 個是一次性起步/收尾過場（由 C++ 狀態機管時機）。
 *  ⚠️ 新值一律追加在尾端，勿插中間（會打亂既有 Blend Poses pin 對應）。 */
UENUM(BlueprintType)
enum class EFightGait : uint8
{
	Idle        UMETA(DisplayName = "Idle"),
	Walk        UMETA(DisplayName = "Walk"),
	Run         UMETA(DisplayName = "Run"),
	Sprint      UMETA(DisplayName = "Sprint"),
	WalkStart   UMETA(DisplayName = "WalkStart"),
	WalkStop    UMETA(DisplayName = "WalkStop"),
	RunStart    UMETA(DisplayName = "RunStart"),
	RunStop     UMETA(DisplayName = "RunStop"),
	SprintStart UMETA(DisplayName = "SprintStart"),
	SprintStop  UMETA(DisplayName = "SprintStop"),
	// 空中（physics 跳躍/墜落）：起跳(一次性)→滯空(循環)→落地(一次性)，由 C++ air sub-machine 管。
	JumpStart   UMETA(DisplayName = "JumpStart"),
	JumpFall    UMETA(DisplayName = "JumpFall"),
	JumpLand    UMETA(DisplayName = "JumpLand")
};

/**
 * 動畫驅動值由 C++ 核心算（速度驅動的 locomotion，非 Motion Matching）。
 * 所有值在 NativeThreadSafeUpdateAnimation（worker thread）計算，故只做「讀取 + 純數學」。
 */
UCLASS()
class FIGHTDEMO_API UFightAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

	// 綁到 AnimGraph 單一 Sequence Player 的 On Update：當 CurrentClip 改變時，把播放位置重置為 0
	//（讓起步/收尾等一次性 clip 從頭播）並請求 inertialization 做平滑切換（需下游有 Inertialization 節點）。
	UFUNCTION(BlueprintCallable, Category = "Locomotion", meta = (BlueprintThreadSafe))
	void ApplyLocomotionClip(const FAnimUpdateContext& Context, const FAnimNodeReference& Node);

	// 綁到 strafe Blend Space 節點的 On Update：當 Direction / StrafeSpeed「大幅跳變」（鍵盤瞬間反向、起跑、換列）時
	// 請求 inertialization → 以「姿勢空間」直接從舊 pose 混到新 pose，不掃過中間取樣（右↔左不經過前方、Idle→Run 不經過 Walk）。
	// ⚠️ 配合 BS_Strafe 的 Smoothing Time 設 0（輸入即時、過渡全靠這裡的 inertialization；需下游接 Inertialization 節點，與 locomotion 共用）。
	UFUNCTION(BlueprintCallable, Category = "Locomotion", meta = (BlueprintThreadSafe))
	void ApplyStrafeBlendSpace(const FAnimUpdateContext& Context, const FAnimNodeReference& Node);

protected:
	// 目前步態（離散）。C++ 狀態機推進；用來決定 CurrentClip。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	EFightGait Gait = EFightGait::Idle;

	// 目前要播的 clip → AnimGraph 單一 Sequence Player 的 Sequence pin 綁這個。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	TObjectPtr<UAnimSequenceBase> CurrentClip;

	// 目前 clip 是否循環（循環步態=true；起步/收尾一次性=false）→ Sequence Player 的 Loop pin 綁這個。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bShouldLoop = true;

	// 水平移動速率（cm/s）。Root Motion 驅動下＝root motion 帶出的實速（供參考/除錯）。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float GroundSpeed = 0.f;

	// 玩家移動輸入量（鍵盤滿推≈1、手把類比給部分值）。Root Motion 驅動下用它決定 Walk/Run。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float MoveInputAmount = 0.f;

	// 是否意圖衝刺（讀玩家衝刺鍵）。決定 Run vs Sprint。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bWantsToSprint = false;

	// 移動方向相對角色朝向，-180~180 度。→ Blend Space 的 Direction 軸（鎖定 strafe 用；
	// 非鎖定且 bOrientRotationToMovement=true 時恆約 0）。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float Direction = 0.f;

	// 是否處於「鎖定 strafe」狀態（鎖定中、非衝刺移動、且在地面）。
	// → AnimGraph 的「Blend Poses by bool」：true 走八向 strafe Blend Space、false 走原本正面 locomotion。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bStrafing = false;

	// strafe Blend Space 的「速度」軸值（離散：Idle=0 / Walk=StrafeWalkBlendSpeed / Run=StrafeRunBlendSpeed）。
	// 離散值＝精準落在 Blend Space 的某一列 → 不會出現「半走半跑」的混合姿勢（與正面 locomotion 同一原則）。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float StrafeSpeed = 0.f;

	// 是否在空中（跳躍 / 墜落）。→ 給 AnimGraph 的「Blend Poses by bool」切換地面/空中。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bIsFalling = false;

	// 是否正在移動（有加速意圖且有速度）。→ Idle/Move 判斷、停步用。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool bIsMoving = false;

	// 完整速度向量（備用，例如做 lean / 額外效果）。
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	FVector Velocity = FVector::ZeroVector;

	// --- 步態判定門檻（Root Motion 驅動：用「輸入意圖」選步態；設計師在 ABP_Hero Class Defaults 可調）---
	// 輸入量低於此值 = Idle（搖桿 deadzone / 沒按方向鍵）。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Gait", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float MoveInputDeadzone = 0.1f;

	// 輸入量達此值 = Run，低於則 Walk（鍵盤滿推≈1=Run；手把類比輕推=Walk）。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Gait", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float WalkRunInputThreshold = 0.7f;

	// 由較快步態降到 Walk 的延遲（秒）：輸入要在 Walk 帶停留超過此值才真的降到 Walk。
	// 防止快速放開搖桿時瞬間掠過 Walk 而誤觸 WalkStop（應為 RunStop）。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Gait", meta = (ClampMin = "0.0"))
	float DownShiftDelay = 0.12f;

	// --- 鎖定 strafe Blend Space 的速度軸對照（須與 BS_Strafe 的列位置一致）---
	// Walk 列在 Blend Space「速度」軸上的座標值（餵 StrafeSpeed）。建議＝角色 WalkSpeed。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "0.0"))
	float StrafeWalkBlendSpeed = 150.f;

	// Run 列在 Blend Space「速度」軸上的座標值（餵 StrafeSpeed）。建議＝角色 RunSpeed、且＝Blend Space 速度軸上限。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "0.0"))
	float StrafeRunBlendSpeed = 375.f;

	// 速度軸（StrafeSpeed）朝目標列值的平滑插值速率（FInterpTo）。★不用 inert 而用插值，避免力道爬升時的速度換列
	// 打斷方向 snap 的混合（搖桿反向甩的根因）。★ 越大越快接近目標(接近離散跳)、越小越平滑。建議 8~14。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "0.5"))
	float StrafeSpeedInterpRate = 10.f;

	// ⚠️ 過渡平滑「不」靠 Blend Space 的 Smoothing Time（它平滑輸入座標、會掃過中間樣本 → 右↔左閃前方、起跑閃 Walk）；
	//    BS_Strafe 兩軸 Smoothing Time 必設 0。方向/速度過渡分兩路（見下）。
	// 大幅反向 / 起步 / 速度換列時的 inertialization 混合時間（秒）：姿勢空間直接混、不碰中間樣本。0=硬切。建議 0.1~0.2。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "0.0"))
	float StrafeBlendTime = 0.15f;

	// 「連續旋轉」時方向的等速跟隨上限（度/秒）：搖桿持續繞圈時 Direction 以此速度平滑轉向跟隨輸入 →
	// strafe 姿勢平順旋轉、不每幀 snap 閃現。越大越跟手（繞圈延遲小）、越小越「重」。建議 540~900。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "0.0"))
	float StrafeDirectionTurnRate = 720.f;

	// 「上一幀輸入算不算穩定(沒在轉)」的逐幀角度門檻（度）。上一幀變化 < 此值＝穩定 → 這一幀若又大變(> Snap 門檻)＝離散跳變→snap+inert；
	// 上一幀就在轉(≥ 此值)＝連續旋轉(繞圈)→平滑跟隨、不 snap。須明顯小於 StrafeDirectionSnapThreshold(35)。建議 10~18。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "0.0", ClampMax = "35.0"))
	float StrafeInputStableThreshold = 15.f;

	// 「近反向的大幅單幀翻轉」門檻（度）：單幀輸入方向變化 > 此值 → 一律當反向、snap+inert（不論當下在不在動）。
	// 修「搖桿反向甩不保證經過中心歸零 → 被當連續旋轉掃過中間＝甩」：複製鍵盤「反向必經中心 0→乾淨換向」的防呆。
	// 須遠大於繞圈的單幀變化（繞圈再快也 <35°/幀）→ 不會誤判繞圈。建議 100~140；越小越容易把快速繞圈也判成反向(會 snap)。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "45.0", ClampMax = "180.0"))
	float StrafeReversalSnapThreshold = 120.f;


	// 「輸入方向跳變」門檻（度）：單幀內玩家輸入方向變化 > 此值 → 視為離散跳變 → 在跳變「起始幀」觸發一次 inertialization
	// （姿勢空間混合、不掃過中間樣本）。鍵盤每次換向都是 ≥45° 的瞬間跳變 → 會觸發 → 有 blend；
	// 手把連續繞圈每幀變化小（< 此值）→ 不觸發 → blend space 直接平順跟隨連續輸入。
	// ⚠️ 設太高（如 100）只有反向(180°)才 blend、其他換向(45/90°)無 blend；建議 30~45（剛好低於鍵盤最小換向 45°）。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float StrafeDirectionSnapThreshold = 35.f;

	// strafe 停步寬限時間（秒）：輸入剛歸零的這段時間內「不」往 Idle 收 —— 反向切換（D→A）中間的 1~數幀無輸入
	// 不會閃一下 Idle 動畫；真的放開超過此時間才停。設 0 = 立即停（會復現閃 Idle）。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Strafe", meta = (ClampMin = "0.0"))
	float StrafeStopGraceTime = 0.15f;

	// --- locomotion clips（設計師在 ABP_Hero Class Defaults 指定；單一 Sequence Player 由 C++ 選播）---
	// 循環 clip（建議都填）：
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> IdleAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> RunAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> SprintAnim;
	// 起步/收尾 clip（選填）：留空 = 該步態無起步/收尾、直接切換；C++ 自動讀 clip 長度，不用填時長。
	// 目前資源只有快跑起步 → 只需填 SprintStartAnim，其餘留空。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkStartAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> WalkStopAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> RunStartAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> RunStopAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> SprintStartAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> SprintStopAnim;
	// 空中（physics 跳躍）clip：JumpStart/JumpLand 一次性、JumpFall 循環。
	// ⚠️ physics 跳：這 3 支務必把 Asset Details > Root Motion 的「Enable Root Motion」關掉（否則水平軌跡會被動畫帶歪）。
	// 留空 = 略過該段（JumpStart 空→直接滯空；JumpLand 空→直接回地面），不會卡住。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> JumpStartAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> JumpFallAnim;
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Clips")
	TObjectPtr<UAnimSequenceBase> JumpLandAnim;

	// 進入空中時，垂直速度高於此值 = 主動跳躍（播 JumpStart）；否則 = 走下平台墜落（直接播 JumpFall）。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Gait", meta = (ClampMin = "0.0"))
	float JumpRiseSpeedThreshold = 100.f;

	// clip 切換時的 inertialization 平滑混合時間（秒）；0=硬切。
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion", meta = (ClampMin = "0.0"))
	float ClipBlendTime = 0.15f;

private:
	// 於 NativeInitializeAnimation / NativeUpdateAnimation 快取，之後 thread-safe 更新只讀。
	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwningCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent> MovementComponent;

	// 玩家角色（用來讀衝刺鍵 / 起跳前搖）；Boss 等非玩家角色為 null。
	UPROPERTY(Transient)
	TObjectPtr<AFightPlayerCharacter> OwningPlayer;

	// 是否正在「起跳前搖」（玩家在地面播 JumpStart、尚未離地）。讀自玩家，決定是否進 JumpStart 步態。
	bool bJumpWindup = false;

	// 是否正在「落地緩衝」（硬落地踩實窗）。讀自玩家：true 時移動中落地仍播 JumpLand（有重量感、不滑步）。
	bool bLandingRecovery = false;

	// 玩家是否要求「鎖定 strafe」（鎖定中且非衝刺移動）。在 game thread 讀玩家、快取給 thread-safe 更新用。
	bool bLockStrafeRequested = false;

	// 玩家「相機相對」的移動輸入世界方向（game thread 快取）。strafe（root motion 驅動）時用它算 Direction —
	// 不能用速度算（速度＝所選 clip 的 root motion，會循環）。
	FVector CachedMoveInputDir = FVector::ZeroVector;

	// strafe 距上次「有移動輸入」後經過的時間（秒）；< StrafeStopGraceTime 時不往 Idle 收（停步寬限）。
	float StrafeNoInputTime = 0.f;

	// 由 thread-safe 更新設旗標、ApplyStrafeBlendSpace（在 anim graph update context 內）消費：
	// 要求一次 inertialization（方向反向跳變 / 起步 / 速度換列時）。
	bool bRequestStrafeInert = false;

	// 上一幀的玩家輸入世界方向（strafe 用）：算逐幀方向變化量，分辨「離散跳變」與「連續旋轉」。無輸入時設為 0。
	FVector LastCachedInputDir = FVector::ZeroVector;

	// 上一幀的輸入逐幀變化量（度）：判斷「上一幀是否在轉」。無輸入時設 0（視為穩定 → 下次大變＝跳變→snap）。
	float LastInputAngleDelta = 0.f;

	// 上一次套用到 Sequence Player 的 clip（用來偵測 CurrentClip 是否改變）。
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> LastAppliedClip;

	// 在 Start/Stop 過場狀態中已累積的時間（秒）。
	float StateTime = 0.f;

	// 「降到 Walk」累積的等待時間（秒），達 DownShiftDelay 才真的降檔。
	float DownShiftTimer = 0.f;

	// 一次性 clip（起步/收尾）是否已快播到結尾。由節點函式依「實際播放位置」設定，
	// 狀態機據此推進（取代用 StateTime 估算，避免與動畫實際進度脫節導致卡在最後一幀）。
	bool bTransitionClipNearEnd = false;

	// 起步/收尾狀態機：依目標基礎步態與「clip 長度」推進 Gait（Idle↔Start↔Loop↔Stop）。
	void UpdateGaitStateMachine(float DeltaSeconds, EFightGait TargetBase);
	// 空中狀態機（起跳→滯空→落地）；優先於地面狀態機，落地直接回對應循環步態（不重播起步）。
	void UpdateAirStateMachine(EFightGait TargetBase);
	void SetGaitState(EFightGait NewGait);
	// 起步/收尾時長＝對應 clip 的 GetPlayLength()（無 clip 回 0 = 略過該過場）。
	float GetStartDuration(EFightGait BaseGait) const;
	float GetStopDuration(EFightGait BaseGait) const;
	// 某步態對應要播的 clip。
	UAnimSequenceBase* GetClipForGait(EFightGait G) const;
};
