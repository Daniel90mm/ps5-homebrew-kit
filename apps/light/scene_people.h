// The people, the parrot and what is not a person. Included by scene.h. People stand at y = 0 and look to +z; +x is their left.
#pragma once
typedef struct Pose { float phase, speed, mouth, blink, feel, arm, yaw, pitch; } Pose;
FN Pose pose_of(Mover m) { Pose q; q.phase = m.pose.x; q.speed = m.pose.y; q.mouth = m.pose.z; q.blink = m.pose.w; q.feel = m.mind.x; q.arm = m.mind.y; q.yaw = m.mind.z; q.pitch = m.mind.w; return q; }
enum { P_SKIN, P_COAT, P_LEGS, P_BOOTS, P_HAIR, P_HAT, P_TRIM };
FN float2 nearer(float2 a, float d, float part) { return d < a.x ? f2(d, part) : a; }
FN float3 head_space(float3 p, Pose q)    // the middle of the head, turned as it looks
{
    p.y -= 1.50f; const float2 a = turn2(p.xz, q.yaw); p.x = a.x; p.z = a.y;
    const float2 b = turn2(p.yz, q.pitch); p.y = b.x; p.z = b.y; return p;
}
FN float person_size(uint who) { return who == 0u ? 0.97f : who == 1u ? 1.04f : who == 2u ? 0.93f : who == 3u ? 1.06f : who == 4u ? 0.99f : 0.95f; }
FN float apron(float3 l, uint who)        // how far inside the apron's edge, in metres: a bib with round corners, and a skirt that goes round the hips
{
    const float x = g_abs(l.x), low = l.y - 0.56f, bib = g_mix(0.150f, 0.088f, g_sat((l.y - 0.92f) * 4.5f));
    const float w = g_mix(who == 1u ? 0.262f : 0.225f, bib, g_smooth(0.86f, 0.95f, l.y));
    return l.z < -0.02f ? -0.05f : g_min(g_min(w - x, 1.135f - l.y - 1.6f * x * x), low - 1.2f * x * x);
}
FN float2 person_part(float3 p, uint who, Pose q)
{
    const float size = person_size(who); p = p * (1.0f / size);
    const float stout = who == 1u ? 1.28f : who == 2u ? 1.12f : who == 3u ? 1.10f : 1.0f, swing = g_sin(q.phase) * q.speed, lift = g_abs(g_cos(q.phase)) * q.speed * 0.03f;
    const float side = p.x > 0.0f ? 1.0f : -1.0f, ax = g_abs(p.x), step_ = side * swing;
    p.y -= lift;
    const float3 a = f3(ax, p.y, p.z);
    const float foot = g_max(0.0f, g_cos(q.phase) * side) * q.speed * 0.10f;
    float2 r = f2(p.y - 0.82f, (float)P_LEGS);       // each half of a body is only felt from close by
    if (p.y < 0.90f) {
        COUNT(C_LEGS);
        const float3 sole = f3(0.12f, 0.065f + foot, step_ * 0.27f + 0.045f);
        r.x = stick(a, f3(0.10f, 0.72f, 0), f3(0.115f, 0.12f + foot, step_ * 0.27f), 0.095f, 0.072f);
        r = nearer(r, g_min(egg(a - sole, 0.078f, 0.075f, 0.145f), stick(a, sole + f3(0, 0.04f, -0.045f), sole + f3(-0.003f, 0.20f, -0.055f), 0.080f, 0.094f)), (float)P_BOOTS);  // with a shaft
    }
    const float hem = who == 2u ? 0.26f : who == 3u ? 0.42f : 0.62f, flare = who == 2u ? 0.30f : who == 3u ? 0.27f : 0.235f;
    const float h = g_sat((p.y - hem) / (1.28f - hem)), wide = g_mix(flare, 0.165f, h * (0.6f + 0.4f * h)) * stout;
    float folds = 0.009f * (1.0f - h) * g_sin(p.x * 38.0f + (p.z > 0.0f ? 0.0f : 2.0f));
    // A waist with a belt or strings, the cloth full above it; a smith has a belly and a broad chest.
    const float w = (p.y - 0.900f) * 22.0f, v = (p.y - 1.02f) * 8.0f;
    folds += -0.026f / (1.0f + w * w) + 0.012f / (1.0f + v * v);
    if (who == 1u) folds += p.z > 0.0f ? 0.16f * p.z / (1.0f + 0.4f * w * w) : 0.0f;
    if (who == 1u || who == 2u) folds += 0.013f * g_smooth(-0.004f, 0.006f, apron(p, who));
    const float body = (length2(f2(p.x, p.z * 1.22f - 0.02f * g_sin(h * 6.0f))) - wide - folds) * 0.70f;
    r = nearer(r, blend(g_max(body, g_max(hem - p.y, p.y - 1.26f)), egg(p - f3(0, 1.22f, 0), 0.205f * stout, 0.12f, 0.145f), 0.10f) - 0.012f, (float)P_COAT);
    const float fear = q.feel > 3.5f && q.feel < 4.5f ? 1.0f : 0.0f;      // both hands go to the chest
    const float up = g_max(side > 0.0f ? q.arm : 0.0f, 0.9f * fear);       // one arm talks
    const float3 shoulder = f3(0.205f * stout, 1.23f, 0), elbow = f3(0.285f * stout, 0.99f + 0.02f * up, -step_ * 0.12f + 0.08f * up - 0.02f);
    const float3 hand = f3(0.27f * stout - 0.03f * up - 0.14f * fear, 0.77f + 0.42f * up, -step_ * 0.24f + 0.05f + 0.20f * up);
    // Sleeves with a cuff; the smith has his rolled up over bare arms.
    const float3 wrist = mix3(elbow, hand, 0.85f), cuff = who == 1u ? elbow : mix3(elbow, hand, 0.68f);
    r = nearer(r, g_min(stick(a, shoulder, elbow, 0.074f, 0.060f), stick(a, cuff, mix3(cuff, wrist, 0.35f), 0.066f, 0.064f)), (float)P_COAT);
    r = nearer(r, stick(a, elbow, wrist, who == 1u ? 0.056f : 0.060f, who == 1u ? 0.040f : 0.050f), who == 1u ? (float)P_SKIN : (float)P_COAT);
    r = nearer(r, g_min(egg(a - hand, 0.046f, 0.060f, 0.050f), stick(a - hand, f3(-0.030f, -0.012f, 0.026f), f3(-0.038f, 0.044f, 0.034f), 0.019f, 0.014f)), (float)P_SKIN);
    r = nearer(r, stick(p, f3(0, 1.24f, 0), f3(0, 1.40f, 0), 0.062f, 0.058f), (float)P_SKIN);
    r = nearer(r, egg(p - f3(0, 1.285f, -0.010f), 0.138f, 0.052f, 0.128f), (float)P_COAT);   // a collar
    if (who == 5u) {                                 // you: a bag with a flap and a rolled blanket on it
        if (p.z < 0.10f) {
            float bag = box3(p - f3(0, 0.955f, -0.220f), 0.105f, 0.130f, 0.040f) - 0.035f;
            bag = g_min(bag, box3(p - f3(0, 1.050f, -0.258f), 0.120f, 0.062f, 0.026f) - 0.024f);
            bag = g_min(bag, egg(a - f3(0.150f, 0.905f, -0.215f), 0.040f, 0.075f, 0.050f));
            r = nearer(r, g_min(bag, stick(a, f3(0, 1.195f, -0.235f), f3(0.135f, 1.195f, -0.235f), 0.056f, 0.056f)), (float)P_TRIM);
        }
    }
    const float3 k = head_space(p, q); const float3 ka = f3(g_abs(k.x), k.y, k.z);
    const float ball = length3(k - f3(0, -0.03f, 0)) - 0.32f;             // all of the head is in it
    if (ball > 0.035f) { r = nearer(r, ball, (float)P_HAIR); r.x *= size * 0.9f; return r; }
    COUNT(C_HEAD);
    float face = egg(k, 0.150f, 0.172f, 0.150f);
    face = blend(face, length3(k - f3(0, -0.105f, 0.045f)) - 0.085f, 0.05f);                          // chin
    face = blend(face, egg(k - f3(0, -0.022f, 0.152f), 0.025f, 0.030f, 0.034f), 0.022f);              // nose
    face = blend(face, length3(ka - f3(0.072f, -0.045f, 0.098f)) - 0.046f, 0.04f);                     // cheeks
    face = g_min(face, egg(ka - f3(0.150f, -0.01f, 0.0f), 0.022f, 0.038f, 0.028f));
    face = g_max(face, -egg(k - f3(0, -0.088f, 0.148f), 0.036f, 0.004f + 0.026f * q.mouth, 0.045f));
    r = nearer(r, face, (float)P_SKIN);
    const float cap = g_max(length3(k * f3(1.0f, 0.93f, 1.0f) - f3(0, 0.012f, -0.012f)) - 0.172f, -(k.y - 0.105f + 0.30f * ka.x + g_smooth(0.05f, -0.06f, k.z) * 0.17f));  // the hair leaves the brow free
    if (who == 0u) {                                 // Mira: a red scarf, tied under the chin
        const float shell = g_max(length3(k - f3(0, 0.0f, -0.018f)) - 0.186f, k.z - 0.075f + 0.30f * g_max(-k.y, 0.0f) - 0.12f * g_max(k.y, 0.0f));
        r = nearer(r, blend(shell, egg(k - f3(0, -0.175f, -0.02f), 0.125f, 0.060f, 0.13f), 0.05f), (float)P_HAT);
        r = nearer(r, g_max(cap - 0.004f, -(k.z - 0.03f)), (float)P_HAIR);
    } else if (who == 1u) {                          // Otto: bald on top, whiskers, goggles on the forehead
        r = nearer(r, g_max(length3(k - f3(0, -0.02f, -0.02f)) - 0.170f, g_max(k.z - 0.01f, k.y - 0.06f)), (float)P_HAIR);
        r = nearer(r, stick(ka, f3(0.02f, -0.062f, 0.158f), f3(0.090f, -0.082f, 0.125f), 0.026f, 0.014f), (float)P_HAIR);
        r = nearer(r, g_max(length3(ka - f3(0.060f, 0.092f, 0.118f)) - 0.050f, -(length3(ka - f3(0.066f, 0.100f, 0.160f)) - 0.034f)), (float)P_TRIM);
        r = nearer(r, g_max(length3(k) - 0.171f, g_abs(k.y - 0.088f) - 0.016f), (float)P_BOOTS);
    } else if (who == 2u) {                          // Bea: grey hair in a bun, round glasses
        r = nearer(r, cap, (float)P_HAIR); r = nearer(r, length3(k - f3(0, 0.172f, -0.075f)) - 0.078f, (float)P_HAIR);
        const float2 g = f2(length2(f2(ka.x - 0.062f, ka.y - 0.012f)) - 0.046f, k.z - 0.158f + 0.4f * ka.x * ka.x * 6.0f);
        r = nearer(r, length2(g) - 0.0055f, (float)P_TRIM);
    } else if (who == 3u) {                          // Sten: a keeper's cap and a white beard
        r = nearer(r, g_max(egg(k - f3(0, 0.105f, -0.01f), 0.190f, 0.082f, 0.185f), 0.075f - k.y), (float)P_HAT);
        r = nearer(r, tube(k - f3(0, 0.086f, -0.005f), 0.164f, 0.022f), (float)P_HAT);
        r = nearer(r, egg(k - f3(0, 0.098f - 0.30f * (k.z - 0.12f), 0.150f), 0.118f, 0.014f, 0.080f), (float)P_BOOTS);
        float beard = g_max(blend(egg(k - f3(0, -0.125f, 0.055f), 0.128f, 0.130f, 0.105f), egg(k - f3(0, -0.225f, 0.110f), 0.075f, 0.095f, 0.060f), 0.06f), k.y + 0.030f + 0.25f * g_max(0.10f - ka.x, 0.0f));
        beard = g_max(beard, -egg(k - f3(0, -0.088f, 0.160f), 0.040f, 0.010f + 0.024f * q.mouth, 0.06f));
        r = nearer(r, beard + 0.004f * g_sin(k.x * 90.0f) * g_sin(k.y * 40.0f), (float)P_HAIR);
    } else if (who == 4u) {                          // Pip: a constable's cap that is too big
        r = nearer(r, cap, (float)P_HAIR);
        r = nearer(r, g_max(egg(k - f3(0, 0.140f, -0.005f), 0.205f, 0.075f, 0.200f), 0.115f - k.y), (float)P_HAT);
        r = nearer(r, tube(k - f3(0, 0.104f, -0.005f), 0.166f, 0.024f), (float)P_HAT);
        r = nearer(r, egg(k - f3(0, 0.116f - 0.30f * (k.z - 0.12f), 0.155f), 0.122f, 0.014f, 0.084f), (float)P_BOOTS);
        r = nearer(r, length3(k - f3(0, 0.140f, 0.180f)) - 0.022f, (float)P_TRIM);
    } else {                                         // you: an orange rain hat, long at the back, and a scarf
        const float3 b = k - f3(0, 0.052f, -0.012f); const float out = length2(f2(b.x, b.z));
        const float wide_ = 0.186f + 0.28f * g_max(-b.z - 0.02f, 0.0f) + 0.10f * g_max(b.z, 0.0f);
        const float2 edge = f2(g_max(out - wide_, 0.0f), g_max(g_abs(b.y + 0.55f * g_max(out - 0.15f, 0.0f)) - 0.003f, 0.0f)); const float brim = length2(edge) * 0.85f - 0.007f;
        const float crown = g_max(egg(k - f3(0, 0.060f, -0.012f), 0.177f, 0.150f, 0.180f), 0.045f - k.y);
        r = nearer(r, blend(crown, brim, 0.016f), (float)P_HAT);
        r = nearer(r, g_max(egg(k - f3(0, -0.035f, -0.022f), 0.180f, 0.135f, 0.152f) - 0.005f * g_sin(k.x * 70.0f), k.z - 0.050f), (float)P_HAIR);
        r = nearer(r, length2(f2(length2(f2(k.x, k.z * 1.08f + 0.012f)) - 0.092f, k.y + 0.180f)) - 0.036f, (float)P_HAT);
    }
    r.x *= size * 0.9f;
    return r;
}
FN float person_distance(float3 p, uint who, Pose q) { return person_part(p, who, q).x; }
FN Surface person_surface(float3 p, float3 n, uint who, Pose q)
{
    const float3 coat = one_of(who, f3(0.045f, 0.165f, 0.27f), f3(0.24f, 0.115f, 0.050f), f3(0.29f, 0.115f, 0.33f), f3(0.105f, 0.155f, 0.145f), f3(0.085f, 0.145f, 0.30f), f3(0.055f, 0.33f, 0.155f));
    const float3 hair = one_of(who, f3(0.10f, 0.045f, 0.018f), f3(0.52f, 0.13f, 0.025f), f3(0.36f, 0.39f, 0.38f), f3(0.72f, 0.69f, 0.60f), f3(0.16f, 0.075f, 0.030f), f3(0.11f, 0.045f, 0.015f));
    const float3 hat = one_of(who, f3(0.70f, 0.050f, 0.042f), f3(0.2f, 0.1f, 0.05f), f3(0.2f, 0.1f, 0.05f), f3(0.050f, 0.145f, 0.24f), f3(0.035f, 0.13f, 0.40f), f3(0.86f, 0.24f, 0.040f));
    const int part = (int)(person_part(p, who, q).y + 0.5f);
    const float lift = g_abs(g_cos(q.phase)) * q.speed * 0.03f * person_size(who);
    const float weave = 0.86f + 0.28f * noise2(f2(p.x + p.z, p.y) * 46.0f), t = noise2(f2(p.x * 6.0f + p.z * 5.0f, p.y * 5.0f));
    Surface s = matter(0.08f, 0.055f, 0.040f, 0.65f);
    if (part == P_COAT) {
        s = matter(coat.x, coat.y, coat.z, 0.95f); s.color = s.color * weave * (0.8f + 0.4f * t);
        const float3 l = p * (1.0f / person_size(who));
        if (who != 1u && who != 2u && l.z > 0.08f && length2(f2(l.x, (g_fract(l.y * 6.5f) - 0.5f) * 0.154f)) < 0.017f && l.y < 1.2f) s = matter(0.75f, 0.55f, 0.22f, 0.35f);
        const float x = g_abs(l.x), belt = x < 0.222f * (who == 1u ? 1.28f : who == 2u ? 1.12f : who == 3u ? 1.10f : 1.0f) ? g_abs(l.y - 0.900f) : 1.0f;   // not on the sleeves
        if (who == 1u || who == 2u) {                // the smith's apron of leather, the baker's of linen: seam, pocket, straps and strings
            if (who == 1u) { s.color = f3(0.34f, 0.31f, 0.24f) * weave * (0.8f + 0.4f * t); if (g_fract(l.x * 17.0f) < 0.14f) s.color = s.color * 0.62f; }  // his shirt
            const float in = apron(l, who);
            const float3 cloth = who == 1u ? f3(0.150f, 0.070f, 0.032f) : f3(0.72f, 0.65f, 0.52f);
            if (in > 0.0f) {
                s.color = cloth * (weave * (0.72f + 0.56f * t)); s.rough = who == 1u ? 0.55f : 0.95f;
                const float px = g_max(x - 0.085f, g_abs(l.y - 0.765f) - 0.055f);                         // a pocket
                if (g_abs(in - 0.014f) < 0.0035f || g_abs(px) < 0.004f) s.color = s.color * (who == 1u ? 1.9f : 0.62f);
                if (px < 0.0f && l.y > 0.800f) s.color = s.color * 0.75f;
            } else if (in > -0.006f && l.z > 0.0f) s.color = s.color * 0.45f;                                // its shadow on the cloth
            if (l.y > 1.08f && in <= 0.0f && g_abs(x - 0.080f) < 0.014f) s.color = cloth * 0.8f;
            if (belt < 0.011f) s.color = cloth * (who == 1u ? 0.55f : 0.7f);
            if (who == 1u && belt < 0.018f && x < 0.020f && l.z > 0.0f) s = matter(0.80f, 0.53f, 0.14f, 0.25f);
        } else if (belt < 0.020f) {                  // a belt with a buckle
            s = matter(0.090f, 0.042f, 0.020f, 0.45f);
            if (l.z > 0.0f && x < 0.026f && (x > 0.017f || belt > 0.012f)) s = matter(0.80f, 0.53f, 0.14f, 0.25f);
        } else if (l.z > 0.0f) {                     // it is open down the front, one side over the other, and has two pockets
            if (g_abs(l.x - 0.030f) < 0.004f) s.color = s.color * 0.45f;
            const float px = g_max(g_abs(x - 0.125f) - 0.045f, g_abs(l.y - 0.800f) - 0.030f);
            if (px < 0.0f) s.color = s.color * (px > -0.005f || g_abs(l.y - 0.8095f) < 0.0025f ? 0.5f : 0.88f);
        }
        if (who == 4u && l.y > 1.16f) s.color = f3(0.78f, 0.50f, 0.10f) * weave;
        if (who == 5u) {                             // the straps of the bag, and a seam down the back
            if (g_abs(g_abs(l.x) - 0.118f) < 0.021f && l.y > (l.z > 0.0f ? 0.84f : 1.10f)) s = matter(0.20f, 0.095f, 0.040f, 0.7f);
            else if (l.z < 0.0f && g_abs(l.x) < 0.005f) s.color = s.color * 0.55f;
        }
        s.color = s.color * (0.72f + 0.28f * g_smooth(0.0f, 0.05f, g_abs(l.y - (who == 2u ? 0.30f : who == 3u ? 0.46f : 0.66f))));  // the hem
    } else if (part == P_LEGS) { s = matter(0.10f, 0.105f, 0.115f, 0.95f); s.color = s.color * weave; }
    else if (part == P_HAIR) { s = matter(hair.x, hair.y, hair.z, 0.7f); s.color = s.color * (0.7f + 0.6f * noise2(f2(p.x * 90.0f, p.y * 14.0f))); }
    else if (part == P_HAT) {
        s = matter(hat.x, hat.y, hat.z, 0.9f); s.color = s.color * weave;
        const float3 k = p * 22.0f;
        if (who == 5u) {
            const float3 c = head_space(f3(p.x, p.y - lift, p.z) * (1.0f / person_size(who)), q);
            if (c.y < -0.12f) s.color = (g_fract(c.y * 26.0f + 0.3f) < 0.5f ? f3(0.62f, 0.11f, 0.075f) : f3(0.70f, 0.62f, 0.46f)) * weave;  // the scarf
            else {                                   // six seams over the crown, a band, and the edge of the brim
                const float3 v = f3(g_abs(c.x), c.y, g_abs(c.z + 0.012f));
                const float seam = c.y > 0.075f ? g_min(v.x, g_abs(v.z * 0.866f - v.x * 0.5f)) : 1.0f;
                s.rough = 0.70f; s.color = s.color * (1.0f - 0.45f * g_smooth(0.007f, 0.002f, seam)) * (1.0f - 0.40f * g_smooth(0.012f, 0.005f, g_abs(c.y - 0.075f)));
            }
        }
        if (who == 0u && g_sin(k.x) * g_sin(k.y) * g_sin(k.z + 1.0f) > 0.42f) s.color = f3(0.85f, 0.74f, 0.55f);
    } else if (part == P_TRIM && who == 5u) {        // the bag: leather with seams and two buckles, and a striped blanket on top
        const float3 l = p * (1.0f / person_size(who)); const float ax = g_abs(l.x);
        s = matter(0.25f, 0.115f, 0.045f, 0.6f); s.color = s.color * (0.75f + 0.5f * t);
        if (l.y > 1.140f) {
            s = matter(0.10f, 0.20f, 0.30f, 0.95f); if (g_abs(g_fract(l.x * 16.0f) - 0.5f) < 0.10f) s.color = f3(0.66f, 0.58f, 0.42f);
            if (ax > 0.172f) s.color = s.color * (0.55f + 0.45f * g_sin(length2(f2(l.y - 1.195f, l.z + 0.235f)) * 420.0f));
            s.color = s.color * weave;
        }
        if (g_abs(ax - 0.066f) < 0.012f && l.z < -0.20f) s.color = f3(0.11f, 0.050f, 0.022f);
        if (l.z < -0.27f && l.y < 1.10f) {
            if (g_abs(l.y - 0.968f) < 0.006f) s.color = s.color * 0.35f;                                  // under the flap
            const float bx = g_abs(ax - 0.066f), by = g_abs(l.y - 0.990f);
            if (bx < 0.021f && by < 0.018f && (bx > 0.012f || by > 0.010f)) s = matter(0.80f, 0.53f, 0.14f, 0.25f);
        }
    } else if (part == P_TRIM) s = who == 2u ? matter(0.05f, 0.04f, 0.035f, 0.3f) : matter(0.80f, 0.53f, 0.14f, 0.25f);
    else if (part == P_SKIN) {
        const float3 k = head_space(f3(p.x, p.y - lift, p.z) * (1.0f / person_size(who)), q);
        const bool dark = who == 1u || who == 4u;
        s = matter(dark ? 0.47f : 0.74f, dark ? 0.25f : 0.43f, dark ? 0.135f : 0.27f, 0.6f); s.color = s.color * (0.93f + 0.14f * t);
        if (k.y > -0.2f && k.z > 0.02f) {
            const float x = g_abs(k.x);
            const bool joy = q.feel > 0.5f && q.feel < 1.5f, rage = q.feel > 1.5f && q.feel < 2.5f, grief = q.feel > 2.5f && q.feel < 3.5f, fear = q.feel > 3.5f && q.feel < 4.5f, shock = q.feel > 4.5f;
            const float blush = g_smooth(0.05f, 0.0f, length2(f2(x - 0.082f, k.y + 0.045f)));
            s.color = mix3(s.color, f3(0.78f, 0.24f, 0.16f), g_sat((joy ? 0.55f : rage ? 0.45f : fear ? 0.05f : 0.32f) * blush + (rage ? 0.12f : 0.0f) + 0.35f * g_smooth(0.028f, 0.010f, length2(f2(k.x, k.y + 0.024f))) * (k.z > 0.155f ? 1.0f : 0.0f)));
            if (fear) s.color = mix3(s.color, f3(0.55f, 0.52f, 0.42f), 0.22f);
            // Eyes: how far they stand open, and what a lid covers.
            const float open = (1.0f - q.blink) * (fear ? 1.22f : shock ? 1.30f : 1.0f);
            const float2 e = f2(x - 0.060f, k.y - 0.014f); const float lid = length2(f2(e.x / g_max(open * 0.92f, 1.0f), e.y / g_max(open, 0.06f)));
            const float look = g_clamp(q.yaw * -0.02f, -0.008f, 0.008f) * (k.x > 0.0f ? 1.0f : -1.0f);
            const float iris = length2(f2(e.x + look, e.y + (grief ? 0.005f : 0.0f))), small = fear ? 0.70f : shock ? 0.80f : 1.0f;
            const float over = rage ? e.y - 0.007f - 0.50f * e.x : grief ? e.y - 0.006f + 0.45f * e.x : joy ? -0.004f - 9.0f * e.x * e.x - e.y : -1.0f;
            if (lid < 0.0345f) { if (e.y > 0.003f) s = matter(0.16f, 0.10f, 0.07f, 0.8f); else s.color = s.color * 0.80f; }                                      // the edge of the lids
            if (lid < 0.029f) {
                if (over > 0.0f) { s = matter(dark ? 0.40f : 0.62f, dark ? 0.20f : 0.33f, dark ? 0.11f : 0.21f, 0.6f); if (over < 0.0045f) s = matter(0.13f, 0.08f, 0.06f, 0.8f); }
                else {
                    s = matter(0.80f, 0.77f, 0.68f, 0.12f);
                    if (iris < 0.0185f * small) s = matter(0.06f, 0.19f, 0.20f, 0.08f);
                    if (iris < 0.0108f * small) s = matter(0.008f, 0.010f, 0.012f, 0.05f);
                    if (open > 0.4f && length2(f2(k.x - (k.x > 0.0f ? 0.066f : -0.054f), k.y - 0.0205f)) < 0.0050f) { s = matter(1.0f, 0.95f, 0.85f, 0.2f); s.glow = 0.30f; }
                }
            }
            // Brows: from the nose outwards.
            const float raise = (joy ? 0.010f : grief ? 0.010f : fear ? 0.018f : shock ? 0.028f : rage ? -0.008f : 0.0f) * (who == 3u || who == 4u ? 0.45f : 1.0f);
            const float slope = rage ? 0.55f : grief ? -0.50f : fear ? -0.42f : -0.15f, u = x - 0.060f;
            if (g_abs(k.y - 0.060f - raise - slope * u + 6.0f * u * u) < 0.0088f - 0.08f * g_abs(u) && g_abs(u) < 0.037f) s = matter(hair.x * 0.8f, hair.y * 0.8f, hair.z * 0.8f, 0.9f);
            if (rage && g_abs(x - 0.012f) < 0.0025f && g_abs(k.y - 0.058f) < 0.014f) s.color = s.color * 0.6f;   // a crease between them
            // Mouth: how wide, how bent, how open.
            const float half_ = joy ? 0.052f : rage ? 0.043f : grief ? 0.036f : shock ? 0.024f : 0.040f, m = k.x / half_;
            const float corner = joy ? 0.020f : rage ? -0.013f : grief ? -0.015f : fear ? -0.006f : shock ? 0.0f : 0.004f;
            const float middle = k.y + 0.090f - corner * (m * m - 0.45f) - (fear ? 0.0035f * g_sin(k.x * 190.0f) : 0.0f);
            const float lip = g_abs(middle) - 0.0050f - (shock ? 0.030f : 0.026f) * q.mouth * g_max(1.0f - m * m, 0.0f);
            if (lip < 0.0f && g_abs(m) < 1.0f) {
                s = matter(0.50f, 0.13f, 0.095f, 0.5f);
                if (q.mouth > 0.10f && lip < -0.0045f) s = (joy || rage || fear) && middle > 0.012f * q.mouth - 0.001f ? matter(0.78f, 0.74f, 0.64f, 0.25f) : middle < -0.012f * q.mouth ? matter(0.55f, 0.12f, 0.10f, 0.4f) : matter(0.09f, 0.015f, 0.012f, 0.5f);
            }
            if (grief && length2(f2(x - 0.070f, (k.y + 0.040f) * (k.y > -0.040f ? 0.45f : 1.0f))) < 0.0075f) { s = matter(0.40f, 0.58f, 0.68f, 0.05f); s.glow = 0.05f; }  // a tear
            if (fear && length2(f2(k.x - 0.108f, (k.y - 0.048f) * (k.y > 0.048f ? 0.5f : 1.0f))) < 0.0075f) { s = matter(0.40f, 0.58f, 0.68f, 0.05f); s.glow = 0.05f; }  // cold sweat
        }
    }
    return s;
}

