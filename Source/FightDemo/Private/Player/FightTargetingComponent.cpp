// FightDemo — 鎖定目標元件實作
#include "Player/FightTargetingComponent.h"

#include "Characters/FightCharacterBase.h"
#include "Characters/FightPlayerCharacter.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"

UFightTargetingComponent::UFightTargetingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UFightTargetingComponent::BeginPlay()
{
	Super::BeginPlay();

	OwnerCharacter = Cast<AFightCharacterBase>(GetOwner());
	if (OwnerCharacter)
	{
		// 相機 / SpringArm 由玩家角色建立（FollowCamera / CameraBoom）；以類別尋找即可，不需在此知道欄位名。
		CameraComp = OwnerCharacter->FindComponentByClass<UCameraComponent>();
		SpringArm = OwnerCharacter->FindComponentByClass<USpringArmComponent>();
		if (SpringArm)
		{
			// 記住未鎖定時的相機位移 / 臂長，解鎖時平滑復原。
			DefaultCameraSocketOffset = SpringArm->SocketOffset;
			DefaultArmLength = SpringArm->TargetArmLength;
		}
	}
}

void UFightTargetingComponent::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);

	if (!OwnerCharacter)
	{
		return;
	}

	if (IsLockedOn())
	{
		// 目標失效（死亡 / 超出 break 距離）→ 自動解鎖。
		if (!IsTargetStillValid(LockedTarget))
		{
			ClearLockOn();
		}
		else
		{
			// 相機框取永遠進行（即使攻擊 / 閃避中，相機仍要持續追著目標）。
			UpdateCameraFraming(DeltaSeconds);
		}
	}

	// 朝向管理：每幀執行且「自我修正」—— 未鎖定設回面向移動方向、鎖定 strafe 時面向目標。
	// 每幀重設可消除競態：若鎖定狀態在動作 Montage 進行中被改變（例：閃避中目標出界自動解鎖），
	// 能力 EndAbility 會把 bOrientRotationToMovement 還原成「進入動作時快取的舊值」，本函式下一幀即修正回正確值。
	// （動作 Montage 進行中本函式會略過、把朝向交給該能力 → 不會干擾方向性閃避 / 攻擊 AutoFace。）
	UpdateOwnerFacing(DeltaSeconds);

	// 相機過肩位移：每幀都跑（鎖定→插值到過肩、解鎖→插值回原位），讓玩家不擋住目標。
	UpdateCameraRig(DeltaSeconds);
}

void UFightTargetingComponent::ToggleLockOn()
{
	if (IsLockedOn())
	{
		ClearLockOn();
		return;
	}

	if (AActor* Best = FindBestTarget())
	{
		SetLockedTarget(Best);
	}
}

void UFightTargetingComponent::ClearLockOn()
{
	const bool bWasLocked = (LockedTarget != nullptr);
	LockedTarget = nullptr;

	// ⚠️ 不在此直接寫 bOrientRotationToMovement —— 交給 TickComponent 的 UpdateOwnerFacing 每幀自我修正。
	// 若在動作 Montage 進行中解鎖（例：閃避中目標出界），這裡若直接寫旗標會與能力 EndAbility 的還原互相覆蓋
	// → 解鎖後旗標停在錯誤值、角色卡住不能面向移動。改由 Tick 在 Montage 結束後修正，無此競態。
	if (bWasLocked)
	{
		OnLockTargetChanged.Broadcast(nullptr);
	}
}

bool UFightTargetingComponent::IsStrafeFacingActive() const
{
	if (!IsLockedOn())
	{
		return false;
	}

	// 衝刺且有移動輸入 → 解除 strafe（改面向移動方向、用正面 Sprint 動畫）。
	if (const AFightPlayerCharacter* Player = Cast<AFightPlayerCharacter>(OwnerCharacter))
	{
		const bool bMoving = !Player->GetMoveInputWorldDir().IsNearlyZero();
		if (Player->IsSprintIntent() && bMoving)
		{
			return false;
		}
	}
	return true;
}

