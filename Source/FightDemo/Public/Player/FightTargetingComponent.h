// FightDemo — 鎖定目標元件（Lock-on）：掛在玩家角色上。
// 職責：① 取得 / 維持鎖定目標（球形偵測 + 相機前向 cone 挑最置中者）；
//       ② 鎖定時每幀「框取」相機（控制旋轉平滑追向目標，讓目標保持在畫面）；
//       ③ 鎖定且非衝刺中時，讓角色平滑面向目標（strafe 八向移動的前提）。
// 鎖定狀態是本元件的權威來源；AnimInstance / HUD 透過玩家角色查詢。
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "FightTargetingComponent.generated.h"

class AFightCharacterBase;
class UCameraComponent;
class USpringArmComponent;
class APlayerController;

// 鎖定目標變更事件（HUD 鎖定準心 WBP_LockOnReticle 可綁定；New Target 為 null = 解除鎖定）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FFightOnLockTargetChanged, AActor*, NewTarget);

UCLASS(ClassGroup = (Fight), meta = (BlueprintSpawnableComponent))
class FIGHTDEMO_API UFightTargetingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFightTargetingComponent();

	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 切換鎖定：未鎖 → 找最佳目標鎖定；已鎖 → 解除。由 AFightPlayerCharacter::OnLockOn 呼叫。
	UFUNCTION(BlueprintCallable, Category = "LockOn")
	void ToggleLockOn();

	// 解除鎖定（廣播 null）。角色朝向旗標不在此寫，由 Tick 的 UpdateOwnerFacing 每幀自我修正（見實作說明）。
	UFUNCTION(BlueprintCallable, Category = "LockOn")
	void ClearLockOn();

	UFUNCTION(BlueprintPure, Category = "LockOn")
	bool IsLockedOn() const { return LockedTarget != nullptr; }

	UFUNCTION(BlueprintPure, Category = "LockOn")
	AActor* GetLockedTarget() const { return LockedTarget; }

	// 「strafe 面向」是否生效：鎖定中且「非（衝刺且有移動輸入）」。
	// 衝刺移動時回 false → 角色改面向移動方向、用正面 Sprint 動畫（不做 Sprint 八向）。
	// AnimInstance 讀此值決定 bStrafing（再加 !bIsFalling）；本元件也用它決定要面向目標還是面向移動。
	UFUNCTION(BlueprintPure, Category = "LockOn")
	bool IsStrafeFacingActive() const;

	// 鎖定狀態變更事件（HUD reticle / 表演可綁定）。
	UPROPERTY(BlueprintAssignable, Category = "LockOn")
	FFightOnLockTargetChanged OnLockTargetChanged;

