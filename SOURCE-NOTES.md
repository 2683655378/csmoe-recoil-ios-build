# CSMoE v22 firstkill — 源码说明

iOS 端 CSMoE（Xash3D 引擎 + CS 客户端/服务端 DLL），bundle id `com.moemod.csmoe`，主程序名 `csmoe-ios`。

## 目录

| 路径 | 内容 |
|---|---|
| `engine/` | Xash3D 引擎（GL 渲染、客户端、服务端宿主、文件系统） |
| `cl_dll/` | 客户端 DLL（HUD、事件、武器表现）。打墙音效在 `events/ev_cs16.cpp` |
| `dlls/` | 服务端 DLL（武器、伤害、bot、材质音效 `sound.cpp`） |
| `pm_shared/` | 玩家移动共享层（脚步、起跳、落地、材质判定） |
| `mainui_cpp/`、`imgui/`、`vgui2_support/` | 自定义 UI 层 |
| `gl-wes-v2/`、`nanogl/` | 渲染后端 |
| `SDL2/` | SDL2 源码（已剔除 test 与冗余副本） |
| `3rdparty/` | 第三方库 |
| `Xcode-iOS/` | Info.plist、Resources（仅图标/启动图/两个 extras.pak） |
| `Android/`、`msvc/` | 其它平台工程，本机 iOS 编译不使用 |

## 编译（Linux 交叉编译到 iOS arm64）

前置：iOS SDK 放在 `/home/user/Doubao/chats/38449861417450498/ios-sdk/iPhoneOS16.5.sdk`，需要 clang-15/llvm-15 与 ldid。

1. 装工具链：`bash restore_toolchain.sh`（apt 装 clang-15/llvm-15，并把 ldid 放到 `/usr/local/bin/ldid`）
2. 编译：`cd CSMoE-v22-firstkill/build-ios && make -j8`
3. 链接：`bash link_firstkill.sh` → 生成 `dist/CSMoE.app/csmoe-ios`
4. 组装打包：`bash assemble_firstkill.sh` → 生成 `dist/CSMoE-v22-unsigned.ipa`

`build-ios/`、`dist/` 是本机产物目录，已从源码包中剔除，首次编译需重新 `cmake` 生成。

## 本版本已做的自定义改动

1. **脚步左右脚交替**（`pm_shared/pm_shared.cpp`、`dlls/client.cpp`）
   - 每个材质 12 个槽位：`0~5` = `player/FOOTSTEPS/R_<材质>1~6.wav`，`6~11` = `L_<材质>1~6.wav`
   - 索引 `(iStepLeft ? 6 : 0) + RandomLong(0,5)`，严格一脚一声
   - 材质组：CONCRETE→TREE、METAL/VENT/GRATE→METAL、DIRT→DIRT、SLOSH→WATER、SNOW→SNOW
2. **步频跟随实际移速**：`PM_StepInterval(speed) = 70000/speed`，夹取 200~500ms
3. **起跳 / 落地按材质**（`PM_Jump` / `PM_CheckFalling`）
   - `player/FOOTSTEPS/JUMP_<材质>.wav`、`DROP_<材质>.wav`
   - 水里优先按内容判定 `PM_FeetInWater()` → `JUMP_WATER` / `DROP_WATER`（水面不是实体，纹理采样会拿到水底材质）
   - 深水游泳分支也补了起跳音（原版只有 `pl_wade*` 且 1 秒冷却）
   - 起跳 / 落地改用 `CHAN_AUTO`，避免被脚步等 `CHAN_BODY` 音效截断
4. **打墙命中音效换成 GUNHIT 素材**（`cl_dll/events/ev_cs16.cpp`、`dlls/sound.cpp`）
   - 材质音：`player/GUNHIT/G_HIT_{TREE,METAL,DIRT,STONE,WATER,SNOW}1~3.wav`
   - 跳弹：`player/GUNHIT/RICCO1~12.wav`，命中概率仍为原版 50%
   - 木材复用 DIRT 组，玻璃/电脑复用 STONE 组，打人仍用官方 `weapons/bullet_hit1/2`
   - `dlls/client.cpp` 增加 18 条 `PRECACHE_SOUND`
5. **移除水下扭曲**（`engine/client/gl_rmain.c` 的 `R_SetupGL`）
   - 删掉 `r_underwater_distortion` 引起的 FOV 正弦摆动；水下雾逻辑保持原版

## 资源不入 IPA

音效资源全部由设备侧提供，编译器只出二进制。放置位置：

- `sound/player/FOOTSTEPS/`：脚步 `R_*/L_*`、`JUMP_*`、`DROP_*`
- `sound/player/GUNHIT/`：`G_HIT_*`、`RICCO*`
- `sound/materials.txt`：材质前缀表（12 类 `CHAR_TEX_*` 映射），缺失会导致所有纹理退回混凝土

包内只保留 `extras.pak`（字体/菜单贴图）与 `extras_cstrike.pak`（BotProfile、touch 配置、gameinfo、启动音乐）。

## 材质音效生效前提

`sound/materials.txt` 每行 `<材质字符> <纹理名前缀>`，客户端与服务端各读一份。表缺失或前缀不匹配时，`TEXTURETYPE_Find` / `PM_FindTextureType` 返回 `CHAR_TEX_CONCRETE`，即所有材质都出声为 TREE。
