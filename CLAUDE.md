# CLAUDE.md — FightDemo（UE 5.6 第三人稱 Boss 戰鬥 Demo）

> 這份文件是專案的「總綱」。每次開始工作前，Claude 都會先讀它。
> 它記錄了**專案目標、技術架構、分工方式、命名契約、UE 5.6 操作雷點、開發路線圖**。

---

## 0. 最重要的協作規則（Claude 必讀）

1. **使用者是「遊戲設計師」，不是程式設計師。** 回覆與文件的重心放在「**在 Unreal 編輯器裡要怎麼一步步操作**」，不要長篇解釋程式內部邏輯。需要時用一句話講「這步達成什麼效果」即可。
2. **一律使用繁體中文回答。** 技術名詞（UE 選單、面板、資產類別、GameplayTag）保留英文原文，因為編輯器介面與程式識別字是英文。
3. **分工（非常重要）：**
   - **Claude 負責**：所有 C++ 撰寫、`.uproject` / `Build.cs` 設定、用**命令列編譯與驗證**、產生 Visual Studio 專案檔、打包。Claude 必須先讓專案「能編譯成功」，設計師才動編輯器。
   - **設計師負責**：編輯器內所有操作 —— 建立 Blueprint 子類別、設定 Animation Montage / Notify、建 Behavior Tree / Blackboard、建 GAS 資料資產（GE/GA）、做關卡、調數值。
4. **交付任何編輯器工作時，Claude 一定要給「逐步操作清單」**：含確切的 UE 5.6 選單路徑、面板名稱、資產類別、要填哪個欄位、填什麼值。把「會靜默失效的必填項」明確標出來。
5. **Claude 維護一份「命名對照表」（見 §6、§7）。** GameplayTag、AnimNotify 名稱、Blackboard Key、Input Action 名稱、C++ 類別 → Blueprint 名稱，**任一邊打錯（大小寫敏感）都會無聲失敗**。新增任何識別字時，同步更新對照表並告知設計師。
6. 程式改動 → Claude 先用 `Build.bat` 編譯 → 回報「編譯成功 / 失敗原因」→ 成功後才請設計師到編輯器操作。

---

## 1. 專案概述

- **引擎**：Unreal Engine 5.6.1（已安裝於 `C:\Program Files\Epic Games\UE_5.6`）
- **類型**：3D 第三人稱、單機（單人）PC、Boss 戰鬥 Demo，魂系手感。
- **輸入裝置**：**鍵盤＋滑鼠**與 **Xbox 手把**都必須能完整操作；每個 gameplay 動作在 `IMC_Default` 同時綁定鍵鼠與手把按鍵（見 §7.6）。
- **玩家機制**：鎖定目標（Lock-on）、翻滾閃避（含無敵幀 i-frames）、輕/重連段（Combo）、格擋與招架（Block / Parry）。
- **Boss 範圍**：單一 Boss、**2 階段**（血量 < 50% 進入第二階段：新增招式、節奏更快）、近戰連段 + 1～2 個特殊招（例：跳躍砸地 JumpSlam、衝刺 Charge）。
- **素材**：**角色模型與戰鬥動畫由設計師自行提供**（攻擊 / 受擊 / 翻滾 / 格擋 / 招架等 Montage）。

---

## 2. 技術架構（已選定）

| 面向 | 方案 | 說明 |
|---|---|---|
| 程式 | **C++ 核心 + Blueprint 子類別** | 核心系統與基底類別用 C++（Claude 寫）；數值、動畫、UI、資產連接用 Blueprint 子類別（設計師調）。 |
| 戰鬥 | **GAS（Gameplay Ability System）** | AbilitySystemComponent + AttributeSet + GameplayAbility + GameplayEffect + GameplayTag + GameplayCue。 |
| Boss AI | **Behavior Tree + Blackboard + AIController** | 雙階段 Boss；C++ 提供自訂 BTTask / BTService / AIController。 |
| 輸入 | **Enhanced Input** | 引擎內建、預設啟用；本專案 `Build.cs` 與 `DefaultInput.ini` 已設定好。 |

**ASC 放在哪裡**：單機 Demo，玩家與 Boss 的 `AbilitySystemComponent` 都掛在各自的 **Character** 上（不是 PlayerState），最簡單、無需網路複寫。Claude 在 `PossessedBy` / `BeginPlay` 呼叫 `InitAbilityActorInfo`。

---

## 3. 專案現況（起點快照）

- 空白 C++ 專案（由 `TP_Blank` 範本建立），模組名 `FightDemo`，編輯器目標 `FightDemoEditor`，可成功編譯。
- 已啟用外掛：只有 `ModelingToolsEditorMode`。**GAS（GameplayAbilities）尚未啟用。**
- `Build.cs` 目前依賴：`Core, CoreUObject, Engine, InputCore, EnhancedInput`。
- **尚不存在**：GameMode、PlayerController、Character、Content 資產、動畫、測試關卡。
- 預設地圖 = `/Engine/Maps/Templates/OpenWorld`（World Partition、過重，**之後要換成自建小型競技場**）。

---

## 4. 開發環境與編譯（Claude 的命令列流程）

引擎路徑：`C:\Program Files\Epic Games\UE_5.6`
專案檔：`C:\Users\redze\Desktop\FightDemo\FightDemo.uproject`

**編譯（最常用）**：
```
& "C:\Program Files\Epic Games\UE_5.6\Engine\Build\BatchFiles\Build.bat" FightDemoEditor Win64 Development -Project="C:\Users\redze\Desktop\FightDemo\FightDemo.uproject" -WaitMutex
```

**乾淨重建（模組載入出問題時）**：用同路徑的 `Rebuild.bat`。

**重新產生 VS 專案檔（新增 / 刪除原始檔後）**：
```
& "C:\Program Files\Epic Games\UE_5.6\Engine\Build\BatchFiles\Build.bat" -projectfiles -project="C:\Users\redze\Desktop\FightDemo\FightDemo.uproject" -game -engine -progress
```

**打包獨立執行檔**（給設計師測試 → 用 `Development`，保留主控台；最終交付才 `Shipping`）：用 `RunUAT.bat BuildCookRun ... -clientconfig=Development -nocompileeditor -prereqs`。輸出平台資料夾在 UE5 叫 **`Windows`**（不是舊的 `WindowsNoEditor`）。

**編譯鐵則：**
- 涉及任何 `UCLASS / USTRUCT / UENUM / UFUNCTION / UPROPERTY`（也就是幾乎所有 GAS / 屬性 / 能力 / 元件工作）→ **設計師必須先完全關閉編輯器**，Claude 才能重建 DLL。
- 若報「`UnrealEditor-FightDemo.dll` 被鎖定」：到工作管理員結束**所有** `UnrealEditor*` 程序（含 `UnrealEditor-Cmd.exe`、Live Coding 視窗、卡住的 `ShaderCompileWorker`）。`-WaitMutex` 只防兩個 UBT 互撞，不會等編輯器釋放 DLL。
- **Live Coding（Ctrl+Alt+F11）只能用於「純函式內容」的小改**；新增能力 / 屬性 / 元件 / 任何 `UPROPERTY` 都不行，請關編輯器做完整重建。
- 編輯器啟動若跳「missing modules / rebuild?」→ **一律按 No**，關掉，請 Claude 從命令列乾淨重建。

---

## 5. 「地基」工作（尚未存在，必須最先完成）

這些是後續所有系統的前提，按順序做：

1. **啟用 GAS**：Claude 在 `.uproject` 的 `Plugins` 加 `{"Name":"GameplayAbilities","Enabled":true}`，在 `Build.cs` 的依賴加 `GameplayAbilities`、`GameplayTags`、`GameplayTasks`，**命令列重建成功**。
   - ⚠️ **EnhancedInput 不要**加進 `.uproject Plugins`（它是引擎內建、預設啟用）。只有 GameplayAbilities 需要手動啟用。
   - 啟用 GameplayAbilities 會連帶啟用 `Niagara`、`DataRegistry`、`GameplayTagsEditor`（正常現象）。
   - ⚠️ UE 5.3+（含 5.6）會**自動**呼叫 `UAbilitySystemGlobals::InitGlobalData()`，**不要**沿用舊教學的手動樣板。（萬一 GameplayCue 不觸發，再考慮在 AssetManager 呼叫一次。）
2. **GameMode + 測試關卡**（目前兩者都沒有，缺了 PIE 不會生出可玩角色）：建 `BP_FightGameMode`（`Default Pawn Class = BP_PlayerCharacter`），自建小型 `L_BossArena`，到 **Project Settings > Maps & Modes** 同時設 **Editor Startup Map** 與 **Game Default Map**。
3. **Player / Boss 的 C++ 基底類別**（Claude 寫）：Character 基底掛 ASC + AttributeSet；Enhanced Input 綁定；Boss 基底 + AIController。
4. 設計師據此建 `BP_PlayerCharacter` / `BP_BossCharacter` 子類別，掛上自備的 Skeletal Mesh 與 Anim Class。

---

## 6. 命名慣例與資料夾結構（共享契約）

**所有 Content 資產放在 `/Content/FightDemo/` 之下**，不要散落在 Content 根目錄。子資料夾：
`Characters, Player, Abilities, Effects, Attributes, AI, Animations, Input, UI, Cues, Maps`

**C++ 原始碼**（`Source/FightDemo/`）：用 `Public/` `Private/`，依系統分子資料夾：`Characters, Abilities, AttributeSets, AI, Player, UI, Core, Encounter`。

**資產前綴對照表：**

| 前綴 | 類型 | 範例 |
|---|---|---|
| `BP_` | Blueprint（角色 / GameMode 等） | `BP_PlayerCharacter`, `BP_BossCharacter`, `BP_FightGameMode`, `BP_BossAIController` |
| `GA_` | GameplayAbility | `GA_Attack_Light`, `GA_Dodge`, `GA_Block`, `GA_Parry`, `GA_Boss_JumpSlam` |
| `GE_` | GameplayEffect | `GE_InitStats`, `GE_DamageInstant`, `GE_CostStamina`, `GE_StaminaRegen`, `GE_Dodge_Invuln`, `GE_BlockReduction` |
| `GC_` | GameplayCue（Notify） | `GC_Hit_Flesh` |
| `AS_` | AttributeSet（C++） | `AS_CombatAttributeSet` |
| `AM_` | Animation Montage | `AM_Attack_Light_1`/`_2`/`_3`（輕攻擊三段，各一支獨立 montage）, `AM_Dodge_F`/`_FR`/`_R`/`_BR`/`_B`/`_BL`/`_L`/`_FL`（八向閃避）, `AM_HitReact_F`/`_B`/`_L`/`_R`（輕受擊四向）, `AM_HeavyHit_Knockback`/`_GroundLoop`/`_Getup`（重受擊三階段）, `AM_Parry`, `AM_Boss_JumpSlam` |
| `ABP_` | Animation Blueprint | `ABP_Hero`, `ABP_Boss` |
| `BS_` | Blend Space | `BS_Strafe`（鎖定八向 strafe locomotion；方向×速度 2D） |
| `CS_` | Camera Shake（Legacy Camera Shake 藍圖） | `CS_BossIntroSlam`（配 `UAnimNotify_CameraShake` 用） |
| `ANS_` | AnimNotifyState（C++） | `ANS_MeleeHitTrace`（命中掃描；逐段可設 `HitReactType` Light/Heavy）, `ANS_ComboWindow`, `ANS_KnockbackLaunch`（重受擊飛出「額外」水平推進，疊加在 root motion 上）, `ANS_Invincibility`, `ANS_ParryWindow` |
| `BT_` / `BB_` | Behavior Tree / Blackboard | `BT_Boss`, `BB_Boss` |
| `IA_` / `IMC_` | Input Action / Mapping Context | `IA_AttackLight`, `IMC_Default` |
| `SK_` / `IK_` / `RTG_` | 骨架網格 / IK Rig / IK Retargeter | `SK_Hero`, `IK_Hero`, `RTG_SourceToHero` |
| `WBP_` | Widget Blueprint | `WBP_HUD`, `WBP_LockOnReticle`, `WBP_BossHealthBar`, `WBP_GameOver`, `WBP_Victory` |
| `L_` | Level | `L_BossArena` |

---

## 7. 戰鬥系統契約（GAS）

