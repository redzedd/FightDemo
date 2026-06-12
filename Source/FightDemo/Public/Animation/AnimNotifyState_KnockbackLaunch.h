// FightDemo — 重受擊「額外飛出推進」AnimNotifyState（ANS_KnockbackLaunch，顯示名 Knockback Launch）
// 放在「飛出倒地」montage 上想要「再多推一段距離」的時間區段：
//   區段期間在角色的 root motion 飛出**之上**，額外加一段往「角色正後方（= 飛出方向）」的水平推進，
//   讓飛出比動畫/HeavyKnockbackScale 更遠。距離由 BoostDistance（cm）控制、發生時間＝這段 notify 的長度。
// ⚠️ 疊加在 root motion 上（需飛出 montage 的 Enable Root Motion = ON，與整個重受擊一致）；只加水平、不影響飛多高。
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AnimNotifyState_KnockbackLaunch.generated.h"

UCLASS(meta = (DisplayName = "Knockback Launch"))
class FIGHTDEMO_API UAnimNotifyState_KnockbackLaunch : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;

	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;

protected:
	// 這段 notify 期間額外往「角色正後方（飛出方向）」推進的水平距離（cm）。在 root motion 飛出之外再加這麼多。
	// 內部換算成速度（BoostDistance / 這段 notify 長度）餵給移動元件，於本段內持續推進。0 = 不額外推。
	UPROPERTY(EditAnywhere, Category = "Knockback", meta = (ClampMin = "0.0"))
	float BoostDistance = 300.f;
};