void UFightTargetingComponent::SetLockedTarget(AActor* NewTarget)
{
	LockedTarget = NewTarget;
	OnLockTargetChanged.Broadcast(NewTarget);
}

AActor* UFightTargetingComponent::FindBestTarget() const
{
	const UWorld* World = GetWorld();
	if (!World || !OwnerCharacter || !CameraComp)
	{
		return nullptr;
	}

	const FVector CamLoc = CameraComp->GetComponentLocation();
	const FVector CamForward = CameraComp->GetForwardVector();
	const float CosLimit = FMath::Cos(FMath::DegreesToRadians(MaxLockOnAngle));

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FightFindLockTarget), false, OwnerCharacter);
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(MaxLockOnRange);
	World->OverlapMultiByChannel(Overlaps, OwnerCharacter->GetActorLocation(), FQuat::Identity,
		TargetTraceChannel, Sphere, Params);

	AActor* Best = nullptr;
	float BestDot = -1.f; // 取「最置中」＝相機前向與指向目標方向的 dot 最大者
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AFightCharacterBase* Candidate = Cast<AFightCharacterBase>(Overlap.GetActor());
		if (!Candidate || Candidate == OwnerCharacter || Candidate->IsDead())
		{
			continue;
		}

		const FVector ToCandidate = (Candidate->GetActorLocation() - CamLoc).GetSafeNormal();
		const float Dot = FVector::DotProduct(CamForward, ToCandidate);
		if (Dot < CosLimit)
		{
			continue; // 在相機 cone 之外
		}
		if (bRequireLineOfSight && !HasLineOfSight(Candidate))
		{
			continue;
		}
		if (Dot > BestDot)
		{
			BestDot = Dot;
			Best = Candidate;
		}
	}
	return Best;
}

bool UFightTargetingComponent::IsTargetStillValid(AActor* Target) const
{
	if (!Target || !OwnerCharacter)
	{
		return false;
	}
	if (const AFightCharacterBase* Char = Cast<AFightCharacterBase>(Target))
	{
		if (Char->IsDead())
		{
			return false;
		}
	}
	const float DistSq = FVector::DistSquared(Target->GetActorLocation(), OwnerCharacter->GetActorLocation());
	const float BreakRange = MaxLockOnRange * BreakRangeMultiplier;
	return DistSq <= BreakRange * BreakRange;
}

bool UFightTargetingComponent::HasLineOfSight(AActor* Target) const
{
	const UWorld* World = GetWorld();
	if (!World || !OwnerCharacter || !Target)
	{
		return false;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FightLockLOS), false, OwnerCharacter);
	Params.AddIgnoredActor(Target);
	const bool bBlocked = World->LineTraceSingleByChannel(Hit,
		OwnerCharacter->GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Params);
	return !bBlocked;
}

void UFightTargetingComponent::UpdateCameraFraming(float DeltaSeconds)
{
	APlayerController* PC = GetOwnerController();
	if (!PC || !CameraComp || !LockedTarget || !OwnerCharacter)
	{
		return;
	}

	const FVector PawnLoc = OwnerCharacter->GetActorLocation();
	const FVector CamLoc = CameraComp->GetComponentLocation();
	const FVector TargetLoc = LockedTarget->GetActorLocation();
	const FVector AimPoint = TargetLoc + FVector(0.f, 0.f, TargetAimZOffset);

	// Yaw 由「角色 → 目標」算（穩定、不受相機自身位置回授影響）。
	FVector ToTargetH = TargetLoc - PawnLoc;
	ToTargetH.Z = 0.f;
	const FRotator CurrentRot = PC->GetControlRotation();
	const float DesiredYaw = ToTargetH.IsNearlyZero() ? CurrentRot.Yaw : ToTargetH.Rotation().Yaw;

	// Pitch 由「相機 → 瞄準點」算（給俯視角），再夾制到合理範圍。
	const float LookPitch = (AimPoint - CamLoc).Rotation().Pitch;
	const float DesiredPitch = FMath::Clamp(LookPitch, MinCameraPitch, MaxCameraPitch);

	const FRotator DesiredRot(DesiredPitch, DesiredYaw, 0.f);
	const FRotator NewRot = FMath::RInterpTo(CurrentRot, DesiredRot, DeltaSeconds, CameraInterpSpeed);
	PC->SetControlRotation(NewRot);
}