### 7.1 GameplayTag 分類（Claude 在 C++ 用 `UE_DEFINE_GAMEPLAY_TAG` 定義為權威來源）

```
Ability.Attack.Light / Ability.Attack.Heavy / Ability.Dodge / Ability.Block / Ability.Parry
Ability.Boss.LightCombo / Ability.Boss.JumpSlam / Ability.Boss.Charge
State.Attacking / State.Blocking / State.Parrying / State.Invincible / State.Staggered / State.Dead / State.Dodging
State.PerfectDodge              ← 完美閃避窗（閃避起手極短時間；攻擊在此窗內被無敵幀擋掉＝完美閃避成功）
State.KnockedDown               ← 重受擊倒地序列中（飛出→倒地Loop→起身）：擋攻擊+閃避、不再播新受擊
State.HitReactCommitted         ← 輕受擊起手「短暫禁止打斷窗」(HitReactUninterruptibleTime 秒)：此窗內連閃避都不能取消受擊；窗過後閃避才可打斷（在 dodge ActivationBlockedTags）
State.Boss.Phase2
Cooldown.Dodge / Cooldown.Attack.Light / Cooldown.Attack.Heavy / ...
Data.Damage                     ← SetByCaller 傷害數值用
Data.HitReact                   ← SetByCaller 帶「受擊類型」(0=Light,1=Heavy)：攻擊 ANS_MeleeHitTrace 設、受擊方在 PostGameplayEffectExecute 讀
Event.Montage.Hit / Event.Parry ← Montage 送給能力的事件
GameplayCue.Hit.Flesh / GameplayCue.Block / ...
```

### 7.2 屬性（`AS_CombatAttributeSet`）
`Health / MaxHealth`、`Stamina / MaxStamina`、`Poise / MaxPoise`（架勢，破防用）、`Damage`（meta 屬性，在 `PostGameplayEffectExecute` 消耗）。

### 7.3 GameplayEffect（設計師在編輯器建，Claude 提供基底）
- `GE_InitStats`：Instant，各屬性 Modifier Op = **Override**，初始化數值。
- `GE_DamageInstant`：Instant，Modifier 目標 = `Damage`，Op = **Add (Base)**，Magnitude = **Set By Caller**（Data Tag = `Data.Damage`）。
- `GE_CostStamina`：Instant，`Stamina` 負值（Add (Base)）。
- `GE_StaminaRegen`：Infinite，Period = 0.1，`Stamina` 正值；用 Components 的 **Require Tags to Apply/Continue This Effect** 設 Ongoing 條件，攻擊（`State.Attacking`）時暫停。
- `GE_Dodge_Invuln`：**已不需要**——無敵幀（`State.Invincible`）改由 `UFightDodgeAbility` 在 C++ 直接上/解（`IFrameDuration`），且 `ANS_MeleeHitTrace` 命中時會檢查 `State.Invincible` 直接略過傷害（不依賴 GE 的 Application Tag Requirement）。保留此 GE 也無害（多一個來源上同 tag），但毋須再建。
- `GE_BlockReduction`：格擋時套用的減傷。

### 7.4 GameplayAbility（設計師建子類別，調 Montage / 數值 / Tag）
`GA_Attack_Light`、`GA_Attack_Heavy`、`GA_Dodge`、`GA_Block`、`GA_Parry`、`GA_Boss_*`。

**命中時機（資料驅動，務必照這個模式）**：Montage 上放 `AnimNotify_GameplayEvent`（或自訂 `ANS_MeleeHitTrace`）送出 `Event.Montage.Hit` → 能力裡用 **Wait Gameplay Event** 任務接收 → 在 EventReceived 做 trace + `Apply Gameplay Effect`（`GE_DamageInstant` 帶 SetByCaller）。**不要**把任意 AnimNotify 直接接 Apply GE（接不回特定能力實例，無效）。

### 7.5 玩家機制 → GAS 對應
- **Lock-on（已實作鎖定相機 + 八向 strafe locomotion，2026-06-07）**：C++ `UFightTargetingComponent`（在 `Player/`，掛在 `BP_PlayerCharacter`，建構子自動建立）。`IA_LockOn`(滑鼠中鍵 / R3) → `AFightPlayerCharacter::OnLockOn` → `ToggleLockOn`。
  - **取得目標**：球形偵測 `ECC_Pawn`（`MaxLockOnRange` 內）→ 篩 `AFightCharacterBase`(非自己、未死) → 取在「相機前向 cone」(`MaxLockOnAngle` 半角)內且**最置中**(相機前向·指向目標 dot 最大)者。`bRequireLineOfSight`(預設關) 可要求無遮蔽。
  - **維持 / 解鎖**：每幀檢查目標活著且距離 ≤ `MaxLockOnRange × BreakRangeMultiplier`(預設1.3，給 hysteresis)，否則自動解鎖。死亡 / 出界 / 再按 LockOn → 解除。
  - **相機框取**：每幀把 `PlayerController` 控制旋轉以 `CameraInterpSpeed` 平滑插值向目標：**Yaw** 取「角色→目標」(穩定不回授)、**Pitch** 取「相機→瞄準點」夾制 `[MinCameraPitch,MaxCameraPitch]`(預設 -60~+40，**上限為正→目標在上方也能仰視框住**)。瞄準點＝目標原點 + `TargetAimZOffset`(預設-30，略俯視把兩者都框進)。SpringArm `bUsePawnControlRotation=true` 故框取靠改控制旋轉；鎖定中 Look 輸入被蓋過。
  - **角色面向（strafe 前提）**：`UpdateOwnerFacing` **每幀執行且自我修正**。鎖定中、strafe 生效、且在地面 → 關 `bOrientRotationToMovement` + 以 `FaceTargetInterpSpeed` 平滑轉向正對目標（→ 移動變八向 strafe）；否則（未鎖 / 衝刺解除 strafe / 空中）→ 設回 `bOrientRotationToMovement=true` 面向移動方向。
    - ⚠️ **每幀自我修正是刻意（審查抓到的競態根治）**：閃避 montage 進行中解鎖時，dodge 的 `EndAbility` 會把 `bOrientRotationToMovement` 還原成「進入閃避時快取的舊值(false)」→ 若 `ClearLockOn` 直接寫旗標會被覆蓋、解鎖後卡住不能轉向。**故 `ClearLockOn` 不寫旗標**，改由 Tick 每幀重設（montage 中略過交給能力，montage 結束後下一幀修正）。**動作 Montage 進行中本元件不碰朝向**（交給攻擊 AutoFace / 閃避鎖向），避免干擾方向性動作。
  - **衝刺解除 strafe（設計師選定，不做 Sprint 八向）**：`IsStrafeFacingActive()` = 鎖定 && !(衝刺意圖 && 有移動輸入)。衝刺移動時回 false → 角色改面向移動方向、用正面 Sprint 動畫；放開衝刺回八向 strafe。
  - **八向動畫＝2D Blend Space（設計師選定）**：`UFightAnimInstance` 輸出 `bStrafing`(= 玩家 `IsLockStrafeActive()` && `!bIsFalling`)、`Direction`(既有，-180~180)、`StrafeSpeed`(離散：Idle=0 / Walk=`StrafeWalkBlendSpeed` / Run=`StrafeRunBlendSpeed`，預設150/375)。strafe 時**跳過起步/收尾狀態機**(無 Start/End)、直接設 `Gait=TargetBase`。AnimGraph 以 `Blend Poses by bool(bStrafing)` 切換：false→既有正面單一 Sequence Player；true→`BS_Strafe`(X=Direction、Y=StrafeSpeed)。離散 `StrafeSpeed` → 精準落在 Blend Space 某列、無半走半跑混合。
    - **方向過渡（Smoothing=0 + inertialization）**：`Direction` 直接跟隨輸入（responsive）；過渡靠 `ApplyStrafeBlendSpace`（綁 Blend Space 節點 On Update）偵測「輸入方向逐幀跳變 > `StrafeDirectionSnapThreshold`(35°，rising edge 只觸發一次) 或速度換列」→ 請求 inertialization（姿勢空間直接混、**不掃過中間樣本**：右↔左不經過前方、Idle→Run 不經過 Walk）；連續小變化不觸發、Blend Space 平順跟隨。⚠️ `BS_Strafe` 兩軸 **Smoothing Time 必為 0**（UE Blend Space Smoothing 平滑的是「輸入座標」會掃過中間樣本，不是要的）。`StrafeStopGraceTime`(0.15s) 停步寬限避免反向中間幀閃 Idle。
    - ⚠️ **搖桿 8 向吸附（2026-06-07，根治鍵鼠/手把不一致）**：鍵盤永遠 8 個離散方向→每次換向都是 ≥45° 跳變→永遠走乾淨 snap+inert；手把連續類比→逐幀小變化掃過中間姿勢＝甩動/快速反向像閃現。架構性差異，下游平滑補不平。**解＝在輸入源把搖桿方向量化成 8 向**：`AFightPlayerCharacter::SnapMoveAxisTo8`（`atan2`→就近 45° sector、**只改方向保留類比力道**→走/跑不受影響；邊界遲滯 `MoveSnapHysteresisDeg`(8°) 防交界抖；`LastMoveSnapSector` 狀態）。`Move()` **只在 `bSnapMoveTo8Directions`(預設true) && `IsLockStrafeActive()` 時**吸附→鎖定 strafe 走 8 向、非鎖定/衝刺維持 360° 類比。鍵盤本來 8 向→吸附 no-op→不受影響、免偵測裝置。可調在 `BP_PlayerCharacter` Details→Movement。💡 教訓：**鍵鼠/手把方向性動畫要一致，在輸入源量化成離散方向，別在下游調平滑去逼近離散。**
  - **HUD reticle**：`OnLockTargetChanged`(委派，傳 New Target / null) + `GetLockedTarget()` 供 `WBP_LockOnReticle` 綁定（reticle 為選用、設計師另做）。
  - ⚠️ **空中不面向目標**：`bStrafing` 與 `UpdateOwnerFacing` 都加 `!IsFalling()` 一致關閉，避免「身體在空中轉向目標、動畫卻播正面跳躍 clip」的視覺脫節。
