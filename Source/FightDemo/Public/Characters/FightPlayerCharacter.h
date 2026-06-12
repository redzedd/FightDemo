// FightDemo — 玩家角色：第三人稱相機 + Enhanced Input（鍵盤/滑鼠與 Xbox 手把共用同一組 Input Action）
#pragma once

#include "CoreMinimal.h"
#include "Characters/FightCharacterBase.h"
#include "Engine/TimerHandle.h"
#include "FightPlayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
class UUserWidget;
class UFightTargetingComponent;
struct FInputActionValue;
enum class EFightAttackInput : uint8;

UCLASS()
class FIGHTDEMO_API AFightPlayerCharacter : public AFightCharacterBase
{
	GENERATED_BODY()

public:
	AFightPlayerCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void PawnClientRestart() override;

	// 是否處於體力疲勞（無法衝刺）狀態 —— 供 UI 顯示提示。
	UFUNCTION(BlueprintPure, Category = "Stamina")
	bool IsStaminaExhausted() const { return bStaminaExhausted; }

	// 動作（閃避/攻擊等）目前能否消耗體力：疲勞時不行（與「無法衝刺」同一條件）。供 GAS 能力 CanActivate 判斷。
	UFUNCTION(BlueprintPure, Category = "Stamina")
	bool CanSpendStamina() const { return !bStaminaExhausted; }

	// 消耗一次性體力（動作用）。即使體力不足也扣到剩下的（最低 0）；扣到 0 立即進疲勞；並重置回復延遲計時
	//（動作會中斷體力回復）。閃避能力在 ActivateAbility 呼叫。
	UFUNCTION(BlueprintCallable, Category = "Stamina")
	void SpendStamina(float Amount);

	// 是否「意圖衝刺」（按住衝刺鍵且未疲勞）。供 AnimInstance 決定 Sprint 步態。
	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsSprintIntent() const { return bWantsToSprint && !bStaminaExhausted; }

	// 是否正在「起跳前搖」（地面播 JumpStart、尚未離地）。供 AnimInstance 進入 JumpStart 步態。
	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsJumpWindupActive() const { return bJumpWindupActive; }

	// 由 JumpStart 動畫上的「Jump Liftoff」notify（或後援計時器）呼叫：真正施加跳躍力。
	UFUNCTION(BlueprintCallable, Category = "Movement")
	void PerformJumpLiftoff();

	// 是否正在「落地緩衝」（硬落地後的踩實窗）。供 AnimInstance 決定移動中是否仍播 JumpLand（不直接接跑）。
	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsLandingRecovery() const { return bLandingRecovery; }

	// 攻擊期間鎖移動：由攻擊能力 ActivateAbility 設 true、EndAbility 設 false。鎖住時 Move() 不平移（但仍記錄輸入方向）。
	virtual void SetActionMovementLocked(bool bLocked) override { bActionMovementLocked = bLocked; }

	// 受擊演出開始 → 取消進行中的跳躍前搖（清計時 + 旗標），避免「前搖中被打斷受擊卻仍起跳」。
	virtual void OnHitReactBegin() override;

	// 玩家當下「相機相對」的移動輸入世界方向（放開時歸零）。即使攻擊鎖移動也會記錄 → 供閃避取向 / 連段取消判斷。
	UFUNCTION(BlueprintPure, Category = "Movement")
	FVector GetMoveInputWorldDir() const { return MoveInputWorldDir; }

	// 是否正在鎖定目標（委派給 TargetingComponent）。供 UI / 表演查詢。
	UFUNCTION(BlueprintPure, Category = "LockOn")
	bool IsLockedOn() const;

	// 鎖定 strafe 面向是否生效（鎖定中且非衝刺移動）。供 AnimInstance 決定 bStrafing。
	UFUNCTION(BlueprintPure, Category = "LockOn")
	bool IsLockStrafeActive() const;

	// 攻擊吸附貼身：在 Duration 秒內以 sweep 位移到 Destination（由攻擊能力 ApplyAttackSnap 呼叫）。Duration≤0 = 瞬間。
	void StartAttackWarp(const FVector& Destination, float Duration);
	void StopAttackWarp();

	// 攻擊 AutoFace：每段開頭起的 Duration 秒內，以 TurnRateDegPerSec（度/秒）平滑轉向面對 Target，時間到即停（不追整段動畫）。
	// Duration≤0＝瞬間朝向一次即停。由攻擊能力 ApplyAttackSnap 每段呼叫（重置時間窗）；EndAbility 呼叫 StopAttackFace 停止。
	void StartAttackFace(AActor* Target, float TurnRateDegPerSec, float Duration);
	void StopAttackFace();

	// --- 開場演出 / 過場（由 Boss 的 EncounterComponent 呼叫）---
	// 淡入/淡出 HUD（render opacity 漸變）。Duration ≤ 0 = 立即。
	UFUNCTION(BlueprintCallable, Category = "UI")
	void SetHUDVisible(bool bVisible, float Duration);

