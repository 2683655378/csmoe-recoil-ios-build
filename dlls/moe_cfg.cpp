/*
moe_cfg.cpp - scripts/<文件名>.txt 的极简解析器实现

解析规则：
	跳过空行、// 开头的整行注释
	按第一个冒号切分 key / value
	行尾 // 之后的注释丢弃
	key 统一转小写后再存
	同一文件只读一次（缓存），读不到就记住"不存在"，避免反复打 IO
*/

#include "extdll.h"
#include "util.h"

#ifdef CLIENT_DLL
#include "hud.h"
#include "cl_util.h"
#endif

#include <map>
#include <string>
#include <vector>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <dirent.h>
#endif

#include "moe_cfg.h"

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

typedef std::map<std::string, std::string> CfgEntryMap;
static std::map<std::string, CfgEntryMap> g_CfgFiles;
static std::map<std::string, bool> g_CfgTried;

static std::string CfgLower(const char *pszText)
{
	std::string s;

	if (!pszText)
		return s;

	for (const char *p = pszText; *p; ++p)
		s.push_back((char)tolower((unsigned char)*p));

	return s;
}

static const char *CfgTrim(char *pszValue)
{
	while (*pszValue == ' ' || *pszValue == '\t' || *pszValue == '\r')
		++pszValue;

	char *pEnd = pszValue + strlen(pszValue);

	while (pEnd > pszValue && (pEnd[-1] == ' ' || pEnd[-1] == '\t' || pEnd[-1] == '\r'))
		*--pEnd = 0;

	return pszValue;
}

// ---------------------------------------------------------------- 大小写处理
static std::string CfgUpper(const std::string &sIn)
{
	std::string s;

	for (size_t i = 0; i < sIn.size(); ++i)
		s.push_back((char)toupper((unsigned char)sIn[i]));

	return s;
}

// weapon_galil.txt -> Weapon_galil.txt（首字母大写，其余保持小写）
static std::string CfgCapFirst(const std::string &sIn)
{
	std::string s = sIn;

	if (!s.empty())
		s[0] = (char)toupper((unsigned char)s[0]);

	return s;
}

// weapon_galil.txt -> Weapon_Galil.txt（每个下划线后的首字母大写）
static std::string CfgTitleCase(const std::string &sIn)
{
	std::string s = sIn;
	bool bUpperNext = true;

	for (size_t i = 0; i < s.size(); ++i)
	{
		if (s[i] == '_')
		{
			bUpperNext = true;
			continue;
		}

		if (bUpperNext)
		{
			s[i] = (char)toupper((unsigned char)s[i]);
			bUpperNext = false;
		}
		else
		{
			s[i] = (char)tolower((unsigned char)s[i]);
		}
	}

	return s;
}

// ------------------------------------------------------------ 引擎 / 直读文件
static char *CfgLoadViaEngine(const char *pszPath)
{
#ifdef CLIENT_DLL
	return (char *)gEngfuncs.COM_LoadFile((char *)pszPath, 5, NULL);
#else
	int iLength = 0;
	return (char *)LOAD_FILE_FOR_ME((char *)pszPath, &iLength);
#endif
}

static void CfgFreeViaEngine(char *pBuffer)
{
#ifdef CLIENT_DLL
	gEngfuncs.COM_FreeFile(pBuffer);
#else
	FREE_FILE(pBuffer);
#endif
}

// 直接按绝对路径读盘（仅当引擎那条路找不到时用，用来兜大小写不一致）
static bool CfgReadRawFile(const char *pszFullPath, std::vector<char> &vecOut)
{
	FILE *pFile = fopen(pszFullPath, "rb");

	if (!pFile)
		return false;

	char szChunk[4096];

	while (true)
	{
		size_t nRead = fread(szChunk, 1, sizeof(szChunk), pFile);

		if (nRead > 0)
			vecOut.insert(vecOut.end(), szChunk, szChunk + nRead);

		if (nRead < sizeof(szChunk))
			break;
	}

	fclose(pFile);

	if (vecOut.empty())
		return false;

	vecOut.push_back(0);
	return true;
}