- **Dodge（已實作八向，2026-06-05）**：C++ 基底 `UFightDodgeAbility`（父類別 `UFightGameplayAbility`，AssetTags 已在建構子設 `Ability.Dodge`）。設計師建 `GA_Dodge` 子類別，在 Class Defaults 的 `DirectionMontages`（`TMap<EFightDodgeDir, UAnimMontage>`）填 8 個方向 → 8 支 `AM_Dodge_*`。能力依玩家「當下按住」的移動輸入（`GetPendingMovementInputVector`，相機相對）就近吸附 8 向播對應 root-motion Montage；**無輸入＝後撤步(Back)**。位移由 montage root motion 帶。閃避期間 C++ 暫時關 `bOrientRotationToMovement` 鎖朝向、`EndAbility` 復原（被打斷也保證復原）；空中拒絕啟用。已呼叫 `CommitAbility` → 之後加 `GE_CostStamina`/`Cooldown.Dodge`/`GE_Dodge_Invuln`（里程碑 4）即自動生效、無需改 C++。⚠️ 8 支 montage 的 Slot 必為 `DefaultSlot`；8 支來源序列 `Enable Root Motion` 須 = ON（閃避才會位移）。
  - **起步committed窗（2026-06-06）**：`GA_Dodge` 的 `CancelWindowStart` > 0 時，閃避起步該秒數內 C++ 授予 `State.Dodging` loose tag（計時到期 / `EndAbility` 解除）。攻擊能力 `ActivationBlockedTags` 含 `State.Dodging` → **此窗內攻擊不能打斷閃避**（保住閃避位移）；窗過後攻擊才能取消閃避。`CancelWindowStart`=0 則不上 tag（攻擊可隨時取消，維持舊行為）。此值同時仍是 roll-cancel（再按閃避接續）的鎖窗。
  - **無敵幀 + 完美閃避 + 殘影 + 慢動作（已實作，2026-06-08）**：
    - **無敵幀（C++ 驅動，不靠 GE）**：閃避起手 `UFightDodgeAbility` 上 `State.Invincible`（`IFrameDuration` 秒，預設0.4）。`ANS_MeleeHitTrace` 命中時檢查 `State.Invincible` → **直接略過傷害**（這是專案唯一讓無敵幀真正擋傷的地方；之前沒人檢查此 tag）。⚠️ 無敵分支**刻意不**把目標加進 `AlreadyHit` → 無敵中途結束、刀仍掃到時揮擊尾段照樣判傷（審查抓到）。
    - **完美閃避窗**：另上更短的 `State.PerfectDodge`（`PerfectDodgeWindow` 秒，預設0.2，≤IFrameDuration）。敵人攻擊在此窗內被無敵幀擋掉 → `ANS_MeleeHitTrace` 呼叫 `AFightCharacterBase::NotifyPerfectDodge` → 找進行中閃避 `TryConsumePerfectDodge`（每次閃避只觸發一次）→ 觸發獎勵。參數在 `GA_Dodge` 的 `Dodge|PerfectDodge` 區。
    - **獎勵**：① **殘影**＝`UFightAfterImageComponent`（基底建構子自動建在所有角色；完美閃避時 `TriggerAfterImage()`）：在 `SpawnDuration` 內生 `GhostCount` 個 `UPoseableMeshComponent` 快照（複製當下姿勢、凍結於世界座標、不 attach），套設計師指定的 ghost 材質、逐漸淡出自毀。**設計師要做一個半透明 ghost 材質、含一個 Scalar 參數**（名稱對齊 `OpacityParameterName`，預設 `Opacity`），指定到 `BP_PlayerCharacter` 的 `AfterImageComponent`。② **全域慢動作**＝`SetGlobalTimeDilation(PerfectDodgeSlowMoScale)` 持續 `PerfectDodgeSlowMoDuration` 真實秒（計時器走遊戲時間故內部乘 Scale 抵銷 dilation；`EndPlay` 有安全網復原避免角色被銷毀時整場卡慢動作）。③ **`OnPerfectDodge` 事件**（BlueprintAssignable）供設計師接音效/特效/UI。參數在 `BP_PlayerCharacter`(=`AFightCharacterBase`)的 `Combat|PerfectDodge` 區。
    - ⚠️ **無敵幀/完美窗計時與 montage 解耦（審查抓到）**：`EndAbility` **只在被中斷/取消/死亡（`bWasCancelled`）時**才強制清無敵幀 tag；正常結束（含 `OnBlendOut` 在 montage 開始混出就觸發、可能早於 IFrameDuration）**不清**，讓計時器自走完 → 無敵幀/完美窗持續到設計師設定的時長，不被 montage 長度/PlayRate 砍短。
