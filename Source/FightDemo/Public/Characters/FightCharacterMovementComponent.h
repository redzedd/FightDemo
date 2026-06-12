// FightDemo — 角色移動元件
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "FightCharacterMovementComponent.generated.h"

/**
 * ⚠️ 為何存在這個 class：`BP_PlayerCharacter` 曾在它存在時被存檔，把「CharacterMovement 元件的類別＝
 * UFightCharacterMovementComponent」序列化進了 .uasset。若刪掉此 class，BP 載入時找不到它 → CharacterMovement
 * 變 null → 角色 T-pose 且不能移動。故必須保留（見 CLAUDE.md §10.20）。
 *
 * 目前唯一的額外行為：重受擊「飛出」時把 root motion 的「垂直(Z)分量」吃掉，只保留水平位移
 * （飛出 montage 常有帶高度的 root motion；全套用會把角色壓進地板/彈飛）。垂直交給重力與地面。
 */
UCLASS()
class FIGHTDEMO_API UFightCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	// 為 true 時：ConstrainAnimRootMotionVelocity 會把 root motion 速度的 Z 歸零（只取水平位移）。
	// 由 AFightCharacterBase 在重受擊飛出階段開啟、飛出結束/清理時關閉。其餘時間 = false ＝完全原生行為（不影響閃避/locomotion）。
	bool bZeroVerticalRootMotion = false;

	// 只放大 root motion 的「水平(X/Y)」位移倍率（垂直 Z 不動）→ 重受擊放大「飛出距離」但「飛多高」維持動畫原值。
	// 由 AFightCharacterBase 在飛出階段設成 HeavyKnockbackScale、結束還原 1。1 = 不縮放（其餘動作不受影響）。
	float HorizontalRootMotionScale = 1.f;

	// 額外水平推進速度（cm/s，世界），方向＝角色「正後方」(-Forward，＝面對攻擊者時的反方向＝飛出方向)。
	// 由 ANS_KnockbackLaunch notify 在其時間窗內設、窗結束清 0 → 在 root motion 飛出之外「再加一段距離」（疊加、不取代）。
	// 0 = 無額外推進。只在 root motion 進行中（ConstrainAnimRootMotionVelocity 被呼叫時）生效。
	float ExtraKnockbackSpeed = 0.f;

protected:
	virtual FVector ConstrainAnimRootMotionVelocity(const FVector& RootMotionVelocity, const FVector& CurrentVelocity) const override;
};
