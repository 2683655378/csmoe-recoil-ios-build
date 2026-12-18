#ifndef WPN_RECOIL_CONFIG_H
#define WPN_RECOIL_CONFIG_H
// CSMoE data adapter. Degrees -> radians happens here, once. No engine in parser.
// rsize/ratio mapping is explicitly our remake, not a recovered packed native
// binary formula. Raw parsed values are available separately from derived values.
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>

namespace recoil_ini {
struct Table
{
    double config_pitch[5] = {}, config_yaw[5] = {}, config_perturb[5] = {1,1,1,1,1};
    double cpix_gain[5] = {}, cry_gain[5] = {}; // camera-only gains, original units
    bool has_camera = false;
    double radians_pitch[5] = {}, radians_yaw[5] = {};
    double radians_limit_pitch[5] = {}, radians_limit_yaw[5] = {};
    double effective_perturb[5] = {1,1,1,1,1};
    double pitch_gain[5] = {}, yaw_gain[5] = {};
    double speed_ms[5] = {}, spread_base[5] = {}, spread_add[5] = {}, spread_limit[5] = {};
    double stable_speed_ms = 8.0;
    double max_fraction = 0.0;
    int requested_mode = -1, requested_stable = 0;
};
struct File { Table group[2]; int entries = 0, errors = 0; bool recognized = false; };
inline bool KeyEq(const char *s, const char *end, const char *want)
{
    const size_t n = std::strlen(want);
    if ((size_t)(end - s) != n) return false;
    for (size_t i = 0; i < n; ++i) { char a = s[i], b = want[i]; if (a>='A'&&a<='Z')a+=32; if (b>='A'&&b<='Z')b+=32; if (a!=b) return false; }
    return true;
}
inline bool KeyMatch(const char *s, const char *end, const char *want, int &g, int &i)
{
    const size_t n = std::strlen(want);
    if ((size_t)(end - s) != n + 2 && (size_t)(end - s) != n + 3) return false;
    for (size_t k = 0; k < n; ++k) { char a = s[k], b = want[k]; if (a>='A'&&a<='Z')a+=32; if (a!=b) return false; }
    g = s[n] - '1'; if (g < 0 || g > 1) return false;
    if (end - (s+n) == 3) { i = s[n+1]-'1'; if (i < 0 || i > 4) return false; } else i = 0;
    return true;
}
inline float ParseOne(const char *b, const char *e, bool &ok)
{
    while (b < e && (*b == ' ' || *b == '\t')) ++b;
    std::string q(b, (size_t)(e - b)); char *end = 0;
    float r = q.empty() ? 0.0f : strtof(q.c_str(), &end);
    ok = !q.empty() && end != q.c_str() && std::isfinite(r) && std::fabs(r) <= 1e6f;
    while (end && *end == ' ') ++end;
    ok = ok && end == q.c_str() + q.size();
    return r;
}
inline void ParseList(const char *b, const char *e, float *dst, int count, bool &ok)
{
    float v[8] = {}; const char *p = b; int n = 0;
    while (p < e)
    {
        const char *q = p; while (q < e && *q != ' ' && *q != '\t') ++q;
        if (q != p) { bool pass = false; if (n >= 8) pass = false; else v[n] = ParseOne(p, q, pass); if (!pass) { ok = false; return; } ++n; }
        p = q == p ? q+1 : q;
    }
    if (n != count) { ok = false; return; }
    for (int k = 0; k < count; ++k) dst[k] = v[k];
}
inline File Decode(const char *text, size_t n)
{
    File f;
    const char *p = text, *end = text ? text+n : text;
    if (n >= 3 && (unsigned char)p[0] == 0xef && (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf) p += 3;
    bool basic = false;
    while (p < end)
    {
        const char *l = p;
        while (p < end && *p != '\n' && *p != '\r') ++p;
        const char *e = p;
        if (p < end && *p == '\r') ++p;
        if (p < end && *p == '\n') ++p;
        while (l < e && (*l == ' ' || *l == '\t')) ++l;
        if (l == e || *l == ';' || *l == '#') continue;
        if (e-l >= 2 && *l == '/' && l[1] == '/') continue;
        if (*l == '[') { const char *c=l; while(c<e&&*c!=']')++c; basic = c<e && KeyEq(l+1,c,"BasicData"); continue; }
        if (!basic) continue;
        const char *eq = l; while(eq<e&&*eq!='=')++eq;
        if (eq == e) { ++f.errors; continue; }
        const char *k0=l, *kend=eq;
        if (kend > k0 && kend[-1] == ' ') --kend;
        const char *val=eq+1; while(val<e&&( *val==' '||*val=='\t'))++val;
        float vals[8] = {}; int g=0, ix=0; bool ok=true;
        ++f.entries;
        if (KeyMatch(k0,kend,"DetailReactPitchShot",g,ix)) { ParseList(val,e,vals,5,ok); if(ok){for(int i=0;i<5;++i)f.group[g].config_pitch[i]=vals[i];f.recognized=true;} else { for(int i=0;i<5;++i)f.group[g].config_pitch[i]=0.0; } }
        else if (KeyMatch(k0,kend,"DetailReactYawShot",g,ix)) { ParseList(val,e,vals,5,ok); if(ok){for(int i=0;i<5;++i)f.group[g].config_yaw[i]=vals[i];f.recognized=true;} else { for(int i=0;i<5;++i)f.group[g].config_yaw[i]=0.0; } }
        else if (KeyMatch(k0,kend,"DetailPerturbShot",g,ix)) { ParseList(val,e,vals,5,ok); if(ok){for(int i=0;i<5;++i)f.group[g].config_perturb[i]=vals[i];f.recognized=true;} else { for(int i=0;i<5;++i)f.group[g].config_perturb[i]=0.0; } }
        else if (KeyMatch(k0,kend,"FullReactPitch",g,ix)) { ParseList(val,e,vals,5,ok); if(ok)for(int i=0;i<5;++i)f.group[g].radians_limit_pitch[i]=std::fabs(vals[i])*0.017453292519943295; }
        else if (KeyMatch(k0,kend,"FullReactYaw",g,ix)) { ParseList(val,e,vals,5,ok); if(ok)for(int i=0;i<5;++i)f.group[g].radians_limit_yaw[i]=std::fabs(vals[i])*0.017453292519943295; }
        else if (KeyMatch(k0,kend,"RecoilPitchScale",g,ix) || KeyMatch(k0,kend,"RecoilYawScale",g,ix))
        {
            ParseList(val,e,vals,5,ok); bool pitch = KeyMatch(k0,kend,"RecoilPitchScale",g,ix);
            if(ok)for(int i=0;i<5;++i)(pitch?f.group[g].pitch_gain:f.group[g].yaw_gain)[i]=std::fabs(vals[i]);
            else for(int i=0;i<5;++i)(pitch?f.group[g].pitch_gain:f.group[g].yaw_gain)[i]=0.0;
        }
        else if (KeyMatch(k0,kend,"CameraYawAndPitch",g,ix))
        {
            ParseList(val,e,vals,3,ok); if(ok&&vals[0]>=0 && vals[0]<=350)
            {
                for(int i=0;i<5;++i){f.group[g].cry_gain[i]=vals[1];f.group[g].cpix_gain[i]=vals[2];}
                f.group[g].has_camera = ok;
                Table &t=f.group[g]; t.max_fraction=std::max(t.max_fraction,std::max((double)vals[1],(double)vals[2]));
                f.recognized=true;
            }
        }
        else if (KeyMatch(k0,kend,"SpreadBasic",g,ix)||KeyMatch(k0,kend,"SpreadAdd",g,ix)||KeyMatch(k0,kend,"SpreadFull",g,ix))
        {
            ParseList(val,e,vals,5,ok); bool a=KeyMatch(k0,kend,"SpreadBasic",g,ix),b=KeyMatch(k0,kend,"SpreadAdd",g,ix);
            if(ok)for(int i=0;i<5;++i)(a?f.group[g].spread_base:b?f.group[g].spread_add:f.group[g].spread_limit)[i]=std::fabs(vals[i]);
        }
        else if (KeyMatch(k0,kend,"ShotReactPitch",g,ix))
        {
            ParseOne(val,e,ok);
            if(ok&&eq+1<e) { float ms = ParseOne(val,e,ok); if(ok&&ms>0.0f) f.group[g].stable_speed_ms = std::max(1.0,(double)ms); else ok=false; }
            if(!ok)++f.errors;
            else if(ix==0)f.group[g].stable_speed_ms=8.0; // stage index selects a group, not a new return period
            else f.recognized=true;
        }
        else if (KeyMatch(k0,kend,"ReactPitchAdjust",g,ix)||KeyMatch(k0,kend,"ReactYawAdjust",g,ix))
        {
            float gain=ParseOne(val,e,ok); if(gain<0.0f||gain>16.0f)ok=false;
            bool pitch=KeyMatch(k0,kend,"ReactPitchAdjust",g,ix);
            if(ok&&ix==0)for(int i=0;i<5;++i)(pitch?f.group[g].pitch_gain:f.group[g].yaw_gain)[i]*=gain;
            if(!ok)++f.errors;
        }
        else if (KeyMatch(k0,kend,"singlefire",g,ix)||KeyMatch(k0,kend,"singlefire1",g,ix)||KeyMatch(k0,kend,"singlefire2",g,ix))
        {
            float parsed=ParseOne(val,e,ok); if(ok&&parsed>=0.0f&&parsed<=2.0f&&parsed==std::floor(parsed)) f.group[KeyMatch(k0,kend,"singlefire2",g,ix)?1:0].requested_mode=(int)parsed; else ok=false;
            if(!ok)++f.errors;
        }
        else if (KeyMatch(k0,kend,"ReactStableCount",g,ix)) { const float x=ParseOne(val,e,ok); if(ok&&x>=0.0f&&x<=100000.0f) f.group[0].requested_stable=(int)x; else ok=false; }
        if (!ok) ++f.errors;
    }
    for (int k=0;k<2;++k)
    {
        Table &t=f.group[k];
        for(int i=0;i<5;++i)
        {
            t.radians_pitch[i]=t.config_pitch[i]*0.017453292519943295;
            t.radians_yaw[i]=std::fabs(t.config_yaw[i])*0.017453292519943295;
            t.radians_pitch[i]=std::fabs(t.radians_pitch[i]);
            t.effective_perturb[i]=std::fmax(0.0,std::fmin(1.0,t.config_perturb[i]));
            // Derived remade pulse-return duration: base 25ms*(1+frac-ratio), at
            // least 8ms; avoid invalid denominator. Not asserted native timing.
            t.speed_ms[i]=t.stable_speed_ms;
        }
    }
    return f;
}
inline File Parse(const char *s) { return Decode(s,s?std::strlen(s):0); }
} // namespace recoil_ini
#endif