// ---- Kiko: his feet are at 0, he is 0.30 m high ----
// pose: beat of the wings, 1 flying to 0 sitting, mouth, blink. mind: feeling, nothing, head yaw, how far he leans forward.
#define BIRD 0.78f
FN float3 bird_space(float3 p, Pose q)               // y along his back to the head, -z out of his back
{
    const float c = g_cos(q.pitch), s = g_sin(q.pitch);
    p.y -= 0.155f; return f3(p.x, p.y * c + p.z * s, p.z * c - p.y * s);
}
FN float3 bird_head(float3 p, Pose q)                // upright, however he leans
{
    p = p - f3(0, 0.175f + 0.135f * g_cos(q.pitch), 0.025f + 0.135f * g_sin(q.pitch));
    const float2 a = turn2(p.xz, q.yaw); return f3(a.x, p.y, a.y);
}
FN float3 wing_space(float3 b, Pose q)               // along the open wing, across it to the front, and up out of it
{
    const float a = 0.12f + 0.70f * g_sin(q.phase), c = g_cos(a), s = g_sin(a), x = g_abs(b.x) - 0.045f, y = 0.030f - b.z;
    float2 w = f2(x * c + y * s, y * c - x * s);
    const float joint = 0.15f * q.speed;
    if (w.x > joint) {                               // the hand of the wing comes after the arm
        const float a2 = 0.50f * g_sin(q.phase - 1.1f) - 0.12f, c2 = g_cos(a2), s2 = g_sin(a2), u = w.x - joint;
        w = f2(joint + u * c2 + w.y * s2, w.y * c2 - u * s2);
    }
    return f3(w.x, b.y - 0.055f, w.y);
}
enum { B_BODY, B_HEAD, B_BEAK, B_WING, B_TAIL, B_FOOT, B_CREST };
FN float2 bird_part(float3 p, Pose q)
{
    p = p * (1.0f / BIRD);
    const float3 b = bird_space(p, q), h = bird_head(p, q); const float bx = g_abs(b.x), folded = 1.0f - q.speed;
    float d = blend(egg(b - f3(0, -0.005f, 0), 0.068f, 0.115f, 0.074f), length3(b - f3(0, 0.055f, 0.016f)) - 0.066f, 0.04f);
    d = blend(d, stick(b, f3(0, -0.08f, -0.01f), f3(0, -0.16f, -0.028f), 0.045f, 0.020f), 0.04f);
    float2 r = f2(d, (float)B_BODY);
    r = nearer(r, blend(length3(h) - 0.064f, d, 0.035f), (float)B_HEAD);
    r = nearer(r, g_min(stick(h, f3(0, 0.006f, 0.052f), f3(0, -0.006f, 0.086f), 0.030f, 0.021f), stick(h, f3(0, -0.006f, 0.086f), f3(0, -0.044f, 0.088f), 0.020f, 0.005f)), (float)B_BEAK);
    r = nearer(r, stick(h, f3(0, -0.028f - 0.012f * q.mouth, 0.045f), f3(0, -0.036f - 0.022f * q.mouth, 0.070f), 0.018f, 0.011f), (float)B_BEAK);
    const float up = q.feel > 1.5f ? 0.030f : 0.0f;  // his crest stands up when something is wrong
    r = nearer(r, stick(f3(g_abs(h.x), h.y, h.z), f3(0.006f, 0.052f, -0.012f), f3(0.016f, 0.074f + up, -0.066f + up), 0.017f, 0.005f), (float)B_CREST);
    // Tail: two long feathers and a shorter one on each side.
    const float3 t = f3(bx, b.y, b.z + 0.034f + 0.05f * (b.y + 0.12f));
    r = nearer(r, g_min(box3(t - f3(0.011f, -0.235f, 0), 0.008f, 0.125f, 0.001f), box3(t - f3(0.030f, -0.190f, -0.004f), 0.009f, 0.085f, 0.001f)) - 0.005f, (float)B_TAIL);
    if (q.speed > 0.03f) {
        const float3 w = wing_space(b, q); const float v = w.x / (0.40f * q.speed);
        const float finger = g_abs(g_fract(w.x * 21.0f) - 0.5f) * g_smooth(0.15f, 0.6f, v);
        const float side = g_max(g_max(w.y - 0.045f + 0.16f * v * v, -0.115f - 0.045f * v + 0.050f * finger - w.y), g_max(w.x - 0.40f * q.speed, -w.x));
        const float thick = g_abs(w.z + 0.5f * w.y * w.y) - 0.008f * (1.2f - g_sat(v));
        r = nearer(r, (length2(f2(g_max(side, 0.0f), g_max(thick, 0.0f))) + g_min(g_max(side, thick), 0.0f) - 0.003f) * 0.72f, (float)B_WING);
    }
    if (folded > 0.03f) {                            // folded: over his sides, the points crossed on the tail
        const float3 w = f3(bx - 0.060f + 0.35f * g_max(-b.y - 0.02f, 0.0f), b.y + 0.030f, b.z + 0.026f);
        r = nearer(r, egg(w, 0.024f * folded, 0.140f, 0.055f), (float)B_WING);
        const float3 a = f3(g_abs(p.x), p.y, p.z);
        r = nearer(r, g_min(stick(a, f3(0.028f, 0.075f, 0.005f), f3(0.030f, 0.012f, 0.012f), 0.020f, 0.009f), g_min(stick(a, f3(0.026f, 0.007f, -0.020f), f3(0.022f, 0.007f, 0.045f), 0.008f, 0.006f), stick(a, f3(0.034f, 0.007f, 0.005f), f3(0.044f, 0.007f, 0.042f), 0.008f, 0.006f))) + 0.02f * q.speed, (float)B_FOOT);
    }
    r.x *= BIRD * 0.88f; return r;
}
FN float parrot_distance(float3 p, Pose q) { return bird_part(p, q).x; }
FN Surface parrot_surface(float3 p, float3 n, Pose q)
{
    const int part = (int)(bird_part(p, q).y + 0.5f);
    p = p * (1.0f / BIRD);
    const float3 b = bird_space(p, q), h = bird_head(p, q);
    const float3 red = f3(0.72f, 0.045f, 0.030f), gold = f3(0.85f, 0.47f, 0.035f), blue = f3(0.030f, 0.13f, 0.50f);
    // Small feathers in rows, like tiles, each a little darker at its root.
    const float row = b.y * 48.0f, across = (b.x + b.z * 0.7f) * 42.0f + 0.5f * g_floor(row), tile = length2(f2(g_fract(across) - 0.5f, g_fract(row) * 0.7f));
    Surface s = matter(red.x, red.y, red.z, 0.75f); s.color = s.color * (0.74f + 0.42f * g_smooth(0.62f, 0.25f, tile));
    if (part == B_BEAK) return matter(0.055f, 0.050f, 0.048f, 0.25f);
    if (part == B_FOOT) return matter(0.16f, 0.13f, 0.11f, 0.6f);
    if (part == B_CREST) return matter(0.80f, 0.10f, 0.03f, 0.7f);
    if (part == B_TAIL) { s.color = mix3(red, blue, g_smooth(-0.18f, -0.26f, b.y)) * (0.7f + 0.3f * g_smooth(0.0f, 0.004f, g_abs(g_abs(b.x) - 0.011f))); return s; }
    if (part == B_HEAD) {
        const float x = g_abs(h.x);
        if (h.z > 0.0f && x > 0.018f && length2(f2(h.y - 0.004f, h.z - 0.034f)) < 0.034f) s = matter(0.80f, 0.74f, 0.64f, 0.7f);  // his bare cheeks
        const float2 e = f2(h.y - 0.014f, h.z - 0.036f); const float eye = length2(e);
        if (x > 0.02f && eye < 0.0165f) {
            s = q.blink > 0.5f || (q.feel > 0.5f && q.feel < 1.5f && e.x < -0.003f) ? matter(0.62f, 0.52f, 0.42f, 0.7f) : matter(0.80f, 0.60f, 0.12f, 0.1f);
            if (q.blink < 0.5f && eye < (q.feel > 3.5f ? 0.006f : 0.0095f)) s = matter(0.008f, 0.008f, 0.01f, 0.05f);
            if (q.blink < 0.5f && length2(e - f2(0.005f, 0.004f)) < 0.003f) { s = matter(1, 0.95f, 0.85f, 0.2f); s.glow = 0.3f; }
        }
        return s;
    }
    if (part == B_WING) {                            // red, then gold, then blue: short feathers over long ones
        float along, down;
        if (q.speed > 0.5f) { const float3 w = wing_space(b, q); along = w.x; down = (0.045f - 0.16f * w.x * w.x * 6.0f - w.y) * (1.0f / 0.16f); }
        else { along = b.z * 0.9f; down = 0.52f - 4.2f * b.y; }
        const float rows = down * 5.0f, f = g_fract(along * 21.0f * (down > 0.62f ? 1.0f : 1.6f) + 0.5f * g_floor(rows) * (down > 0.62f ? 0.0f : 1.0f));
        s.color = down < 0.36f ? red : down < 0.62f ? gold : blue;
        s.color = s.color * (0.55f + 0.45f * g_smooth(0.0f, 0.13f, g_min(f, 1.0f - f))) * (down < 0.62f ? 0.70f + 0.30f * g_smooth(1.0f, 0.75f, g_fract(rows)) : 1.0f);
        if (down > 0.62f && g_abs(f - 0.5f) < 0.045f) s.color = s.color * 1.5f;                             // the shaft of a feather
    }
    return s;
}
FN float tall_distance(float3 p, float time)        // four metres of something that is thin
{
    p.x += 0.10f * g_sin(time * 0.7f) * p.y * 0.25f;
    const float3 a = f3(g_abs(p.x), p.y, p.z);
    float d = stick(a, f3(0.09f, 0, 0), f3(0.07f, 1.75f, 0), 0.05f, 0.07f);
    d = blend(d, stick(p, f3(0, 1.75f, 0), f3(0, 2.95f, 0.05f), 0.14f, 0.18f), 0.15f);
    d = blend(d, stick(a, f3(0.17f, 2.95f, 0), f3(0.33f, 1.75f, 0.05f), 0.055f, 0.040f), 0.08f);
    d = g_min(d, stick(a, f3(0.33f, 1.75f, 0.05f), f3(0.30f, 0.45f, 0.16f), 0.040f, 0.016f));
    return g_min(d, egg(p - f3(0.07f, 3.42f, 0.06f), 0.17f, 0.30f, 0.19f)) * 0.9f;
}
