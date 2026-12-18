#ifndef WPN_RECOIL_HOST_H
#define WPN_RECOIL_HOST_H
// Engine-independent, deterministic remake of the server / prediction shot state.
// This is not recovered Compete-King machine code. The engine adapter must keep
// a stable integer clock + usercmd index; real elapsed time can arrive in variable
// increments because every shot is a discrete transition.
#include "wpn_recoil.h"
#include "wpn_recoil_config.h"
#include <cmath>

namespace recoil_host {
struct Stamp
{
    unsigned int epoch, shot;
    float pitch, yaw; // authoritative recoil-only offsets, radians
    Stamp(unsigned int e = 0, unsigned int s = 0, float p = 0.0f, float y = 0.0f): epoch(e), shot(s), pitch(p), yaw(y) {}
};
inline bool SameOffset(const Stamp &a, const Stamp &b) { return a.epoch == b.epoch && a.shot == b.shot && a.pitch == b.pitch && a.yaw == b.yaw; }
inline bool Usable(const recoil_ini::Table &t)
{
    if (!(t.pitch_gain[0] > 0.0 && t.pitch_gain[0] <= 16.0 && t.yaw_gain[0] > 0.0 && t.yaw_gain[0] <= 16.0)) return false;
    if (!(t.cpix_gain[0] >= 0.0 && t.cpix_gain[0] <= 8.0 && t.cry_gain[0] >= 0.0 && t.cry_gain[0] <= 8.0)) return false;
    for (int i = 0; i < 5; ++i)
        if (!std::isfinite(t.config_pitch[i]) || !std::isfinite(t.config_yaw[i]) || !std::isfinite(t.effective_perturb[i])) return false;
    return true;
}
inline int PickGroup(const recoil_ini::File &f)
{
    if (f.recognized && f.errors == 0 && f.group[0].requested_mode == 0 && Usable(f.group[0])) return 0;
    return -1;
}

struct Controller
{
    recoil_math::State state{};
    recoil_ini::File file{};
    unsigned int epoch = 0, shot = 0;
    int group = -1;
    bool loaded = false, await_release = false, has_applied = false;
    unsigned int stable = 0;
    Stamp applied{};
    float max_pitch = 0.0f, max_yaw = 0.0f; // chain-scoped safety limit (remake)
    float sample_time = 0.0f;
    unsigned int sample_serial = 0, camera_version = 0;
    unsigned int release_serial = 0;
    // Restart for reload/deploy/round/respawn/switch. Clients extrapolate from the
    // resulting owned state, not from a fictitious shot count after the reset.
    bool Restart() { recoil_math::Clear(state); await_release = false; stable = 0; max_pitch = max_yaw = 0.0f; ++shot; ++camera_version; ++release_serial; return true; }
    void Unload() { Restart(); file = recoil_ini::File{}; loaded = false; group = -1; epoch = 0; }
    bool Accept(const char *text, size_t bytes, unsigned int generation)
    {
        file = recoil_ini::Decode(text, bytes);
        group = PickGroup(file);
        loaded = group >= 0;
        epoch = loaded ? generation : 0;
        shot = 0; await_release = false; has_applied = false; stable = 0; applied = Stamp{};
        sample_serial = 0; sample_time = 0.0f; state = {}; max_pitch = max_yaw = 0.0f; ++camera_version;
        return loaded;
    }
    const recoil_ini::Table *table() const { return loaded && group >= 0 ? &file.group[group] : nullptr; }
    // Advance by actual delta time on server or prediction. Check the command
    // serial, not the render frame count. Disable toggles do not zero their state.
    bool Advance(float dt)
    {
        if (!table() || !std::isfinite(dt) || !(dt > 0.0f) || dt > 0.25f) return false;
        recoil_math::Update(state, {dt, 1.0});
        return true;
    }
    // The M4A1 function calls this ONLY where the bullet is actually consumed.
    // The original path is still authoritative for the timing and all effects.
    bool Fire(bool on_ground, bool held, bool reloading, int weapon, int ammo, float accuracy)
    {
        const recoil_ini::Table *t = table();
        if (!t || reloading || weapon != 22 || ammo != 2 || !std::isfinite(accuracy) || accuracy <= 0.0f) return false;
        // A release prevents a later hold from being classified as a current sweep.
        // await_release is set on a non-shooting input, so no wall-time guess is needed.
        if (!held && !await_release) { state.burst = false; state.shot = 0; ++release_serial; }
        const bool continuation = held && state.burst && !await_release && state.shot > 0 && t->requested_mode == 0;
        await_release = !held;
        unsigned int lane = continuation ? (state.shot <= 4 ? state.shot - 1 : 4) : 0;
        recoil_ini::Table &q = file.group[group];
        float sign = on_ground ? 1.0f : -1.0f;
        // Five indexing entries in the imported group format; outside five use the
        // last selector. Camera is computed locally at render time, never punched
        // into the player aim or mixed with the projectile's roll/spread.
        if (!continuation) max_pitch = max_yaw = 0.0f;
        max_pitch = std::fmax(max_pitch, std::fabs(static_cast<float>(q.radians_limit_pitch[lane])));
        max_yaw = std::fmax(max_yaw, std::fabs(static_cast<float>(q.radians_limit_yaw[lane])));
        recoil_math::Shot s{sign * std::fabs(q.radians_pitch[lane]) * q.pitch_gain[lane],
                           sign * std::fabs(q.radians_yaw[lane]) * q.yaw_gain[lane],
                           max_pitch, max_yaw,
                           q.effective_perturb[lane],
                           q.stable_speed_ms > 0.0 ? 1.0 / q.stable_speed_ms : 0.0,
                           sign * std::fabs(q.radians_pitch[lane]) * q.pitch_gain[lane] * q.cpix_gain[lane],
                           sign * std::fabs(q.radians_yaw[lane]) * q.yaw_gain[lane] * q.cry_gain[lane],
                           continuation};
        const float cap_p = max_pitch, cap_y = max_yaw, v_p = state.pitch, v_y = state.yaw;
        recoil_math::Fire(state, s);
        if (std::fabs(state.pitch) > cap_p) state.pitch = state.pitch < 0.0f ? -cap_p : cap_p;
        if (std::fabs(state.yaw) > cap_y) state.yaw = state.yaw < 0.0f ? -cap_y : cap_y;
        (void)v_p; (void)v_y;
        state.camera_pitch = state.camera_yaw = 0.0; // camera is a separate render path, not an aim impulse
        // Remember the maximum of the current chain, not only the newly selected band.
        // A change of phase must never shrink an already earned offset.
        ++shot; stable = lane + 1; state.shot = stable;
        return true;
    }
    Stamp Due() const { return Stamp(epoch, shot, static_cast<float>(state.pitch), static_cast<float>(state.yaw)); }
    bool Publish()
    {
        if (!loaded && epoch == 0) return false;
        const Stamp d = Due();
        if (epoch == 0 || (has_applied && SameOffset(d, applied))) return false;
        applied = d; has_applied = true;
        return true;
    }
};

struct View
{
    recoil_ini::Table camera{};
    double pitch = 0.0, yaw = 0.0;
    bool has_camera = false;
    Stamp published{};
    bool fresh = false;
    const recoil_ini::Table *SetCamera(const recoil_ini::Table &t)
    {
        if (!Usable(t)) return nullptr;
        camera = t; camera.cry_gain[0] = t.cry_gain[0] * 0.28;
        camera.cpix_gain[0] = t.cpix_gain[0] * 0.28;
        has_camera = true;
        return &camera;
    }
    void Reset() { *this = View{}; }
    // Display only. The aim already carries the authoritative recoil; camera
    // response is something different. This bridge does not claim original CF.
    bool Accept(const Stamp &s, bool enabled)
    {
        if (!enabled || !s.epoch || !std::isfinite(s.pitch) || !std::isfinite(s.yaw)) return false;
        if (published.epoch != s.epoch || published.shot != s.shot)
        {
            if (published.epoch == s.epoch)
            {
                // One corrective additive kick, not a continuous global integrator.
                // A server sample changes only presentation; old recoil is never
                // recomputed on accept (which would double-count).
                const float dp = s.pitch - published.pitch, dy = s.yaw - published.yaw;
                AddVisual(dp * 0.20, dy * 0.20);
            }
            else { pitch = yaw = 0.0; }
        }
        published = s; fresh = true; return true;
    }
    double CorrectionPitch() const { return std::isfinite(pitch) ? std::fmax(-0.22,std::fmin(0.22, pitch - eye.pitch)) : 0.0; }
    double CorrectionYaw() const { return std::isfinite(yaw) ? std::fmax(-0.18,std::fmin(0.18, yaw - eye.yaw)) : 0.0; }
    void StoreEye(double p, double y)
    {
        if (std::isfinite(p) && std::isfinite(y)) eye = {p, y};
    }
    struct Eye { double pitch = 0.0, yaw = 0.0; } eye{};
    void DecayFor(double dt)
    {
        const double current_pitch = pitch, current_yaw = yaw;
        Advance(static_cast<float>(dt)); // predict the same camera bridge as the server on this sample
        if (std::isfinite(pitch)) pitch = current_pitch + (pitch - current_pitch) * 0.45;
        if (std::isfinite(yaw)) yaw = current_yaw + (yaw - current_yaw) * 0.45;
    }
    void Advance(float dt)
    {
        if (!has_camera || !std::isfinite(dt) || !(dt > 0.0f) || dt > 0.25f) return;
        recoil_math::State c{}; c.camera_pitch = pitch; c.camera_yaw = yaw;
        recoil_math::Update(c, {dt, 1.0}); pitch = c.camera_pitch; yaw = c.camera_yaw;
    }
    void AddVisual(double pitch_delta, double yaw_delta)
    {
        if (!has_camera) return;
        const double limit_p = 0.30, limit_y = 0.25; // bounded additive feedback; base look stays free
        pitch = std::fmax(-limit_p, std::fmin(limit_p, pitch + pitch_delta));
        yaw = std::fmax(-limit_y, std::fmin(limit_y, yaw + yaw_delta));
    }
};
} // namespace recoil_host
#endif