protected:
	virtual void BeginPlay() override;

	// --- 偵測 / 維持參數（在 BP_PlayerCharacter 的 TargetingComponent 上可調）---
	// 取得目標的最大距離（cm）。
	UPROPERTY(EditAnywhere, Category = "LockOn", meta = (ClampMin = "100.0"))
	float MaxLockOnRange = 1500.f;

	// 維持鎖定的距離倍率：距離超過 MaxLockOnRange * 此值 才自動解鎖（給一點 hysteresis，避免在邊緣抖動掉鎖）。
	UPROPERTY(EditAnywhere, Category = "LockOn", meta = (ClampMin = "1.0"))
	float BreakRangeMultiplier = 1.3f;

	// 取得目標時，目標相對「相機前向」的最大夾角（半角，度）。越小越要「看著目標」才鎖得到。
	UPROPERTY(EditAnywhere, Category = "LockOn", meta = (ClampMin = "1.0", ClampMax = "180.0"))
	float MaxLockOnAngle = 60.f;

	// 取得目標時是否需要無遮蔽（對 Visibility 通道做一次 LineTrace）。預設關（避免被薄物擋住鎖不到）。
	UPROPERTY(EditAnywhere, Category = "LockOn")
	bool bRequireLineOfSight = false;

	// 偵測目標用的碰撞通道（角色膠囊在 ECC_Pawn）。
	UPROPERTY(EditAnywhere, Category = "LockOn")
	TEnumAsByte<ECollisionChannel> TargetTraceChannel = ECC_Pawn;

	// --- 相機框取（鎖定時控制旋轉追向目標）---
	// 控制旋轉追向目標的插值速度（越大越快貼上、越小越柔和）。
	UPROPERTY(EditAnywhere, Category = "LockOn|Camera", meta = (ClampMin = "0.0"))
	float CameraInterpSpeed = 10.f;

	// 瞄準點相對「目標原點」的高度偏移（cm）。負值＝瞄準點往下 → 相機略微俯視、把玩家與目標都框進畫面。
	UPROPERTY(EditAnywhere, Category = "LockOn|Camera")
	float TargetAimZOffset = -30.f;

	// 鎖定時相機 Pitch 的夾制範圍（度，負＝俯視、正＝仰視）。
	// ⚠️ 下限(MinCameraPitch) 是「靠近敵人時不要變 Top-Down」的關鍵：相機抬高後靠近目標會想俯衝，
	//    把下限收在 -45 左右＝最多俯 45°、不會變俯視；想更不俯就再往 0 靠（如 -35）。
	// 上限為正值 → 目標在相機上方（Boss 跳躍 / 玩家跳起）時相機能仰視框住目標，不會被硬夾成往下看而彈動。
	UPROPERTY(EditAnywhere, Category = "LockOn|Camera")
	float MinCameraPitch = -45.f;

	UPROPERTY(EditAnywhere, Category = "LockOn|Camera")
	float MaxCameraPitch = 40.f;

	// 鎖定時相機的位移（SpringArm SocketOffset，相對視角：X=前後、Y=左右、Z=上下）。
	// 預設純抬高（Y=0、Z=80）→ 相機升到玩家頭上方俯看，玩家不再擋住目標（修「鎖定看過去 Boss 被完全擋住」）。
	// 想要過肩可把 Y 設正(右)/負(左)；想更高就加大 Z；想拉遠用下方的 LockedArmLengthBonus。
	UPROPERTY(EditAnywhere, Category = "LockOn|Camera")
	FVector LockedCameraSocketOffset = FVector(0.f, 0.f, 80.f);

	// 鎖定時相機臂長的加成（cm，加在 SpringArm 原本 TargetArmLength 上）。0=鎖定與平常同距離；
	// 正值＝鎖定時相機拉遠（抬高後想把玩家與目標都框進、避免太近俯衝，可加 100~200）。
	UPROPERTY(EditAnywhere, Category = "LockOn|Camera")
	float LockedArmLengthBonus = 0.f;

	// 鎖定/解鎖時相機過肩位移的進出插值速度（越大切換越快）。
	UPROPERTY(EditAnywhere, Category = "LockOn|Camera", meta = (ClampMin = "0.0"))
	float CameraOffsetInterpSpeed = 6.f;

	// --- 角色面向目標 ---
	// 角色平滑面向目標的插值速度（越大越快轉到正對目標）。
	UPROPERTY(EditAnywhere, Category = "LockOn|Facing", meta = (ClampMin = "0.0"))
	float FaceTargetInterpSpeed = 12.f;

private:
	// 目前鎖定的目標（null = 未鎖定）。
	UPROPERTY(Transient)
	TObjectPtr<AActor> LockedTarget;

	// 擁有者（玩家角色）與其相機元件，BeginPlay 快取。
	UPROPERTY(Transient)
	TObjectPtr<AFightCharacterBase> OwnerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> CameraComp;

	UPROPERTY(Transient)
	TObjectPtr<USpringArmComponent> SpringArm;

	// SpringArm 的原始 SocketOffset / TargetArmLength（未鎖定時的值）；解鎖時相機平滑復原到此。
	FVector DefaultCameraSocketOffset = FVector::ZeroVector;
	float DefaultArmLength = 0.f;

	// 取得 / 維持目標的內部工具。
	AActor* FindBestTarget() const;
	bool IsTargetStillValid(AActor* Target) const; // 仍在鎖定（活著、未超出 break 距離）
	bool HasLineOfSight(AActor* Target) const;
	void SetLockedTarget(AActor* NewTarget);

	// 鎖定時每幀更新。
	void UpdateCameraFraming(float DeltaSeconds);
	void UpdateOwnerFacing(float DeltaSeconds);
	// 相機過肩位移：鎖定 → 插值到 LockedCameraSocketOffset、解鎖 → 插值回 DefaultCameraSocketOffset（每幀都跑）。
	void UpdateCameraRig(float DeltaSeconds);

	// 擁有者目前是否正在播放任何 Montage（攻擊 / 閃避 / 受擊等動作）→ 此時把朝向交給該動作控制，本元件不介入。
	bool IsOwnerPlayingMontage() const;

	APlayerController* GetOwnerController() const;
};