- **Combo（輕攻擊已實作，2026-06-06；採「多支獨立 Montage」版）**：C++ 基底 `UFightAttackAbility`（父類別 `UFightGameplayAbility`）。設計師建 `GA_Attack_Light` 子類別，Class Defaults 設 `AttackInput=Light`、`ComboMontages`=**一個 Montage 陣列**（每一擊一支獨立 montage：`AM_Attack_Light_1/_2/_3`，依序排，**不切 Section**）。每支 montage 上放 `ANS_ComboWindow`（`UAnimNotifyState_ComboWindow`）標可接段輸入緩衝窗、`ANS_MeleeHitTrace`（`UAnimNotifyState_MeleeHitTrace`）標命中幀。
  - **為何不用單一 montage 切 Section**：UE5 沒有獨立 Sections 分頁、清除自動接續對設計師太繞 → 2026-06-06 改成多支獨立 montage（設計師只要做 3 支 AM 丟進清單）。代價是換段＝換播新 montage 會打斷舊段的 PlayMontageAndWait，故 finish 回呼用 `bAdvancing` 旗標 + 「最新 `CurrentMontage` 仍在播則忽略」兩道保險，避免換段被誤判成攻擊結束。
  - ⚠️ **被取代舊段的延遲 notify 回呼（已修，2026-06-06；審查抓到）**：UE 5.6 `FAnimMontageInstance::Stop` 只開始 blend-out、**不同步**結束 active notify；被換掉的舊段 montage 在 blend-out 期間仍 tick，其 `ANS_ComboWindow` 的 `NotifyEnd` 會**延遲**到新段播放中才觸發。`bAdvancing`（只在換段同步窗為真）擋不住 → 會把新段 committed 揮擊誤設 `bWindowClosed=true` → 按住移動就被收尾移動取消砍掉連段。**修法**：`ANS_ComboWindow` 把所屬 `Animation`(=該 Montage) 傳給 `OpenComboWindow/CloseComboWindow`，能力比對 `CurrentMontage` 不符就忽略（同 `OnAttackMontageFinished` 的 montage-identity 保險）。**新增 montage 驅動的回呼一律要做這層 identity 防護。**
  - **連段流程**：起手播 `ComboMontages[0]` → 窗內（或窗前緩衝）再按攻擊 → `AdvanceCombo` 換播 `ComboMontages[Next]`；沒接則該支播完自然 `EndAbility`。
  - **連段循環（2026-06-06）**：`AdvanceCombo` 到最後一段再按會**繞回第一段**（`Next` 越界 → 0）→ 連打可無限循環。⚠️ 最後一支 montage 也要放 `ANS_ComboWindow` 才接得回去。
  - **每段三階段 + 可取消模型（2026-06-06 重做）**：每段 = 揮擊committed段（`bCancelable=false`、鎖移動、不可被取消）→ `ANS_ComboWindow`（`OpenComboWindow` 設 `bCancelable=true`）→ 收尾段（`CloseComboWindow` 設 `bWindowClosed=true`、仍 `bCancelable`）。**全程鎖移動**（不在窗內解鎖，避免攻擊姿勢原地轉向）；要移動是靠「取消攻擊」達成。
  - **攻擊輸入分流（`NotifyComboInputPressed`）**：窗開→`AdvanceCombo`（接段/循環）；committed段→緩衝（預輸入，窗一開消化）；收尾段（窗已關）→`GoToSegment(0)` **重起連段**（修「收尾按攻擊沒反應」）。
  - **移動取消＝僅收尾段（2026-06-06 改回「窗結束移動」）**：角色 `Tick` 只在 `IsMovementCancelable()`（==`bWindowClosed`，即收尾段）且 `MoveInputWorldDir` 有值時 → `Attack->CancelInto()` 轉 locomotion。**連段窗「開啟中」按住移動不取消** → 可安心連段（窗只用來接招）；窗結束沒接招、有移動輸入才轉移動。
  - **跳躍取消（與移動不同時機）**：`OnJumpPressed` 在 `IsCancelable()`（窗開起算）→ 先 `CancelInto` 再跳（JumpStart 不被攻擊 montage 蓋掉），committed段則擋跳。閃避（class-based）則任何時候都能打斷攻擊。攻擊優先：攻擊輸入在輸入階段先於 `Tick`/同幀處理（接段/重起→新段 committed）。
  - **空中不可攻擊（2026-06-06）**：`UFightAttackAbility::CanActivateAbility` 在 `IsFalling()` 時回 false（暫時；之後做空中攻擊再放開）。
  - **攻擊吸附（自動面對 + 貼身，2026-06-06；貼身改 warp）**：每段揮擊起手 `ApplyAttackSnap` → `FindSnapTarget` 以 `max(SnapMinRange,SnapMaxRange)` 球形偵測 `ECC_Pawn` 找 `AFightCharacterBase`(非自己、未死)。**判定**：`SnapMinRange` 內**任何方向**(360°)皆可吸；超過則需在**正面 cone**(`SnapFrontAngleDeg`)內且 ≤ `SnapMaxRange`（＝「正向面對鎖定更遠」）。挑「最正對(actor forward·dir 最大)、同等取最近」者。找到 → `SetActorRotation` 瞬間面對 + **C++ 貼身 warp**：算終點＝敵人往我這側退 `SnapStopDistance`，呼叫 `AFightPlayerCharacter::StartAttackWarp(Dest, SnapWarpDuration)`，在玩家 `Tick` 內 ease-out `SetActorLocation(sweep)` 位移過去（**保證貼上、不靠估算**；sweep 防穿）。貼身期間 `ApplyAttackSnap` 回傳 root motion 倍率 **0**（關掉 montage 位移避免雙重 / 用身體推怪）；無目標回 1（montage 自身 root motion）。`EndAbility` `StopAttackWarp` + 重設 `AnimRootMotionTranslationScale=1`。⚠️ 貼身用 C++ warp、**不再依賴 montage 前衝**（已移除 `LungeNominalDistance`/`MaxLungeScale`）。
    - **怪被玩家撞飛（2026-06-06；根因已找到並根除）**：症狀「玩家高速移動/閃避經過怪時，怪被噴飛（Vel ~1000、Falling、拋物線）」。**真正根因＝玩家「手上那把刀」的碰撞**：刀（武器 mesh）有碰撞 body，玩家移動/揮刀時刀戳進 Boss 膠囊 → Boss 的 CMC 解穿透把自己彈開 → 高速＝噴飛。（前面改玩家「膠囊」Ignore 都沒用，因兇手是手上的刀/Mesh body 不是膠囊；探針點到 `CharacterMesh0` 是因為刀掛在它上面。）
      **找法**：Boss `Tick` 探針，速度飆高時 `OverlapMultiByObjectType(AllObjects)` 掃周圍重疊元件印名 → 點到玩家身上的元件。
      **根除（設計師端）**：把**玩家手上武器（刀）的 Collision 設 `NoCollision`**（在 `BP_PlayerCharacter` 的武器 component，或武器 BP）。⚠️ 近戰命中靠 `ANS_MeleeHitTrace` 從 `weapon_rSocket` 球形掃描判定、**不靠刀的碰撞** → 關掉不影響攻擊命中。⚠️ **以後新增任何「手持武器」都要把它的碰撞關掉**。
      **C++ 防護**：`AFightPlayerCharacter::BeginPlay` 也把 `GetMesh()`(CharacterMesh) `SetCollisionEnabled(NoCollision)`（玩家身體 mesh 也不推怪；命中/實心都靠膠囊；死亡 ragdoll 由 HandleDeath 設 "Ragdoll" profile 再開）。
      **最終碰撞配置**：玩家膠囊 + Boss 膠囊 `ECC_Pawn`→`ECR_Block`(實心、不能穿過)；玩家 Mesh = NoCollision、手持武器 = NoCollision、Boss Mesh `ECC_Pawn`→`ECR_Ignore` + `SetSimulatePhysics(false)`；雙方 `bEnablePhysicsInteraction=false`；Boss **保留移動**(MOVE_Walking) 讓受擊 montage 的 root motion 能擊退。
      ⚠️ Boss 受擊擊退需：Boss `Anim Class` 有指定(ABP)、受擊 montage 帶 root motion、RootMotionMode 套用 montage root motion。
      **教訓**：① 角色被不明力噴飛 → 用 `OverlapMultiByObjectType` 探針點名兇手，比逐一猜快太多；② 兇手常是「手持武器 mesh 的碰撞 body」——武器一律關碰撞，命中用 socket trace。
    - **不一段段貼近（2026-06-06）**：只有與敵距離 > `StopDist + SnapReWarpSlack` 才補貼 → 連段中小幅擊退不會每段往前蹭。
    - **吸附只第一段（2026-06-07）**：`bSnapFirstHitOnly`（預設 true）→ 只有**第一段**揮擊（`ComboIndex==0`）才貼身 warp 衝上去；第二段之後**只 AutoFace 面對敵人、不再貼上**，位移交給 montage 自身 root motion（`ApplyAttackSnap` 在 `ComboIndex>0` 回傳倍率 1）。設 false＝舊行為（每段都貼身）。⚠️ 後續段要有前衝感 → 該段來源序列 `Enable Root Motion`=ON。
    - **AutoFace 改平滑轉向 + 時間窗（2026-06-07）**：玩家的 AutoFace 不再每段瞬間 `SetActorRotation`（連段中敵人左右偏移會跳）→ 改 `AFightPlayerCharacter::StartAttackFace(Target, SnapFaceTurnRate, SnapFaceDuration)`，在玩家 `Tick` 內以 `RInterpConstantTo` 等速（`SnapFaceTurnRate` 度/秒，預設720）平滑追面。**只在每段開頭 `SnapFaceDuration` 秒內追**（預設0.2s），時間窗過了就停、**不追整段動畫**（`AttackFaceElapsed` 計時）。`EndAbility`→`StopAttackFace`。`SnapFaceTurnRate`/`SnapFaceDuration`=0＝每段開頭瞬間朝向一次即停（舊行為）。非玩家（Boss）仍瞬間轉。
    - **死亡目標不追（2026-06-07）**：敵人死亡時玩家若連打不停，原本會一直鎖死屍方向。修法：`FindSnapTarget` 本就排除 `IsDead()`（死敵不再被選為新目標）＋ `StartAttackFace` 拒絕死亡目標 ＋ Tick 追面每幀檢查目標 `IsDead()`/失效就立即停。→ 敵人一死，追面/吸附即解除，玩家可自由移動取消。
    - 參數全在 `GA_Attack_*` 的 Attack|Snap 區（`SnapMinRange/SnapMaxRange/SnapFrontAngleDeg/SnapStopDistance/SnapWarpDuration/SnapReWarpSlack`）。⚠️ warp 用玩家 Tick 驅動 → 目前僅玩家支援；Boss 攻擊貼身之後另做。
  - **啟用方式**：刻意走「**類別＋型別屬性**」而非 AssetTag（`AFightPlayerCharacter::TriggerAttack` 找 `AttackInput` 相符的子類別啟用；能力進行中則改 `NotifyComboInputPressed` 推進連段）—— 避開 dodge 踩過的「BP 重新實例化掉 AssetTags → 靜默失效」雷。之後加重擊：做一個 `AttackInput=Heavy` 的 `GA_Attack_Heavy` 子類別即可，**免改 C++**。
  - **命中頓挫 hitstop（2026-06-07，打擊回饋主力）**：`ANS_MeleeHitTrace` 命中時對**攻擊者與被擊中者各**呼叫 `FightCharacterBase::ApplyHitStop(TimeDilation, Duration)` → 把該 actor 的 `CustomTimeDilation` 壓到 `HitStopTimeDilation`(預設0.05≈定格) `HitStopDuration`(預設0.08s) 後用世界計時器復原 → 雙方同時定格一瞬間＝打擊頓挫。`CustomTimeDilation` 只影響本 actor（動畫/移動/Tick 同步慢），計時器走世界時間不受其影響故可靠復原。參數在 `ANS_MeleeHitTrace` 的 Hit|HitStop 區（`bHitStop/HitStopTimeDilation/HitStopDuration`，逐 notify 可調）。可重用（Boss 攻擊之後也能用）。
  - **揮空倍速、命中降原速（2026-06-07，預設關）**：每段攻擊以 `PlayRate × MissPlayRateMultiplier` 播；命中時 `NotifyHitLanded()` 用 `Montage_SetPlayRate` 降回 `PlayRate`。**每段獨立**（`bSegmentHitLanded` 每段在 `PlayComboMontage` 重置）。`MissPlayRateMultiplier` 預設 **1.0＝關閉**（打擊感改用上面的 hitstop）；>1 才開啟揮空倍速。參數在 `GA_Attack_*` 的 Attack 區。
  - **命中＝資料驅動但傷害在 Notify 套**：`ANS_MeleeHitTrace` 在命中幀對掃到、帶 ASC 的目標直接套 `DamageEffect`(=`GE_DamageInstant`) 並以 SetByCaller(`Data.Damage`) 帶傷害值（每段對同一目標只打一次）。傷害值/socket/形狀皆在 Notify 的 Details 逐段可調。
    - **偵測形狀 `TraceMode`（2026-06-07）**：`Line`（射線檢測，**預設**）/ `Sphere`（球形掃描，舊行為，半徑 `TraceRadius`）。**逐 notify 可獨立切**（Boss 之後可各自設）。
    - **Line＝沿攻擊方向掃過（swept，2026-06-07）**：沿刀身 `StartSocket(weapon_rSocket=手)→EndSocket(刀尖)` 取 `NumBladeSamples` 個點，**每點從「上一幀位置→這一幀位置」掃**（`SweepMultiByChannel` 半徑=`TraceThickness` 粗度；粗度 0 退化成 `LineTraceMultiByChannel`）→ 連成揮擊掃過的整個面，揮太快也不會穿過敵人漏判。`PrevSamplesByMesh` 存每 mesh 上一幀取樣點；`NotifyBegin` 清掉（本段第一幀無上一幀＝原地點檢）。
    - ⚠️ **Line 模式建議設 `EndSocket`＝刀尖 socket**（需在 Skeleton 加一個刀尖 socket）；留空＝退路：從手部 socket 沿其本地 X 軸延伸 `LineLength`(預設120)，方向不一定貼刀刃。調不準先開 notify 的 `bDrawDebug` 看紅線位置。粗度 `TraceThickness`(預設10)、取樣數 `NumBladeSamples`(預設4) 逐 notify 可調。
  - **攻擊鎖移動非鎖朝向**：攻擊期間 `SetActionMovementLocked(true)` 讓 `Move()` 不 `AddMovementInput`（無輸入＝不會因 `bOrientRotationToMovement` 轉向），位移交給 Montage root motion；`EndAbility` 一定解除（含被打斷）。刻意不像 dodge 快取 `bOrientRotationToMovement`，避免「攻擊→dodge 取消」兩能力巢狀快取造成朝向永久卡死的 bug。
  - **`MoveInputWorldDir`（攻擊中閃避取向關鍵）**：`Move()` 即使在鎖移動時也會記錄玩家「相機相對」的輸入世界方向到 `MoveInputWorldDir`（`MoveCompleted` 放開時歸零）。閃避 `ComputeDodgeDirection` **優先讀它**（鎖移動時 `GetPending/LastMovementInputVector` 會是 0 → 否則攻擊中閃避永遠判成後撤）；連段的移動取消也讀它。
  - **受擊硬直 + 死亡（已實作，2026-06-06；受擊改四向）**：傷害套用後 `CombatAttributeSet` 呼叫 `AFightCharacterBase::HandleDamaged(Dmg, Instigator, ReactType)` → `SelectHitReactMontage` 依「攻擊者相對受擊者朝向」分前/後/左/右（`HitReactMontages` TMap，找不到精準方向退回 Front、再退任一），播在 DefaultSlot（會打斷自己攻擊）+ 上 `State.Staggered`（硬直期間擋攻擊，到時自動解）；血量歸零（`HandleHealthChanged` 偵測，涵蓋 GE 與 Debug 兩路）→ `HandleDeath`：上 `State.Dead`(基底擋所有能力)、取消能力、停移動、關膠囊碰撞、播 `DeathMontage` 或 ragdoll、廣播 `OnDeath`。設計師在 BP 子類別填 `HitReactMontages`(4 向)/`DeathMontage`。
  - ✅ **死亡定格 + Game Over 畫面（已實作，2026-06-09，見記憶 `death-screen-implementation`）**：
    - **定格最後一幀（基底，玩家/Boss 通用）**：`HandleDeath` 播 `DeathMontage` 後排程 `FreezeDeathPose`（在 montage 自然 blend-out **之前**觸發＝死亡 montage 仍滿權重）→ `Montage_Pause`+`Montage_SetPosition` 到末端 **＋ `Mesh->bPauseAnims=true` 硬定格整個 mesh 評估**＝**持住死亡姿勢、不混回站姿**（修「死亡動畫播完切回 Idle / 還能原地跑」）。⚠️ **Boss 必須靠 `bPauseAnims`**：Boss locomotion 是 root-motion 驅動的獨立 AnimInstance（`TickChase` 每幀設 LocoState=Idle），光 montage pause 在某些 ABP 接法底層 Idle 仍會露；`bPauseAnims` 直接停 mesh 評估＝任何角色鐵定凍住。觸發點扣掉 montage BlendOut 故與其設定無關。`FreezeDeathPose` 定格後 `StopMovementImmediately`+`DisableMovement` settle。完成時呼叫 virtual `OnDeathAnimComplete()`（基底 no-op；ragdoll 路徑用 2s 後援延遲觸發）。
    - **死亡 root motion 位移 + 瞬間面對攻擊者（2026-06-09，同擊飛邏輯）**：montage 路徑**不再 `DisableMovement`**（舊版會關掉 root motion）→ 保持移動讓死亡 montage 的 root motion 帶位移（往後仰倒滑）。`bDeathFacesAttacker`(預設true)＝死亡起手 `SetActorRotation` **瞬間**面對攻擊者(Killer，**無 Duration**，同 `StartHeavyHitReact`)；關 `bOrientRotationToMovement`(否則往後滑會轉成背對)；`bDeathHorizontalOnly`(預設true，同擊飛的 `bKnockbackHorizontalOnly`)＝只取水平 root motion 貼地滑/false 切 Flying 帶垂直弧線；膠囊改 `ECC_Pawn→Ignore`（屍體不擋 Boss，但仍與世界/地板碰撞讓 root motion 貼地滑）。⚠️ 死亡 montage 來源序列須 **Enable Root Motion=ON** 才有位移。**ragdoll 路徑維持舊行為**（DisableMovement+膠囊 NoCollision+物理）。targeting 元件的 `UpdateOwnerFacing` 因「montage 進行中略過」(含 paused 死亡 montage 仍算 playing)→ 不會回寫 `bOrientRotationToMovement` 干擾死亡朝向。
    - **鎖操作（玩家覆寫 `HandleDeath`）**：`Super` 後 `ClearLockOn`+歸零 `MoveInputWorldDir`+`DisableInput(PC)`＝死亡後移動/攻擊/閃避全不反應。
    - **Game Over UI（玩家覆寫 `OnDeathAnimComplete`）**：建立 `GameOverWidget`（設計師指定的 `WBP_GameOver`）→ `AddToViewport(100)` → `StartFadeIn`(render opacity 0→1) → 切 `FInputModeUIOnly`+聚焦 widget（pawn 輸入已 disable，靠 UI 焦點收按鍵）。
    - **任意鍵重置場景（`UFightGameOverWidget`，繼承 `UUserWidget`）**：`NativeTick` 漸變 render opacity；**完全淡入後** `bReadyForInput=true`，`NativeOnKeyDown`(鍵盤/手把按鈕)/`NativeOnMouseButtonDown`(滑鼠) 任一觸發 → `RestartLevel`＝`OpenLevel(GetCurrentLevelName)` 重載當前關卡。⚠️ 顯隱靠 render opacity、勿用 Visibility=Collapsed/Hidden(會停 NativeTick→淡入不觸發)。
    - **設計師待辦**：建 `WBP_GameOver`(父類別＝`UFightGameOverWidget`)放「GAME OVER」美術+「按任意鍵」提示(可接 `OnFadeInComplete` 事件開始閃爍)、調 `FadeInDuration`；在 `BP_PlayerCharacter` 的 `UI|GameOverWidgetClass` 指定它；`DeathMontage` 建議設 **Blend Out=0**(定格更乾淨)、**來源序列 Enable Root Motion=ON**(死亡才有位移)、最後一幀＝想定格的死亡姿勢；`Combat|Death` 的 `bDeathFacesAttacker`/`bDeathHorizontalOnly` 預設即合用(死亡 clip 帶垂直弧線才把 `bDeathHorizontalOnly` 設 false)。
  - **輕/重受擊分流（已實作，2026-06-09，見記憶 `hitreact-light-heavy-implementation`）**：受擊類型由**攻擊方** `ANS_MeleeHitTrace` 的 `HitReactType`(Light/Heavy) 逐段指定 → 透過傷害 GE 的 **SetByCaller(`Data.HitReact`)**(0/1) 帶給受擊方 → `PostGameplayEffectExecute` 讀出傳給 `HandleDamaged`。所有受擊邏輯仍集中在 `AFightCharacterBase`（funnel）。**Boss 不受影響**：未填 `HeavyHitReactMontage` → 重受擊自動退回輕受擊（現行行為）。
    - **輕受擊**：照舊四向 montage，但硬直時間＝`動畫長度 × LightStaggerRatio`(預設0.7)＝動畫播到此比例就解 `State.Staggered`＝可再操作（攻擊/取消移動）。
      - **閃避打斷 + 禁止打斷窗（2026-06-09）**：閃避**不**檢查 `State.Staggered` → 過了禁止窗後仍可隨時打斷輕受擊；但起手 `HitReactUninterruptibleTime`(預設0.15s) 內上 `State.HitReactCommitted`(在 dodge `ActivationBlockedTags`) → **此短窗內連閃避都不能取消受擊**（給受擊一點定身感）。窗過 / 硬直結束(`ClearStagger`) / 升級重受擊(`StartHeavyHitReact`) / 死亡(`ClearHitReactState`) 都會清掉此 tag（`ClearHitReactCommit`）。`HitReactUninterruptibleTime`=0＝舊行為(閃避隨時打斷)。
      - **受擊中不可跳（2026-06-09）**：`AFightPlayerCharacter::OnJumpPressed` 與 `PerformJumpLiftoff` 都檢查 `AFightCharacterBase::IsInHitReact()`(=重受擊序列中 或 持有 `State.Staggered`) → 受擊中按跳直接擋掉（修「保持受擊動畫卻跳起來」）。前搖中被打斷受擊＝基底 `HandleDamaged` 呼叫 virtual `OnHitReactBegin()`，玩家覆寫取消跳躍前搖(清 `bJumpWindupActive`+計時)。受擊脫離請改用閃避(過禁止窗後)。
    - **重受擊（三階段純 C++ timer 狀態機）**：`StartHeavyHitReact`→`EnterHeavyGroundLoop`→`EnterHeavyGetup`→`FinishHeavyHitReact`。起手 `CancelAllAbilities`(同步先跑→解掉攻擊那條鎖，避免巢狀解鎖競態) → 面對攻擊者(`SetActorRotation`) → 上 `State.KnockedDown`(擋攻擊+閃避，已加進兩能力 `ActivationBlockedTags`) + 鎖移動(獨立旗標 `bHitReactLockMovement`，玩家 `Move()` 讀；**刻意與攻擊的 `bActionMovementLocked` 分開**) + 關 `bOrientRotationToMovement`(快取還原；否則 root motion 往後飛時角色會轉去背對攻擊者) → 播飛出 montage。**飛出位移＝飛出 montage 的 root motion，水平距離 × `HeavyKnockbackScale`**(預設1.5；⚠️**只放大水平(X/Y)距離、不放大高度(Z)**——由 `UFightCharacterMovementComponent::ConstrainAnimRootMotionVelocity` 的 `HorizontalRootMotionScale` 只縮放水平分量，避免 uniform `SetAnimRootMotionTranslationScale` 連飛多高一起放大；飛出結束還原 1)——⚠️**已從早期的 `SetActorLocation`+`ANS_KnockbackLaunch` 改為 root motion**（SetActorLocation 會讓 mesh root 飄移→接 Loop 時被拉回；root motion 則 capsule+mesh 同步）。飛出 clip 常帶**垂直(Z) root motion**，垂直處理由 `bKnockbackHorizontalOnly` 二選一：**true**(預設)＝自訂 `UFightCharacterMovementComponent::ConstrainAnimRootMotionVelocity` **把 root motion 的 Z 歸零**(只取水平、角色貼地往後滑)；**false**＝飛出期間切 **`MOVE_Flying`**，root motion 完整帶「飛天再落地」上下弧線、capsule sweep 卡地板不穿地（⚠️ 帶垂直弧線的 clip 一定要設 false——用 Walking 模式套垂直 root motion 會把角色**壓進地板**）。倒地 Loop 躺 `HeavyGroundLoopDuration` 秒(可選 `bGroundLoopInvincible`)、起身**一律無敵**；`FinishHeavyHitReact` 清 tag/解鎖/還原 scale·orient·Flying·收計時。
    - ⚠️ **階段交接不可閃站姿（飛出→倒地）— 提前 crossfade 才是正解（2026-06-09 修正）**：DefaultSlot 開了 Always Update Source Pose → 飛出 montage 一旦「開始混出」就會露 locomotion 站姿（朝向與躺姿差 90°）＝「保持動畫然後旋轉 90 度起立」。**關鍵＝必須趁飛出 montage「還在滿權重」時就讓倒地 Loop 接手**（montage 直接 A→B crossfade、不經 source pose）。早期用 `Montage_SetBlendingOutDelegate`「等飛出開始混出才接」仍會差一步＝那一刻飛出已開始淡向站姿 → 還是露 Idle（使用者實測到）。**現行＝timer 在「飛出結束前 `max(HeavyKnockbackCrossfadeLead(預設0.12), 飛出 montage BlendOut)` 秒」觸發 `EnterHeavyGroundLoop`**＝飛出仍滿權重時接手＝乾淨 crossfade。BlendingOut 委派改當後援（`EnterHeavyGroundLoop` 只從 Knockback 階段生效＝timer+委派重複呼叫安全）。⚠️ `HeavyKnockbackCrossfadeLead` 太大會把飛出尾段切掉、飛出距離變短。（倒地→起身不需提前量：倒地 Loop 是**強制循環**故起身接手時它仍滿權重、本來就乾淨。）
    - ⚠️ **審查抓到的真雷（2026-06-09 已修）**：① **被擊飛的目標不套 hitstop**：`ANS_MeleeHitTrace` 命中時若目標 `IsInKnockbackPhase()` 就跳過 hitstop——hitstop 壓 `CustomTimeDilation` 凍結擊飛 root motion，但相位計時走世界時間 → 擊飛被截短/失準。② **空中重受擊退回輕受擊**：`HandleDamaged` 重受擊分支加 `!IsFalling()`(同閃避/攻擊慣例)。
    - **設計師待辦**：BP_PlayerCharacter 的 `Combat|HitReact` 填 4 向 `HitReactMontages` + 調 `LightStaggerRatio` + `HitReactUninterruptibleTime`(受擊禁止打斷窗，預設0.15s)；`Combat|HitReact|Heavy` 填 `HeavyHitReactMontage`(來源序列 **Enable Root Motion=ON**，clip 為「往後仰倒」)/`HeavyGroundLoopMontage`(Montage 設循環或長度≥躺地秒數)/`HeavyGetupMontage` + 調 `HeavyKnockbackScale`(飛出距離倍率，arc clip 設 1 較不變形)/`HeavyKnockbackCrossfadeLead`(飛出→倒地交棒提前秒數，預設0.12；露 Idle 就調大、飛出被切短就調小)/`HeavyGroundLoopDuration`/`bGroundLoopInvincible`/`bKnockbackHorizontalOnly`(飛天再落地的 clip 設 **false**)。**想再加飛出距離**＝在飛出 montage 上放一段 `ANS_KnockbackLaunch`(顯示名 Knockback Launch)、設 `BoostDistance`(cm)＝在 root motion 之上「再推一段」往正後方的水平距離(只加水平、不影響飛多高，疊加在 `HeavyKnockbackScale` 之上)。要 Boss 對玩家造成重受擊＝把該 Boss 攻擊 montage 的 `ANS_MeleeHitTrace` 的 `HitReactType` 設 Heavy。可用 `DebugApplyHitReact`(BlueprintCallable) 不靠 Boss 直接測手感。
  - **體力回復規則（2026-06-06 改）**：`UpdateStamina` 的回復**只看**「距上次 `SpendStamina` 是否超過 `StaminaRegenDelay`」，**不再因「正在播 montage」暫停**（否則 0 耗體力的攻擊連打時 montage 不斷 → 永遠不回血）。耗體力動作（閃避 / 未來耗體攻擊）靠 `SpendStamina` 重置計時來延後回復，行為不變；衝刺扣體力（drain）仍維持「動作 montage 中不扣」。
  - ⚠️ 連段/受擊/死亡 Montage 的 Slot 都必為 `DefaultSlot`（與閃避共用 ABP_Hero 的 Slot 節點）；想要攻擊前衝則來源序列 `Enable Root Motion`=ON、定點揮則 OFF。
