#ifndef WPN_RECOIL_H
#define WPN_RECOIL_H
// Portable recoil model for CSMoE. Source remake, NOT packed DLL native recovery.
// No engine ABI, I/O, random source, weapon name or host clock dependency.
// Units: radians and seconds. Target values are signed EYE OFFSETS; never copy
// them into v_angle or integrate them as mouse look. Camera is explicitly separate.
namespace recoil_math {

struct State
{
    double pitch = 0.0; // our vertical offset in neutral +up convention
    double yaw = 0.0;   // our signed offset in neutral +right convention
    double camera_pitch = 0.0; // display residual only, not part of aim
    double camera_yaw = 0.0;
    double recovery_speed = 0.0; // non-negative rad/s, 0 means stationary
    int shot = 0; // this input group's shot ordinal, resets on explicit reason
    bool burst = false; // whether the previous event belongs to the current fire group
};

struct Frame { double dt; double recovery_scale; }; // actual elapsed, user speed factor
struct Shot
{
    double pitch, yaw; // signed impulse rad, positive means +up/+right internally
    double max_pitch, max_yaw; // positive magnitude limits on this axis, rad
    double perturb; // 0..1 shape factor, applied only to the added impulse after first round
    double speed; // finite rad/s pulse restore; 0 = instant impulse
    double camera_pitch, camera_yaw; // separate camera-space impulses rad
    bool repeat; // true only if this is within the same input sequence
};

inline double Exp(double x) { return __builtin_exp(x); }
inline double Abs(double x) { return x < 0.0 ? -x : x; }
inline double Limit(double x, double bound) { return x > bound ? bound : (x < -bound ? -bound : x); }
inline bool Numeric(double x) { return x - x == 0.0; }

// Initialize only module state. Other code owns the base aim and input commands.
inline void Reset(State &s) { s = State{}; }

// Integrate the pulse magnitude (not a game timer or hit scan). dt is real time
// and never skipped tiny frames. The pulse direction may not reflect at zero.
// Separate camera relaxation does not feed back into the aim recovery.
inline void Update(State &s, const Frame &f)
{
    if (!Numeric(f.dt) || !Numeric(f.recovery_scale) || f.dt < 0.0 || f.recovery_scale < 0.0) return;
    const double elapsed = f.dt * f.recovery_scale; // non-negative seconds actually restored
    if (elapsed == 0.0 || !(s.recovery_speed > 0.0) || !Numeric(s.recovery_speed)) return;
    double travel = s.recovery_speed * elapsed;
    const double ap = Abs(s.pitch), ay = Abs(s.yaw);
    const double np = ap > travel ? ap - travel : 0.0;
    const double ny = ay > travel ? ay - travel : 0.0;
    s.pitch = s.pitch < 0.0 ? -np : np;
    s.yaw = s.yaw < 0.0 ? -ny : ny;
    if (np == 0.0 && ny == 0.0) s.recovery_speed = 0.0;
    // Only render path may consume the following values. Do not multiply yaw by
    // pitch, derive cross-axis angles, or apply these to the ballistic vector.
    const double decay = 1.0 - Exp(-8.0 * elapsed);
    s.camera_pitch += -s.camera_pitch * decay;
    s.camera_yaw += -s.camera_yaw * decay;
    if (Abs(s.camera_pitch) < 1e-12) s.camera_pitch = 0.0;
    if (Abs(s.camera_yaw) < 1e-12) s.camera_yaw = 0.0;
}

// Only successful shots trigger this. 'repeat' is explicit input group state;
// not an age heuristic and not m_iShotsFired from the old implementation. Shot
// direction and cap are independent axes. Camera gain is absent here by design.
inline void Fire(State &s, const Shot &a)
{
    if (!Numeric(a.pitch) || !Numeric(a.yaw) || !Numeric(a.perturb) || !Numeric(a.max_pitch) || !Numeric(a.max_yaw))
        return;
    const bool repeat = a.repeat && s.burst && s.shot > 0;
    const double q = repeat ? Limit(Abs(a.perturb), 1.0) : 1.0;
    const double cp = Limit(Abs(a.max_pitch), 3.141592653589793);
    const double cy = Limit(Abs(a.max_yaw), 3.141592653589793);
    s.pitch = Limit(s.pitch + a.pitch * q, cp);
    s.yaw = Limit(s.yaw + a.yaw * q, cy);
    if (a.speed > 0.0 && Numeric(a.speed)) s.recovery_speed = a.speed;
    else s.recovery_speed = 0.0;
    if (Numeric(a.camera_pitch)) s.camera_pitch += a.camera_pitch * q;
    if (Numeric(a.camera_yaw)) s.camera_yaw += a.camera_yaw * q;
    s.shot = repeat ? s.shot + 1 : 1;
    s.burst = a.repeat;
}

// Used at an explicit end-of-fire or non-shooting intervention. Clears only our
// offset, not the user's pitch nor the transient camera; a caller can retrigger
// or switch the native recoil source after clearing this module's contribution.
inline void BreakSequence(State &s) { s.burst = false; s.shot = 0; }
inline void Clear(State &s) { s = State{}; }
double SpreadAngle(double base, double extra, double cap, double accuracy, bool continuous, bool stable);
int PickSide(int left, int right, int other, double sample);
} // namespace recoil_math
#endif
