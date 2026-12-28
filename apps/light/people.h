// Island's people in real light: seven characters as signed distance functions.
// Five villagers, Kiko the red parrot, and the player. Each is given in its own space:
// origin on the ground in the middle, front towards +z, metres. Adults are about 1.6 to 1.85 m,
// Kiko is about 0.5 m. Stylised like stop-motion puppets: big heads and hands, matte cloth,
// wet eyes and a tiny catchlight. person_distance is the distance; person_surface returns
// the material at a point. Pose is filled by people_pose.h on the CPU or by the game.
// Cost: estimate about 500 to 900 instructions for one person_distance call (no stack, no calls);
// person_surface is called once per hit, estimate about 700 instructions. Run check_chip.sh for
// the exact count on the chip; podman was not present in the build container.
#pragma once
#include "gpuc.h"

enum PersonWho { PERSON_MIRA = 0, PERSON_OTTO, PERSON_BEA, PERSON_STEN, PERSON_PIP, PERSON_KIKO, PERSON_YOU, PEOPLE_COUNT };
enum PersonGesture { PERSON_GESTURE_NONE = 0, PERSON_GESTURE_WAVE, PERSON_GESTURE_POINT, PERSON_GESTURE_OFFER,
                     PERSON_GESTURE_HOLD, PERSON_GESTURE_HIPS, PERSON_GESTURES };
// q.feel uses the values of enum Feel in apps/island/relay.h:
// 0 calm, 1 happy, 2 angry, 3 sad, 4 afraid, 5 surprised.

typedef struct Pose {
    float phase;      // walk phase, radians. One full turn (2 pi) is two steps.
    float speed;      // forward speed, metres a second. Negative walks backwards.
    float yaw;        // head turn, radians. Positive turns the face towards +x.
    float pitch;      // head nod, radians. Positive looks up.
    float blink;      // 0 open, 1 shut.
    float mouth;      // 0 closed, 1 wide open (speech).
    int feel;         // 0 calm, 1 happy, 2 angry, 3 sad, 4 afraid, 5 surprised.
    int gesture;      // enum PersonGesture.
    float arm;        // 0 none to 1 full arm gesture.
    float t;          // seconds, for breathing, cloth sway and wing flutter.
    float eye_yaw;    // eye turn within the sockets, radians. 0 looks straight ahead.
    float eye_pitch;  // eye lookup within the sockets, radians.
} Pose;

// ---- Island palette in linear light (apps/island/art.h, converted from sRGB) ----
#define P_RGB_n 0.00439f, 0.01370f, 0.01096f
#define P_RGB_l 0.00857f, 0.03190f, 0.02416f
#define P_RGB_m 0.01370f, 0.05613f, 0.04092f
#define P_RGB_c 0.90466f, 0.83880f, 0.69387f
#define P_RGB_s 0.27468f, 0.42327f, 0.34670f
#define P_RGB_o 1.00000f, 0.25818f, 0.04667f
#define P_RGB_b 0.19462f, 0.08438f, 0.03689f
#define P_RGB_d 0.09531f, 0.03955f, 0.01600f
#define P_RGB_g 0.04971f, 0.38133f, 0.14703f
#define P_RGB_R 0.76052f, 0.04667f, 0.03955f
#define P_RGB_r 0.39157f, 0.02315f, 0.02956f
#define P_RGB_y 1.00000f, 0.55834f, 0.04231f
#define P_RGB_u 0.02843f, 0.18782f, 0.57758f
#define P_RGB_w 0.68669f, 0.61050f, 0.45641f
#define P_RGB_q 0.58408f, 0.11444f, 0.01298f
#define P_RGB_F 0.10462f, 0.14703f, 0.13287f
#define P_RGB_G 0.10224f, 0.35153f, 0.08650f
#define P_RGB_H 0.17465f, 0.45079f, 0.09084f
#define P_RGB_D 0.02519f, 0.14413f, 0.08022f
#define P_RGB_a 0.01681f, 0.10462f, 0.19462f
#define P_RGB_A 0.02843f, 0.17465f, 0.28315f
#define P_RGB_f 0.52100f, 0.76815f, 0.70110f
#define P_RGB_S 0.78354f, 0.58408f, 0.25818f
#define P_RGB_t 0.32314f, 0.36625f, 0.33245f
#define P_RGB_v 0.13843f, 0.16827f, 0.15896f
#define P_RGB_k 0.80695f, 0.45641f, 0.25415f
#define P_RGB_j 0.46208f, 0.19462f, 0.08438f
#define P_RGB_i 0.04374f, 0.15593f, 0.29177f
#define P_RGB_p 0.26225f, 0.10224f, 0.34191f
#define P_RGB_I 0.13014f, 0.31855f, 0.50888f
#define P_RGB_J 0.85499f, 0.32778f, 0.06848f
#define P_RGB_K 0.65837f, 0.10224f, 0.07227f
#define P_RGB_O 0.26225f, 0.33245f, 0.30947f
#define P_RGB_V 0.44520f, 0.37124f, 0.27468f
#define P_RGB_X 0.85499f, 0.78354f, 0.61721f
#define P_RGB_Z 0.26225f, 0.07036f, 0.01444f
#define P_RGB_e 0.83077f, 0.29177f, 0.38133f
#define P_RGB_Y 1.00000f, 0.67954f, 0.14413f

#define P_TWO_PI 6.28318530718f

// ---- Small signed distance primitives ----
FN float p_sd_sphere(float3 p, float3 c, float r) { return length3(p - c) - r; }
FN float p_sd_ell(float3 p, float3 c, float3 r)
{
    const float3 q = f3((p.x - c.x) / r.x, (p.y - c.y) / r.y, (p.z - c.z) / r.z);
    const float m = g_min(r.x, g_min(r.y, r.z));
    return (length3(q) - 1.0f) * m;  // conservative: never overestimates
}
FN float p_sd_box(float3 p, float3 c, float3 h, float r)
{
    const float3 q = f3(g_abs(p.x - c.x) - h.x, g_abs(p.y - c.y) - h.y, g_abs(p.z - c.z) - h.z);
    const float3 o = max3(q, 0.0f);
    return length3(o) + g_min(g_max(q.x, g_max(q.y, q.z)), 0.0f) - r;
}
FN float p_sd_capsule(float3 p, float3 a, float3 b, float r)
{
    const float3 pa = p - a, ba = b - a;
    const float h = g_sat(dot3(pa, ba) / g_max(dot3(ba, ba), 1e-8f));
    return length3(pa - ba * h) - r;
}
FN float p_sd_ring(float3 p, float3 c, float R, float r)
{
    const float dx = p.x - c.x, dy = p.y - c.y;
    const float rr = g_sqrt(dx * dx + dy * dy) - R;
    const float dz = p.z - c.z;
    return g_sqrt(rr * rr + dz * dz) - r;
}
FN float3 p_rot_y_inv(float3 p, float a)
{
    const float c = g_cos(a), s = g_sin(a);
    return f3(c * p.x - s * p.z, p.y, s * p.x + c * p.z);
}


// ---- Materials ----
FN Surface p_mat(float3 c, float rough, float wet, float glow)
{
    Surface s;
    s.color = c;
    s.rough = rough;
    s.wet = wet;
    s.glow = glow;
    return s;
}