- **Block**：`GA_Block` 按住型（輸入綁 **Started + Completed**），啟用 `State.Blocking`，傷害走 `GE_BlockReduction`。
- **Parry**：`ANS_ParryWindow` 標完美招架窗；命中落在窗內 → 對攻擊者套用 stagger（`State.Staggered`）。

### 7.6 輸入配置（鍵盤＋滑鼠 / Xbox 手把都要支援）

**鐵則：每個 gameplay 動作在 `IMC_Default` 都要「同一個 Input Action 加兩列以上的 Key 綁定」—— 一列鍵鼠、一列 Xbox 手把**，讓兩種裝置都能完整遊玩。C++ 綁定是走 Input Action（裝置無關），所以**不需要寫兩套程式**。以下為預設值（可調，請保持一鍵一動作、避免衝突）：

| 動作 (Input Action) | 鍵盤 / 滑鼠 | Xbox 手把 |
|---|---|---|
| `IA_Move` | W / A / S / D | 左類比 Left Thumbstick |
| `IA_Look` | 滑鼠移動 | 右類比 Right Thumbstick |
| `IA_Jump` | Space | A（Face Button Bottom）|
| `IA_AttackLight` | 滑鼠左鍵 | X（Face Button Left）|
| `IA_AttackHeavy` | 滑鼠右鍵 | Y（Face Button Top）|
| `IA_Dodge` | Left Shift（點按 Tap）| B（Face Button Right）|
| `IA_Sprint`（按住衝刺）| Left Shift（按住 Hold）| L3（左類比按下 Left Thumbstick Button）|
| `IA_Block`（按住）| Q | LB（Left Shoulder）|
| `IA_Parry` | F | LT（Left Trigger）|
| `IA_LockOn`（切換）| 滑鼠中鍵 | R3（右類比按下）|
| `IA_SwitchTargetLeft` | 滑鼠滾輪上 | D-pad Left |
| `IA_SwitchTargetRight` | 滑鼠滾輪下 | D-pad Right |

**Xbox 手把專屬設定（Enhanced Input）：**
- 左/右類比在 IMC 綁 `Gamepad Left/Right Thumbstick 2D-Axis`，**務必加 Dead Zone modifier**（消除類比漂移）；右類比視角可再加 **Scalar** 調靈敏度。
- 移動的鍵盤側用標準 WASD-to-Axis2D（W=Swizzle、S=Swizzle+Negate、A=Negate、D 無修飾）；**手把左類比是原生 2D 軸，不要加 Swizzle/Negate**。
- 板機鍵（LT/RT）直接用 `Gamepad Left/Right Trigger` 這個鍵當按鈕用（內建門檻），不需另接 Axis1D。
- Block 按住型：鍵盤 Q 與手把 LB 都綁同一個 `IA_Block`，C++ 統一用 `Started`（開始格擋）+ `Completed`（放開結束），兩裝置行為一致。

### 7.7 Boss 開場演出 + Boss 血條（已實作，2026-06-07；里程碑 6/7 的 UI＋觸發地基）

**開場觸發 → 演出**（C++：`AFightBossEncounterTrigger` + `UFightBossEncounterComponent`，原始碼在 `Encounter/`）：
- `UFightBossEncounterComponent` 由 `AFightBossCharacter` 建構子**自動建立**（設計師零設定就有；參數在 `BP_BossCharacter` 的 `EncounterComponent` Details）。
- `AFightBossEncounterTrigger`（**關卡放置的 Box**）偵測玩家(`AFightPlayerCharacter`)進入 → **一次性**呼叫 Boss 的 EncounterComponent `StartEncounter(IntroCamera)`。Box 設 `QueryOnly` + 對 `ECC_Pawn` Overlap。`Boss`/`IntroCamera` 欄位在關卡實例用滴管指定（`Boss` 留空＝自動找場上第一個帶 EncounterComponent 的角色）。
- **狀態機（純 Timer，無 Tick）**：淡出玩家 HUD → `StartCameraFade` 淡入黑(`bHoldWhenFinished=true` 維持黑) → **全黑中** `SetViewTargetWithBlend(IntroCamera, 0)` **硬切**（玩家看不到切換）→ **全黑停留 `BlackHoldTime`** → 淡出黑 → Boss `PlayAnimMontage(IntroMontage)`（DefaultSlot）→ `SetViewTargetWithBlend(Player, ReturnBlendTime, VTBlend_Cubic)` 平滑拉回 → 淡入 HUD + 建立/淡入 Boss 血條 → `bCombatActive=true` + 廣播 **`OnCombatStart`**（⚠️ 里程碑 6 的 Boss AIController/BT 要綁這裡才開始攻擊）。所有時間參數在 EncounterComponent Details 可調（`HUDFadeOutTime/FadeToBlackTime/BlackHoldTime/FadeFromBlackTime/IntroHoldTime/PostMontageHold/ReturnBlendTime/HUDFadeInTime/BarFadeInTime`）。**黑幕總時長 = FadeToBlackTime + BlackHoldTime + FadeFromBlackTime**。
  - ⚠️ **出場動畫拉回靠「montage 結束回呼」(`Montage_SetEndDelegate` → `OnIntroMontageEnded`)，不靠估算時間**：故設計師調整 IntroMontage 的長度 / Rate Scale / play rate，鏡頭都會精準等到動畫真正播完(+`PostMontageHold`)才拉回。另有後援計時器(估算長度+2s)防回呼漏觸發；`bIntroMontageHandled` 確保只拉回一次。
