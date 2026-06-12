// FightDemo — Boss 開場觸發器（關卡放置的 Box）。
// 設計師用法：把這個 Actor 拖進關卡、調整 Box 大小擺在競技場入口；
//   在 Details 用滴管指定 Boss（要啟動的 Boss 實例）與 IntroCamera（框 Boss 的相機 Actor）。
// 玩家走進 Box → 呼叫 Boss 身上的 EncounterComponent 開始開場（一次性，觸發後自動關閉）。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FightBossEncounterTrigger.generated.h"

class UBoxComponent;

UCLASS()
class FIGHTDEMO_API AFightBossEncounterTrigger : public AActor
{
	GENERATED_BODY()

public:
	AFightBossEncounterTrigger();

protected:
	virtual void BeginPlay() override;

	// 觸發範圍（Box）。在關卡裡縮放此元件即可調整觸發區域大小。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<UBoxComponent> TriggerBox;

	// 要啟動的 Boss 實例（在關卡裡用滴管選 BP_BossCharacter）。
	// 留空 = 自動找場上第一個帶 EncounterComponent 的角色。
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<AActor> Boss;

	// 開場時框 Boss 的相機（在關卡裡用滴管選 CameraActor / CineCameraActor）。
	// 留空 = 不運鏡（只做淡入淡出與動畫）。
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<AActor> IntroCamera;

	UFUNCTION()
	void OnTriggerOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

private:
	// 已觸發過（一次性）。
	bool bFired = false;

	// 解析要啟動的 Boss（Boss 欄位優先；留空則自動搜尋場上帶 EncounterComponent 的角色）。
	AActor* ResolveBoss() const;
};