// ---- Rig: proportions and gait, in canonical adult metres ----
FN float p_scale(int who)
{
    if (who == PERSON_MIRA) return 0.97f;
    if (who == PERSON_OTTO) return 0.95f;
    if (who == PERSON_BEA) return 0.91f;
    if (who == PERSON_STEN) return 1.03f;
    if (who == PERSON_PIP) return 0.88f;
    return 1.00f;
}
FN float p_width(int who)
{
    if (who == PERSON_OTTO) return 1.16f;
    if (who == PERSON_PIP) return 0.88f;
    if (who == PERSON_BEA) return 1.02f;
    if (who == PERSON_MIRA) return 0.94f;
    return 1.00f;
}
FN float3 p_skin(int who)
{
    if (who == PERSON_OTTO || who == PERSON_PIP) return f3(P_RGB_j);
    return f3(P_RGB_k);
}
FN float3 p_hair_color(int who)
{
    if (who == PERSON_OTTO) return f3(P_RGB_q);
    if (who == PERSON_BEA) return f3(P_RGB_F);
    if (who == PERSON_STEN) return f3(P_RGB_w);
    if (who == PERSON_PIP) return f3(P_RGB_b);
    return f3(P_RGB_d);
}
FN float3 p_iris_color(int who)
{
    if (who == PERSON_OTTO) return f3(0.075f, 0.095f, 0.055f);
    if (who == PERSON_BEA) return f3(0.045f, 0.095f, 0.130f);
    if (who == PERSON_STEN) return f3(0.110f, 0.135f, 0.145f);
    if (who == PERSON_PIP) return f3(0.140f, 0.080f, 0.030f);
    if (who == PERSON_MIRA) return f3(0.095f, 0.045f, 0.020f);
    return f3(0.070f, 0.040f, 0.020f);
}
FN float p_walk_amt(const Pose q) { return g_smooth(0.02f, 0.30f, g_abs(q.speed)); }
FN float p_step_len(const Pose q) { return 0.42f + 0.30f * g_min(g_abs(q.speed), 1.8f); }
FN float p_bob(const Pose q)
{
    return 0.013f * p_walk_amt(q) * g_abs(g_sin(q.phase * 2.0f)) + 0.0035f * g_sin(q.t * 1.6f);
}
FN float p_zlean(const Pose q) { return 0.070f * g_clamp(q.speed, -1.6f, 1.6f); }
FN float3 p_head_local_at(float3 p, const Pose q, float bob, float zl)
{
    const float3 pivot = f3(0.0f, 1.47f + bob, zl);
    const float3 a = p_rot_y_inv(p - pivot, q.yaw);
    const float c = g_cos(q.pitch), s = g_sin(q.pitch);
    return f3(a.x, c * a.y - s * a.z, s * a.y + c * a.z);
}
FN float3 p_head_local(float3 p, Pose q) { return p_head_local_at(p, q, p_bob(q), p_zlean(q)); }
FN float p_foot_turn(const Pose q, int side)
{
    return g_fract(q.phase * 0.159154943f + (side ? 0.5f : 0.0f));
}
FN float p_foot_z_at(float turn, float amp)
{
    if (turn < 0.5f) return amp * (1.0f - 4.0f * turn);
    return amp * (-1.0f + 4.0f * (turn - 0.5f));
}
FN float p_foot_lift_at(float turn, float walk)
{
    if (turn <= 0.5f) return 0.0f;
    return 0.085f * walk * g_sin((turn - 0.5f) * P_TWO_PI);
}
FN float3 p_foot_center_at(float turn, int side, float w, float zl, float walk, float amp)
{
    const float sx = side ? -1.0f : 1.0f;
    return f3(sx * 0.105f * w, 0.060f + p_foot_lift_at(turn, walk), zl * 0.25f + p_foot_z_at(turn, amp) + 0.035f);
}
FN float3 p_ankle_at(float3 f) { return f3(f.x, f.y + 0.045f, f.z - 0.025f); }
FN float3 p_hip_at(float bob, float zl, int side, float w)
{
    const float sx = side ? -1.0f : 1.0f;
    return f3(sx * 0.085f * w, 0.88f + bob, zl * 0.35f);
}
FN float3 p_knee_at(float3 hip, float3 ankle, float walk, float w)
{
    return (hip + ankle) * 0.5f + f3(0.0f, 0.0f, (0.035f + 0.020f * walk) * w);
}
FN float3 p_shoulder_at(float bob, float zl, int side, float w)
{
    const float sx = side ? -1.0f : 1.0f;
    return f3(sx * 0.175f * w, 1.38f + bob, zl * 0.85f);
}
FN float3 p_hand_target_at(int side, int who, const Pose q, float w, float bob, float zl, float walk, float cph)
{
    const float sx = side ? -1.0f : 1.0f;
    (void)who;
    float x = sx * (0.175f * w + 0.040f * w);
    float y = 0.90f + bob + 0.012f * g_sin(q.t * 1.5f + (side ? 1.7f : 0.0f));
    float z = zl + 0.030f - sx * 0.170f * walk * cph;
    y += 0.025f * walk * g_abs(cph);
    if (q.feel == 1) { x += sx * 0.045f * w; y += 0.105f; z += 0.025f; }
    else if (q.feel == 2) { x += sx * 0.040f * w; y += 0.02f; z -= 0.015f; }
    else if (q.feel == 3) { x -= sx * 0.025f * w; y -= 0.015f; z += 0.03f; }
    else if (q.feel == 4) { x = sx * 0.105f * w; y = 1.21f + bob; z = zl + 0.20f; }
    else if (q.feel == 5) { x += sx * 0.10f * w; y += 0.14f; z += 0.06f; }
    const float g = g_sat(q.arm);
    if (g > 0.0f && q.gesture != 0) {
        float gx = x, gy = y, gz = z;
        int use = 0;
        if (q.gesture == 1) {
            if (side == 1) {
                use = 1;
                const float wv = g_sin(q.t * 8.5f);
                gx = -0.330f * w + 0.085f * wv;
                gy = 1.76f + bob + 0.025f * wv;
                gz = zl + 0.06f;
            }
        } else if (q.gesture == 2) {
            if (side == 1) { use = 1; gx = -0.265f * w; gy = 1.30f + bob; gz = zl + 0.42f; }
        } else if (q.gesture == 3) {
            use = 1; gx = sx * 0.215f * w; gy = 1.24f + bob; gz = zl + 0.22f;
        } else if (q.gesture == 4) {
            use = 1; gx = sx * 0.075f * w; gy = 1.13f + bob; gz = zl + 0.25f;
        } else if (q.gesture == 5) {
            use = 1; gx = sx * 0.215f * w; gy = 1.02f + bob; gz = zl + 0.01f;
        }
        if (use) { x = g_mix(x, gx, g); y = g_mix(y, gy, g); z = g_mix(z, gz, g); }
    }
    return f3(x, y, z);
}
FN float3 p_elbow_at(float3 S, float3 H, int side, float w)
{
    const float sx = side ? -1.0f : 1.0f;
    const float3 m = (S + H) * 0.5f;
    return f3(m.x + sx * 0.055f * w, m.y - 0.015f, m.z - 0.045f);
}
FN float p_foot_u(const Pose q, int side) { return p_foot_turn(q, side); }
FN float p_foot_z(const Pose q, int side)
{
    return p_foot_z_at(p_foot_turn(q, side), 0.5f * p_step_len(q) * p_walk_amt(q));
}
FN float p_foot_lift(const Pose q, int side)
{
    return p_foot_lift_at(p_foot_turn(q, side), p_walk_amt(q));
}
FN float3 p_foot_center(const Pose q, int side, float w)
{
    return p_foot_center_at(p_foot_turn(q, side), side, w, p_zlean(q), p_walk_amt(q), 0.5f * p_step_len(q) * p_walk_amt(q));
}
FN float3 p_ankle(const Pose q, int side, float w) { return p_ankle_at(p_foot_center(q, side, w)); }
FN float3 p_hip(const Pose q, int side, float w) { return p_hip_at(p_bob(q), p_zlean(q), side, w); }
FN float3 p_knee(const Pose q, int side, float w)
{
    return p_knee_at(p_hip(q, side, w), p_ankle(q, side, w), p_walk_amt(q), w);
}
FN float3 p_shoulder(const Pose q, int side, float w) { return p_shoulder_at(p_bob(q), p_zlean(q), side, w); }
FN float3 p_hand_target(int side, int who, const Pose q, float w)
{
    return p_hand_target_at(side, who, q, w, p_bob(q), p_zlean(q), p_walk_amt(q), g_cos(q.phase));
}
FN float3 p_elbow(const Pose q, int side, int who, float w)
{
    return p_elbow_at(p_shoulder(q, side, w), p_hand_target(side, who, q, w), side, w);
}

