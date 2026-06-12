// FightDemo — 玩家角色實作
#include "Characters/FightPlayerCharacter.h"

#include "AbilitySystem/FightAbilitySystemComponent.h"
#include "AbilitySystem/FightGameplayTags.h"
#include "AbilitySystem/FightDodgeAbility.h"
#include "AbilitySystem/FightAttackAbility.h"
#include "Player/FightTargetingComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Blueprint/UserWidget.h"
#include "UI/FightGameOverWidget.h"
#include "AbilitySystem/CombatAttributeSet.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Engine/Engine.h"

AFightPlayerCharacter::AFightPlayerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true; // 衝刺/體力需要每幀更新

	// 角色朝移動方向轉，控制旋轉只驅動相機（標準第三人稱）。
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.f, 500.f, 0.f);
		// 攻擊/閃避 Montage 帶 Root Motion 期間仍允許物理轉向，否則動畫播放中無法朝輸入方向微調朝向。
		// （鎖定 Boss 里程碑會改成面向目標，屆時調整此處與 bOrientRotationToMovement。）
		MoveComp->bAllowPhysicsRotationDuringAnimRootMotion = true;
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 350.f;
	CameraBoom->bUsePawnControlRotation = true; // 由控制旋轉（滑鼠 / 右類比）帶動

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// 鎖定目標元件：鎖定時控制相機框取目標、讓角色面向目標（strafe）。參數在此元件 Details 可調。
	TargetingComponent = CreateDefaultSubobject<UFightTargetingComponent>(TEXT("TargetingComponent"));
}

void AFightPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = RunSpeed;
		// 轉向速率統一在此套用（可在 BP 改 RotationRateYaw 調手感；避免 CharacterMovement 面板殘留值）。
		MoveComp->RotationRate = FRotator(0.f, RotationRateYaw, 0.f);
		// 跳躍參數統一在此套用（保證一致、避免 BP CharacterMovement 面板殘留值造成忽大忽小/跳太高）。
		MoveComp->JumpZVelocity = JumpHeightVelocity;
		MoveComp->AirControl = AirControlAmount;
		// 不對物理物件施力：避免玩家靠近/重疊到「在模擬物理」的角色（如怪物 mesh）時把它彈飛。
		MoveComp->bEnablePhysicsInteraction = false;
	}
	JumpMaxHoldTime = JumpHoldTime; // 0 = 固定跳躍高度（不可變跳）
	JumpMaxCount = MaxJumpCount;

	// 玩家膠囊對 Pawn 設 Block：實心、被 Boss 擋住、不能穿過。
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	}

	// ⚠️ 撞飛根因：玩家的 Mesh(CharacterMesh) 的 Physics Asset 碰撞 body 會穿進 Boss 膠囊並推它（玩家移動時把 Boss 解穿透彈飛）。
	// 元件層級改 Pawn response 蓋不到每根 body → 直接把整個 Mesh 碰撞關掉（NoCollision）。
	// 玩家的實心/被命中都靠膠囊，Mesh 純視覺不需要碰撞；死亡 ragdoll 由 HandleDeath 設 "Ragdoll" profile 再開，不受影響。
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// 建立並顯示 HUD（僅本機控制的玩家）。HUDWidgetClass 由設計師指定 WBP_HUD。
	if (IsLocallyControlled() && HUDWidgetClass)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			HUDWidget = CreateWidget<UUserWidget>(PC, HUDWidgetClass);
			if (HUDWidget)
			{
				HUDWidget->AddToViewport();
			}
		}
	}
}

void AFightPlayerCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	// 在此加入 Mapping Context（保證 LocalPlayer 已就緒）。鍵鼠與手把綁定同一組 IMC。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		// ⚠️ 重置輸入模式回「Game Only」：Game Over 畫面曾設 FInputModeUIOnly（其 SetIgnoreInput(true) 是設在
		//   GameViewportClient 上，而 viewport client 由 GameInstance 持有、**跨 OpenLevel 不會重建** → 重載關卡後仍殘留
		//   ignore input ＝新玩家完全不能操作。每次玩家重生在此強制設回 GameOnly（SetIgnoreInput(false)）根治。
		PC->SetInputMode(FInputModeGameOnly());

		if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
				ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
			{
				Subsystem->ClearAllMappings();
				if (DefaultMappingContext)
				{
					Subsystem->AddMappingContext(DefaultMappingContext, 0);
				}
			}
		}
	}
}

void AFightPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC)
	{
		return;
	}

	if (MoveAction)
	{
		EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AFightPlayerCharacter::Move);
		// 放開移動鍵：歸零記錄的輸入方向（避免閃避/連段取消讀到殘留的舊方向）。
		EIC->BindAction(MoveAction, ETriggerEvent::Completed, this, &AFightPlayerCharacter::MoveCompleted);
	}
	if (LookAction)
	{
		EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &AFightPlayerCharacter::Look);
	}
	if (JumpAction)
	{
		// 起跳走 OnJumpPressed：bUseAnimatedJump 時先播前搖、等離地幀才施力（見 OnJumpPressed/PerformJumpLiftoff）。
		EIC->BindAction(JumpAction, ETriggerEvent::Started, this, &AFightPlayerCharacter::OnJumpPressed);
		EIC->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	}

	// 戰鬥（地基階段為占位：尚未授予能力時 ActivateAbilityByTag 為 no-op）
	if (AttackLightAction)
	{
		EIC->BindAction(AttackLightAction, ETriggerEvent::Started, this, &AFightPlayerCharacter::OnAttackLight);
	}
	if (AttackHeavyAction)
	{
		// 重擊若用 Hold trigger，會在達到 Hold 門檻時觸發 Triggered。
		EIC->BindAction(AttackHeavyAction, ETriggerEvent::Triggered, this, &AFightPlayerCharacter::OnAttackHeavy);
	}
	if (DodgeAction)
	{
		EIC->BindAction(DodgeAction, ETriggerEvent::Started, this, &AFightPlayerCharacter::OnDodge);
	}
	if (BlockAction)
	{
		// 按住型：Started 開始格擋、Completed 放開結束。
		EIC->BindAction(BlockAction, ETriggerEvent::Started, this, &AFightPlayerCharacter::OnBlockStarted);
		EIC->BindAction(BlockAction, ETriggerEvent::Completed, this, &AFightPlayerCharacter::OnBlockCompleted);
	}
	if (ParryAction)
	{
		// 招架若用 Tap trigger，於放開（Triggered）時觸發。
		EIC->BindAction(ParryAction, ETriggerEvent::Triggered, this, &AFightPlayerCharacter::OnParry);
	}
	if (LockOnAction)
	{
		EIC->BindAction(LockOnAction, ETriggerEvent::Started, this, &AFightPlayerCharacter::OnLockOn);
	}
	if (SprintAction)
	{
		// 按住型：按下開始衝刺、放開結束。
		EIC->BindAction(SprintAction, ETriggerEvent::Started, this, &AFightPlayerCharacter::OnSprintStarted);
		EIC->BindAction(SprintAction, ETriggerEvent::Completed, this, &AFightPlayerCharacter::OnSprintCompleted);
	}
}

void AFightPlayerCharacter::Move(const FInputActionValue& Value)
{
	FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller)
	{
		return;
	}

	// 鎖定 strafe 時把「移動方向」吸附到 8 向（只改方向、保留類比力道＝輕推走/推到底跑）→ 搖桿與鍵盤的
	// 八向 strafe 動畫過渡一致：連續類比方向會讓 strafe Blend Space 逐幀掃過中間姿勢（甩動/看不到乾淨過渡）；
	// 吸附成 8 向後每次換向都是一次離散跳變＝乾淨的 snap+inertialization，與鍵盤完全相同。
	// 非鎖定 / 衝刺解除 strafe → 維持 360° 類比（自由跑動滑順）。鍵盤本來就是 8 向，吸附對它無作用。
	const bool bSnapActive = bSnapMoveTo8Directions && IsLockStrafeActive();
	if (bSnapActive)
	{
		Axis = SnapMoveAxisTo8(Axis);
	}
	else
	{
		LastMoveSnapSector = -1; // 離開 strafe：重置遲滯，下次進 strafe 重新就近吸附
	}

	// 輸入阻尼（Input Damping）：鎖定 strafe 時對輸入軸做低通濾波 → 快速變換方向不會立刻反映到動畫方向，消除八向原地抽動。
	// 用 Vector2DInterpTo 同時平滑「方向與力道」：快速來回甩桿時濾波值被反覆拉回中心附近（力道小）→ 角色幾乎不動、動畫穩定；
	// 持續繞圈時濾波值貼著輸入慢一拍跟隨（不經過中心）→ 平順旋轉；真的反向則濾波值經過中心 deadzone → 觸發既有的乾淨換向。
	// 非鎖定/衝刺解除 strafe → 不阻尼，濾波狀態跟著原始輸入（下次進 strafe 不會跳一下）。
	const bool bDampActive = bEnableInputDamping && IsLockStrafeActive();
	if (bDampActive)
	{
		const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
		DampedMoveAxis = FMath::Vector2DInterpTo(DampedMoveAxis, Axis, Dt, InputDampingSpeed);
		Axis = DampedMoveAxis;
	}
	else
	{
		DampedMoveAxis = Axis;
	}

	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	// 永遠記錄「相機相對」的輸入世界方向（即使攻擊鎖移動）→ 供攻擊中閃避取向、連段取消判斷。
	MoveInputWorldDir = Forward * Axis.Y + Right * Axis.X;

	// 攻擊揮擊段 / 重受擊倒地序列鎖移動：不平移（也因此不會因 bOrientRotationToMovement 轉向）。
	// 位移交給攻擊 Montage root motion / 擊飛 notify。兩條鎖刻意分開（見 IsHitReactMovementLocked 註解）。
	if (bActionMovementLocked || IsHitReactMovementLocked())
	{
		return;
	}

	AddMovementInput(Forward, Axis.Y);
	AddMovementInput(Right, Axis.X);
}

