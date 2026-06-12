// FightDemo — 持續螢幕抖動 AnimNotifyState 實作
#include "Animation/AnimNotifyState_CameraShake.h"

#include "Components/SkeletalMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraShakeBase.h"
#include "Kismet/GameplayStatics.h"

void UAnimNotifyState_CameraShake::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	if (!MeshComp || !ShakeClass)
	{
		return;
	}

	if (APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(MeshComp, 0))
	{
		CamMgr->StartCameraShake(ShakeClass, Scale);
	}
}

void UAnimNotifyState_CameraShake::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	if (!MeshComp || !ShakeClass)
	{
		return;
	}

	if (APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(MeshComp, 0))
	{
		// 停止此 Shake 類別的所有實例；bImmediately=false → 依其 OscillationBlendOutTime 平滑收尾（不會硬切）。
		CamMgr->StopAllInstancesOfCameraShake(ShakeClass, false);
	}
}

FString UAnimNotifyState_CameraShake::GetNotifyName_Implementation() const
{
	return TEXT("CameraShake");
}