// ---- Body parts (canonical space) ----
FN float p_pelvis_d(float3 p, const Pose q, float w)
{
    const float3 c = f3(0.0f, 0.90f + p_bob(q) * 0.5f, p_zlean(q) * 0.30f);
    return p_sd_ell(p, c, f3(0.140f * w, 0.100f, 0.100f * w));
}
FN float p_torso_d(float3 p, const Pose q, float w)
{
    const float bob = p_bob(q), zl = p_zlean(q);
    const float d = p_sd_ell(p, f3(0.0f, 1.17f + bob, zl * 0.70f), f3(0.150f * w, 0.230f, 0.110f * w));
    const float sh = p_sd_ell(p, f3(0.0f, 1.345f + bob, zl * 0.83f), f3(0.195f * w, 0.080f, 0.105f * w));
    return g_min(d, sh);
}
FN float p_neck_d(float3 p, const Pose q, float w)
{
    const float3 a = f3(0.0f, 1.40f + p_bob(q), p_zlean(q) * 0.80f);
    const float3 b = f3(0.0f, 1.49f + p_bob(q), p_zlean(q) * 0.90f);
    return p_sd_capsule(p, a, b, 0.048f * w);
}
FN float p_boot_d(float3 p, int side, const Pose q, float w)
{
    const float3 c = p_foot_center(q, side, w);
    return p_sd_box(p, c, f3(0.047f * w, 0.030f, 0.072f * w), 0.024f * w);
}
FN float p_leg_upper_d(float3 p, int side, const Pose q, float w)
{
    return p_sd_capsule(p, p_hip(q, side, w), p_knee(q, side, w), 0.062f * w);
}
FN float p_leg_lower_d(float3 p, int side, const Pose q, float w)
{
    return p_sd_capsule(p, p_knee(q, side, w), p_ankle(q, side, w), 0.052f * w);
}
FN float p_arm_upper_d(float3 p, int side, int who, const Pose q, float w)
{
    return p_sd_capsule(p, p_shoulder(q, side, w), p_elbow(q, side, who, w), 0.055f * w);
}
FN float p_arm_lower_d(float3 p, int side, int who, const Pose q, float w)
{
    return p_sd_capsule(p, p_elbow(q, side, who, w), p_hand_target(side, who, q, w), 0.045f * w);
}
FN float p_hand_d(float3 p, int side, int who, const Pose q, float w)
{
    const float sx = side ? -1.0f : 1.0f;
    const float3 H = p_hand_target(side, who, q, w);
    const float d = p_sd_ell(p, H, f3(0.048f * w, 0.056f * w, 0.044f * w));
    const float3 T = H + f3(-sx * 0.032f * w, 0.022f * w, 0.032f * w);
    return g_min(d, p_sd_ell(p, T, f3(0.022f * w, 0.030f * w, 0.022f * w)));
}

// Extra clothing per character (canonical space).
FN float p_mira_scarf_d(float3 p, const Pose q, float w, float bob, float zl)
{
    float d = p_sd_ell(p, f3(0.0f, 1.42f + bob, zl * 0.85f + 0.005f * w), f3(0.112f * w, 0.055f, 0.104f * w));
    d = g_min(d, p_sd_sphere(p, f3(0.085f * w, 1.39f + bob, zl * 0.85f + 0.075f * w), 0.044f * w));
    const float sway = g_sin(q.t * 2.3f) * 0.018f + g_clamp(q.speed, -1.5f, 1.5f) * 0.035f;
    const float3 a = f3(0.085f * w, 1.39f + bob, zl * 0.85f + 0.02f);
    const float3 b = f3(0.170f * w + sway, 1.07f + bob + 0.012f * g_sin(q.t * 3.2f), 0.015f * w - 0.075f);
    d = g_min(d, p_sd_capsule(p, a, b, 0.031f * w));
    const float3 a2 = f3(0.060f * w, 1.38f + bob, zl * 0.85f + 0.035f);
    const float3 b2 = f3(0.035f * w - sway * 0.8f, 1.11f + bob + 0.010f * g_sin(q.t * 2.7f + 1.0f), -0.085f);
    return g_min(d, p_sd_capsule(p, a2, b2, 0.026f * w));
}
FN float p_mira_coat_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    const float3 c = f3(0.0f, 0.97f + bob * 0.4f, zl * 0.35f);
    return p_sd_box(p, c, f3(0.120f * w, 0.155f, 0.078f * w), 0.078f * w);
}
FN float p_otto_apron_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    float d = p_sd_box(p, f3(0.0f, 1.06f + bob, zl * 0.60f + 0.075f * w), f3(0.115f * w, 0.200f, 0.032f), 0.025f);
    for (int s = 0; s < 2; s++) {
        const float sx = s ? -1.0f : 1.0f;
        const float3 a = f3(sx * 0.092f * w, 1.30f + bob, zl * 0.68f + 0.068f * w);
        const float3 b = f3(sx * 0.080f * w, 1.41f + bob, zl * 0.82f + 0.010f);
        d = g_min(d, p_sd_capsule(p, a, b, 0.015f));
    }
    return d;
}
FN float p_bea_skirt_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    const float3 c = f3(0.0f, 0.75f + bob * 0.35f, zl * 0.25f);
    return p_sd_box(p, c, f3(0.100f * w, 0.155f, 0.068f * w), 0.098f * w);
}
FN float p_bea_apron_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    const float z = zl * 0.30f + 0.146f * w;
    float d = p_sd_box(p, f3(0.0f, 0.79f + bob * 0.35f, z), f3(0.076f * w, 0.150f, 0.018f), 0.018f);
    d = g_min(d, p_sd_box(p, f3(0.0f, 0.735f + bob * 0.35f, z + 0.024f), f3(0.048f * w, 0.034f, 0.009f), 0.010f));
    return d;
}
FN float p_sten_coat_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    const float3 c = f3(0.0f, 0.97f + bob * 0.6f, zl * 0.45f);
    float d = p_sd_box(p, c, f3(0.130f * w, 0.250f, 0.085f * w), 0.082f * w);
    d = g_min(d, p_sd_ell(p, f3(0.0f, 1.36f + bob, zl * 0.82f), f3(0.190f * w, 0.060f, 0.118f * w)));
    return d;
}
FN float p_sten_buttons_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    float d = 1e9f;
    for (int i = 0; i < 4; i++) {
        const float y = 1.27f - 0.105f * (float)i + bob;
        const float z = zl * 0.50f + 0.160f * w;
        d = g_min(d, p_sd_sphere(p, f3(0.045f * w, y, z), 0.017f * w));
    }
    return d;
}
FN float p_pip_belt_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    float d = p_sd_box(p, f3(0.0f, 1.020f + bob, zl * 0.50f), f3(0.094f * w, 0.022f, 0.068f * w), 0.018f);
    d = g_min(d, p_sd_box(p, f3(0.0f, 1.020f + bob, zl * 0.50f + 0.100f * w), f3(0.026f, 0.024f, 0.010f), 0.008f));
    return d;
}
FN float p_you_coat_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    const float3 c = f3(0.0f, 1.03f + bob * 0.7f, zl * 0.50f);
    return p_sd_box(p, c, f3(0.120f * w, 0.190f, 0.078f * w), 0.078f * w);
}
FN float p_you_strap_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    const float3 a = f3(0.112f * w, 1.35f + bob, zl * 0.78f + 0.105f * w);
    const float3 b = f3(-0.130f * w, 1.03f + bob * 0.6f, zl * 0.50f + 0.155f * w);
    return p_sd_capsule(p, a, b, 0.016f);
}
FN float p_you_bag_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    const float3 c = f3(-0.165f * w, 1.00f + bob * 0.5f, zl * 0.40f + 0.020f);
    float d = p_sd_box(p, c, f3(0.060f * w, 0.078f, 0.036f), 0.022f);
    d = g_min(d, p_sd_box(p, c + f3(0.0f, 0.030f, 0.045f), f3(0.056f * w, 0.030f, 0.012f), 0.010f));
    return d;
}
FN float p_you_placket_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    const float3 a = f3(0.0f, 1.28f + bob, zl * 0.65f + 0.140f * w);
    const float3 b = f3(0.0f, 0.86f + bob * 0.5f, zl * 0.42f + 0.148f * w);
    return p_sd_capsule(p, a, b, 0.012f);
}
FN float p_you_toggles_d(float3 p, const Pose q, float w, float bob, float zl)
{
    (void)q;
    float d = 1e9f;
    for (int i = 0; i < 3; i++) {
        const float f = (float)i * 0.5f;
        const float y = g_mix(1.24f, 0.95f, f) + bob;
        const float z = g_mix(zl * 0.65f + 0.140f * w, zl * 0.42f + 0.148f * w, f) + 0.010f;
        d = g_min(d, p_sd_sphere(p, f3(0.0f, y, z), 0.017f * w));
    }
    return d;
}

