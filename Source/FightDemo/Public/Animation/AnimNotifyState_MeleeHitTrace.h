// FightDemo — 近戰命中掃描 AnimNotifyState（ANS_MeleeHitTrace）
// 放在攻擊 Montage「刀刃揮過、應造成傷害」的時間區段上：
//   區段期間每幀沿武器 socket 做球形掃描，對掃到、且帶 ASC 的敵對目標套用 DamageEffect（GE_DamageInstant），
//   傷害值以 SetByCaller(Data.Damage) 傳入。每個區段對同一目標只打一次（避免一刀多次扣血）。
// 設計師在攻擊 Montage 時間軸用 Add Notify State... > 「Melee Hit Trace」加上，並在 Details 設 DamageEffect / Damage。
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AbilitySystem/FightCombatTypes.h"
#include "AnimNotifyState_MeleeHitTrace.generated.h"

class UGameplayEffect;

/** 命中偵測形狀。Sphere = 沿 socket 球形掃描（範圍大、寬容）；Line = 沿刀身的射線檢測（精準、貼刀刃）。 */
UENUM(BlueprintType)
enum class EFightMeleeTraceMode : uint8
{
	Sphere UMETA(DisplayName = "Sphere Sweep 球形掃描"),
	Line   UMETA(DisplayName = "Line Trace 射線檢測")
};

UCLASS(meta = (DisplayName = "Melee Hit Trace"))
class FIGHTDEMO_API UAnimNotifyState_MeleeHitTrace : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;

	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;

	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;

protected:
	// 命中偵測形狀：Line = 沿「StartSocket→EndSocket」的射線檢測（精準、貼刀刃，預設）；Sphere = 沿同一段做球形掃描（範圍大、寬容）。
	UPROPERTY(EditAnywhere, Category = "Hit")
	EFightMeleeTraceMode TraceMode = EFightMeleeTraceMode::Line;

	// 命中時套用的 GameplayEffect（設計師指定 GE_DamageInstant；其 Magnitude 為 SetByCaller(Data.Damage)）。
	UPROPERTY(EditAnywhere, Category = "Hit")
	TSubclassOf<UGameplayEffect> DamageEffect;

	// 本段攻擊的傷害值（透過 SetByCaller(Data.Damage) 帶入 DamageEffect）。可逐段設不同值。
	UPROPERTY(EditAnywhere, Category = "Hit")
	float Damage = 10.f;

	// 本段攻擊讓對方播「輕受擊」或「重受擊（擊飛倒地）」。透過 SetByCaller(Data.HitReact) 傳給受擊方，
	// 受擊方在 CombatAttributeSet::PostGameplayEffectExecute 讀出 → HandleDamaged 決定演出。
	// ⚠️ 受擊方需有對應的重受擊 montage（玩家在 BP_PlayerCharacter 填）才會走重受擊；沒填則自動退回輕受擊。逐段可調。
	UPROPERTY(EditAnywhere, Category = "Hit")
	EFightHitReactType HitReactType = EFightHitReactType::Light;

	// 掃描起點 socket（GhostSamurai 刀掛點＝刀柄/手部 weapon_rSocket）。Line 模式＝刀身線起點。
	UPROPERTY(EditAnywhere, Category = "Hit")
	FName StartSocket = FName(TEXT("weapon_rSocket"));

	// 終點 socket（刀尖）。Line 模式：刀身線 = StartSocket→此 socket（請在 Skeleton 加一個刀尖 socket 並填這裡，最精準）。
	// Sphere 模式：有設則沿「起點→終點」整條刀身球形掃，留空 = 只在起點做球形掃。
	// ⚠️ Line 模式留空 = 退而求其次：從 StartSocket 沿其本地 X 軸延伸 LineLength（方向不一定貼刀刃，建議仍設刀尖 socket）。
	UPROPERTY(EditAnywhere, Category = "Hit")
	FName EndSocket = NAME_None;

	// 球半徑（cm）。**僅 Sphere 模式用**。weapon_rSocket 在手上，半徑要夠大才涵蓋刀身揮擊範圍；打不到先調大、空揮也中先調小。
	UPROPERTY(EditAnywhere, Category = "Hit", meta = (ClampMin = "0.0"))
	float TraceRadius = 90.f;

	// **Line 模式：射線粗度（cm）**。沿刀身取樣點，每點從「上一幀位置→這一幀位置」掃過 → 連成揮擊掃過的面，不會穿過去漏判。
	// 0 = 純細線（易漏）；建議 6~15 給刀刃一點厚度。
	UPROPERTY(EditAnywhere, Category = "Hit", meta = (ClampMin = "0.0"))
	float TraceThickness = 10.f;

	// **Line 模式：沿刀身取樣點數**（含刀柄、刀尖端點）。越多越不會漏掉刀身中段，但較耗效能。2 = 只取刀柄與刀尖。
	UPROPERTY(EditAnywhere, Category = "Hit", meta = (ClampMin = "1"))
	int32 NumBladeSamples = 4;

	// **僅 Line 模式、且未設 EndSocket 時的退路**：從 StartSocket 沿其本地 X 軸延伸的射線長度（cm）＝估算刀身長。
	UPROPERTY(EditAnywhere, Category = "Hit", meta = (ClampMin = "0.0"))
	float LineLength = 120.f;

	// 掃描用的碰撞通道（預設 Pawn = 打角色）。
	UPROPERTY(EditAnywhere, Category = "Hit")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Pawn;

	// --- 命中頓挫（hitstop）：打中時把攻擊者與被擊中者一瞬間放慢，給打擊回饋 ---
	// 開關。
	UPROPERTY(EditAnywhere, Category = "Hit|HitStop")
	bool bHitStop = true;

	// 頓挫期間的時間流速（0~1）。0.05 ≈ 幾乎定格；0.2 ≈ 明顯放慢。
	UPROPERTY(EditAnywhere, Category = "Hit|HitStop", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HitStopTimeDilation = 0.05f;

	// 頓挫持續時間（秒，真實時間）。0.05~0.12 之間最有打擊感；太久會卡頓。
	UPROPERTY(EditAnywhere, Category = "Hit|HitStop", meta = (ClampMin = "0.0"))
	float HitStopDuration = 0.08f;

	// 開啟後在畫面畫出掃描範圍，方便對位調 socket / 半徑（正式關閉）。
	UPROPERTY(EditAnywhere, Category = "Hit")
	bool bDrawDebug = false;

private:
	// 沿目前刀身（StartSocket→EndSocket）算出 NumBladeSamples 個世界座標取樣點（含兩端）。EndSocket 未設時用 X 軸延伸退路。
	void ComputeBladeSamples(const USkeletalMeshComponent* MeshComp, TArray<FVector>& OutSamples) const;

	// 每個正在揮擊的 mesh 各自記錄「本段已命中過的目標」，避免一段多次扣血、且支援多角色同時揮擊（共用同一 notify 物件）。
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, TSet<TWeakObjectPtr<AActor>>> HitActorsByMesh;

	// Line 模式：每個 mesh 上一幀的刀身取樣點世界座標 → 本幀從「上一幀點→這一幀點」掃過（連成揮擊掃過的面）。
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, TArray<FVector>> PrevSamplesByMesh;
};