void AFightPlayerCharacter::MoveCompleted(const FInputActionValue& Value)
{
	// 放開移動鍵 → 歸零，避免閃避/連段取消讀到殘留的舊方向。
	MoveInputWorldDir = FVector::ZeroVector;
	LastMoveSnapSector = -1; // 放開：重置 8 向吸附遲滯，下次重新就近吸附（不套交界遲滯）
	DampedMoveAxis = FVector2D::ZeroVector; // 放開：清掉輸入阻尼濾波狀態，避免殘留方向
}

FVector2D AFightPlayerCharacter::SnapMoveAxisTo8(const FVector2D& RawAxis)
{
	// 把移動輸入軸（相機相對：X=右、Y=前）的「方向」吸附到最近的 8 向，力道（長度）原樣保留 → 走/跑判斷不受影響。
	const float Mag = RawAxis.Size();
	if (Mag < KINDA_SMALL_NUMBER)
	{
		LastMoveSnapSector = -1; // 無輸入（過中心 / 放開）：重置 → 下次有輸入時直接就近吸附、不套交界遲滯
		return FVector2D::ZeroVector;
	}

	// 原始角度（度，-180~180）。0=右、90=前、180=左、-90=後（與 8 向 strafe 一致）。
	const float RawAngle = FMath::RadiansToDegrees(FMath::Atan2(RawAxis.Y, RawAxis.X));

	int32 Sector;
	if (LastMoveSnapSector < 0)
	{
		// 首次推桿：直接取最近的 8-向 sector。
		Sector = FMath::RoundToInt(RawAngle / 45.f);
	}
	else
	{
		// 已在某 sector：要離開目前 sector 中心超過 (22.5° + 遲滯) 才換向 → 桿停在交界附近不會逐幀抖動。
		const float CurrentCenter = LastMoveSnapSector * 45.f;
		const float DeltaToCenter = FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentCenter, RawAngle));
		Sector = (DeltaToCenter > (22.5f + MoveSnapHysteresisDeg))
			? FMath::RoundToInt(RawAngle / 45.f)
			: LastMoveSnapSector;
	}

	Sector = ((Sector % 8) + 8) % 8; // 收斂到 0~7
	LastMoveSnapSector = Sector;

	const float Rad = FMath::DegreesToRadians(Sector * 45.f);
	return FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * Mag; // 只改方向、保留原始力道
}

void AFightPlayerCharacter::StartAttackWarp(const FVector& Destination, float Duration)
{
	AttackWarpStart = GetActorLocation();
	AttackWarpEnd = FVector(Destination.X, Destination.Y, AttackWarpStart.Z); // 維持高度，只在平面貼上
	AttackWarpElapsed = 0.f;
	AttackWarpDuration = FMath::Max(0.f, Duration);

	if (AttackWarpDuration <= 0.f)
	{
		SetActorLocation(AttackWarpEnd, /*bSweep=*/true); // 瞬間貼上
		bAttackWarping = false;
	}
	else
	{
		bAttackWarping = true;
	}
}