- **過場凍結玩家**：`AFightPlayerCharacter::EnterCinematic`（`DisableInput` + `StopMovementImmediately` + `ClearLockOn` + 歸零 `MoveInputWorldDir`）；`ExitCinematic` 還原。元件在 `StartEncounter` 快取「同一個」pawn，結束用快取解凍（防中途換 pawn 卡輸入）。玩家 HUD 淡入淡出＝`SetHUDVisible(bVisible, Duration)`（Tick 內 lerp `HUDWidget` render opacity）。
- ⚠️ **出場動畫要播得出來**：`BP_BossCharacter` 的 Mesh 必須有 **Anim Class（`ABP_Boss`）** 且 montage **Slot=DefaultSlot**，否則 `PlayAnimMontage` 回 0、動畫**靜默不播**（已加 `UE_LOG(Warning)` 提示）。`IntroMontage` 留空＝跳過動畫、僅停留 `IntroHoldTime`。
- **螢幕抖動（可重用，兩種）**：對本機玩家相機 `GetPlayerCameraManager(0)->StartCameraShake`（view target 是玩家或開場相機都生效）。Shake 類別＝設計師建的 **Legacy Camera Shake** 藍圖（`ULegacyCameraShake` 在 `EngineCameras` 外掛，`EnabledByDefault=true` 故免改 .uproject）。兩個 notify 都在 `Animation/`：
  - `UAnimNotify_CameraShake`（瞬間，顯示名 **Camera Shake**）：單發；抖多久由 Shake 自身 `OscillationDuration`(正值) 決定。命中爆一下用。
  - `UAnimNotifyState_CameraShake`（持續，顯示名 **Camera Shake (Sustained)**）：`NotifyBegin` 開始抖、`NotifyEnd` `StopAllInstancesOfCameraShake(bImmediately=false)` 平滑收尾 → **抖多久＝這段 notify 在 Montage 上的長度**。⚠️ 搭配的 Shake 要設 `OscillationDuration = -1`(無限) 才撐得滿整段。
  - 兩者各 notify 可調 `ShakeClass`/`Scale`。Legacy Camera Shake 參數：Rot/Loc/FOV Oscillation 的 `Amplitude`(幅度)/`Frequency`(頻率＝抖多快，高速抖動拉高此值)/`Waveform`(Sine/PerlinNoise)。

**Boss 血條**（C++：`UFightBossHealthBarWidget`，**繼承 `UFightStatBarWidget`**）：
- **重用基底 chip/殘影**；每幀 `SetTargetPercent(Boss->GetHealthPercent())` 餵血量（基底處理掉血殘影）。`BindToBoss` 先餵一次當前血量初始化、再淡入（不會開場從滿格掉到當前值）。
- **二階段閃光/變色**：血量跌破 `Phase2Threshold`(預設 0.5) → **一次性** latch 觸發閃光(`Phase2FlashColor`)後主色換 `Phase2FillColor`（用基底 `FillColor`/`AlertColor`+`SetAlert` 驅動，基底以 CInterpTo 過渡）。死亡(P≈0)時 `P>KINDA_SMALL_NUMBER` 守門避免誤觸。與里程碑 6 的 50% 階段門檻對齊。
- **死亡**：綁 `Boss->OnDeath` → 淡出移除自己。解綁安全：重綁前 / 死亡後 / `NativeDestruct` 都 `RemoveDynamic`（審查抓到的懸掛委派）。
- **設計師建 `WBP_BossHealthBar`**（父類別＝`UFightBossHealthBarWidget`）：內含**兩個 Progress Bar 命名 `FillBar`（上層主條）/ `ChipBar`（下層殘影）**，ChipBar 畫在 FillBar **後面、同位置同大小**，整條擺**畫面中下方**。⚠️ 名稱大小寫須完全一致（`BindWidget`，錯了 WBP 編譯失敗）。⚠️ **顯隱一律靠 render opacity，勿用 Visibility=Collapsed/Hidden**（會停 `NativeTick` → 淡入永遠不觸發）。配色在 WBP 的 Class Defaults：`StatBar|Colors`(FillColor/ChipColor/AlertColor) 與 `BossBar|Phase2`(Phase2FillColor/Phase2FlashColor/Phase2FlashTime)。

**勝利畫面（Boss 死亡，仿艾爾登「擊敗敵人」，已實作 2026-06-09）**：`UFightVictoryWidget`（繼承 `UUserWidget`）＝**自動** render opacity「淡入→停留→淡出→`RemoveFromParent`」純 Timer/NativeTick 演出（**不需輸入**，與等按鍵的 `UFightGameOverWidget` 相對）；參數 `FadeInDuration`/`HoldDuration`/`FadeOutDuration` + `OnVictoryShown` 事件。`UFightBossEncounterComponent::BeginPlay` 綁 owner(Boss) 的 **`OnDeathAnimFinished`**（死亡動畫**定格後**才觸發，非死亡當下；基底 `FinishDeathSequence` 統一廣播，與 `OnDeath` 區分）→ `OnBossDied` 建立並 `StartVictorySequence`（一次性 `bVictoryShown`；ZOrder 90）。⚠️ 顯隱靠 render opacity、勿 Collapsed/Hidden（停 NativeTick）。**設計師建 `WBP_Victory`**(父＝`UFightVictoryWidget`)放置中「VICTORY/擊敗」美術 → 在 `BP_BossCharacter` 的 `EncounterComponent` → `Encounter|UI|VictoryWidgetClass` 指定它（留空＝不顯示）。

---

## 8. Boss AI 設計

- ✅ **Boss 追擊（root motion 驅動「保持間距對峙」locomotion）已實作（2026-06-08，里程碑 6 起步）**：
  - **行為**（全在 `AFightBossCharacter::TickChase`，玩家相對算）：**永遠面向玩家**；距離 > `RunStartRange`(中距離,預設500) 跑步逼近、< `WalkStartRange`(近距離,350) 切走路（兩者間遲滯不亂跳）；走路時 > `AdvanceRange`(230) 前進、< `RetreatRange`(170) 後退、中間窄甜蜜區才 Idle（玩家會動故幾乎一直喬位）。參數在 `BP_BossCharacter` 的 `AI|Chase` 區。
  - ⚠️ **刻意放棄 NavMesh/MoveTo**（曾先做 velocity-MoveTo→再 root motion-MoveTo，最終因需求轉此）：MoveTo 無法「面向玩家**同時後退**」、且會把臉轉向移動方向。改玩家相對 root motion 方向移動 → **不需 NavMesh / BB_Boss / BT_Boss / BP_BossAIController 也能追**（那四個保留給之後的攻擊 BT）。代價：不繞障礙（開闊競技場適用；有柱子需繞路再把遠距離那段加回尋路）。`AFightAIController` + `UBTService_UpdateTargetAndDistance` 仍在 codebase（編譯、留給攻擊用）。
  - **locomotion = root motion 方向 clip**：`EFightBossLocoState`{Idle/WalkForward/WalkBackward/Run}（在 `FightBossCharacter.h`）；`AFightBossCharacter` 算狀態、`UFightBossAnimInstance` 依狀態算 `CurrentClip`。ABP 接法**同 `ABP_Hero`：單一 Sequence Player**（clips 在 Class Defaults 指定 `IdleAnim`/`WalkForwardAnim`/`WalkBackwardAnim`/`RunAnim`、Sequence Player 的 On Update Function 綁 `ApplyLocomotionClip` → C++ `SetSequenceWithInertialBlending` 切 clip，免綁 Sequence pin）。三個關鍵雷：
    - ⚠️ **RootMotionMode 屬 `UAnimInstance`**：`SetRootMotionMode(ERootMotionMode::RootMotionFromEverything)` 在 `UFightBossAnimInstance::NativeInitializeAnimation`。`UCharacterMovementComponent`/`USkeletalMeshComponent` 無此成員（誤設 C2039，踩過）。enum 在 `Animation/AnimEnums.h`、setter 在 `AnimInstance.h`。
    - ⚠️ **步態用「狀態」選、不用實際速度**：root motion 下 Idle 零位移→速度 0→用速度選永遠卡 Idle（雞生蛋）。
    - ⚠️ **轉向手動**：root motion 下 `bOrientRotationToMovement` 無效（velocity≡面向＝原地打轉）→ Tick 用 `FMath::FixedTurn` 以 `RotationRateYaw` 轉向玩家；`bUseControllerRotationYaw`/`bUseControllerDesiredRotation`/`bOrientRotationToMovement` 全關。
    - ⚠️ **硬前提 + root motion 飄移雷（踩過）**：走/跑/起步/收尾等「會動的」clip 須 `Enable Root Motion`=ON（含**向後走**、root 真有位移）；但 **Idle 必須 OFF**——否則 RootMotionFromEverything 下 idle 的 root 飄移會讓 Boss 慢慢「黏上玩家」（`TickChase` 只轉身不位移，位移全來自 root motion，兇手＝idle clip）。
  - **起步/收尾狀態機（2026-06-08）**：`UFightBossAnimInstance` 跑 `Idle→Start→Move→Stop→Idle`（`EAnimPhase`）；起步/收尾 clip **每方向各一組**（`RunStartAnim`/`RunStopAnim`、`WalkForwardStartAnim`/`WalkForwardStopAnim`、`WalkBackwardStartAnim`/`WalkBackwardStopAnim`）**選填、留空＝直接過渡**。`StartedState`/`MovingState` 鎖定方向 → `GetStartClip`/`GetStopClip` 依方向選。一次性 clip 近結尾偵測同玩家做法（`ApplyLocomotionClip` 讀實際 `GetAccumulatedTime`）。⚠️ 甜蜜區(走路 Idle)與移動頻繁切換時收尾會常觸發 → 嫌「一頓一頓」就把甜蜜區 `[RetreatRange,AdvanceRange]` 拉寬。
  - **開場 gating**：Boss `BeginPlay` 綁**自身** EncounterComponent `OnCombatStart` → 演出結束才追；debug `bDebugChaseImmediately`=true 一進遊戲就追（不必觸發開場）。
  - **設計師端最小接法**（比 MoveTo 版少很多）：`BP_BossCharacter`（locomotion 自動跑，`AI|Chase` 參數可調；參數已 `EditAnywhere`＝關卡實例 / PIE 即時可調，`bDrawChaseDebug` 畫距離環）+ `ABP_Boss` reparent `UFightBossAnimInstance` → Class Defaults 指定 clip：循環 `IdleAnim`(⚠️Root Motion OFF)/`WalkForwardAnim`/`WalkBackwardAnim`/`RunAnim`(會動的=ON) + 選填起步收尾（每方向各組：`Run`/`WalkForward`/`WalkBackward` 的 `*StartAnim`/`*StopAnim`，=ON）→ AnimGraph **單一 Sequence Player**（Loop=true、On Update Function=`ApplyLocomotionClip`）→ **Inertialization** → `Slot 'DefaultSlot'` → Output。**不需** NavMesh/BB_Boss/BT_Boss/BP_BossAIController、不需 Blend Poses by Enum。
