// FightDemo — 殘影（afterimage / ghost trail）元件。
// 觸發後在短時間內、每隔一小段就「複製角色當下骨骼姿勢」成一個凍結在世界座標的 PoseableMesh 快照，
// 套上設計師提供的半透明 ghost 材質，並逐漸淡出後自毀 → 角色快速位移時留下一串殘影。
// 目前用途：完美閃避成功時呼叫（AFightCharacterBase::TriggerPerfectDodgeReward）；可重用（Boss 衝刺等之後也能用）。
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FightAfterImageComponent.generated.h"

class UPoseableMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;

UCLASS(ClassGroup = (FightDemo), meta = (BlueprintSpawnableComponent))
class FIGHTDEMO_API UFightAfterImageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFightAfterImageComponent();

	// 觸發一串殘影：之後 SpawnDuration 秒內每 (SpawnDuration/GhostCount) 秒生一個快照，各自淡出 GhostLifetime 秒後自毀。
	// 重複呼叫＝重新開始這串（已存在的舊殘影仍各自淡完）。
	UFUNCTION(BlueprintCallable, Category = "AfterImage")
	void TriggerAfterImage();

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 殘影材質（設計師提供：半透明、最好帶 Fresnel/Emissive 的 ghost 材質）。⚠️ 留空＝不顯示殘影（會出警告）。
	// 材質須有一個 Scalar 參數叫 OpacityParameterName，元件用它做淡出。
	UPROPERTY(EditAnywhere, Category = "AfterImage")
	TObjectPtr<UMaterialInterface> GhostMaterial;

	// ghost 材質裡控制不透明度的 Scalar 參數名（元件每幀把它從 InitialOpacity 淡到 0）。材質沒這個參數＝不會淡出（但仍顯示）。
	UPROPERTY(EditAnywhere, Category = "AfterImage")
	FName OpacityParameterName = FName(TEXT("Opacity"));

	// 每個殘影剛生成時的不透明度（材質 OpacityParameterName 的起始值）。
	UPROPERTY(EditAnywhere, Category = "AfterImage", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InitialOpacity = 0.6f;

	// 一串殘影要生幾個快照。
	UPROPERTY(EditAnywhere, Category = "AfterImage", meta = (ClampMin = "1"))
	int32 GhostCount = 5;

	// 生這串殘影的總時長（秒）。建議 ≈ 閃避無敵幀時長，讓殘影涵蓋整個位移。
	UPROPERTY(EditAnywhere, Category = "AfterImage", meta = (ClampMin = "0.01"))
	float SpawnDuration = 0.35f;

	// 每個殘影的「總壽命」（秒）＝淡入 + 停留 + 淡出全部加起來。越長拖尾越久。
	UPROPERTY(EditAnywhere, Category = "AfterImage", meta = (ClampMin = "0.01"))
	float GhostLifetime = 0.4f;

	// 每個殘影「淡入」的時間（秒）：0→InitialOpacity。要快速淡入設小一點（0.04~0.08）；0 = 不淡入、直接出現。
	// 淡出時間 = GhostLifetime - FadeInTime（剩下的時間 InitialOpacity→0）。
	UPROPERTY(EditAnywhere, Category = "AfterImage", meta = (ClampMin = "0.0"))
	float FadeInTime = 0.06f;

private:
	// 生一個「凍結當下姿勢」的殘影快照。
	void SpawnGhost();

	// 一個進行中的殘影：它的 PoseableMesh + 各材質槽的 MID（用來淡出）+ 已存活時間。
	struct FActiveGhost
	{
		TWeakObjectPtr<UPoseableMeshComponent> Mesh;
		TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> MIDs;
		float Elapsed = 0.f;
	};
	TArray<FActiveGhost> ActiveGhosts;

	// 來源骨架網格（owner 的 GetMesh()），BeginPlay 快取。
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> SourceMesh;

	// 這串殘影是否還在「生成中」、已生成多久、距上次生成多久。
	bool bSpawning = false;
	float SpawnElapsed = 0.f;
	float TimeSinceLastSpawn = 0.f;
};