void AFightPlayerCharacter::StopAttackWarp()
{
	bAttackWarping = false;
}

void AFightPlayerCharacter::StartAttackFace(AActor* Target, float TurnRateDegPerSec, float Duration)
{
	// 死亡目標不追（避免敵人死後還鎖著它的方向打）。
	const AFightCharacterBase* TargetChar = Cast<AFightCharacterBase>(Target);
	if (!Target || (TargetChar && TargetChar->IsDead()))
	{
		return;
	}
	AttackFaceTarget = Target;
	AttackFaceTurnRate = FMath::Max(0.f, TurnRateDegPerSec);
	AttackFaceDuration = Duration;
	AttackFaceElapsed = 0.f;
	bAttackFacing = true;
}

void AFightPlayerCharacter::StopAttackFace()
{
	bAttackFacing = false;
	AttackFaceTarget = nullptr;
}

void AFightPlayerCharacter::Look(const FInputActionValue& Value)
{
	// 鎖定時不接受手動鏡頭操作：相機完全由 TargetingComponent 框取目標（否則 Look 輸入會與框取互推、產生「微操」殘留）。
	if (IsLockedOn())
	{
		return;
	}

	const FVector2D Axis = Value.Get<FVector2D>();
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void AFightPlayerCharacter::OnJumpPressed()
{
	// 受擊中（輕受擊硬直 / 重受擊倒地序列）不能跳：否則會「保持受擊動畫卻跳起來」。受擊脫離請用閃避（過了禁止窗後）。
	if (IsInHitReact())
	{
		return;
	}

	// 攻擊中按跳：可取消階段（連段窗起算）→ 先結束攻擊讓 JumpStart 顯示、不被攻擊 montage 蓋掉；
	// 揮擊committed段 → 擋住跳躍（不能在出招中段跳）。
	if (UFightAttackAbility* Attack = GetActiveAttackAbility())
	{
		if (!Attack->IsCancelable())
		{
			return;
		}
		Attack->CancelInto();
	}

	// 非動畫起跳：維持原本「按下立即跳」。
	if (!bUseAnimatedJump)
	{
		Jump();
		return;
	}

	// 動畫起跳：只在地面、未在前搖中時啟動前搖（AnimInstance 會在地面播 JumpStart）。
	// 不卡 CanJump()：實際施力在 PerformJumpLiftoff 用 LaunchCharacter 保證觸發，避免起步中偶發不跳。
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (MoveComp && !MoveComp->IsFalling() && !bJumpWindupActive)
	{
		bJumpWindupActive = true;
		// 後援：到時間還沒收到 Liftoff notify 就強制起跳，避免卡在前搖。
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(JumpWindupTimerHandle, this,
				&AFightPlayerCharacter::PerformJumpLiftoff, JumpWindupMaxTime, false);
		}
	}
}

void AFightPlayerCharacter::PerformJumpLiftoff()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(JumpWindupTimerHandle);
	}
	if (!bJumpWindupActive)
	{
		return; // 已起跳或未在前搖（notify 與後援計時器只會有一個生效）
	}
	bJumpWindupActive = false;

	// 前搖中被打斷受擊（Boss 在 JumpStart 前搖期間打到玩家）→ 取消起跳，不要「保持受擊動畫卻跳起來」。
	if (IsInHitReact())
	{
		return;
	}

	// 直接以 LaunchCharacter 施加垂直跳躍力（可靠，不靠 CheckJumpInput 的單幀窗 → 修「起步中跳偶發不離地、卡在地面」）。
	// 保留水平速度(bXYOverride=false)、覆寫垂直(bZOverride=true)。
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (!MoveComp->IsFalling())
		{
			LaunchCharacter(FVector(0.f, 0.f, JumpHeightVelocity), false, true);
			JumpCurrentCount = FMath::Max(JumpCurrentCount, 1); // 與跳躍系統計數一致（空中偵測/限制二段跳）
		}
	}
}

void AFightPlayerCharacter::OnHitReactBegin()
{
	// 受擊開始 → 取消跳躍前搖（否則前搖計時器之後仍會 PerformJumpLiftoff 把玩家彈起來，雖然 PerformJumpLiftoff 也有受擊守門）。
	if (bJumpWindupActive)
	{
		bJumpWindupActive = false;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(JumpWindupTimerHandle);
		}
	}
}