// ---- Head parts (head-local coordinates: pivot at origin) ----
FN float p_face_z(float x, float y)
{
    const float dx = x / 0.105f, dy = (y - 0.140f) / 0.120f;
    return 0.010f + 0.105f * g_sqrt(g_max(1.0f - dx * dx - dy * dy, 0.02f));
}
FN float p_head_skin_d(float3 h) { return p_sd_ell(h, f3(0.0f, 0.140f, 0.010f), f3(0.105f, 0.120f, 0.105f)); }
FN float p_ear_d(float3 h, int side)
{
    const float sx = side ? -1.0f : 1.0f;
    return p_sd_ell(h, f3(sx * 0.104f, 0.142f, 0.004f), f3(0.018f, 0.030f, 0.020f));
}
FN float p_nose_d(float3 h)
{
    float d = p_sd_capsule(h, f3(0.0f, 0.146f, 0.098f), f3(0.0f, 0.114f, 0.122f), 0.012f);
    d = g_min(d, p_sd_ell(h, f3(0.0f, 0.108f, 0.124f), f3(0.021f, 0.020f, 0.022f)));
    return d;
}
FN float p_eye_white_d(float3 h, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float ry = 0.0025f + 0.0165f * (1.0f - 0.85f * g_sat(q.blink));
    return p_sd_ell(h, f3(sx * 0.043f, 0.153f, 0.103f), f3(0.0195f, ry, 0.017f));
}
FN float p_iris_d(float3 h, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float ix = sx * 0.043f + 0.011f * g_sin(g_clamp(q.eye_yaw, -0.45f, 0.45f));
    const float iy = 0.153f + 0.008f * g_sin(g_clamp(q.eye_pitch, -0.35f, 0.35f));
    const float rz = 0.006f * (1.0f - 0.65f * g_sat(q.blink));
    return p_sd_ell(h, f3(ix, iy, 0.1205f), f3(0.0108f, 0.0108f, rz));
}
FN float p_spark_d(float3 h, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float ix = sx * 0.043f + 0.011f * g_sin(g_clamp(q.eye_yaw, -0.45f, 0.45f));
    const float iy = 0.153f + 0.008f * g_sin(g_clamp(q.eye_pitch, -0.35f, 0.35f));
    return p_sd_ell(h, f3(ix - 0.0038f, iy + 0.0042f, 0.1260f), f3(0.0052f, 0.0052f, 0.0052f));
}
FN float p_eyelid_d(float3 h, int side, const Pose q)
{
    (void)q;
    const float sx = side ? -1.0f : 1.0f;
    const float y = 0.153f + 0.002f;
    return p_sd_capsule(h, f3(sx * 0.025f, y, 0.115f), f3(sx * 0.062f, y, 0.106f), 0.0042f);
}
FN float p_brow_d(float3 h, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float x0 = sx * 0.018f, x1 = sx * 0.071f;
    float y0 = 0.184f, y1 = 0.187f;
    if (q.feel == 1) { y0 = 0.192f; y1 = 0.190f; }
    else if (q.feel == 2) { y0 = 0.172f; y1 = 0.195f; }
    else if (q.feel == 3) { y0 = 0.196f; y1 = 0.178f; }
    else if (q.feel == 4) { y0 = 0.199f; y1 = 0.194f; }
    else if (q.feel == 5) { y0 = 0.206f; y1 = 0.204f; }
    const float3 a = f3(x0, y0, p_face_z(x0, y0) + 0.005f);
    const float3 b = f3(x1, y1, p_face_z(x1, y1) + 0.005f);
    return p_sd_capsule(h, a, b, q.feel == 2 ? 0.0100f : 0.0085f);
}
FN float p_lip_upper_d(float3 h, const Pose q)
{
    const float wide = (q.feel == 1 ? 1.12f : (q.feel == 3 || q.feel == 4) ? 0.88f : 1.0f) * 0.031f;
    const float corner = q.feel == 1 ? 0.006f : (q.feel == 3 ? -0.008f : (q.feel == 2 ? -0.004f : 0.0f));
    const float z = p_face_z(0.0f, 0.070f) + 0.006f;
    return p_sd_capsule(h, f3(-wide, 0.076f + corner, z), f3(wide, 0.076f + corner, z), 0.0075f);
}
FN float p_lip_lower_d(float3 h, const Pose q)
{
    const float m = g_sat(q.mouth);
    const float wide = (q.feel == 1 ? 1.12f : (q.feel == 3 || q.feel == 4) ? 0.88f : 1.0f) * 0.027f;
    const float corner = q.feel == 1 ? 0.006f : (q.feel == 3 ? -0.008f : (q.feel == 2 ? -0.004f : 0.0f));
    const float y = 0.061f + corner - 0.030f * m;
    const float z = p_face_z(0.0f, 0.065f) + 0.006f;
    return p_sd_capsule(h, f3(-wide, y, z), f3(wide, y, z), 0.0080f);
}
FN float p_mouth_in_d(float3 h, const Pose q)
{
    const float m = g_sat(q.mouth);
    const float wide = (q.feel == 1 ? 1.10f : (q.feel == 5 ? 0.90f : 1.0f)) * 0.028f;
    const float z = p_face_z(0.0f, 0.068f) + 0.002f;
    return p_sd_ell(h, f3(0.0f, 0.068f - 0.016f * m, z), f3(wide, 0.0035f + 0.0175f * m, 0.011f));
}
FN float p_teeth_d(float3 h, const Pose q)
{
    if (q.mouth < 0.06f) return 1e9f;
    const float z = p_face_z(0.0f, 0.074f) + 0.001f;
    return p_sd_ell(h, f3(0.0f, 0.074f - 0.005f * q.mouth, z), f3(0.0145f, 0.0042f, 0.0046f));
}
FN float p_tongue_d(float3 h, const Pose q)
{
    if (q.mouth < 0.30f) return 1e9f;
    const float m = g_sat(q.mouth);
    const float z = p_face_z(0.0f, 0.058f) + 0.011f;
    return p_sd_ell(h, f3(0.0f, 0.058f - 0.014f * m, z), f3(0.015f, 0.0055f, 0.0055f));
}