void UFightTargetingComponent::UpdateCameraRig(float DeltaSeconds)
{
	if (!SpringArm)
	{
		return;
	}
	// 鎖定 → 目標為抬高位移 + 臂長加成；未鎖定 → 復原到原始值。VInterpTo / FInterpTo 平滑進出。
	const FVector TargetOffset = IsLockedOn() ? LockedCameraSocketOffset : DefaultCameraSocketOffset;
	const float TargetArmLength = IsLockedOn() ? (DefaultArmLength + LockedArmLengthBonus) : DefaultArmLength;
	SpringArm->SocketOffset = FMath::VInterpTo(SpringArm->SocketOffset, TargetOffset, DeltaSeconds, CameraOffsetInterpSpeed);
	SpringArm->TargetArmLength = FMath::FInterpTo(SpringArm->TargetArmLength, TargetArmLength, DeltaSeconds, CameraOffsetInterpSpeed);
}

void UFightTargetingComponent::UpdateOwnerFacing(float DeltaSeconds)
{
	UCharacterMovementComponent* MoveComp = OwnerCharacter->GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	// 動作 Montage 進行中（攻擊 / 閃避 / 受擊）→ 朝向交給該能力，本元件不碰朝向設定與旋轉。
	if (IsOwnerPlayingMontage())
	{
		return;
	}

	// strafe 面向：鎖定中、strafe 生效、且在地面才面向目標。
	// 空中（跳躍/墜落）即使鎖定也走正面 locomotion（跳躍 clip）——與 AnimInstance 的 bStrafing = ... && !bIsFalling 一致；
	// 故空中改回「面向移動方向」、不旋轉面向目標，避免身體在空中扭轉而動畫沒跟（視覺脫節）。
	const bool bStrafeFace = IsLockedOn() && IsStrafeFacingActive() && !MoveComp->IsFalling();
	if (bStrafeFace && LockedTarget)
	{
		// strafe：關閉「面向移動方向」，改由本元件平滑把角色轉向正對目標。
		MoveComp->bOrientRotationToMovement = false;

		FVector ToTarget = LockedTarget->GetActorLocation() - OwnerCharacter->GetActorLocation();
		ToTarget.Z = 0.f;
		if (!ToTarget.IsNearlyZero())
		{
			const FRotator Current = OwnerCharacter->GetActorRotation();
			const FRotator Desired(0.f, ToTarget.Rotation().Yaw, 0.f);
			const FRotator NewRot = FMath::RInterpTo(Current, Desired, DeltaSeconds, FaceTargetInterpSpeed);
			OwnerCharacter->SetActorRotation(FRotator(0.f, NewRot.Yaw, 0.f));
		}
	}
	else
	{
		// 未鎖定 / 衝刺解除 strafe / 空中 → 回到「面向移動方向」（標準第三人稱；衝刺時用正面 Sprint 動畫）。
		MoveComp->bOrientRotationToMovement = true;
	}
}

bool UFightTargetingComponent::IsOwnerPlayingMontage() const
{
	if (!OwnerCharacter)
	{
		return false;
	}
	if (const USkeletalMeshComponent* Mesh = OwnerCharacter->GetMesh())
	{
		if (const UAnimInstance* AnimInst = Mesh->GetAnimInstance())
		{
			return AnimInst->IsAnyMontagePlaying();
		}
	}
	return false;
}

APlayerController* UFightTargetingComponent::GetOwnerController() const
{
	return OwnerCharacter ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
}
