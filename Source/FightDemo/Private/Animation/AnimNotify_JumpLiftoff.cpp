// FightDemo — 起跳「離地幀」notify 實作
#include "Animation/AnimNotify_JumpLiftoff.h"

#include "Characters/FightPlayerCharacter.h"
#include "Components/SkeletalMeshComponent.h"

void UAnimNotify_JumpLiftoff::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (!MeshComp)
	{
		return;
	}
	if (AFightPlayerCharacter* Character = Cast<AFightPlayerCharacter>(MeshComp->GetOwner()))
	{
		Character->PerformJumpLiftoff();
	}
}

FString UAnimNotify_JumpLiftoff::GetNotifyName_Implementation() const
{
	return TEXT("JumpLiftoff");
}