void AFightPlayerCharacter::ActivateAbilityByTag(const FGameplayTag& AbilityTag)
{
	if (AbilitySystemComponent)
	{
		FGameplayTagContainer AbilityTags;
		AbilityTags.AddTag(AbilityTag);
		AbilitySystemComponent->TryActivateAbilitiesByTag(AbilityTags);
	}
}

void AFightPlayerCharacter::OnAttackLight()
{
	TriggerAttack(EFightAttackInput::Light);
}

void AFightPlayerCharacter::OnAttackHeavy()
{
	// 重攻擊本里程碑尚未做（未授予 Heavy 能力 → 安全 no-op）。之後做一個 AttackInput=Heavy 的 GA 子類別即生效。
	TriggerAttack(EFightAttackInput::Heavy);
}

void AFightPlayerCharacter::TriggerAttack(EFightAttackInput AttackInput)
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	// 能力進行中 → 把這次按鍵當「連段輸入」交給它（窗內接下一段、窗外緩衝）。
	if (UFightAttackAbility* Active = GetActiveAttackAbility())
	{
		Active->NotifyComboInputPressed();
		return;
	}

	// 沒有進行中的攻擊 → 找對應 AttackInput 的攻擊能力子類別啟用（以「類別＋型別屬性」啟用，
	// 避免 dodge 踩過的「BP 重新實例化掉 AssetTags → 靜默失效」雷）。
	for (const FGameplayAbilitySpec& Spec : AbilitySystemComponent->GetActivatableAbilities())
	{
		if (const UFightAttackAbility* Attack = Cast<UFightAttackAbility>(Spec.Ability))
		{
			if (Attack->GetAttackInput() == AttackInput)
			{
				AbilitySystemComponent->TryActivateAbility(Spec.Handle);
				return;
			}
		}
	}
}

void AFightPlayerCharacter::OnDodge()
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	// 以「能力類別」啟用閃避，不依賴 AssetTags —— 避免 BP 重新實例化後 Ability.Dodge 標籤遺失，
	// 導致 TryActivateAbilitiesByTag 找不到能力而完全無法觸發（2026-06-06 排查到的根因）。
	for (const FGameplayAbilitySpec& Spec : AbilitySystemComponent->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->IsA(UFightDodgeAbility::StaticClass()))
		{
			AbilitySystemComponent->TryActivateAbility(Spec.Handle);
			return;
		}
	}
}

void AFightPlayerCharacter::OnBlockStarted()
{
	ActivateAbilityByTag(FightGameplayTags::Ability_Block);
}

void AFightPlayerCharacter::OnBlockCompleted()
{
	// 結束格擋：取消帶有 Block 標籤的能力。
	if (AbilitySystemComponent)
	{
		FGameplayTagContainer AbilityTags;
		AbilityTags.AddTag(FightGameplayTags::Ability_Block);
		AbilitySystemComponent->CancelAbilities(&AbilityTags);
	}
}

void AFightPlayerCharacter::OnParry()
{
	ActivateAbilityByTag(FightGameplayTags::Ability_Parry);
}

void AFightPlayerCharacter::OnLockOn()
{
	if (TargetingComponent)
	{
		TargetingComponent->ToggleLockOn();
	}
}

bool AFightPlayerCharacter::IsLockedOn() const
{
	return TargetingComponent && TargetingComponent->IsLockedOn();
}

bool AFightPlayerCharacter::IsLockStrafeActive() const
{
	return TargetingComponent && TargetingComponent->IsStrafeFacingActive();
}

void AFightPlayerCharacter::OnSprintStarted()
{
	bWantsToSprint = true;
}

void AFightPlayerCharacter::OnSprintCompleted()
{
	bWantsToSprint = false;
}