- ✅ **Boss 近戰攻擊（BT 驅動，重用玩家攻擊能力）已實作（2026-06-08，里程碑 6）**：設計師選定「BT 驅動 + 只做基本近戰連段」。
  - **攻擊能力＝重用 `UFightAttackAbility`**（玩家同一個 C++ 類別）：設計師建 `GA_Boss_LightCombo`（BP，父類別 `UFightAttackAbility`），填 `ComboMontages`（一支或多支 Boss 攻擊 montage）。玩家專屬的貼身 warp / 平滑追面對 Boss 自動 no-op（`Cast<AFightPlayerCharacter>` 守門）；非玩家路徑＝起手瞬間 `SetActorRotation` 面對目標 + 用 montage 自身 root motion 位移（**Boss 不 warp**，要前衝就讓攻擊來源序列 `Enable Root Motion`=ON）。
  - **AI 自動串連段 `bAutoAdvanceCombo`（預設 false）**：`GA_Boss_LightCombo` 設 true → 一次啟用＝自動演完整套 `ComboMontages`（不靠輸入推進、**不循環**到最後一段就停）。⚠️ 自動接段在 **`CloseComboWindow`（窗關）** 觸發（不是窗開）→ 保證每段的 `ANS_MeleeHitTrace` 命中幀都打完才換段（窗開換段會跳過命中幀＝只有最後一擊有傷害，審查抓到）。故多段 Boss montage 每段（除最後）要放 `ANS_ComboWindow`、且其窗結束要在該段 `ANS_MeleeHitTrace` 之後。
  - ✅ **攻擊預告（telegraph）+ 前搖最短時間保證（已實作，2026-06-09，見記憶 `attack-telegraph-windup-implementation`）**：在 `UFightAttackAbility`（玩家/Boss 共用），**預設關**＝玩家不受影響；在 `GA_Boss_LightCombo` 的 `Attack|Telegraph` 開 `bAttackTelegraph` 即生效。一次攻擊發動的**第一段**、第一個 `ANS_MeleeHitTrace` 之前 `TelegraphLeadTime` 秒（同一個值兼作「前搖最短秒數」），廣播 `AFightCharacterBase::OnAttackTelegraph`(BlueprintAssignable，傳 `Attacker`/`LeadTime`)，設計師在 `BP_BossCharacter` 綁它生成「全螢幕十字光」等預告 VFX。`bStretchWindupToLead`(預設 true)＝若「起手→命中」天生短於 `TelegraphLeadTime`，C++ 自動 `Montage_SetPlayRate` 放慢前搖到剛好 `TelegraphLeadTime`，到命中幀回原速。
    - **三個刻意實作點（審查後定版）**：① **預告只一次/發動**（`bTelegraphFiredThisActivation`，只在 `ActivateAbility`/`EndAbility` 重置）＝連段繞回第一段不重閃、不重放慢。② **預告觸發走動畫時鐘不走世界計時器**：放慢情形起手即觸發（已對齊）；天生夠長情形用 `PollTelegraph` 逐幀比 `Montage_GetPosition`（同命中幀 `ANS_MeleeHitTrace` NotifyBegin 那條時鐘）→ 不被 hitstop/`CustomTimeDilation`/慢動作拉偏。③ **還原速率雙保險**：正常由第一個 `ANS_MeleeHitTrace` NotifyBegin → `OnWindupHitWindowReached` 在命中幀精準還原；被打斷（dodge/受擊/死亡/換段）由 `ClearTelegraphState` 主動還原（否則放慢的 montage 會以慢速 blend-out）。
    - ⚠️ **硬前提**：第一段 montage **必須有 `ANS_MeleeHitTrace`**（否則無法定位預告時機 → 整個功能略過 + 出 `UE_LOG(Warning)`）。`OnAttackTelegraph` 是**角色層**事件（玩家攻擊若也開 `bAttackTelegraph` 會一樣廣播；玩家連段繞回因「一次發動只一次」不會重閃）。
  - **BTTask `UBTTask_ActivateBossAbility`（✅ Claude 提供）**：在 `BT_Boss` 放此 Task → 指定 `AbilityClass=GA_Boss_LightCombo`、`AcceptableRange`(預設250,距離門檻)、`PostAttackCooldown`(預設1.5s,攻擊後反擊空檔)。距離≤門檻且冷卻好 → 以**類別**啟用能力（避 AssetTag 雷）→ 保持 InProgress 輪詢能力是否演完 → 完成起冷卻 → Succeeded；太遠/冷卻中 → 立刻 Failed（Selector 落空，Boss 繼續靠 C++ 追擊喬位）。`bCreateNodeInstance=true`（成員變數保存冷卻）。`TargetKey` 讀 BB 的 `TargetActor`、留空退回 Player 0（死亡目標不打）。⚠️ **能力必須也在 `BP_BossCharacter` 的 `DefaultAbilities` 授予**，否則 Task 找不到 spec → 靜默失敗。
  - **追擊 ↔ 攻擊協調**：攻擊（`State.Attacking`）/ 受擊（`State.Staggered`）期間 `TickChase` 暫停（不轉不走，交給該 montage 主宰 root motion + 朝向）；`AFightBossCharacter::IsActionBusy()` 餵給 `UFightBossAnimInstance` → 攻擊中底層 locomotion 強制 Idle、跳過收尾 Stop clip（避免 Stop clip 的 root motion 疊加上攻擊 montage＝多餘位移，審查抓到）。
  - ✅ **Boss 受擊不被連打鎖死（攻擊霸體，已實作，2026-06-09，見記憶 `boss-attack-implementation`）**：原問題＝玩家連打 Boss → 每下都刷新 `State.Staggered` → Boss 永遠進不了攻擊（Staggered 擋攻擊發動）。解＝**兩段一起**（設計師在 Boss 兩處開）：
    - **A. 攻擊中霸體**＝`BP_BossCharacter` 的 `Combat|HitReact` → **`bHyperArmorWhileAttacking`**(預設false，Boss 開)。`AFightCharacterBase::HandleDamaged` 早退：持有 `State.Attacking` 時被打**照樣受傷但不播受擊、不硬直、不打斷攻擊**。移動/待機(無 State.Attacking)時被打仍正常受擊→打斷移動(TickChase 看 Staggered 暫停，行為不變)。
    - **B. 硬直中可發動攻擊**＝`GA_Boss_LightCombo` 的 `Attack` → **`bCanActivateWhileStaggered`**(預設false，Boss 開)。`State.Staggered` **已從 `UFightAttackAbility` 的 `ActivationBlockedTags` 移除**、改在 `CanActivateAbility` 條件判斷（`!bCanActivateWhileStaggered && 持有 Staggered → 擋`）＝**逐 GA 可切**：玩家照舊硬直中不能攻擊、Boss 設 true 可硬直中強行攻擊。攻擊一發動 `ActivateAbility` 呼叫 `AFightCharacterBase::CancelLightHitReactForAction()` 清掉殘留 Staggered/禁止窗/計時（攻擊 montage 也蓋掉受擊 montage）。⚠️ 重受擊倒地 `State.KnockedDown` 仍一律擋攻擊（不受 B 影響）。
    - **兩段缺一不可**：只開 A＝霸體但起不了手(仍被 Staggered 擋發動)；只開 B＝起得了手但下一下又被受擊打斷攻擊。合起來＝Boss 隨時能切攻擊 + 攻擊全程不被打斷。`PostAttackCooldown` 空檔仍可被打斷移動(Boss 脆弱窗)。
  - **BT 必須有 AIController 跑**：Boss 建構子已設 `AIControllerClass=AFightAIController` + `AutoPossessAI=PlacedInWorldOrSpawned`（追擊純 C++ 本不需 controller，攻擊改走 BT 才需要）。設計師建 `BP_BossAIController`（父類別 `AFightAIController`）指定 `BehaviorTreeAsset=BT_Boss`，並把 `BP_BossCharacter` 的 `AIControllerClass` 改成它。⚠️ `bRequireCombatStart`(controller,預設 true)＝等開場演出 `OnCombatStart` 才跑 BT；單獨測攻擊請設 false + Boss `bDebugChaseImmediately=true`。
- **Blackboard `BB_Boss` keys**（名稱須與 C++ `FBlackboardKeySelector` 預設完全一致）：`TargetActor`(Object/Actor)、`DistanceToTarget`(Float)、`Phase`(Int：0=一階段、1=二階段)、`bCanSeeTarget`(Bool)、`HomeLocation`(Vector)。基本近戰只需 `TargetActor`（BT 一定要綁一個 BB 資產；其餘 key 給之後階段/視線用）。
- **`BT_Boss` 結構**：
  - **本輪（基本近戰）最小結構**：Blackboard=`BB_Boss`；根 **Selector** → 子節點 `BTTask_ActivateBossAbility`；根加 **Service** `Update Target And Distance`（✅ 已提供，每 0.1s 寫 `TargetActor`/`DistanceToTarget`）。Task 太遠/冷卻就失敗、BT 自動重啟重評估。
  - **之後（階段切換）目標結構**：頂層 **Phase Selector** → 子節點 `Phase2`（**左 / 高優先**）、`Phase1`（右 / fallback）。
    - 階段門控 decorator：`Phase2` 上 Blackboard decorator（`Phase == 1`、Notify = On Value Change、**Observer Aborts = Both**）；`Phase1` 上（`Phase == 0`、**Observer Aborts = Self**，不是 Lower Priority）。
    - ⚠️ `BTTask_ActivateBossAbility::AbortTask` 已處理被搶占：取消進行中攻擊（清 `State.Attacking` 解凍追擊）+ 起冷卻，故 Phase2 用 Observer Aborts=Both 搶占攻擊是安全的。
- **冷卻**：以 GAS 能力本身的 Cooldown GameplayEffect 為準；BT Cooldown decorator 只做粗略節奏（GAS 還在冷卻時 Task 失敗是正常的）。
- **階段切換**：Claude 在 C++ 監聽 Health 變化（`PostGameplayEffectExecute`），<50% 時設 `State.Boss.Phase2` 並寫 `Phase` key（**單向 latch**，回血超過 50% 不退回；只在 Health 下降時檢查，避免 MaxHealth 變動誤觸）。
- **EQS**（選用，走位 / 繞圈）：5.6 預設可用（Environment Query Editor 預設啟用），不需額外開外掛。

---

## 9. 角色與動畫匯入流程（設計師自備素材）

- 匯入骨架網格到 `Content/FightDemo/Characters`：Import Options 勾 **Skeletal Mesh**；同角色第一次匯入 Skeleton 留空（新建），之後的動畫指定**同一 Skeleton** 共用。
- **是否需要 Retarget**：若動畫與角色網格**同一套骨架** → 指定同骨架即可，**直接建 Montage，完全不用 IK Rig/Retargeter**。只有來源骨架 ≠ 目標骨架才做 IK Rig → IK Retargeter →（離線）Export 動畫，**輸出後的序列才能建 Montage**。
- 建 Montage：對 Animation Sequence 右鍵 > **Create** >（Anim Assets 區）> **Anim Montage**（自動沿用骨架）。
- ⚠️ **最常見的「Montage 播了卻沒畫面」原因**：Montage 的 **Slot 名稱**（預設 `DefaultSlot`）必須與角色 Animation Blueprint 之 AnimGraph 裡的 **Slot 節點名稱完全一致**。所以 ABP 要先有對應 Slot 節點再測試播放。
- **Motion Warping notify**（衝刺 / 砸地對位）：先把 notify 的 `Root Motion Modifier` 設成 **Skew Warp**，`Warp Target Name`（例 `CombatTarget`）欄位才會出現**在該 modifier 上**（不在 notify 本身）。

---

## 10. UE 5.6 操作雷點（研究已對照引擎原始碼驗證 — 照舊教學最常踩）

> 網路上 5.2 以前的 GAS 教學在這些點全部過時，務必以下表為準。

1. **GameplayEffect 的標籤改用 Components 陣列**（pre-5.3 的 inline 欄位已從主面板移除）：
   - 授予標籤 → 加 Component **「Grant Tags to Target Actor」**，填 **Add Tags**。
   - 持續/套用條件 → 加 Component **「Require Tags to Apply/Continue This Effect」** 的 Ongoing/Application Tag Requirements。
