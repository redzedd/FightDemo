// FightDemo — 殘影元件 實作
#include "Characters/FightAfterImageComponent.h"

#include "GameFramework/Character.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/SkeletalMesh.h"

UFightAfterImageComponent::UFightAfterImageComponent()
{
	// 只在「有進行中殘影」時才需要 tick（生成 + 淡出）；其餘時間自動關 tick 省效能。
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UFightAfterImageComponent::BeginPlay()
{
	Super::BeginPlay();

	if (const ACharacter* OwnerChar = Cast<ACharacter>(GetOwner()))
	{
		SourceMesh = OwnerChar->GetMesh();
	}
}

void UFightAfterImageComponent::TriggerAfterImage()
{
	if (!SourceMesh)
	{
		return;
	}
	if (!GhostMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("[AfterImage] %s 的 FightAfterImageComponent 沒指定 GhostMaterial → 不顯示殘影。請在 BP 指定一個半透明 ghost 材質（含 Scalar 參數 %s）。"),
			*GetNameSafe(GetOwner()), *OpacityParameterName.ToString());
		return;
	}

	// 開始這串殘影：立刻生第一個，之後在 TickComponent 依間隔續生。
	bSpawning = true;
	SpawnElapsed = 0.f;
	TimeSinceLastSpawn = 0.f;
	SpawnGhost();

	SetComponentTickEnabled(true);
}

void UFightAfterImageComponent::SpawnGhost()
{
	if (!SourceMesh || !SourceMesh->GetSkeletalMeshAsset() || !GhostMaterial)
	{
		return;
	}

	// 建一個 PoseableMesh，設成同一套骨架網格，註冊到世界（不 attach → 用世界座標凍結原地）。
	UPoseableMeshComponent* Ghost = NewObject<UPoseableMeshComponent>(GetOwner());
	if (!Ghost)
	{
		return;
	}
	Ghost->SetSkinnedAssetAndUpdate(SourceMesh->GetSkeletalMeshAsset(), /*bReinitPose=*/false);
	Ghost->RegisterComponent();
	// 不 attach 到任何 parent → 世界座標即相對座標，凍結原地不跟著角色移動（角色閃走後殘影留在原處）。
	Ghost->SetWorldTransform(SourceMesh->GetComponentTransform());

	// 凍結：複製來源當下的骨骼姿勢（之後不再更新＝定格的快照）。關碰撞、關陰影、關 tick。
	Ghost->CopyPoseFromSkeletalComponent(SourceMesh);
	Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ghost->SetCastShadow(false);
	Ghost->PrimaryComponentTick.bCanEverTick = false;
	Ghost->SetComponentTickEnabled(false);

	// 每個材質槽套一份 ghost 材質的 MID（之後逐幀調 OpacityParameterName 做淡出）。
	FActiveGhost Entry;
	Entry.Mesh = Ghost;
	const int32 NumMats = Ghost->GetNumMaterials();
	for (int32 i = 0; i < NumMats; ++i)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GhostMaterial, this);
		if (MID)
		{
			// 初始不透明度：有淡入就從 0 起（Tick 包絡會拉上來），否則直接 InitialOpacity。
			MID->SetScalarParameterValue(OpacityParameterName, (FadeInTime > 0.f) ? 0.f : InitialOpacity);
			Ghost->SetMaterial(i, MID);
			Entry.MIDs.Add(MID);
		}
	}
	ActiveGhosts.Add(MoveTemp(Entry));
}

void UFightAfterImageComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// 續生殘影（這串還在生成期內）。
	if (bSpawning)
	{
		SpawnElapsed += DeltaTime;
		TimeSinceLastSpawn += DeltaTime;

		const float Interval = SpawnDuration / FMath::Max(1, GhostCount);
		while (bSpawning && TimeSinceLastSpawn >= Interval)
		{
			TimeSinceLastSpawn -= Interval;
			if (SpawnElapsed < SpawnDuration)
			{
				SpawnGhost();
			}
		}
		if (SpawnElapsed >= SpawnDuration)
		{
			bSpawning = false;
		}
	}

	// 淡出 + 回收已存在的殘影。
	for (int32 i = ActiveGhosts.Num() - 1; i >= 0; --i)
	{
		FActiveGhost& G = ActiveGhosts[i];
		G.Elapsed += DeltaTime;

		// 淡入淡出包絡：[0, FadeInTime] 由 0→1 快速淡入；之後 1→0 淡出到 GhostLifetime。
		float Env;
		if (FadeInTime > 0.f && G.Elapsed < FadeInTime)
		{
			Env = G.Elapsed / FadeInTime;                                  // 淡入
		}
		else
		{
			const float OutDuration = FMath::Max(0.01f, GhostLifetime - FadeInTime);
			Env = 1.f - (G.Elapsed - FadeInTime) / OutDuration;            // 淡出
		}
		const float Opacity = InitialOpacity * FMath::Clamp(Env, 0.f, 1.f);

		if (!G.Mesh.IsValid() || G.Elapsed >= GhostLifetime)
		{
			if (G.Mesh.IsValid())
			{
				G.Mesh->DestroyComponent();
			}
			ActiveGhosts.RemoveAt(i);
			continue;
		}

		for (const TWeakObjectPtr<UMaterialInstanceDynamic>& MIDPtr : G.MIDs)
		{
			if (UMaterialInstanceDynamic* MID = MIDPtr.Get())
			{
				MID->SetScalarParameterValue(OpacityParameterName, Opacity);
			}
		}
	}

	// 沒在生成、也沒殘留殘影 → 關 tick 省效能。
	if (!bSpawning && ActiveGhosts.Num() == 0)
	{
		SetComponentTickEnabled(false);
	}
}

void UFightAfterImageComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (FActiveGhost& G : ActiveGhosts)
	{
		if (G.Mesh.IsValid())
		{
			G.Mesh->DestroyComponent();
		}
	}
	ActiveGhosts.Reset();

	Super::EndPlay(EndPlayReason);
}