	// 進入過場：停止移動 + 鎖住輸入 + 解除鎖定（開場演出期間玩家不能動）。
	UFUNCTION(BlueprintCallable, Category = "Cinematic")
	void EnterCinematic();

	// 離開過場：還原輸入控制。
	UFUNCTION(BlueprintCallable, Category = "Cinematic")
	void ExitCinematic();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// 死亡：先跑基底（播死亡動畫 + 排程定格），再鎖住玩家操作（解鎖定 / 清輸入 / DisableInput）。
	virtual void HandleDeath(AActor* Killer) override;
	// 死亡動畫定格後：建立 Game Over UI 並開始淡入；切 UI 輸入模式 + 聚焦 widget，讓「任意鍵重置場景」收得到。
	virtual void OnDeathAnimComplete() override;

	// --- UI（HUD）---
	// 設計師在 BP_PlayerCharacter 的 Class Defaults 指定為 WBP_HUD。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UUserWidget> HUDWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HUDWidget;

	// Game Over 畫面：設計師在 BP_PlayerCharacter 指定為 WBP_GameOver（父類別＝UFightGameOverWidget）。留空＝死亡不顯示 UI。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<class UFightGameOverWidget> GameOverWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<class UFightGameOverWidget> GameOverWidget;

	// --- 相機 ---
	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	// --- 鎖定目標（Lock-on）---
	// 鎖定邏輯（找目標 / 框相機 / 面向目標）的元件；可調參數在此元件的 Details。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LockOn")
	TObjectPtr<UFightTargetingComponent> TargetingComponent;

	// --- Enhanced Input：設計師在 BP_PlayerCharacter 的 Class Defaults 指派以下資產 ---
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Combat")
	TObjectPtr<UInputAction> AttackLightAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Combat")
	TObjectPtr<UInputAction> AttackHeavyAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Combat")
	TObjectPtr<UInputAction> DodgeAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Combat")
	TObjectPtr<UInputAction> BlockAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Combat")
	TObjectPtr<UInputAction> ParryAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Combat")
	TObjectPtr<UInputAction> LockOnAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Combat")
	TObjectPtr<UInputAction> SprintAction;

	// --- 移動速度 / 衝刺（Details 可調）---
	// 【速度驅動 locomotion】角色由 CharacterMovement 速度推動，這三個值＝實際移動速率（cm/s）。
	// 直接設給 MaxWalkSpeed；ABP 的 Blend Space 讀「實際 GroundSpeed」做混合，
	// 所以 Blend Space 的 Speed 軸上限請對齊 SprintSpeed（見 UFightAnimInstance）。

	// 走路速率（cm/s）。目前鍵盤恆滿推 = 跑，無走路；走路保留給手把類比輕推 / 之後調整用。
	// 也供體力門檻對照。
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float WalkSpeed = 180.f;

	// 跑步速率（cm/s）。非衝刺時 MaxWalkSpeed = 此值。
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float RunSpeed = 375.f;

	// 衝刺速率（cm/s）。按住衝刺且未疲勞時 MaxWalkSpeed = 此值。Blend Space Speed 軸上限對齊此值。
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float SprintSpeed = 600.f;

	// 角色轉向速率（度/秒，Yaw）。越大轉越快、越小越「重」。在 BeginPlay 套到 CharacterMovement.RotationRate
	//（請改這裡，不要改 Character Movement 面板的 Rotation Rate，會被蓋過）。0 = 立即朝向（瞬轉）。
	UPROPERTY(EditDefaultsOnly, Category = "Movement", meta = (ClampMin = "0.0"))
	float RotationRateYaw = 500.f;

	// 鎖定 strafe 時把搖桿「移動方向」吸附到 8 向（只改方向、保留類比力道＝走/跑）。
	// ⚠️ 預設關閉：實測發現吸附把連續類比輸入切成一格一格 45° 跳變，反而讓快速繞圈「每跨一格就 snap 一次」＝閃現更嚴重。
	// 改用 FightAnimInstance 的「連續旋轉→平滑跟隨／靜止突跳→snap+inert」處理，搖桿維持 360° 類比移動更自然。保留此開關備用。
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	bool bSnapMoveTo8Directions = false;

