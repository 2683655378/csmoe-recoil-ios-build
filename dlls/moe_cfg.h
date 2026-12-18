/*
moe_cfg.h - 轻量配置文件读取（scripts/<文件名>.txt，Key: Value 格式）

用途：把单件武器/投掷物的关键参数外置成文本，改文件即可调整，不必重编。
支持：
	Key: Value          一行一个字段
	// 注释             整行或行尾都可以
	文件缺失 / 字段缺失  自动回落到调用处给的默认值

示例：
	MCFG_Int("weapon_hegrenade", "Amount", 1)
	读的是 scripts/weapon_hegrenade.txt 里的 "Amount: x"

服务端与客户端各持一份实例（sv:: / cl::），避免同名静态符号互相顶替。
*/

#ifndef MOE_CFG_H
#define MOE_CFG_H

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

float MCFG_Float(const char *pszFile, const char *pszKey, float flDefault);
int   MCFG_Int(const char *pszFile, const char *pszKey, int iDefault);
const char *MCFG_Str(const char *pszFile, const char *pszKey, const char *pszDefault);

// 列表写法："{3}" / "{3, 4, 6}" / "{0.5, 0.6}"，返回实际个数（最多 iMax）
// 配置文件是否存在（scripts/<名>.txt 真的读到了内容才返回 true）
bool  MCFG_Exists(const char *pszFile);

int   MCFG_List(const char *pszFile, const char *pszKey, const char *pszDefault, float *pOut, int iMax);

// 路径大小写自适应：把 "weapons/Galil-1.WAV" 这种可能和磁盘上大小写不一致的相对路径，
// 换成磁盘上真实名字（"weapons/galil-1.wav"），找不到就原样返回。
// 结果按小写 key 缓存，可反复调用；音效 / 模型路径都能用
const char *MCFG_Path(const char *pszRelPath);

}	// namespace

#endif // MOE_CFG_H
