// FightDemo — Boss 角色基底實作
#include "Characters/FightBossCharacter.h"

#include "Encounter/FightBossEncounterComponent.h"
#include "AI/FightAIController.h"
#include "AbilitySystem/FightGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"

AFightBossCharacter::AFightBossCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 追擊 locomotion 走 root motion 驅動 + 每幀手動面向玩家（見 TickChase）→ 開啟 Tick。
	PrimaryActorTick.bCanEverTick = true;

	// 方向完全由 TickChase 手動轉（永遠面向玩家）；控制旋轉 / 朝移動方向都關掉
	//（root motion 下 bOrientRotationToMovement 也無法 steer：velocity≡面向＝原地打轉）。
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = false;
		MoveComp->bUseControllerDesiredRotation = false;
	}

	// 開場演出元件：被關卡 EncounterTrigger 觸發後跑整段開場（淡出 HUD→黑→運鏡→出場動畫→拉回→顯示血條）。
	EncounterComponent = CreateDefaultSubobject<UFightBossEncounterComponent>(TEXT("EncounterComponent"));

	// Boss 攻擊靠 Behavior Tree（AIController 跑 BT_Boss）→ 必須有 AIController 佔據 Boss。
	//（追擊是純 C++ Tick、本不需 controller；但攻擊改走 BT，所以這裡開啟自動佔據。）
	// 預設用 C++ 的 AFightAIController；設計師在 BP_BossCharacter 改成 BP_BossAIController（其 Class Defaults 指定 BT_Boss）。
	AIControllerClass = AFightAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AFightBossCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 實心：膠囊 Block Pawn → 玩家被擋住、不能穿過。強制不模擬物理。
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Capsule->SetSimulatePhysics(false);
	}

	// Mesh 不擋玩家（命中/實心靠膠囊）、強制不模擬物理（死亡 ragdoll 由 HandleDeath 再開）。
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetSimulatePhysics(false);
		MeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}

	// 不對物理物件施力。保留 MOVE_Walking → root motion（locomotion 與 受擊/開場/死亡 montage）才能帶動 Boss。
	//（root motion 模式 RootMotionFromEverything 設在 UFightBossAnimInstance；位移由動畫 root 帶、不靠速度。）
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bEnablePhysicsInteraction = false;
		MoveComp->bOrientRotationToMovement = false;
		MoveComp->bUseControllerDesiredRotation = false;
	}

	// 開場演出結束（OnCombatStart）→ 開始追擊。debug 或已在戰鬥中則立即進入。
	if (EncounterComponent)
	{
		EncounterComponent->OnCombatStart.AddDynamic(this, &AFightBossCharacter::OnCombatStarted);
		if (EncounterComponent->IsCombatActive())
		{
			bCombatEngaged = true;
		}
	}
	if (bDebugChaseImmediately)
	{
		bCombatEngaged = true;
	}
}

void AFightBossCharacter::OnCombatStarted()
{
	bCombatEngaged = true;
}

AActor* AFightBossCharacter::GetChaseTarget() const
{
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (const AFightCharacterBase* AsFight = Cast<AFightCharacterBase>(Player))
	{
		if (AsFight->IsDead())
		{
			return nullptr;
		}
	}
	return Player;
}

void AFightBossCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickChase(DeltaSeconds);
}