void AFightPlayerCharacter::UpdateStamina(float DeltaSeconds)
{
	UCombatAttributeSet* Stats = GetCombatAttributeSet();
	if (!Stats)
	{
		return;
	}

	const float Stamina = Stats->GetStamina();
	const float MaxStamina = Stats->GetMaxStamina();

	// 體力歸零 → 進入疲勞；回復到門檻（MaxStamina * SprintRecoverFraction）以上 → 解除疲勞。
	if (Stamina <= 0.f)
	{
		bStaminaExhausted = true;
	}
	else if (bStaminaExhausted && Stamina >= MaxStamina * SprintRecoverFraction)
	{
		bStaminaExhausted = false;
	}

	// 真的在衝刺才扣體力：按住衝刺意圖 + 未疲勞 + 在地面 + 不在動作中 + 實際移動速度達門檻。
	// 架構 B 下實際速度由動畫 root motion 帶動，所以「速度達門檻」＝真的衝起來了；
	// 起步加速段（未達門檻）/ 站著按衝刺（速度 0）天然不扣，免靠 ABP 回報。
	// ⚠️ 空中（跳躍/墜落）即使保有水平速度也不扣體力（修「空中按衝刺扣體力」bug）。
	// ⚠️ 動作中（閃避/攻擊等 Montage）也不扣：montage 的 root motion 速度不是「衝刺」，避免 Dodge 按著 Shift 被扣體力。
	//    locomotion 走 Sequence Player（非 montage），正常跑步不受影響；任何動作 montage 都會抑制 → 通用、不需逐招處理。
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const bool bAirborne = MoveComp && MoveComp->IsFalling();
	const UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const bool bInActionMontage = AnimInst && AnimInst->IsAnyMontagePlaying();
	const bool bDraining = bWantsToSprint && !bStaminaExhausted && !bAirborne && !bInActionMontage
		&& GetVelocity().Size2D() >= SprintStaminaSpeedThreshold;
	if (bDraining)
	{
		Stats->SetStamina(FMath::Max(0.f, Stamina - SprintStaminaCostPerSecond * DeltaSeconds));
		TimeSinceStaminaUse = 0.f;
	}
	else
	{
		// 一段時間沒消耗體力後自動回復（疲勞期間也會回復，回到門檻即可再衝刺）。
		// 回復只看「距上次實際消耗(SpendStamina) 是否超過 StaminaRegenDelay」，不再因「正在播 montage」而暫停 ——
		// 否則 0 耗體力的攻擊（連打時 montage 不斷）會永遠卡住回復。耗體力的動作（閃避 / 未來耗體攻擊）會在 SpendStamina
		// 重置此計時 → 該動作後 StaminaRegenDelay 內自然不回，行為不變。
		TimeSinceStaminaUse += DeltaSeconds;
		if (TimeSinceStaminaUse >= StaminaRegenDelay && Stamina < MaxStamina)
		{
			Stats->SetStamina(FMath::Min(MaxStamina, Stamina + StaminaRegenPerSecond * DeltaSeconds));
		}
	}
}

void AFightPlayerCharacter::SpendStamina(float Amount)
{
	UCombatAttributeSet* Stats = GetCombatAttributeSet();
	if (!Stats || Amount <= 0.f)
	{
		return;
	}

	// 即使體力不足也允許：扣到剩下的（最低 0）。扣到 0 立即進疲勞 → 擋住後續動作（含同幀 roll-cancel），
	// 需回復到門檻（MaxStamina * SprintRecoverFraction）才解除（與衝刺共用同一疲勞狀態）。
	const float NewStamina = FMath::Clamp(Stats->GetStamina() - Amount, 0.f, Stats->GetMaxStamina());
	Stats->SetStamina(NewStamina);
	if (NewStamina <= 0.f)
	{
		bStaminaExhausted = true;
	}

	// 重置回復延遲計時 → 動作後不會立刻回體力（修「邊閃避邊回復」）。
	TimeSinceStaminaUse = 0.f;
}

void AFightPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// HUD 淡入淡出（開場演出用）：等速漸變 render opacity 到目標值。先於下方移動邏輯，確保即使無 MoveComp 也會跑。
	if (HUDWidget && HUDOpacity != HUDTargetOpacity)
	{
		HUDOpacity = FMath::FInterpConstantTo(HUDOpacity, HUDTargetOpacity, DeltaSeconds, HUDFadeRate);
		HUDWidget->SetRenderOpacity(HUDOpacity);
	}

	// debug：把無敵幀 / 完美閃避窗畫在場景（bDebugDodgeWindows 開時）。放在 MoveComp 早退之前，確保一定會畫。
	DrawDodgeWindowDebug();

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	UpdateStamina(DeltaSeconds);

	// 收尾段（連段窗結束後）若有移動輸入 → 取消攻擊轉成移動（乾淨切回 locomotion）。
	// 連段窗開啟「中」不取消 → 按住移動也能安心連段；攻擊輸入在輸入階段先於 Tick 處理（接段/重起→新段不可取消），不會誤取消。
	if (UFightAttackAbility* Attack = GetActiveAttackAbility())
	{
		if (Attack->IsMovementCancelable() && MoveInputWorldDir.SizeSquared2D() >= 0.0025f)
		{
			Attack->CancelInto();
		}
	}

	// 攻擊 AutoFace：每段開頭的 AttackFaceDuration 秒內平滑（等速）轉向目標 → 連段中敵人左右偏移時不會瞬間 snap；
	// 時間窗過了就停（不追整段動畫）；目標死亡 / 消失也立即停（避免敵人死後還鎖著它的方向打）。
	if (bAttackFacing)
	{
		AActor* FaceTarget = AttackFaceTarget.Get();
		const AFightCharacterBase* FaceChar = Cast<AFightCharacterBase>(FaceTarget);
		AttackFaceElapsed += DeltaSeconds;
		const bool bTimeUp = AttackFaceDuration > 0.f && AttackFaceElapsed >= AttackFaceDuration;

		if (!FaceTarget || (FaceChar && FaceChar->IsDead()) || bTimeUp)
		{
			bAttackFacing = false; // 目標死亡/消失或時間窗結束 → 停止追面。
		}
		else
		{
			FVector To = FaceTarget->GetActorLocation() - GetActorLocation();
			To.Z = 0.f;
			if (To.SizeSquared() > KINDA_SMALL_NUMBER)
			{
				const FRotator Current = GetActorRotation();
				const FRotator Desired(0.f, To.Rotation().Yaw, 0.f);
				// 等速轉向（度/秒）；AttackFaceTurnRate 越大越快、Duration≤0 = 立即朝向。
				const FRotator NewRot = (AttackFaceTurnRate <= 0.f || AttackFaceDuration <= 0.f)
					? Desired
					: FMath::RInterpConstantTo(Current, Desired, DeltaSeconds, AttackFaceTurnRate);
				SetActorRotation(FRotator(0.f, NewRot.Yaw, 0.f));
			}
			if (AttackFaceDuration <= 0.f)
			{
				bAttackFacing = false; // Duration≤0：瞬間朝向一次即停。
			}
		}
	}

	// 攻擊吸附貼身位移：在 AttackWarpDuration 內 ease-out 位移到鎖定敵人身旁（sweep 碰撞、不穿過障礙/敵人）。
	if (bAttackWarping)
	{
		AttackWarpElapsed += DeltaSeconds;
		const float A = (AttackWarpDuration > 0.f) ? FMath::Clamp(AttackWarpElapsed / AttackWarpDuration, 0.f, 1.f) : 1.f;
		const float Eased = 1.f - (1.f - A) * (1.f - A); // ease-out：起步快、收尾慢
		SetActorLocation(FMath::Lerp(AttackWarpStart, AttackWarpEnd, Eased), /*bSweep=*/true);
		if (A >= 1.f)
		{
			bAttackWarping = false;
		}
	}

	// 速度驅動 locomotion：MaxWalkSpeed = 實際移動速率。非衝刺 = RunSpeed、衝刺 = SprintSpeed。
	MoveComp->MaxWalkSpeed = (bWantsToSprint && !bStaminaExhausted) ? SprintSpeed : RunSpeed;

	// 追蹤本次下墜的峰值速度（落地時用來判斷力道；下墜時 Velocity.Z 為負，取正值峰值）。
	if (MoveComp->IsFalling())
	{
		PeakFallSpeed = FMath::Max(PeakFallSpeed, -MoveComp->Velocity.Z);
	}

	// 落地緩衝（吸收）：硬落地後短暫把速度壓低「踩實」、再在緩衝時間內線性回到全速 →
	// 有重量感又不會「保持落地姿勢往前滑」（滑步的本質就是落地時速度沒降）。
	if (LandingRecoverTimer > 0.f)
	{
		LandingRecoverTimer = FMath::Max(0.f, LandingRecoverTimer - DeltaSeconds);
		const float Alpha = (HardLandingRecoverTime > 0.f) ? (1.f - LandingRecoverTimer / HardLandingRecoverTime) : 1.f;
		const float SpeedCap = MoveComp->MaxWalkSpeed * FMath::Lerp(LandingSpeedMultiplier, 1.f, Alpha);
		MoveComp->MaxWalkSpeed = SpeedCap; // 限制重新加速
		// 直接夾住當前水平速度 → 落地瞬間踩實，不靠慣性滑出去。
		const FVector HVel(MoveComp->Velocity.X, MoveComp->Velocity.Y, 0.f);
		if (HVel.SizeSquared() > SpeedCap * SpeedCap)
		{
			const FVector Dir = HVel.GetSafeNormal();
			MoveComp->Velocity.X = Dir.X * SpeedCap;
			MoveComp->Velocity.Y = Dir.Y * SpeedCap;
		}
		if (LandingRecoverTimer <= 0.f)
		{
			bLandingRecovery = false;
		}
	}
}

void AFightPlayerCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	// 以下墜峰值速度判斷落地力道：硬落地 → 啟動落地緩衝（踩實窗，AnimInstance 會在移動中也播 JumpLand）。
	const float Impact = PeakFallSpeed;
	PeakFallSpeed = 0.f;
	if (Impact >= HardLandingSpeedThreshold && HardLandingRecoverTime > 0.f)
	{
		bLandingRecovery = true;
		LandingRecoverTimer = HardLandingRecoverTime;
	}
}

void AFightPlayerCharacter::SetHUDVisible(bool bVisible, float Duration)
{
	HUDTargetOpacity = bVisible ? 1.f : 0.f;
	HUDFadeRate = (Duration > 0.f) ? (1.f / Duration) : 1000.f; // ≤0 = 立即

	if (Duration <= 0.f && HUDWidget)
	{
		HUDOpacity = HUDTargetOpacity;
		HUDWidget->SetRenderOpacity(HUDOpacity);
	}
}

void AFightPlayerCharacter::EnterCinematic()
{
	if (bCinematicMode)
	{
		return;
	}
	bCinematicMode = true;

	// 停止當前移動（避免過場期間殘留速度滑動）。
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}

	// 歸零記錄的移動輸入方向：若進場那刻正按住方向鍵，DisableInput 後 MoveCompleted 不會觸發，
	// 殘留方向會帶進戰鬥（誤觸連段取消 / 閃避取向）。在此清掉。
	MoveInputWorldDir = FVector::ZeroVector;

	// 解除鎖定（避免鎖定相機框取干擾開場運鏡）。
	if (TargetingComponent && TargetingComponent->IsLockedOn())
	{
		TargetingComponent->ClearLockOn();
	}

	// 鎖住輸入（移動/攻擊/閃避全部不反應）。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		DisableInput(PC);
	}
}

void AFightPlayerCharacter::ExitCinematic()
{
	if (!bCinematicMode)
	{
		return;
	}
	bCinematicMode = false;

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		EnableInput(PC);
	}
}

void AFightPlayerCharacter::HandleDeath(AActor* Killer)
{
	Super::HandleDeath(Killer); // 基底：State.Dead、取消能力、停/關移動、播死亡 montage、排程定格最後一幀。

	// 鎖住玩家操作：解鎖定 + 清掉殘留輸入方向 + DisableInput（移動 / 攻擊 / 閃避全部不反應）。死亡後不再操作。
	if (TargetingComponent && TargetingComponent->IsLockedOn())
	{
		TargetingComponent->ClearLockOn();
	}
	MoveInputWorldDir = FVector::ZeroVector;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		DisableInput(PC);
	}
}

void AFightPlayerCharacter::OnDeathAnimComplete()
{
	// 死亡動畫定格後 → 建立 Game Over UI 並淡入。設計師沒指定 WBP_GameOver 就不做（安全 no-op）。
	if (!GameOverWidgetClass)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	if (!GameOverWidget)
	{
		GameOverWidget = CreateWidget<UFightGameOverWidget>(PC, GameOverWidgetClass);
	}
	if (!GameOverWidget)
	{
		return;
	}

	GameOverWidget->AddToViewport(100); // 高 ZOrder 蓋在 HUD 上
	GameOverWidget->StartFadeIn();

	// 切 UI 輸入模式 + 聚焦 widget：pawn 輸入已 DisableInput，靠 UI 焦點讓 widget 收得到「任意鍵」（鍵盤/手把/滑鼠）。
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(GameOverWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(InputMode);
}