// Hair and headwear. Each returns distance in head-local coordinates.
FN float p_hair_back_d(float3 h)
{
    return p_sd_ell(h, f3(0.0f, 0.157f, -0.026f), f3(0.112f, 0.116f, 0.108f));
}
FN float p_hair_fringe_d(float3 h)
{
    return p_sd_ell(h, f3(0.0f, 0.228f, 0.042f), f3(0.086f, 0.030f, 0.052f));
}
FN float p_mira_hood_d(float3 h)
{
    const float wrap = p_sd_ell(h, f3(0.0f, 0.165f, -0.012f), f3(0.118f, 0.120f, 0.118f));
    const float open = p_sd_ell(h, f3(0.0f, 0.120f, 0.082f), f3(0.090f, 0.112f, 0.085f));
    return g_max(wrap, -open);
}
FN float p_you_hood_d(float3 h)
{
    const float wrap = p_sd_ell(h, f3(0.0f, 0.158f, -0.028f), f3(0.128f, 0.142f, 0.128f));
    const float peak = p_sd_ell(h, f3(0.0f, 0.200f, -0.118f), f3(0.060f, 0.075f, 0.068f));
    const float open = p_sd_ell(h, f3(0.0f, 0.118f, 0.088f), f3(0.092f, 0.118f, 0.088f));
    return g_max(g_min(wrap, peak), -open);
}
FN float p_bea_bun_d(float3 h)
{
    return p_sd_ell(h, f3(0.0f, 0.278f, -0.022f), f3(0.052f, 0.048f, 0.050f));
}
FN float p_otto_rim_d(float3 h)
{
    const float z = 0.078f;
    float d = p_sd_ring(h, f3(-0.043f, 0.235f, z), 0.031f, 0.0085f);
    d = g_min(d, p_sd_ring(h, f3(0.043f, 0.235f, z), 0.031f, 0.0085f));
    d = g_min(d, p_sd_capsule(h, f3(-0.014f, 0.235f, z), f3(0.014f, 0.235f, z), 0.007f));
    return d;
}
FN float p_otto_lens_d(float3 h)
{
    const float z = 0.079f;
    float d = p_sd_ell(h, f3(-0.043f, 0.235f, z), f3(0.0255f, 0.0255f, 0.0075f));
    d = g_min(d, p_sd_ell(h, f3(0.043f, 0.235f, z), f3(0.0255f, 0.0255f, 0.0075f)));
    return d;
}
FN float p_otto_strap_d(float3 h)
{
    float d = p_sd_capsule(h, f3(-0.074f, 0.235f, 0.066f), f3(-0.108f, 0.228f, -0.015f), 0.008f);
    d = g_min(d, p_sd_capsule(h, f3(0.074f, 0.235f, 0.066f), f3(0.108f, 0.228f, -0.015f), 0.008f));
    return d;
}
FN float p_otto_moustache_d(float3 h)
{
    const float z = p_face_z(0.035f, 0.088f) + 0.006f;
    float d = p_sd_capsule(h, f3(0.0f, 0.092f, z), f3(0.048f, 0.079f, z - 0.008f), 0.012f);
    d = g_min(d, p_sd_capsule(h, f3(0.0f, 0.092f, z), f3(-0.048f, 0.079f, z - 0.008f), 0.012f));
    return d;
}
FN float p_bea_glasses_d(float3 h)
{
    const float z = 0.122f;
    float d = p_sd_ring(h, f3(-0.043f, 0.153f, z), 0.030f, 0.0045f);
    d = g_min(d, p_sd_ring(h, f3(0.043f, 0.153f, z), 0.030f, 0.0045f));
    d = g_min(d, p_sd_capsule(h, f3(-0.014f, 0.155f, z), f3(0.014f, 0.155f, z), 0.0045f));
    d = g_min(d, p_sd_capsule(h, f3(-0.073f, 0.154f, 0.112f), f3(-0.104f, 0.148f, 0.010f), 0.0045f));
    d = g_min(d, p_sd_capsule(h, f3(0.073f, 0.154f, 0.112f), f3(0.104f, 0.148f, 0.010f), 0.0045f));
    return d;
}
FN float p_sten_cap_d(float3 h)
{
    float d = p_sd_box(h, f3(0.0f, 0.255f, -0.005f), f3(0.100f, 0.032f, 0.090f), 0.022f);
    d = g_min(d, p_sd_ell(h, f3(0.0f, 0.292f, -0.008f), f3(0.126f, 0.027f, 0.118f)));
    return d;
}
FN float p_sten_visor_d(float3 h)
{
    return p_sd_box(h, f3(0.0f, 0.239f, 0.088f), f3(0.078f, 0.012f, 0.048f), 0.016f);
}
FN float p_sten_badge_d(float3 h)
{
    return p_sd_box(h, f3(0.0f, 0.258f, 0.106f), f3(0.016f, 0.016f, 0.008f), 0.004f);
}
FN float p_sten_beard_d(float3 h)
{
    const float z = p_face_z(0.0f, 0.098f) + 0.006f;
    float d = p_sd_capsule(h, f3(0.0f, 0.100f, z), f3(0.056f, 0.084f, z - 0.012f), 0.014f);
    d = g_min(d, p_sd_capsule(h, f3(0.0f, 0.100f, z), f3(-0.056f, 0.084f, z - 0.012f), 0.014f));
    const float beard = p_sd_ell(h, f3(0.0f, 0.035f, 0.040f), f3(0.099f, 0.086f, 0.088f));
    const float open = p_sd_ell(h, f3(0.0f, 0.075f, 0.120f), f3(0.050f, 0.036f, 0.060f));
    return g_min(d, g_max(beard, -open));
}
FN float p_pip_crown_d(float3 h)
{
    return p_sd_ell(h, f3(0.0f, 0.252f, -0.008f), f3(0.112f, 0.060f, 0.105f));
}
FN float p_pip_band_d(float3 h)
{
    return p_sd_box(h, f3(0.0f, 0.226f, -0.005f), f3(0.100f, 0.018f, 0.090f), 0.016f);
}
FN float p_pip_visor_d(float3 h)
{
    return p_sd_box(h, f3(0.0f, 0.213f, 0.084f), f3(0.075f, 0.012f, 0.052f), 0.018f);
}
FN float p_pip_badge_d(float3 h)
{
    return p_sd_box(h, f3(0.0f, 0.236f, 0.106f), f3(0.015f, 0.015f, 0.008f), 0.004f);
}

// One union for the human body. `want` 0 is fast distance only; 1 of 2 is not used here.
FN float p_human_core(float3 p, int who, const Pose q)
{
    const float w = p_width(who);
    const float walk = p_walk_amt(q);
    const float step = 0.42f + 0.30f * g_min(g_abs(q.speed), 1.8f);
    const float amp = 0.5f * step * walk;
    const float bob = 0.013f * walk * g_abs(g_sin(q.phase * 2.0f)) + 0.0035f * g_sin(q.t * 1.6f);
    const float zl = 0.070f * g_clamp(q.speed, -1.6f, 1.6f);
    // Torso core.
    float d = p_sd_ell(p, f3(0.0f, 0.90f + bob * 0.5f, zl * 0.30f), f3(0.140f * w, 0.100f, 0.100f * w));
    d = g_min(d, p_sd_ell(p, f3(0.0f, 1.17f + bob, zl * 0.70f), f3(0.150f * w, 0.230f, 0.110f * w)));
    d = g_min(d, p_sd_ell(p, f3(0.0f, 1.345f + bob, zl * 0.83f), f3(0.195f * w, 0.080f, 0.105f * w)));
    d = g_min(d, p_sd_capsule(p, f3(0.0f, 1.40f + bob, zl * 0.80f), f3(0.0f, 1.49f + bob, zl * 0.90f), 0.048f * w));
    // Legs, boots, arms and hands.
    for (int side = 0; side < 2; side++) {
        const float sx = side ? -1.0f : 1.0f;
        const float turn = g_fract(q.phase * 0.159154943f + (side ? 0.5f : 0.0f));
        const float3 fc = p_foot_center_at(turn, side, w, zl, walk, amp);
        const float3 ankle = p_ankle_at(fc);
        const float3 hip = p_hip_at(bob, zl, side, w);
        const float3 knee = p_knee_at(hip, ankle, walk, w);
        d = g_min(d, p_sd_box(p, fc, f3(0.047f * w, 0.030f, 0.072f * w), 0.024f * w));
        d = g_min(d, p_sd_capsule(p, hip, knee, 0.062f * w));
        d = g_min(d, p_sd_capsule(p, knee, ankle, 0.052f * w));
        const float3 S = p_shoulder_at(bob, zl, side, w);
        const float3 H = p_hand_target_at(side, who, q, w, bob, zl, walk, g_cos(q.phase));
        const float3 E = p_elbow_at(S, H, side, w);
        d = g_min(d, p_sd_capsule(p, S, E, 0.055f * w));
        d = g_min(d, p_sd_capsule(p, E, H, 0.045f * w));
        d = g_min(d, p_sd_ell(p, H, f3(0.048f * w, 0.056f * w, 0.044f * w)));
        d = g_min(d, p_sd_ell(p, H + f3(-sx * 0.032f * w, 0.022f * w, 0.032f * w), f3(0.022f * w, 0.030f * w, 0.022f * w)));
    }
    if (who == PERSON_MIRA) {
        d = g_min(d, p_mira_scarf_d(p, q, w, bob, zl));
        d = g_min(d, p_mira_coat_d(p, q, w, bob, zl));
    } else if (who == PERSON_OTTO) {
        d = g_min(d, p_otto_apron_d(p, q, w, bob, zl));
    } else if (who == PERSON_BEA) {
        d = g_min(d, p_bea_skirt_d(p, q, w, bob, zl));
        d = g_min(d, p_bea_apron_d(p, q, w, bob, zl));
    } else if (who == PERSON_STEN) {
        d = g_min(d, p_sten_coat_d(p, q, w, bob, zl));
        d = g_min(d, p_sten_buttons_d(p, q, w, bob, zl));
    } else if (who == PERSON_PIP) {
        d = g_min(d, p_pip_belt_d(p, q, w, bob, zl));
    } else if (who == PERSON_YOU) {
        d = g_min(d, p_you_coat_d(p, q, w, bob, zl));
        d = g_min(d, p_you_strap_d(p, q, w, bob, zl));
        d = g_min(d, p_you_bag_d(p, q, w, bob, zl));
        d = g_min(d, p_you_placket_d(p, q, w, bob, zl));
        d = g_min(d, p_you_toggles_d(p, q, w, bob, zl));
    }
    // Head in its own turned frame.
    const float3 h = p_head_local_at(p, q, bob, zl);
    d = g_min(d, p_head_skin_d(h));
    for (int side = 0; side < 2; side++) {
        d = g_min(d, p_ear_d(h, side));
        d = g_min(d, p_eye_white_d(h, side, q));
        if (q.blink < 0.80f) {
            d = g_min(d, p_iris_d(h, side, q));
            d = g_min(d, p_spark_d(h, side, q));
        } else {
            d = g_min(d, p_eyelid_d(h, side, q));
        }
        d = g_min(d, p_brow_d(h, side, q));
    }
    d = g_min(d, p_nose_d(h));
    d = g_min(d, p_lip_upper_d(h, q));
    d = g_min(d, p_lip_lower_d(h, q));
    d = g_min(d, p_mouth_in_d(h, q));
    d = g_min(d, p_teeth_d(h, q));
    d = g_min(d, p_tongue_d(h, q));
    if (who == PERSON_MIRA) {
        d = g_min(d, p_mira_hood_d(h));
    } else if (who == PERSON_OTTO) {
        d = g_min(d, p_hair_back_d(h));
        d = g_min(d, p_hair_fringe_d(h));
        d = g_min(d, p_otto_rim_d(h));
        d = g_min(d, p_otto_lens_d(h));
        d = g_min(d, p_otto_strap_d(h));
        d = g_min(d, p_otto_moustache_d(h));
    } else if (who == PERSON_BEA) {
        d = g_min(d, p_hair_back_d(h));
        d = g_min(d, p_hair_fringe_d(h));
        d = g_min(d, p_bea_bun_d(h));
        d = g_min(d, p_bea_glasses_d(h));
    } else if (who == PERSON_STEN) {
        d = g_min(d, p_hair_back_d(h));
        d = g_min(d, p_sten_cap_d(h));
        d = g_min(d, p_sten_visor_d(h));
        d = g_min(d, p_sten_badge_d(h));
        d = g_min(d, p_sten_beard_d(h));
    } else if (who == PERSON_PIP) {
        d = g_min(d, p_hair_back_d(h));
        d = g_min(d, p_hair_fringe_d(h));
        d = g_min(d, p_pip_crown_d(h));
        d = g_min(d, p_pip_band_d(h));
        d = g_min(d, p_pip_visor_d(h));
        d = g_min(d, p_pip_badge_d(h));
    } else {
        d = g_min(d, p_you_hood_d(h));
    }
    return d;
}