void AFightBossCharacter::TickChase(float DeltaSeconds)
{
	LocoState = EFightBossLocoState::Idle;

	AActor* Target = GetChaseTarget();
	FVector ToTarget = Target ? (Target->GetActorLocation() - GetActorLocation()) : FVector::ZeroVector;
	ToTarget.Z = 0.f;
	const float Distance = ToTarget.Size();

	// 攻擊 / 受擊硬直中：交給該動作 montage 主宰（root motion 位移 + 朝向），追擊本幀不轉也不走，
	// 避免兩套 root motion 與朝向打架（攻擊靠能力的 AutoFace snap 面對玩家；受擊靠擊退 montage）。
	// 也存成員給 UFightBossAnimInstance 讀（攻擊中強制 Idle 底層 locomotion，避免收尾 Stop clip 的 root motion 疊加上攻擊 montage）。
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	bActionBusy = ASC && (ASC->HasMatchingGameplayTag(FightGameplayTags::State_Attacking)
		|| ASC->HasMatchingGameplayTag(FightGameplayTags::State_Staggered));

	if (!IsDead() && bCombatEngaged && Target && Distance > KINDA_SMALL_NUMBER && !bActionBusy)
	{
		// 永遠面向玩家（只轉 Yaw；root motion 的前/後位移即沿此朝向＝朝玩家 / 背玩家）。
		const float TargetYaw = ToTarget.Rotation().Yaw;
		const float NewYaw = (RotationRateYaw > 0.f)
			? FMath::FixedTurn(GetActorRotation().Yaw, TargetYaw, RotationRateYaw * DeltaSeconds) // 等速轉向，含角度 wrap
			: TargetYaw;                                                                          // 0 = 瞬轉
		SetActorRotation(FRotator(0.f, NewYaw, 0.f));

		// 走 / 跑 遲滯：跑到 < 近距離才切走路；走到 > 中距離才切跑步（中間保持現步態，不亂跳）。
		if (bRunning)
		{
			if (Distance < WalkStartRange)
			{
				bRunning = false;
			}
		}
		else if (Distance > RunStartRange)
		{
			bRunning = true;
		}

		if (bRunning)
		{
			LocoState = EFightBossLocoState::Run; // 向前跑逼近（root motion 往前＝朝玩家）
		}
		// 走路保持間距：太遠→前進、太近→後退、甜蜜區→Idle（甜蜜區窄，玩家會動故幾乎一直在喬位）。
		else if (Distance > AdvanceRange)
		{
			LocoState = EFightBossLocoState::WalkForward;
		}
		else if (Distance < RetreatRange)
		{
			LocoState = EFightBossLocoState::WalkBackward;
		}
		else
		{
			LocoState = EFightBossLocoState::Idle;
		}
	}

#if ENABLE_DRAW_DEBUG
	if (bDrawChaseDebug)
	{
		DrawChaseDebug(Target, Distance);
	}
#endif
}

void AFightBossCharacter::DrawChaseDebug(const AActor* Target, float Distance) const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 距離環畫在腳底高度的水平面（XY 平面）。
	FVector Center = GetActorLocation();
	if (const UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Center.Z -= Capsule->GetScaledCapsuleHalfHeight();
	}
	const FVector AxisX(1.f, 0.f, 0.f);
	const FVector AxisY(0.f, 1.f, 0.f);
	const int32 Segments = 48;
	const float Thickness = 2.f;

	DrawDebugCircle(World, Center, RunStartRange,  Segments, FColor::Red,    false, -1.f, 0, Thickness, AxisX, AxisY, false);
	DrawDebugCircle(World, Center, WalkStartRange, Segments, FColor::Orange, false, -1.f, 0, Thickness, AxisX, AxisY, false);
	DrawDebugCircle(World, Center, AdvanceRange,   Segments, FColor::Green,  false, -1.f, 0, Thickness, AxisX, AxisY, false);
	DrawDebugCircle(World, Center, RetreatRange,   Segments, FColor::Blue,   false, -1.f, 0, Thickness, AxisX, AxisY, false);

	FColor StateColor = FColor::White;
	const TCHAR* StateName = TEXT("Idle");
	switch (LocoState)
	{
	case EFightBossLocoState::Run:          StateColor = FColor::Red;   StateName = TEXT("Run"); break;
	case EFightBossLocoState::WalkForward:  StateColor = FColor::Green; StateName = TEXT("WalkForward"); break;
	case EFightBossLocoState::WalkBackward: StateColor = FColor::Blue;  StateName = TEXT("WalkBackward"); break;
	default:                                StateColor = FColor::White; StateName = TEXT("Idle"); break;
	}

	if (Target)
	{
		const FVector TargetGround(Target->GetActorLocation().X, Target->GetActorLocation().Y, Center.Z);
		DrawDebugLine(World, Center, TargetGround, StateColor, false, -1.f, 0, Thickness);
	}

	if (GEngine)
	{
		const FString Msg = FString::Printf(
			TEXT("Boss  dist:%.0f  state:%s   |  Run>%.0f  Walk<%.0f  Adv>%.0f  Ret<%.0f"),
			Distance, StateName, RunStartRange, WalkStartRange, AdvanceRange, RetreatRange);
		GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID(), 0.f, StateColor, Msg);
	}
#endif
}