#ifndef _WIN32
// 在目录里找名字（忽略大小写）一致的条目，找到就把真实文件名带回来
static bool CfgScanDir(const char *pszDir, const char *pszWant, std::string &sRealName)
{
	DIR *pDir = opendir(pszDir);

	if (!pDir)
		return false;

	bool bFound = false;
	struct dirent *pEntry;

	while ((pEntry = readdir(pDir)) != NULL)
	{
		if (pEntry->d_name[0] == '.')
			continue;

		if (strcasecmp(pEntry->d_name, pszWant) == 0)
		{
			sRealName = pEntry->d_name;
			bFound = true;
			break;
		}
	}

	closedir(pDir);

	return bFound;
}
#endif

// 大小写不敏感地找 scripts/<名>：先让引擎按几种常见写法试，
// 还找不到就去磁盘目录里扫一遍，拿到真实文件名后直接读文件
static bool CfgFindAndRead(const std::string &sNameLower, std::string &sFilePathOut, std::vector<char> &vecContent)
{
	std::vector<std::string> vecCand;

	vecCand.push_back(sNameLower);
	vecCand.push_back(CfgCapFirst(sNameLower));
	vecCand.push_back(CfgTitleCase(sNameLower));
	vecCand.push_back(CfgUpper(sNameLower));

	// 1) 引擎路径：scripts/<候选>
	for (size_t i = 0; i < vecCand.size(); ++i)
	{
		char szPath[192];
		snprintf(szPath, sizeof(szPath), "scripts/%s", vecCand[i].c_str());

		char *pBuffer = CfgLoadViaEngine(szPath);

		if (pBuffer)
		{
			sFilePathOut = szPath;
			vecContent.assign(pBuffer, pBuffer + strlen(pBuffer) + 1);
			CfgFreeViaEngine(pBuffer);

			if (!vecContent.empty() && vecContent[vecContent.size() - 1] == 0)
				return true;
		}
	}

#ifndef _WIN32
	// 2) 磁盘扫描：iOS 上文件系统区分大小写，用户放的文件可能叫 Weapon_GALIL.TXT
	std::vector<std::string> vecDirs;
	const char *pszHome = getenv("HOME");

	if (pszHome && *pszHome)
	{
		vecDirs.push_back(std::string(pszHome) + "/Documents/CSMoE-Full/csmoe/scripts");
		vecDirs.push_back(std::string(pszHome) + "/Documents/CSMoE-Full/valve/scripts");
		vecDirs.push_back(std::string(pszHome) + "/Documents/CSMoE/csmoe/scripts");
	}

	vecDirs.push_back("scripts");
	vecDirs.push_back("csmoe/scripts");
	vecDirs.push_back("valve/scripts");
	vecDirs.push_back("./csmoe/scripts");
	vecDirs.push_back("./valve/scripts");

	for (size_t i = 0; i < vecDirs.size(); ++i)
	{
		std::string sRealName;

		if (!CfgScanDir(vecDirs[i].c_str(), sNameLower.c_str(), sRealName))
			continue;

		std::string sFull = vecDirs[i] + "/" + sRealName;

		if (CfgReadRawFile(sFull.c_str(), vecContent))
		{
			sFilePathOut = sFull;
			return true;
		}
	}
#endif

	return false;
}