// ---- Kiko the red parrot: origin at the feet on the ground, front +z ----
FN float p_kiko_bob(const Pose q)
{
    return 0.012f * p_walk_amt(q) * g_abs(g_sin(q.phase * 2.0f)) + 0.006f * g_sin(q.t * 2.4f);
}
FN float3 p_kiko_head_local(float3 p, const Pose q)
{
    const float3 pivot = f3(0.0f, 0.335f + p_kiko_bob(q), 0.0f);
    float3 a = p_rot_y_inv(p - pivot, q.yaw);
    const float c = g_cos(q.pitch), s = g_sin(q.pitch);
    return f3(a.x, c * a.y - s * a.z, s * a.y + c * a.z);
}
FN float p_k_body_d(float3 p, const Pose q)
{
    const float3 c = f3(0.0f, 0.225f + p_kiko_bob(q), -0.010f + p_zlean(q) * 0.25f);
    return p_sd_ell(p, c, f3(0.086f, 0.115f, 0.102f));
}
FN float p_k_head_d(float3 h)
{
    return p_sd_ell(h, f3(0.0f, 0.065f, 0.025f), f3(0.076f, 0.073f, 0.078f));
}
FN float p_k_leg_d(float3 p, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float3 a = f3(sx * 0.036f, 0.125f + p_kiko_bob(q), 0.0f);
    const float3 b = f3(sx * 0.034f, 0.026f, 0.012f);
    return p_sd_capsule(p, a, b, 0.012f);
}
FN float p_k_foot_d(float3 p, int side)
{
    const float sx = side ? -1.0f : 1.0f;
    const float3 c = f3(sx * 0.036f, 0.014f, 0.024f);
    return p_sd_ell(p, c, f3(0.024f, 0.014f, 0.040f));
}
FN float p_k_tail_d(float3 p, const Pose q)
{
    const float sw = 0.028f * g_sin(q.t * 2.1f) + 0.040f * g_clamp(q.speed, -1.0f, 1.0f);
    const float3 a = f3(0.0f, 0.215f + p_kiko_bob(q), -0.080f);
    const float3 b = f3(sw, 0.025f, -0.300f);
    float d = p_sd_capsule(p, a, b, 0.026f);
    const float3 c = f3(-0.030f + sw * 0.5f, 0.070f, -0.245f);
    d = g_min(d, p_sd_ell(p, c, f3(0.026f, 0.075f, 0.032f)));
    const float3 c2 = f3(0.032f + sw * 0.5f, 0.075f, -0.240f);
    return g_min(d, p_sd_ell(p, c2, f3(0.024f, 0.070f, 0.030f)));
}
FN float3 p_k_wing_tip(const Pose q, int side)
{
    const float sx = side ? -1.0f : 1.0f;
    const float g = g_sat(q.arm);
    const float3 folded = f3(sx * 0.098f, 0.145f + p_kiko_bob(q), -0.035f);
    float gx, gy, gz;
    if (q.gesture == 1) {  // both wings flap up and out
        gx = sx * (0.205f + 0.035f * g_sin(q.t * 12.0f));
        gy = 0.300f + 0.045f * g_sin(q.t * 12.0f + 0.8f);
        gz = -0.015f;
    } else if (q.gesture == 2) {
        gx = sx * 0.150f; gy = 0.245f; gz = 0.155f;
    } else if (q.gesture == 3) {
        gx = sx * 0.170f; gy = 0.250f; gz = 0.080f;
    } else {
        gx = sx * 0.112f; gy = 0.180f; gz = -0.030f;
    }
    return f3(g_mix(folded.x, gx, g), g_mix(folded.y, gy, g), g_mix(folded.z, gz, g));
}
FN float p_k_wing_d(float3 p, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float3 S = f3(sx * 0.072f, 0.262f + p_kiko_bob(q), -0.008f);
    const float3 T = p_k_wing_tip(q, side);
    return p_sd_capsule(p, S, T, 0.040f);
}
FN float p_k_wing_tip_d(float3 p, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float3 T = p_k_wing_tip(q, side);
    return p_sd_ell(p, T + f3(sx * 0.006f, -0.010f, -0.012f), f3(0.034f, 0.058f, 0.046f));
}
FN float p_k_eye_patch_d(float3 h, int side)
{
    const float sx = side ? -1.0f : 1.0f;
    return p_sd_ell(h, f3(sx * 0.043f, 0.076f, 0.068f), f3(0.027f, 0.030f, 0.026f));
}
FN float p_k_eye_white_d(float3 h, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float ry = 0.002f + 0.026f * (1.0f - 0.88f * g_sat(q.blink));
    return p_sd_ell(h, f3(sx * 0.047f, 0.079f, 0.080f), f3(0.024f, ry, 0.020f));
}
FN float p_k_pupil_d(float3 h, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float ix = sx * 0.049f + 0.012f * g_sin(g_clamp(q.eye_yaw, -0.4f, 0.4f));
    const float iy = 0.080f + 0.010f * g_sin(g_clamp(q.eye_pitch, -0.35f, 0.35f));
    const float rz = 0.008f * (1.0f - 0.65f * g_sat(q.blink));
    return p_sd_ell(h, f3(ix, iy, 0.099f), f3(0.0115f, 0.0115f, rz));
}
FN float p_k_spark_d(float3 h, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    const float ix = sx * 0.049f + 0.012f * g_sin(g_clamp(q.eye_yaw, -0.4f, 0.4f));
    const float iy = 0.080f + 0.010f * g_sin(g_clamp(q.eye_pitch, -0.35f, 0.35f));
    return p_sd_ell(h, f3(ix - 0.0045f, iy + 0.0050f, 0.1085f), f3(0.0062f, 0.0062f, 0.0062f));
}
FN float p_k_lid_d(float3 h, int side, const Pose q)
{
    (void)q;
    const float sx = side ? -1.0f : 1.0f;
    return p_sd_ell(h, f3(sx * 0.044f, 0.086f, 0.077f), f3(0.027f, 0.012f, 0.022f));
}
FN float p_k_crest_d(float3 h, const Pose q)
{
    const float up = q.feel == 2 || q.feel == 5 ? 1.0f : (q.feel == 4 ? -0.35f : 0.0f);
    float d = 1e9f;
    for (int i = 0; i < 3; i++) {
        const float f = (float)i - 1.0f;
        const float3 a = f3(f * 0.020f, 0.128f, 0.010f);
        const float3 b = f3(f * 0.028f, 0.168f + up * 0.022f, -0.030f - up * 0.012f);
        d = g_min(d, p_sd_capsule(h, a, b, 0.013f));
    }
    return d;
}
FN float p_k_brow_d(float3 h, int side, const Pose q)
{
    const float sx = side ? -1.0f : 1.0f;
    float y0 = 0.108f, y1 = 0.106f;
    if (q.feel == 1) { y0 = 0.112f; y1 = 0.120f; }
    else if (q.feel == 2) { y0 = 0.098f; y1 = 0.122f; }
    else if (q.feel == 3) { y0 = 0.121f; y1 = 0.102f; }
    else if (q.feel == 4) { y0 = 0.124f; y1 = 0.118f; }
    else if (q.feel == 5) { y0 = 0.130f; y1 = 0.128f; }
    return p_sd_capsule(h, f3(sx * 0.018f, y0, 0.098f), f3(sx * 0.068f, y1, 0.078f), 0.008f);
}
FN float p_k_beak_upper_d(float3 h)
{
    float d = p_sd_ell(h, f3(0.0f, 0.048f, 0.112f), f3(0.045f, 0.042f, 0.054f));
    d = g_min(d, p_sd_capsule(h, f3(0.0f, 0.062f, 0.140f), f3(0.0f, 0.010f, 0.174f), 0.023f));
    return g_min(d, p_sd_sphere(h, f3(0.0f, 0.004f, 0.166f), 0.014f));
}
FN float p_k_beak_lower_d(float3 h, const Pose q)
{
    const float m = g_sat(q.mouth);
    return p_sd_ell(h, f3(0.0f, 0.008f - 0.042f * m, 0.108f - 0.012f * m), f3(0.033f, 0.023f, 0.041f));
}
FN float p_k_mouth_d(float3 h, const Pose q)
{
    const float m = g_sat(q.mouth);
    return p_sd_ell(h, f3(0.0f, 0.022f - 0.018f * m, 0.106f), f3(0.023f, 0.004f + 0.018f * m, 0.024f));
}
FN float p_k_tongue_d(float3 h, const Pose q)
{
    if (q.mouth < 0.25f) return 1e9f;
    const float m = g_sat(q.mouth);
    return p_sd_ell(h, f3(0.0f, 0.010f - 0.015f * m, 0.118f), f3(0.012f, 0.006f, 0.016f));
}
FN float p_kiko_core(float3 p, const Pose q)
{
    float d = p_k_body_d(p, q);
    for (int side = 0; side < 2; side++) {
        d = g_min(d, p_k_leg_d(p, side, q));
        d = g_min(d, p_k_foot_d(p, side));
        d = g_min(d, p_k_wing_d(p, side, q));
        d = g_min(d, p_k_wing_tip_d(p, side, q));
    }
    d = g_min(d, p_k_tail_d(p, q));
    const float3 h = p_kiko_head_local(p, q);
    d = g_min(d, p_k_head_d(h));
    for (int side = 0; side < 2; side++) {
        d = g_min(d, p_k_eye_patch_d(h, side));
        d = g_min(d, p_k_eye_white_d(h, side, q));
        if (q.blink < 0.80f) {
            d = g_min(d, p_k_pupil_d(h, side, q));
            d = g_min(d, p_k_spark_d(h, side, q));
        } else {
            d = g_min(d, p_k_lid_d(h, side, q));
        }
        d = g_min(d, p_k_brow_d(h, side, q));
    }
    d = g_min(d, p_k_crest_d(h, q));
    d = g_min(d, p_k_beak_upper_d(h));
    d = g_min(d, p_k_beak_lower_d(h, q));
    d = g_min(d, p_k_mouth_d(h, q));
    d = g_min(d, p_k_tongue_d(h, q));
    return d;
}

