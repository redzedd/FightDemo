// FightDemo — 重受擊「額外飛出推進」AnimNotifyState 實作
#include "Animation/AnimNotifyState_KnockbackLaunch.h"

#include "Characters/FightCharacterMovementComponent.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	UFightCharacterMovementComponent* GetFightCMC(USkeletalMeshComponent* MeshComp)
	{
		if (const ACharacter* Character = MeshComp ? Cast<ACharacter>(MeshComp->GetOwner()) : nullptr)
		{
			return Cast<UFightCharacterMovementComponent>(Character->GetCharacterMovement());
		}
		return nullptr;
	}
}

void UAnimNotifyState_KnockbackLaunch::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	if (UFightCharacterMovementComponent* CMC = GetFightCMC(MeshComp))
	{
		// 速度 = 距離 / 這段窗的時長 → 在本段內持續往角色正後方推進，整段累積位移 ≈ BoostDistance。
		// （走移動元件的 root motion 速度合成路徑 → 與飛出 root motion 疊加、受 sweep/地面解算，不會穿牆/穿地。）
		const float Speed = (TotalDuration > KINDA_SMALL_NUMBER) ? (BoostDistance / TotalDuration) : 0.f;
		CMC->ExtraKnockbackSpeed = Speed;
	}
}

void UAnimNotifyState_KnockbackLaunch::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	if (UFightCharacterMovementComponent* CMC = GetFightCMC(MeshComp))
	{
		CMC->ExtraKnockbackSpeed = 0.f;
	}
}

FString UAnimNotifyState_KnockbackLaunch::GetNotifyName_Implementation() const
{
	return TEXT("KnockbackLaunch");
}