// ---------------------------------------------------------------- 解析内容
static void CfgParseBuffer(char *pBuffer, CfgEntryMap &entries)
{
	char *p = pBuffer;

	while (*p)
	{
		char *pLine = p;

		while (*p && *p != '\n')
			++p;

		if (*p == '\n')
			*p++ = 0;

		char *s = pLine;

		while (*s == ' ' || *s == '\t' || *s == '\r')
			++s;

		if (!*s || (s[0] == '/' && s[1] == '/'))
			continue;

		// key 与 value 的分隔符：冒号或等号都认（DrawAnim = {3, 4} 这种写法）
		char *pColon = s;
		while (*pColon && *pColon != ':' && *pColon != '=')
			++pColon;

		if (!*pColon)
			continue;

		*pColon = 0;

		char *pKeyEnd = pColon - 1;

		while (pKeyEnd >= s && (*pKeyEnd == ' ' || *pKeyEnd == '\t' || *pKeyEnd == '\r'))
			*pKeyEnd-- = 0;

		std::string key = CfgLower(s);
		char *pValue = pColon + 1;

		while (*pValue == ' ' || *pValue == '\t')
			++pValue;

		// 行尾注释
		char *pComment = strstr(pValue, "//");

		if (pComment)
		{
			*pComment = 0;

			char *pEnd = pComment - 1;

			while (pEnd >= pValue && (*pEnd == ' ' || *pEnd == '\t'))
				*pEnd-- = 0;
		}

		const char *pszTrimmed = CfgTrim(pValue);

		if (!key.empty() && *pszTrimmed)
			entries[key] = pszTrimmed;
	}
}

static void CfgLoadFile(const char *pszFile)
{
	// 记缓存时统一用小写名：weapon_galil / Weapon_GALIL 视作同一个文件
	std::string file = CfgLower(pszFile);

	if (g_CfgTried.find(file) != g_CfgTried.end())
		return;

	g_CfgTried[file] = false;

	std::string sNameLower = file + ".txt";
	std::string sPath;
	std::vector<char> vecContent;

	if (!CfgFindAndRead(sNameLower, sPath, vecContent))
		return;

	CfgEntryMap &entries = g_CfgFiles[file];

	CfgParseBuffer(&vecContent[0], entries);

	g_CfgTried[file] = true;
}

static const char *CfgLookup(const char *pszFile, const char *pszKey)
{
	CfgLoadFile(pszFile);

	std::string file = CfgLower(pszFile);
	std::string key = CfgLower(pszKey);

	auto itFile = g_CfgFiles.find(file);

	if (itFile == g_CfgFiles.end())
		return NULL;

	auto it = itFile->second.find(key);

	if (it == itFile->second.end())
		return NULL;

	return it->second.c_str();
}

// 把相对路径按大小写不敏感的方式落成磁盘上的真实名字
//   "weapons/Galil-1.WAV" -> "weapons/galil-1.wav"
// 目录段也一起适配（"Weapons/Galil-1.wav" -> "weapons/galil-1.wav"）
// 找不到就原样返回；结果按小写 key 缓存，只扫一次
const char *MCFG_Path(const char *pszRelPath)
{
	static std::map<std::string, std::string> s_PathCache;

	if (!pszRelPath || !*pszRelPath)
		return pszRelPath;

	std::string sKey = CfgLower(pszRelPath);

	auto itCache = s_PathCache.find(sKey);

	if (itCache != s_PathCache.end())
		return itCache->second.c_str();

#ifdef _WIN32
	s_PathCache[sKey] = pszRelPath;
	return s_PathCache[sKey].c_str();
#else
	// 统一成 '/' 再按段拆
	std::vector<std::string> vecSeg;
	std::string sCur;

	for (const char *p = pszRelPath; ; ++p)
	{
		if (*p == '/' || *p == (char)92 || *p == 0)
		{
			if (!sCur.empty())
				vecSeg.push_back(sCur);

			sCur.clear();

			if (!*p)
				break;
		}
		else
		{
			sCur.push_back(*p);
		}
	}

	if (vecSeg.empty())
		return pszRelPath;

	// 可能的内容根：mod 根 / csmoe / valve，以及沙盒里的绝对目录
	std::vector<std::string> vecRoots;

	vecRoots.push_back("");
	vecRoots.push_back("csmoe");
	vecRoots.push_back("valve");

	const char *pszHome = getenv("HOME");

	if (pszHome && *pszHome)
	{
		vecRoots.push_back(std::string(pszHome) + "/Documents/CSMoE-Full/csmoe");
		vecRoots.push_back(std::string(pszHome) + "/Documents/CSMoE-Full/valve");
	}

	std::string sResolved;

	// 两套段：原样，以及加了 "sound/" 前缀的（音效实际放在 sound/ 目录下）
	// 命中带前缀的那套时，返回值要把 "sound" 去掉，才是引擎 precache 认的相对路径
	for (int iTry = 0; iTry < 2 && sResolved.empty(); ++iTry)
	{
		// 只对音效做 sound/ 前缀尝试：路径里已经带 sound/ 就不重复加
		if (iTry == 1 && CfgLower(vecSeg[0].c_str()) == "sound")
			break;

		for (size_t iRoot = 0; iRoot < vecRoots.size() && sResolved.empty(); ++iRoot)
		{
			std::string sDir = vecRoots[iRoot];
			std::string sJoined;
			bool bOk = true;

			if (iTry == 1)
			{
				std::string sReal;

				if (!CfgScanDir(sDir.empty() ? "." : sDir.c_str(), "sound", sReal))
					continue;

				sDir = (sDir.empty() ? std::string(".") : sDir) + "/" + sReal;
			}

			for (size_t iSeg = 0; iSeg < vecSeg.size(); ++iSeg)
			{
				std::string sReal;

				if (!CfgScanDir(sDir.empty() ? "." : sDir.c_str(), vecSeg[iSeg].c_str(), sReal))
				{
					bOk = false;
					break;
				}

				sJoined += (sJoined.empty() ? "" : "/") + sReal;
				sDir = (sDir.empty() ? std::string(".") : sDir) + "/" + sReal;
			}

			if (bOk)
				sResolved = sJoined;
		}
	}

	if (sResolved.empty())
		sResolved = pszRelPath;

	s_PathCache[sKey] = sResolved;

	return s_PathCache[sKey].c_str();
#endif
}