2. **GameplayCue 不在 Components**：在 GE 的專屬 **「Gameplay Cues」** 區陣列加一筆，設 `GameplayCueTags`。
3. **Modifier Op 名稱**是 **`Add (Base)` / `Add (Final)` / `Override`**，沒有純 `Add`。傷害/消耗/回復用 `Add (Base)`。
4. Project Settings 的 GAS 設定頁叫 **「Gameplay Abilities Settings」**（在 **Plugins** 區，不是 Game 區）；`GameplayCueNotifyPaths`（例 `/Game/FightDemo/Cues`）在這裡設。
5. **Enhanced Input + GAS 綁定**：**不要**用 `BindAbilityActivationToInputComponent`（那是 legacy 輸入路徑，Enhanced Input 不會餵它）。改用 `EnhancedInputComponent::BindAction` → 在回呼呼叫 `TryActivateAbilityByClass / TryActivateAbilitiesByTag` 或 `AbilitySpecInputPressed/Released`。
6. **Input Trigger 對應的 ETriggerEvent**：帶 **Hold / Tap** 的 IA 要綁 **Triggered**（不是 Started，否則永遠不觸發）；**Block 按住**型要同時綁 **Started**（開始）與 **Completed**（放開）；Move/Look 綁 Triggered 每幀更新。
7. 同一個 IMC、同優先序下，**一個鍵綁兩個 IA 會同時觸發兩個動作** → 鍵位務必去衝突（例：重擊與格擋不要都綁滑鼠右鍵）。
8. **BT 階段門控**：Phase2（左/高優先）decorator `Observer Aborts = Both`；Phase1（右/fallback）= `Self`。兩邊都設 Lower Priority 是錯的。
9. **測試關卡**：不要嘗試存到 `/Engine/...` 唯讀地圖；自建 Basic 關卡，Maps & Modes 同時設 **Editor Startup Map + Game Default Map**，否則 PIE/打包仍載入 OpenWorld。
10. `InitGlobalData()` 在 5.3+ 自動呼叫 → **不要**加舊版手動樣板。
11. EnhancedInput 是引擎內建預設啟用 → **不要**加進 `.uproject Plugins`；只有 GameplayAbilities 要手動啟用。
12. **GAS 除錯**：PIE 中按 `` ` `` 開主控台輸入 `showdebug abilitysystem`，可即時看屬性 / 生效中的 GE / 標籤；用畫面提示的鍵切換偵錯對象（玩家/Boss）。
13. **Gameplay Debugger（AI）**：PIE 按 `'`（單引號）開啟，面板空白時用畫面提示鍵把偵錯目標切到 Boss，再看 Behavior Tree 分頁的當前節點與 Blackboard 值。
14. **Xbox 手把**：類比軸（左右類比）在 IMC 一定要加 **Dead Zone** modifier，否則靜止會漂移；板機（LT/RT）當按鈕用 `Gamepad Trigger` 鍵即可。每個動作務必同時有鍵鼠與手把綁定（見 §7.6）。
15. **physics 跳躍的跳躍 clip 要設「兩個」root motion 旗標，缺一不可（已讀 5.6 原始碼驗證；2026-06-05 實機踩過）**：跳躍 clip 的位移是烤在 **root 骨頭**裡（檔名 `_Root`）。在 `Root Motion from Everything` 模式下，
    - ① **`Enable Root Motion` = OFF**：否則動畫 root 速度會在起跳瞬間**覆蓋掉** physics 跳躍初速（`ConstrainAnimRootMotionVelocity`），把跳吃成「原地小跳、移動才正常」。關掉後 `HandleAssetPlayerTickedInternal` 不累加該 clip 的 root motion，physics 乾淨主宰。
    - ② **`Force Root Lock` = ON，且 `Root Motion Root Lock` = `RefPose`**：只關 ①、root 骨頭的 keyframe 仍會把 **mesh 整個拉走**（看得到的角色飄出畫面）而 **capsule（攝影機掛點）只走 physics** → 「角色跳出螢幕、攝影機不跟」。Force Root Lock 把 root 骨頭鎖在 pose（`AnimSequence.cpp:1827,1840` 的 `|| bForceRootLock`），mesh 不飄、跟著 capsule，攝影機自動跟上。此旗標即使 `Enable Root Motion`=OFF 仍生效、且不帶動位移。⚠️ **務必用 `RefPose` 不要用 `Anim First Frame`**：Anim First Frame 讓每支 clip 各自鎖到自己的第 0 幀 root，三支＋locomotion 不一致 → 切換瞬間 root 彈一下（起跳抖、接 Loop 不順）；RefPose 全部鎖同一參考位置 → 切換平順。
    - **對照**：locomotion 與 8 支閃避序列 = `Enable Root Motion` ON（要靠 root 位移移動）；3 支跳躍序列 = `Enable Root Motion` OFF + `Force Root Lock` ON。Montage 的 root motion（閃避）在兩種 RootMotionMode 下都會套用。
16. **physics 跳的空中動畫（已實作，2026-06-05）**：不改 AnimGraph、不用 Blend Poses by bool；以 C++ 在 `UFightAnimInstance` 擴充離散步態 `JumpStart/JumpFall/JumpLand`（air sub-machine 優先於地面步態），設計師只在 `ABP_Hero` Class Defaults → Locomotion|Clips 指定 `JumpStartAnim/JumpFallAnim/JumpLandAnim` 三支序列即可（單一 Sequence Player + `GetClipForGait` 自動選播）。落地直接回對應「循環」步態、不重播起步，避免移動中落地頓挫。
17. **動畫驅動起跳（已實作，2026-06-05）**：`AFightPlayerCharacter` 的 `bUseAnimatedJump`(預設 true) 讓「按下→先在地面播 JumpStart 前搖→動畫的 `Jump Liftoff` notify 才真正 `Jump()` 施力」（更貼動畫、起跳慢一拍）。notify 是 C++ `UAnimNotify_JumpLiftoff`（Add Notify 清單選「Jump Liftoff」，免打字），放在 JumpStart 序列「腳離地幀」。有後援計時器 `JumpWindupMaxTime`(0.5s) 防漏放 notify。設成 false＝按下立即跳。⚠️ 體力：`UpdateStamina` 已加 `!IsFalling()`，空中跑跳不扣體力。
18. **相機貼近 Boss 被拉近/閃爍（已根除，2026-06-07）**：`USpringArmComponent` 的碰撞探測（`bDoCollisionTest`）預設用 `ECC_Camera` 通道；玩家貼近 Boss 時 Boss 膠囊擋住探測 → 相機被拉到玩家與 Boss 之間造成閃爍。**根除**：`FightCharacterBase::BeginPlay` 把**所有角色**膠囊 + Mesh 對 `ECC_Camera` 設 `ECR_Ignore`（玩家自己是 SpringArm owner 本就被忽略；改成所有角色一律忽略相機探測）。牆壁等場景物件仍會擋相機（保留防穿牆）。⚠️ 以後新增的角色都自動套用（在基底）。
19. **攻擊結束閃一下「攻擊前的 locomotion」（純編輯器修，2026-06-07）**：症狀＝跑步中攻擊、攻擊結束沒輸入時會**閃一下跑步**才回 Idle。根因＝Montage 在 `Slot 'DefaultSlot'` 播到**滿權重**時，UE Slot 節點預設**停止更新底下來源 pose**（省效能）→ 單一 Sequence Player **定格在按攻擊當下的 Run clip**；Montage 淡出時露出該定格 Run。**修法**：`ABP_Hero` AnimGraph 點 `Slot 'DefaultSlot'` 節點 → Details → Settings 勾 **`Always Update Source Pose`**（讓 Montage 蓋住時底層 locomotion 仍每幀更新；攻擊期間移動被鎖→輸入0→底層早轉 Idle，淡出即 Idle）。⚠️ 任何「Montage 蓋在 locomotion slot 上、結束後閃舊 pose」都是這顆 checkbox。（步態本身是輸入驅動，非速度驅動，故與殘餘速度無關。）
20. ⚠️⚠️⚠️ **自訂角色元件換 class（`SetDefaultSubobjectClass`）→ BP 序列化 class 名→事後刪 class＝角色 T-pose 不能動（2026-06-07 踩到並修復）**：在 C++ 角色建構子用 `ObjectInitializer.SetDefaultSubobjectClass<UMyComp>(ACharacter::CharacterMovementComponentName)` 換掉元件 class 後，**只要 BP 子類別在該 class 存在期間被存過檔，BP 的 .uasset 就把「該元件＝UMyComp」序列化進去**。之後**刪掉 `UMyComp`** → BP 載入找不到 class → CharacterMovement 變 null → **角色 T-pose（root-motion 驅動下：CMC null→AnimInstance early-return→CurrentClip 沒設→播空＝參考姿勢）＋完全不能移動**，而且 **ABP/BP 仍可能編譯無紅字**（易誤判成動畫接線問題）。**確認**：`grep -rl "你的元件class名" Content/` 命中 .uasset 即是。**解＝保留 class**（不可刪）＋保留建構子 `SetDefaultSubobjectClass`，讓 BP 引用解析回來。教訓：**換 inherited 元件 class 是「單向決定」，事後拔掉會破壞 BP**；要嘛長期保留，要嘛一開始就別換（改用元件內旗標/邏輯分支）。「編譯正常但 runtime T-pose＋不能動」第一個就懷疑「移動元件 null」，用 grep Content/ 找殘留最快。詳見記憶 `ue-custom-cmc-bp-serialization-trap`。
    - ⚠️ 此 `UFightCharacterMovementComponent` 現在**不再是空殼**：override 了 `ConstrainAnimRootMotionVelocity`，在重受擊飛出時（`bZeroVerticalRootMotion`，由 `AFightCharacterBase` 開關）把 root motion 速度的 **Z 歸零**（飛出 clip 常帶垂直位移→全套用會把角色壓進地板/彈飛；只取水平、垂直交給重力）。其餘時間 `bZeroVerticalRootMotion=false`＝完全原生行為。

---

## 11. 開發路線圖（里程碑）

> 每個里程碑：Claude 寫 C++ → 命令列編譯成功 → 交付設計師「逐步編輯器操作清單」→ PIE 驗證。

1. **地基**：啟用 GAS + 模組；GameMode + 測試關卡；Player/Boss C++ 基底 + ASC/AttributeSet。
2. **角色與輸入**：匯入角色/動畫；Enhanced Input（IMC/IA）；基本移動 + 第三人稱相機。
3. **玩家基礎戰鬥**：AttributeSet 數值；輕/重攻擊連段（Combo window）；傷害（SetByCaller）；HUD（HP/耐力/架勢）。
4. **防禦機制**：翻滾 + i-frame；格擋（減傷）；招架 → stagger。🔄 進行中：**翻滾八向 + 無敵幀（C++）+ 完美閃避（殘影 + 慢動作）已實作（2026-06-08）**；**玩家輕/重受擊已實作（2026-06-09，輕＝可調比例硬直、重＝面向來向→反向飛出→倒地Loop→起身，見 §7.5）**；剩格擋（減傷）與招架（→ stagger）。
5. **鎖定系統**：TargetingComponent + 相機/朝向 + 鎖定準心 Widget。✅ **鎖定相機 + 八向 strafe locomotion 已實作（2026-06-07，見 §7.5）**；剩 reticle Widget（選用）與目標切換（單 Boss 暫不需要）。
6. **Boss 戰鬥**：Boss AttributeSet；BT/Blackboard；近戰招式；**階段切換（<50% HP）**。🔄 進行中：**追擊已實作（2026-06-08，見 §8）**；**BT 驅動近戰攻擊已實作（2026-06-08，`BTTask_ActivateBossAbility` + 重用 `UFightAttackAbility` 的 `GA_Boss_LightCombo` + `bAutoAdvanceCombo`，見 §8）**；剩階段切換（<50% HP）與多招式/隨機選招。
7. **Boss 特殊招 + 演出**：JumpSlam / Charge + Motion Warping + GameplayCue（VFX/SFX/震動）。
8. **打磨與封裝**：數值平衡、受擊回饋、勝負流程；`Development` 打包給設計師測試。

---

## 12. 工作流程備忘（Claude）

- 每個系統開工前，先確認其前置「地基」已存在；缺了先補。
- 任何 C++ 改動後務必 `Build.bat` 編譯並回報結果，再請設計師操作編輯器。
- 給編輯器步驟：繁中、逐步、含確切資產/選單/欄位名稱，標出「必填否則靜默失效」的項目。
- 新增任何 GameplayTag / Notify / Blackboard Key / Input Action / 類別名 → 同步更新本檔 §6、§7 的對照表並告知設計師。
- 不確定 UE 5.6 行為時，以 §10 驗證表為準；仍不確定就明說，不要照舊教學瞎猜。
```