// ---- Public distance ----
FN float person_scale(int who) { return who == PERSON_KIKO ? 1.12f : p_scale(who); }
FN float person_distance(float3 p, int who, Pose q)
{
    const float s = person_scale(who);
    const float inv = 1.0f / s;
    if (who == PERSON_KIKO) return p_kiko_core(p * inv, q) * s;
    return p_human_core(p * inv, who, q) * s;
}

// ---- Surface materials: pick the nearest part to the hit point ----
FN Surface p_human_surface(float3 p, int who, const Pose q)
{
    const float w = p_width(who);
    float bd = 1e9f;
    Surface bs = p_mat(f3(P_RGB_c), 0.80f, 0.05f, 0.0f);
#define P_PICK(dd, ss) { const float p_ad_ = g_abs(dd); if (p_ad_ < bd) { bd = p_ad_; bs = (ss); } }
    const float3 skin = p_skin(who);
    const float3 hair = p_hair_color(who);
    const float3 shirt = who == PERSON_MIRA ? f3(P_RGB_i) : who == PERSON_OTTO ? f3(P_RGB_b) :
                         who == PERSON_BEA ? f3(P_RGB_p) : who == PERSON_STEN ? f3(P_RGB_F) :
                         who == PERSON_PIP ? f3(P_RGB_y) : f3(P_RGB_g);
    const float3 legs = who == PERSON_MIRA ? f3(P_RGB_F) : who == PERSON_OTTO ? f3(P_RGB_d) :
                        who == PERSON_BEA ? f3(P_RGB_n) : who == PERSON_STEN ? f3(P_RGB_d) :
                        who == PERSON_PIP ? f3(P_RGB_u) : f3(P_RGB_b);
    const Surface skinM = p_mat(skin, 0.72f, 0.08f, 0.0f);
    const Surface clothM = p_mat(shirt, 0.90f, 0.03f, 0.0f);
    const float bob = p_bob(q), zl = p_zlean(q);
    // Body.
    P_PICK(p_pelvis_d(p, q, w), p_mat(legs, 0.86f, 0.04f, 0.0f));
    P_PICK(p_torso_d(p, q, w), clothM);
    P_PICK(p_neck_d(p, q, w), skinM);
    for (int side = 0; side < 2; side++) {
        P_PICK(p_boot_d(p, side, q, w), p_mat(f3(P_RGB_d), 0.55f, 0.18f, 0.0f));
        P_PICK(p_leg_upper_d(p, side, q, w), p_mat(legs, 0.88f, 0.03f, 0.0f));
        P_PICK(p_leg_lower_d(p, side, q, w), p_mat(legs, 0.88f, 0.03f, 0.0f));
        P_PICK(p_arm_upper_d(p, side, who, q, w), clothM);
        const int bare = who == PERSON_OTTO;
        P_PICK(p_arm_lower_d(p, side, who, q, w), bare ? p_mat(skin, 0.72f, 0.10f, 0.0f) : clothM);
        P_PICK(p_hand_d(p, side, who, q, w), p_mat(skin, 0.70f, 0.10f, 0.0f));
    }
    if (who == PERSON_MIRA) {
        P_PICK(p_mira_scarf_d(p, q, w, bob, zl), p_mat(f3(P_RGB_R), 0.88f, 0.04f, 0.0f));
        P_PICK(p_mira_coat_d(p, q, w, bob, zl), clothM);
    } else if (who == PERSON_OTTO) {
        P_PICK(p_otto_apron_d(p, q, w, bob, zl), p_mat(f3(0.150f, 0.060f, 0.024f), 0.62f, 0.16f, 0.0f));
    } else if (who == PERSON_BEA) {
        P_PICK(p_bea_skirt_d(p, q, w, bob, zl), p_mat(f3(P_RGB_p), 0.90f, 0.03f, 0.0f));
        P_PICK(p_bea_apron_d(p, q, w, bob, zl), p_mat(f3(P_RGB_S), 0.92f, 0.03f, 0.0f));
    } else if (who == PERSON_STEN) {
        P_PICK(p_sten_coat_d(p, q, w, bob, zl), p_mat(f3(P_RGB_F), 0.90f, 0.05f, 0.0f));
        P_PICK(p_sten_buttons_d(p, q, w, bob, zl), p_mat(f3(P_RGB_S), 0.35f, 0.25f, 0.0f));
    } else if (who == PERSON_PIP) {
        P_PICK(p_pip_belt_d(p, q, w, bob, zl), p_mat(f3(P_RGB_n), 0.55f, 0.18f, 0.0f));
    } else if (who == PERSON_YOU) {
        P_PICK(p_you_coat_d(p, q, w, bob, zl), clothM);
        P_PICK(p_you_strap_d(p, q, w, bob, zl), p_mat(f3(P_RGB_d), 0.62f, 0.14f, 0.0f));
        P_PICK(p_you_bag_d(p, q, w, bob, zl), p_mat(f3(P_RGB_b), 0.62f, 0.14f, 0.0f));
        P_PICK(p_you_placket_d(p, q, w, bob, zl), p_mat(f3(P_RGB_l), 0.88f, 0.04f, 0.0f));
        P_PICK(p_you_toggles_d(p, q, w, bob, zl), p_mat(f3(P_RGB_b), 0.42f, 0.20f, 0.0f));
    }
    // Head.
    const float3 h = p_head_local_at(p, q, bob, zl);
    P_PICK(p_head_skin_d(h), skinM);
    P_PICK(p_nose_d(h), p_mat(f3(g_mix(skin.x, 0.83077f, 0.12f), g_mix(skin.y, 0.29177f, 0.05f), skin.z * 0.95f), 0.70f, 0.10f, 0.0f));
    for (int side = 0; side < 2; side++) {
        P_PICK(p_ear_d(h, side), skinM);
        P_PICK(p_eye_white_d(h, side, q), p_mat(f3(P_RGB_c), 0.18f, 1.00f, 0.0f));
        if (q.blink < 0.80f) {
            P_PICK(p_iris_d(h, side, q), p_mat(p_iris_color(who), 0.10f, 1.00f, 0.0f));
            P_PICK(p_spark_d(h, side, q), p_mat(f3(1.0f, 0.98f, 0.92f), 0.04f, 1.00f, 1.15f));
        } else {
            P_PICK(p_eyelid_d(h, side, q), p_mat(hair, 0.85f, 0.05f, 0.0f));
        }
        P_PICK(p_brow_d(h, side, q), p_mat(hair, 0.88f, 0.03f, 0.0f));
    }
    P_PICK(p_lip_upper_d(h, q), p_mat(f3(0.42f, 0.115f, 0.105f), 0.55f, 0.28f, 0.0f));
    P_PICK(p_lip_lower_d(h, q), p_mat(f3(0.42f, 0.115f, 0.105f), 0.55f, 0.28f, 0.0f));
    P_PICK(p_mouth_in_d(h, q), p_mat(f3(0.035f, 0.008f, 0.008f), 0.40f, 0.55f, 0.0f));
    P_PICK(p_teeth_d(h, q), p_mat(f3(P_RGB_c), 0.22f, 0.85f, 0.0f));
    P_PICK(p_tongue_d(h, q), p_mat(f3(P_RGB_e), 0.32f, 0.80f, 0.0f));
    if (who == PERSON_MIRA) {
        P_PICK(p_mira_hood_d(h), p_mat(f3(P_RGB_R), 0.88f, 0.04f, 0.0f));
    } else if (who == PERSON_OTTO) {
        P_PICK(p_hair_back_d(h), p_mat(hair, 0.86f, 0.04f, 0.0f));
        P_PICK(p_hair_fringe_d(h), p_mat(hair, 0.86f, 0.04f, 0.0f));
        P_PICK(p_otto_rim_d(h), p_mat(f3(P_RGB_S), 0.34f, 0.22f, 0.0f));
        P_PICK(p_otto_lens_d(h), p_mat(f3(P_RGB_f), 0.07f, 1.00f, 0.06f));
        P_PICK(p_otto_strap_d(h), p_mat(f3(P_RGB_d), 0.60f, 0.15f, 0.0f));
        P_PICK(p_otto_moustache_d(h), p_mat(hair, 0.88f, 0.04f, 0.0f));
    } else if (who == PERSON_BEA) {
        P_PICK(p_hair_back_d(h), p_mat(hair, 0.86f, 0.04f, 0.0f));
        P_PICK(p_hair_fringe_d(h), p_mat(hair, 0.86f, 0.04f, 0.0f));
        P_PICK(p_bea_bun_d(h), p_mat(hair, 0.86f, 0.04f, 0.0f));
        P_PICK(p_bea_glasses_d(h), p_mat(f3(P_RGB_n), 0.32f, 0.25f, 0.0f));
    } else if (who == PERSON_STEN) {
        P_PICK(p_hair_back_d(h), p_mat(hair, 0.86f, 0.04f, 0.0f));
        P_PICK(p_sten_cap_d(h), p_mat(f3(P_RGB_F), 0.88f, 0.05f, 0.0f));
        P_PICK(p_sten_visor_d(h), p_mat(f3(P_RGB_n), 0.55f, 0.20f, 0.0f));
        P_PICK(p_sten_badge_d(h), p_mat(f3(P_RGB_S), 0.34f, 0.22f, 0.0f));
        P_PICK(p_sten_beard_d(h), p_mat(f3(P_RGB_w), 0.92f, 0.03f, 0.0f));
    } else if (who == PERSON_PIP) {
        P_PICK(p_hair_back_d(h), p_mat(hair, 0.86f, 0.04f, 0.0f));
        P_PICK(p_hair_fringe_d(h), p_mat(hair, 0.86f, 0.04f, 0.0f));
        P_PICK(p_pip_crown_d(h), p_mat(f3(P_RGB_u), 0.84f, 0.06f, 0.0f));
        P_PICK(p_pip_band_d(h), p_mat(f3(P_RGB_n), 0.55f, 0.20f, 0.0f));
        P_PICK(p_pip_visor_d(h), p_mat(f3(P_RGB_n), 0.50f, 0.22f, 0.0f));
        P_PICK(p_pip_badge_d(h), p_mat(f3(P_RGB_y), 0.32f, 0.24f, 0.0f));
    } else {
        P_PICK(p_you_hood_d(h), clothM);
    }
#undef P_PICK
    return bs;
}