bool MCFG_Exists(const char *pszFile)
{
	CfgLoadFile(pszFile);

	std::string file = CfgLower(pszFile);

	return g_CfgFiles.find(file) != g_CfgFiles.end();
}

const char *MCFG_Str(const char *pszFile, const char *pszKey, const char *pszDefault)
{
	const char *pszValue = CfgLookup(pszFile, pszKey);

	return pszValue ? pszValue : pszDefault;
}

// 跳过列表符号跳到第一个数字（"{3}" 也能被 MCFG_Int / MCFG_Float 读成 3）
static const char *CfgSkipToNumber(const char *p)
{
	while (p && *p && ((*p < '0' || *p > '9') && *p != '-'))
		++p;

	return p;
}

int MCFG_Int(const char *pszFile, const char *pszKey, int iDefault)
{
	const char *pszValue = CfgLookup(pszFile, pszKey);

	if (!pszValue)
		return iDefault;

	pszValue = CfgSkipToNumber(pszValue);

	return *pszValue ? atoi(pszValue) : iDefault;
}

float MCFG_Float(const char *pszFile, const char *pszKey, float flDefault)
{
	const char *pszValue = CfgLookup(pszFile, pszKey);

	if (!pszValue)
		return flDefault;

	pszValue = CfgSkipToNumber(pszValue);

	return *pszValue ? (float)atof(pszValue) : flDefault;
}

int MCFG_List(const char *pszFile, const char *pszKey, const char *pszDefault, float *pOut, int iMax)
{
	const char *p = CfgLookup(pszFile, pszKey);

	if (!p || !*p)
		p = pszDefault;

	int iCount = 0;

	while (p && *p && iCount < iMax)
	{
		if ((*p < '0' || *p > '9') && *p != '-')
		{
			++p;
			continue;
		}

		char szNum[32];
		int n = 0;

		if (*p == '-')
			szNum[n++] = *p++;

		while ((*p >= '0' && *p <= '9') || *p == '.')
		{
			if (n < 31)
				szNum[n++] = *p;
			++p;
		}

		szNum[n] = 0;
		pOut[iCount++] = (float)atof(szNum);
	}

	return iCount;
}

}	// namespace sv / cl
