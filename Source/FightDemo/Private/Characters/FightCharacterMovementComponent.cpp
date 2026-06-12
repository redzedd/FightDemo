// FightDemo — 角色移動元件實作
#include "Characters/FightCharacterMovementComponent.h"

#include "GameFramework/Character.h"

FVector UFightCharacterMovementComponent::ConstrainAnimRootMotionVelocity(const FVector& RootMotionVelocity, const FVector& CurrentVelocity) const
{
	// 先走原生（在 falling 時會保留 CurrentVelocity.Z＝維持重力效果）。
	FVector Result = Super::ConstrainAnimRootMotionVelocity(RootMotionVelocity, CurrentVelocity);

	// 重受擊飛出：clip 的 root motion 常帶垂直(Z)位移（被擊飛時身體上下起伏）；全套用會把角色推進地板/彈飛。
	// 把 root motion 的 Z 速度歸零＝只取水平飛出，垂直交給重力 + 地面解算（角色維持貼地、不沉底）。
	if (bZeroVerticalRootMotion)
	{
		Result.Z = 0.f;
	}

	// 只放大「水平(X/Y)」位移、不動垂直(Z) → 放大「飛出距離」但「飛多高」維持動畫原本高度（避免 SetAnimRootMotionTranslationScale
	// 連 Z 一起放大＝飛太高）。其餘動作 HorizontalRootMotionScale=1＝no-op、不受影響。
	if (!FMath::IsNearlyEqual(HorizontalRootMotionScale, 1.f))
	{
		Result.X *= HorizontalRootMotionScale;
		Result.Y *= HorizontalRootMotionScale;
	}

	// 額外水平推進（ANS_KnockbackLaunch notify 設）：在 root motion 之上「再加一段」往角色正後方(=飛出方向)的水平速度。
	// 只加水平、不動 Z（不影響飛多高）。疊加在縮放後的 root motion 上。
	if (!FMath::IsNearlyZero(ExtraKnockbackSpeed) && CharacterOwner)
	{
		FVector Back = -CharacterOwner->GetActorForwardVector();
		Back.Z = 0.f;
		if (Back.Normalize())
		{
			Result += Back * ExtraKnockbackSpeed;
		}
	}
	return Result;
}
