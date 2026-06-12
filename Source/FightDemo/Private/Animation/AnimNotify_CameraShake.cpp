// FightDemo — 螢幕抖動 notify 實作
#include "Animation/AnimNotify_CameraShake.h"

#include "Components/SkeletalMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraShakeBase.h"
#include "Kismet/GameplayStatics.h"

void UAnimNotify_CameraShake::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (!MeshComp || !ShakeClass)
	{
		return;
	}

	// 單機 demo：對本機玩家相機抖（無論目前 view target 是玩家還是開場相機都生效）。
	if (APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(MeshComp, 0))
	{
		CamMgr->StartCameraShake(ShakeClass, Scale);
	}
}

FString UAnimNotify_CameraShake::GetNotifyName_Implementation() const
{
	return TEXT("CameraShake");
}
