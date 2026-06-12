# 量測 GhostSamurai locomotion 動畫的 root motion 平均速度 (cm/s)
# 用法：編輯器 Output Log 指令列輸入：
#   py "C:/Users/redze/Desktop/FightDemo/measure_rootmotion.py"
# 需先啟用外掛 "Python Editor Script Plugin" 並重啟編輯器。

import unreal

# 要量的動畫（前進方向的 Walk/Run/Sprint loop，外加 Idle 對照）
clips = [
    "/Game/GhostSamurai_Bundle/GhostSamurai/Katana/Apose/GhostSamurai_APose_Idle",
    "/Game/GhostSamurai_Bundle/GhostSamurai/Katana/Apose/Movement/Walk/GhostSamurai_APose_Strafe_Walk_F_Loop_Root",
    "/Game/GhostSamurai_Bundle/GhostSamurai/Katana/Apose/Movement/Run/GhostSamurai_APose_Strafe_Run_F_Loop_Root",
    "/Game/GhostSamurai_Bundle/GhostSamurai/Katana/Apose/Movement/Run/GhostSamurai_APose_Strafe_Run_F_Sprint_Root",
]

unreal.log("======== ROOT MOTION SPEED (cm/s) ========")
for path in clips:
    try:
        anim = unreal.load_asset(path)
        if anim is None:
            unreal.log_warning("  找不到: " + path)
            continue

        length = anim.get_play_length()
        if length <= 0.0:
            unreal.log_warning("  長度為 0: " + anim.get_name())
            continue

        # ExtractRootTrackTransform 在 0 與 結尾，取兩點水平位移
        t_start = unreal.AnimationLibrary.extract_root_track_transform(anim, 0.0)
        t_end = unreal.AnimationLibrary.extract_root_track_transform(anim, length)
        p0 = t_start.translation
        p1 = t_end.translation
        dx = p1.x - p0.x
        dy = p1.y - p0.y
        dist = (dx * dx + dy * dy) ** 0.5
        speed = dist / length

        unreal.log("  %-44s  len=%.3fs  dist=%.1fcm  SPEED=%.1f cm/s"
                   % (anim.get_name(), length, dist, speed))
    except Exception as e:
        unreal.log_error("  錯誤 %s : %s" % (path, str(e)))
unreal.log("==========================================")