FN Surface p_kiko_surface(float3 p, const Pose q)
{
    float bd = 1e9f;
    Surface bs = p_mat(f3(P_RGB_R), 0.72f, 0.12f, 0.0f);
#define P_PICK(dd, ss) { const float p_ad_ = g_abs(dd); if (p_ad_ < bd) { bd = p_ad_; bs = (ss); } }
    const Surface redM = p_mat(f3(P_RGB_R), 0.70f, 0.12f, 0.0f);
    P_PICK(p_k_body_d(p, q), redM);
    for (int side = 0; side < 2; side++) {
        P_PICK(p_k_leg_d(p, side, q), p_mat(f3(P_RGB_q), 0.55f, 0.18f, 0.0f));
        P_PICK(p_k_foot_d(p, side), p_mat(f3(P_RGB_q), 0.55f, 0.18f, 0.0f));
        P_PICK(p_k_wing_d(p, side, q), redM);
        P_PICK(p_k_wing_tip_d(p, side, q), p_mat(f3(P_RGB_u), 0.68f, 0.16f, 0.0f));
    }
    P_PICK(p_k_tail_d(p, q), p_mat(f3(P_RGB_r), 0.70f, 0.14f, 0.0f));
    const float3 h = p_kiko_head_local(p, q);
    P_PICK(p_k_head_d(h), redM);
    for (int side = 0; side < 2; side++) {
        P_PICK(p_k_eye_patch_d(h, side), p_mat(f3(P_RGB_c), 0.72f, 0.15f, 0.0f));
        P_PICK(p_k_eye_white_d(h, side, q), p_mat(f3(0.95f, 0.90f, 0.72f), 0.16f, 1.00f, 0.0f));
        if (q.blink < 0.80f) {
            P_PICK(p_k_pupil_d(h, side, q), p_mat(f3(P_RGB_n), 0.08f, 1.00f, 0.0f));
            P_PICK(p_k_spark_d(h, side, q), p_mat(f3(1.0f, 0.98f, 0.92f), 0.04f, 1.00f, 1.15f));
        } else {
            P_PICK(p_k_lid_d(h, side, q), p_mat(f3(P_RGB_R), 0.72f, 0.12f, 0.0f));
        }
        P_PICK(p_k_brow_d(h, side, q), p_mat(f3(P_RGB_y), 0.75f, 0.10f, 0.0f));
    }
    P_PICK(p_k_crest_d(h, q), p_mat(f3(P_RGB_y), 0.72f, 0.12f, 0.0f));
    P_PICK(p_k_beak_upper_d(h), p_mat(f3(1.0f, 0.42f, 0.08f), 0.34f, 0.36f, 0.0f));
    P_PICK(p_k_beak_lower_d(h, q), p_mat(f3(0.62f, 0.17f, 0.035f), 0.38f, 0.30f, 0.0f));
    P_PICK(p_k_mouth_d(h, q), p_mat(f3(0.035f, 0.006f, 0.008f), 0.40f, 0.55f, 0.0f));
    P_PICK(p_k_tongue_d(h, q), p_mat(f3(P_RGB_e), 0.32f, 0.80f, 0.0f));
#undef P_PICK
    return bs;
}

FN Surface person_surface(float3 p, float3 n, int who, Pose q)
{
    (void)n;
    const float s = person_scale(who);
    if (who == PERSON_KIKO) return p_kiko_surface(p * (1.0f / s), q);
    return p_human_surface(p * (1.0f / s), who, q);
}
