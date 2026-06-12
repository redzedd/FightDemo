// FightDemo — 連段輸入窗 AnimNotifyState 實作
#include "Animation/AnimNotifyState_ComboWindow.h"

#include "AbilitySystem/FightAttackAbility.h"
#include "Characters/FightCharacterBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimMontage.h"

void UAnimNotifyState_ComboWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	if (!MeshComp)
	{
		return;
	}
	if (AFightCharacterBase* Character = Cast<AFightCharacterBase>(MeshComp->GetOwner()))
	{
		if (UFightAttackAbility* Attack = Character->GetActiveAttackAbility())
		{
			// 傳入此 notify 所屬的 Montage（= Animation），讓能力可忽略被取代的舊段延遲回呼。
			Attack->OpenComboWindow(Cast<UAnimMontage>(Animation));
		}
	}
}

void UAnimNotifyState_ComboWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	if (!MeshComp)
	{
		return;
	}
	if (AFightCharacterBase* Character = Cast<AFightCharacterBase>(MeshComp->GetOwner()))
	{
		if (UFightAttackAbility* Attack = Character->GetActiveAttackAbility())
		{
			Attack->CloseComboWindow(Cast<UAnimMontage>(Animation));
		}
	}
}

FString UAnimNotifyState_ComboWindow::GetNotifyName_Implementation() const
{
	return TEXT("ComboWindow");
}
