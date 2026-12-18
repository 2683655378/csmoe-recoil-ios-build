CSMoE-v22-firstkill 工作版源码（导出时间 2026-12-16）

一、当前状态
- 武器只保留 9 类：weapon_m4a1 / weapon_awp / weapon_deagle / weapon_knife /
  weapon_hegrenade / weapon_flashbang / weapon_smokegrenade / weapon_c4，
  外加生化武器 knife_zombi / weapon_zombiebomb。
- dlls/wpn_shared/ 只剩上述武器的 .cpp/.h 与共用件
  （wpn_grenade_action.h / melee_shared.h / wpn_grenvoice.h /
  wpn_inspect.cpp / wpn_run.* / wpn_melee_run.* / wpn_txtfire.*）。
- 已彻底移除「自定义添加武器」机制（通用 txt 武器类 TXTW_*），
  武器回到每把一个编译类；被移除的 99 个旧武器源码在聊天根 _removed_weapon_src2/。
- 武器参数全部外置：scripts/weapon_<类名>.txt，cpp 不保留默认值。
- HUD 图标三键：WeaponIcon（右下角枪显 + 右侧武器列表）→ gfx/vgui/weaponlist/，
  DeathIcon（右上角击杀提示）→ gfx/vgui/death/，
  ArmoryIcon（仓库格子）→ gfx/vgui/weaponbuy/。
- m4a1 已无消音模式：单点 ShootAnim1/3、扫射 SweepAnim1/3 两套帧号只读 txt，
  空仓冷却键为 EmptyCooldown。

二、构建（iOS）
1. bash restore_toolchain.sh          # 安装 clang-15/ldid，输出 toolchain ok
2. cd build-ios
   cmake -DCMAKE_TOOLCHAIN_FILE=<聊天根>/analysis/ios-linux.toolchain.cmake ..
   make -j8                            # 先确认 grep -E "error:" 无输出
3. bash link_firstkill.sh             # 链接 dist/CSMoE.app/csmoe-ios
4. bash assemble_firstkill.sh         # 伪签名并打包 dist/CSMoE-v22-unsigned.ipa

注意：本包未包含 build-ios/ 与 dist/（构建产物）以及根目录历史 ipa 副本。
SDL2/ 与 Xcode-iOS/ 作为依赖一并保留。