	// 8 向吸附的邊界遲滯（度）：搖桿停在兩向交界(離 sector 中心 22.5°)附近時，要再多偏離此角度才換向 → 避免交界逐幀抖動。
	// 0 = 無遲滯（交界處可能抖）。建議 5~12。
	UPROPERTY(EditDefaultsOnly, Category = "Movement", meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float MoveSnapHysteresisDeg = 8.f;

	// --- 輸入阻尼（Input Damping）：鎖定 strafe 時平滑「移動輸入」以減少八向動畫原地抽動 ---
	// 開啟後，鎖定 strafe 時對搖桿/方向鍵的輸入軸做低通濾波（Vector2DInterpTo 朝目標平滑插值，同時平滑方向與力道）。
	//  - 快速來回甩桿/連續快速變換方向 → 濾波值被反覆拉回中心附近（力道變小）→ 角色幾乎不動、動畫穩定 → 消除原地抽動。
	//  - 持續繞圈 → 濾波值慢一拍貼著輸入跟隨（不經過中心）→ 平順旋轉。
	//  - 真的反向（按住一邊再按住另一邊）→ 濾波值經過中心 deadzone → 觸發 AnimInstance 既有的「乾淨換向 snap」。
	// 代價：方向反應略有延遲（阻尼本質，強度可調）。非鎖定/衝刺解除 strafe 時不作用（自由跑動維持即時手感）。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Input Damping")
	bool bEnableInputDamping = true;

	// 輸入阻尼強度＝平滑插值速率（FInterpTo 的 InterpSpeed）。
	// ★越大越跟手（阻尼越弱、延遲越小、抽動抑制越少）；★越小越平滑（阻尼越強、抽動越少但延遲越明顯）。
	// 建議 6~15：先用預設 8 試手感，抽動仍明顯就調小（如 5），覺得太鈍就調大（如 12）。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Input Damping", meta = (ClampMin = "0.1"))
	float InputDampingSpeed = 8.f;

	// --- 跳躍（Details 可調）---
	// ⚠️ 這四個值在 BeginPlay 套到 CharacterMovement / ACharacter，所以請改「這裡(Movement|Jump)」而非 Character Movement 面板的對應欄位（會被蓋過）。
	// 起跳垂直初速（cm/s）。太大會跳出螢幕；魂系手感建議 380~480。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump")
	float JumpHeightVelocity = 420.f;

	// 按住跳躍鍵可額外延長上升的時間（秒）。0 = 每次跳一樣高（建議，修「忽大忽小」）；>0 = 可變跳躍（按越久越高）。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump", meta = (ClampMin = "0.0"))
	float JumpHoldTime = 0.f;

	// 可連續跳躍次數。1 = 單段跳（建議）；2 = 二段跳。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump", meta = (ClampMin = "1"))
	int32 MaxJumpCount = 1;

	// 空中水平操控 0~1。0 = 空中完全不能改方向（最硬派）；0.2 給一點微調。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AirControlAmount = 0.2f;

	// 動畫驅動起跳：true = 按下後先在地面播 JumpStart 前搖，等動畫的「Jump Liftoff」notify（或下方後援時間）才真正施力（更貼動畫、起跳慢一拍）；false = 按下立即跳。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump")
	bool bUseAnimatedJump = true;

	// 動畫起跳後援：前搖超過此秒數仍沒收到 Liftoff notify，就強制起跳（避免漏放 notify 卡在前搖）。建議 ≤ JumpStart clip 長度。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump", meta = (ClampMin = "0.05"))
	float JumpWindupMaxTime = 0.5f;

	// --- 落地緩衝（重量感）---
	// 落地當下「下墜峰值速度」≥ 此值才算「硬落地」→ 播落地緩衝(JumpLand)＋短暫降速踩實。
	// 一般跳躍落地的衝擊速度 ≈ JumpHeightVelocity(420)；走下小平台則較低。設在兩者之間 = 只有真正的落下/跳躍有重量。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump", meta = (ClampMin = "0.0"))
	float HardLandingSpeedThreshold = 350.f;

	// 落地緩衝時長（秒）：這段期間把速度壓低「踩實」再線性回到全速。建議 ≈ JumpLand clip 長度。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump", meta = (ClampMin = "0.0"))
	float HardLandingRecoverTime = 0.2f;

	// 落地瞬間的速度下限比例（0~1）：越低踩得越實（0.15 ≈ 幾乎定住再衝出去），之後在緩衝時間內線性回到 1。
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Jump", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LandingSpeedMultiplier = 0.15f;

	// --- 體力（Details 可調）---
	// 衝刺時每秒消耗的體力
	UPROPERTY(EditDefaultsOnly, Category = "Stamina")
	float SprintStaminaCostPerSecond = 25.f;

	// 實際移動速度 ≥ 此門檻才算「真的在衝刺」而扣體力（設在 RunSpeed 與 SprintSpeed 之間）。
	// 起步加速段未達門檻不扣、站著按衝刺(速度0)不扣 —— 天然取代舊的 RunFast loop 旗標。
	UPROPERTY(EditDefaultsOnly, Category = "Stamina", meta = (ClampMin = "0.0"))
	float SprintStaminaSpeedThreshold = 450.f;

	// 每秒回復的體力
	UPROPERTY(EditDefaultsOnly, Category = "Stamina")
	float StaminaRegenPerSecond = 20.f;

	// 最後一次消耗體力後，隔多久才開始回復（秒）
	UPROPERTY(EditDefaultsOnly, Category = "Stamina")
	float StaminaRegenDelay = 1.0f;

	// 體力歸零後，需回復到 MaxStamina 的此比例（0~1）才能再次衝刺
	UPROPERTY(EditDefaultsOnly, Category = "Stamina", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SprintRecoverFraction = 0.3f;

	// --- 輸入回呼 ---
	void Move(const FInputActionValue& Value);
	void MoveCompleted(const FInputActionValue& Value); // 放開移動鍵：歸零 MoveInputWorldDir
	void Look(const FInputActionValue& Value);

	void OnJumpPressed();
	void OnAttackLight();
	void OnAttackHeavy();
	void OnDodge();
	void OnBlockStarted();
	void OnBlockCompleted();
	void OnParry();
	void OnLockOn();
	void OnSprintStarted();
	void OnSprintCompleted();

private:
	// 用 GameplayTag 啟用能力（地基階段尚未授予能力時為安全的 no-op）
	void ActivateAbilityByTag(const struct FGameplayTag& AbilityTag);

	// 攻擊輸入路由：能力進行中 → 推進連段；否則找對應 AttackInput 的攻擊能力子類別啟用。
	void TriggerAttack(EFightAttackInput AttackInput);

	// 把移動輸入軸（相機相對 2D：X=右、Y=前）的「方向」吸附到最近的 8 向、保留原始力道；含邊界遲滯（避免交界抖動）。
	// 維護 LastMoveSnapSector。鎖定 strafe 時於 Move() 呼叫。
	FVector2D SnapMoveAxisTo8(const FVector2D& RawAxis);

	// 體力更新（在 Tick 內）。衝刺意圖 + 實際速度達門檻才扣。
	void UpdateStamina(float DeltaSeconds);

	bool bWantsToSprint = false;
	float TimeSinceStaminaUse = 0.f;
	bool bStaminaExhausted = false;

	// 動畫起跳：是否正在前搖（地面播 JumpStart、尚未施力離地）。
	bool bJumpWindupActive = false;
	// 前搖後援計時器（沒收到 Liftoff notify 時強制起跳）。
	FTimerHandle JumpWindupTimerHandle;

	// 落地緩衝：是否在踩實窗內、剩餘時間、以及本次下墜的峰值速度（判斷落地力道）。
	bool bLandingRecovery = false;
	float LandingRecoverTimer = 0.f;
	float PeakFallSpeed = 0.f;

	// 攻擊期間鎖移動輸入（攻擊能力設定）。
	bool bActionMovementLocked = false;

	// 玩家當下「相機相對」的移動輸入世界方向（Move 記錄、MoveCompleted 歸零）。鎖移動時仍記錄，供閃避取向 / 連段取消。
	FVector MoveInputWorldDir = FVector::ZeroVector;

	// 8 向吸附的遲滯狀態：目前所在的 8-向 sector（0~7；-1 = 無輸入 / 剛放開 / 剛進 strafe，下次直接就近吸附不套遲滯）。
	// 由 Move()/SnapMoveAxisTo8 維護、MoveCompleted 重置。
	int32 LastMoveSnapSector = -1;

	// 輸入阻尼的濾波狀態（相機相對 2D 軸：X=右、Y=前）。Move() 每幀朝原始輸入 Vector2DInterpTo；MoveCompleted 歸零。
	FVector2D DampedMoveAxis = FVector2D::ZeroVector;

	// 攻擊吸附貼身位移狀態（在 Tick 內插值移動到鎖定敵人身旁）。
	bool bAttackWarping = false;
	FVector AttackWarpStart = FVector::ZeroVector;
	FVector AttackWarpEnd = FVector::ZeroVector;
	float AttackWarpElapsed = 0.f;
	float AttackWarpDuration = 0.f;

	// 攻擊 AutoFace 狀態（在 Tick 內平滑轉向目標，只在每段開頭 AttackFaceDuration 秒內生效）。
	bool bAttackFacing = false;
	TWeakObjectPtr<AActor> AttackFaceTarget;
	float AttackFaceTurnRate = 720.f; // 度/秒
	float AttackFaceElapsed = 0.f;     // 本段已追面時間
	float AttackFaceDuration = 0.2f;   // 追面時間窗（秒）；過了就停、不追整段

	// HUD 淡入淡出狀態（render opacity 等速漸變，在 Tick 內套到 HUDWidget）。
	float HUDOpacity = 1.f;
	float HUDTargetOpacity = 1.f;
	float HUDFadeRate = 0.f; // 每秒變化量（1/Duration）

	// 是否處於過場（開場演出）凍結狀態。
	bool bCinematicMode = false;
};
