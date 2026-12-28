// Tiny zero-dependency neural brains for Island: villager social behaviour and Entity stalking tactics.
// Trained offline with scripts/train_island_brain.py and verified against written rules in tests/bench_brain.cpp.
// Total static constexpr weights: 408 + 208 = 616 floats (2464 bytes, under 4 KB). No heap allocations.
#pragma once
#include <math.h>
#include <stdint.h>

namespace isle {

enum Sense {
    S_HOUR_SIN, S_HOUR_COS, S_DARK, S_DISTANCE, S_MOOD, S_TALKING, S_FOLLOWING, S_FIND,
    S_HOME, S_NOON, S_EVENING, S_WHO, S_WEATHER, S_SHUNNED, S_HOT_BELIEF, S_GONE,
    SENSES
};

enum Behaviour {
    B_WORK, B_HOME, B_MEET, B_GREET, B_FOLLOW, B_HELP, B_HIDE, B_WHISPER,
    BEHAVIOURS
};

enum StalkerSense {
    E_DIST, E_COS, E_SIN, E_RUN, E_STARE, E_NIGHTS,
    E_BRAVE, E_DECOY, E_FOOLS, E_TIME, E_COVER, E_BLAMED,
    STALKER_SENSES
};

enum StalkerTactic {
    T_FLANK, T_SPEED, T_AMBUSH, T_SKEPTIC,
    STALKER_TACTICS
};

static constexpr int V_IN = SENSES;            // 16
static constexpr int V_HID = 16;
static constexpr int V_OUT = BEHAVIOURS;       // 8
static constexpr int V_PARAMS = V_IN * V_HID + V_HID + V_HID * V_OUT + V_OUT;  // 408

static constexpr int E_IN = STALKER_SENSES;    // 12
static constexpr int E_HID = 12;
static constexpr int E_OUT = STALKER_TACTICS;  // 4
static constexpr int E_PARAMS = E_IN * E_HID + E_HID + E_HID * E_OUT + E_OUT;  // 208

static constexpr int TOTAL_BRAIN_PARAMS = V_PARAMS + E_PARAMS;                 // 616
static constexpr int TOTAL_BRAIN_BYTES = TOTAL_BRAIN_PARAMS * (int)sizeof(float);

struct BrainTrace {
    bool neural = true;
    int who = -1;
    float inputs[8] = {};
    int inputIds[8] = {};
    float hidden[8] = {};
    float probs[V_OUT] = {};
    int action = B_WORK;
    float confidence = 1.0f;
    float stalker[E_OUT] = {0.0f, 1.0f, 0.0f, 0.0f};
    float stalkerHidden[8] = {};
    bool stalkerActive = false;
};

struct VillagerWeights {
    float w1[V_HID][V_IN];
    float b1[V_HID];
    float w2[V_OUT][V_HID];
    float b2[V_OUT];
};

struct StalkerWeights {
    float w1[E_HID][E_IN];
    float b1[E_HID];
    float w2[E_OUT][E_HID];
    float b2[E_OUT];
};

inline float clampf_(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float sigmoid_(float x) { return 1.0f / (1.0f + expf(-clampf_(x, -12.0f, 12.0f))); }

inline void pickTop8(const float (&in)[V_IN], float (&vals)[8], int (&ids)[8])
{
    bool used[V_IN] = {};
    for (int k = 0; k < 8; k++) {
        int best = 0;
        float bestMag = -1.0f;
        for (int i = 0; i < V_IN; i++) {
            if (used[i]) continue;
            const float mag = fabsf(in[i]);
            if (mag > bestMag) bestMag = mag, best = i;
        }
        used[best] = true;
        ids[k] = best;
        vals[k] = in[best];
    }
}

inline int behaveRules(const float (&in)[V_IN])
{
    if (in[S_TALKING] > 0.5f) return B_GREET;
    if (in[S_FOLLOWING] > 0.5f) return in[S_FIND] > 0.5f && in[S_MOOD] > 0.0f ? B_HELP : B_FOLLOW;
    if (in[S_MOOD] <= -0.6f && in[S_DISTANCE] < 0.2f) return B_HIDE;
    if (in[S_DISTANCE] < 0.09f) return B_GREET;
    if (in[S_DARK] > 0.5f) return B_HOME;
    if (in[S_NOON] > 0.5f || in[S_EVENING] > 0.5f) return B_MEET;
    return B_WORK;
}

// BEGIN_VILLAGER_WEIGHTS
static constexpr VillagerWeights VILLAGER_WEIGHTS = {
    {
        {-0.043375f, -0.096100f, -2.058287f, 0.647122f, -0.278979f, -0.134104f, -1.529145f, -0.093463f, 0.195144f, 0.138932f, 0.558383f, 0.228196f, -2.326600f, -2.735538f, 0.158072f, -3.168527f},
        {0.018328f, 0.183179f, 0.289377f, -3.286246f, -0.312107f, 0.628331f, 0.998968f, -1.414893f, -0.071043f, -0.108456f, 0.079232f, 0.103122f, 0.238908f, 0.169113f, 0.039213f, 0.126894f},
        {-0.038007f, 0.020407f, -1.030887f, -0.673374f, -0.650297f, -0.255332f, -0.716067f, -0.106704f, -0.001792f, -0.300057f, 0.354009f, 0.092844f, -1.043198f, -1.382541f, 0.233118f, -1.855842f},
        {-0.043062f, -0.151612f, 0.163801f, -0.408766f, -2.142768f, -0.520921f, 2.129066f, -0.923212f, -0.316898f, -0.037725f, 0.105942f, -0.083953f, -0.096569f, 0.186786f, 0.162528f, -0.135304f},
        {0.045140f, -0.088809f, 0.011656f, -1.130259f, 1.356199f, 0.320881f, 0.269208f, 0.434961f, -0.020734f, -0.090619f, -0.730424f, -0.210420f, -0.210145f, -0.222109f, -0.027518f, 0.626491f},
        {0.116961f, 0.061412f, -0.023923f, 0.459995f, 1.706728f, -0.724847f, -0.688538f, 1.387373f, -0.347584f, 0.344689f, 0.244284f, 0.113402f, 0.160012f, 0.199686f, 0.839111f, 0.037171f},
        {0.008869f, 0.151472f, 0.192325f, -2.784670f, 0.590924f, 1.041284f, 2.342760f, 0.729666f, -0.303502f, -0.326467f, -0.172348f, -0.074021f, 0.048510f, 0.077641f, 0.150729f, 0.073309f},
        {-0.123501f, -0.319912f, 0.560472f, -1.850835f, 0.344136f, 0.656345f, -1.485689f, 1.212081f, 0.201751f, -0.478908f, -0.329449f, 0.273690f, -0.074886f, 0.197186f, -0.988254f, -0.028050f},
        {0.093050f, -0.113339f, -0.245255f, 0.690575f, 0.432516f, -0.166350f, 1.898836f, 0.779468f, -0.062018f, -0.856680f, -1.041625f, 0.162741f, -0.666235f, -0.213149f, -1.202389f, 0.180403f},
        {-0.102425f, -0.019930f, 0.107644f, -3.910197f, -0.485890f, 0.607824f, -1.225907f, -0.232220f, -0.009564f, -0.075223f, -0.109222f, -0.188986f, 0.118841f, 0.186338f, -0.084566f, 0.079966f},
        {-0.039766f, 0.063540f, 0.324406f, -2.641134f, 0.412103f, 0.871851f, 2.425769f, 0.778585f, 0.175638f, 0.864223f, 0.625711f, 0.088584f, -0.008804f, 0.341636f, -0.361078f, -0.254598f},
        {-0.110127f, 0.164425f, -1.733483f, 1.131165f, 0.578333f, -0.047299f, 1.704013f, 1.121716f, 0.187550f, 0.062407f, -0.833036f, 0.172861f, -1.018023f, -1.641425f, 0.387418f, -0.327626f},
        {-0.078706f, -0.003891f, 0.336112f, 0.914494f, -0.228850f, -0.740291f, 1.553799f, -0.423643f, -0.045198f, 0.602974f, 0.215971f, 0.071083f, -0.396271f, -0.232031f, -1.013420f, 0.025664f},
        {-0.018256f, 0.137354f, 0.001686f, -1.074783f, -0.958139f, 0.261428f, 0.729501f, -1.230086f, 0.150163f, -0.387471f, -0.608184f, -0.053955f, -0.675273f, -0.295120f, 1.303729f, 0.470691f},
        {-0.075188f, -0.027702f, -0.107480f, 2.195288f, 1.782602f, 0.958119f, -1.758731f, -2.691216f, 0.030351f, -0.033706f, 0.093019f, -0.131306f, -0.052062f, -0.141402f, 0.214382f, -0.114293f},
        {-0.186662f, 0.056386f, -0.667950f, -1.542363f, -0.111906f, 1.016721f, -1.533296f, -0.153108f, 0.133588f, 0.640509f, 0.595459f, 0.027196f, -0.749499f, -0.760166f, -0.247611f, -1.045524f},
    },
    {0.529264f, -0.000872f, 0.408376f, -0.887976f, 0.044840f, -0.918627f, 0.497061f, 0.676915f, 0.043075f, 0.567043f, 0.185196f, -0.352863f, -0.321505f, 0.484733f, 0.540590f, 0.772178f},
    {
        {1.190990f, -1.691310f, 0.726574f, -1.414665f, 0.598718f, -1.653733f, -0.931230f, 1.567395f, 2.750029f, -1.036962f, -2.477442f, 1.030839f, -0.021085f, -1.546702f, 0.815911f, 0.042996f},
        {-1.962522f, -1.377503f, -1.351067f, -0.654336f, -1.355228f, 0.124989f, -1.245093f, -0.439552f, -1.038172f, -1.436675f, -1.047282f, -1.838710f, -0.671338f, -1.120752f, 1.180411f, -0.761780f},
        {1.826727f, -0.952021f, -0.493020f, -0.946976f, -0.659904f, 0.640382f, -1.987979f, -0.669531f, -0.416341f, -1.356853f, 0.367449f, -0.141282f, 1.787975f, -2.157558f, 0.684388f, 1.709651f},
        {0.180050f, 2.139428f, 0.474023f, -1.467661f, 1.004409f, -1.234862f, 3.034124f, 1.978499f, -1.276785f, 2.971152f, 2.093765f, -0.569600f, -1.212822f, 0.930115f, 0.608068f, 1.886433f},
        {-0.644924f, 0.887984f, -0.548460f, 2.347027f, -0.243785f, -1.661249f, 0.947910f, -1.696307f, 1.863001f, -1.465589f, 1.255962f, 0.539399f, 1.661720f, 0.667530f, 0.630588f, -0.655347f},
        {0.022642f, -0.812116f, -0.353475f, -0.649144f, 1.865486f, 2.796988f, 0.448580f, 1.026847f, 0.960194f, -0.674480f, 0.817129f, 1.231043f, 0.536279f, -1.325330f, -2.166669f, -0.289324f},
        {-0.063812f, 1.928259f, 0.979191f, 2.374321f, -0.986378f, -1.568167f, -1.114812f, 0.582408f, -1.204477f, 2.116093f, 0.129844f, -0.747885f, 0.262455f, 1.481274f, -2.492050f, -0.157816f},
        {1.141097f, -1.325075f, 1.086754f, -0.478170f, 0.588196f, 1.508091f, -0.784944f, -1.986302f, -1.294407f, -1.541190f, -2.127801f, 1.828741f, -1.106245f, 1.541482f, 0.537052f, 0.498003f},
    },
    {-0.020382f, 0.025384f, -0.593534f, 0.639357f, 0.105789f, -0.431362f, -0.372572f, 0.128461f},
};
// END_VILLAGER_WEIGHTS

// BEGIN_STALKER_WEIGHTS
static constexpr StalkerWeights STALKER_WEIGHTS = {
    {
        {-0.342797f, -0.355154f, -0.500396f, 0.500533f, 0.545505f, -0.428330f, 0.524826f, -0.011690f, -0.539894f, -0.210134f, 0.456070f, -0.046846f},
        {0.563988f, 0.096505f, 0.177997f, -1.181874f, -0.328979f, -0.411686f, 0.683118f, 0.036088f, 1.004393f, 0.279023f, -0.283477f, 0.181697f},
        {0.125510f, 0.740982f, 0.531916f, 0.014743f, 0.425271f, -0.229398f, 0.765482f, 0.263552f, 0.948244f, -0.232883f, -0.174247f, -0.202987f},
        {-0.334093f, -0.004479f, 0.524843f, 0.462400f, -0.093625f, 0.280566f, -0.426188f, -0.533164f, 0.358402f, 0.682034f, -0.250187f, 0.584909f},
        {-0.036845f, -0.482302f, -0.468075f, 0.439817f, 0.200850f, -0.256369f, -0.116583f, 0.039334f, 0.233980f, 0.293746f, -0.677526f, 0.668586f},
        {-0.059287f, 0.136748f, -1.024573f, 0.236566f, 0.392229f, 0.978005f, -0.037012f, 0.529794f, -0.204097f, -0.047383f, -0.174145f, 0.707958f},
        {-0.033349f, -0.088756f, 0.109885f, -0.523015f, 0.374909f, -0.502308f, 0.058475f, 0.340801f, -2.372989f, -0.244331f, -0.011987f, 0.020319f},
        {-0.126606f, 0.314766f, -0.220436f, 0.424440f, 0.034869f, 0.623243f, -0.259376f, 0.123486f, 1.314904f, 0.054135f, 0.640569f, 0.304469f},
        {0.096390f, 0.193603f, 1.862565f, 0.421845f, -0.091999f, 0.681072f, -0.412049f, 0.198575f, -0.075550f, 0.349957f, 0.185597f, 0.189912f},
        {0.042981f, 0.106519f, -2.549332f, 0.107780f, -0.082818f, -0.214590f, -0.249238f, -0.162960f, 0.222544f, -0.568951f, -0.205920f, -0.000694f},
        {0.049521f, 0.063598f, -0.035607f, 0.459246f, -0.155165f, 0.220170f, 0.496419f, -0.369953f, 0.971388f, -0.196954f, -0.523623f, -0.175769f},
        {0.938663f, -0.038640f, 0.035105f, -0.637213f, 0.432035f, -0.266135f, -0.319956f, 0.607262f, 0.994564f, -0.874496f, 0.033283f, -0.039038f},
    },
    {-0.160725f, -0.498696f, 0.414452f, 0.189118f, -0.046436f, 0.013329f, 1.340681f, -0.543545f, 0.088084f, 0.547869f, 0.255968f, -0.320687f},
    {
        {-0.111073f, -0.055738f, 0.223314f, -0.037349f, 0.206516f, -0.124545f, -0.147015f, -0.050576f, 0.074998f, -1.478072f, 0.096987f, -0.045153f},
        {-0.478224f, -1.496907f, -0.602303f, 0.317829f, -0.057192f, -0.136264f, -0.586715f, 0.475075f, 1.078083f, 0.709894f, 0.167999f, -1.053261f},
        {0.587809f, -1.270647f, 0.528758f, -0.300710f, 0.584794f, -0.693517f, 0.244235f, 0.324824f, 0.195089f, -0.018288f, 1.154554f, -1.043942f},
        {0.205926f, 1.042088f, 0.275652f, -0.029526f, 0.411541f, -0.620275f, -1.914475f, 1.963532f, -0.157976f, -0.178885f, 1.310755f, 1.341876f},
    },
    {-0.002981f, 0.088787f, 0.634835f, 0.037695f},
};
// END_STALKER_WEIGHTS

struct VillagerBrain {
    static int eval(const float (&in)[V_IN], float (&probsOut)[V_OUT], float (&hidOut)[V_HID],
                    float &confOut, const VillagerWeights &w = VILLAGER_WEIGHTS)
    {
        float logits[V_OUT];
        for (int h = 0; h < V_HID; h++) {
            float sum = w.b1[h];
            for (int i = 0; i < V_IN; i++) sum += w.w1[h][i] * in[i];
            hidOut[h] = tanhf(sum);
        }
        int best = 0;
        float maxLogit = -1e30f;
        for (int o = 0; o < V_OUT; o++) {
            float sum = w.b2[o];
            for (int h = 0; h < V_HID; h++) sum += w.w2[o][h] * hidOut[h];
            logits[o] = sum;
            if (sum > maxLogit) maxLogit = sum, best = o;
        }
        float expSum = 0.0f;
        for (int o = 0; o < V_OUT; o++) {
            const float e = expf(clampf_(logits[o] - maxLogit, -20.0f, 0.0f));
            probsOut[o] = e;
            expSum += e;
        }
        const float inv = expSum > 0.0f ? 1.0f / expSum : 1.0f;
        for (int o = 0; o < V_OUT; o++) probsOut[o] *= inv;
        confOut = probsOut[best];
        return best;
    }

    static int eval(const float (&in)[V_IN], const VillagerWeights &w = VILLAGER_WEIGHTS)
    {
        float probs[V_OUT];
        float hid[V_HID];
        float conf = 0.0f;
        return eval(in, probs, hid, conf, w);
    }

    static void record(BrainTrace &tr, int who, bool neural, const float (&in)[V_IN],
                       int act, float conf, const float (&probs)[V_OUT], const float (&hid)[V_HID])
    {
        tr.neural = neural;
        tr.who = who;
        pickTop8(in, tr.inputs, tr.inputIds);
        for (int k = 0; k < 8; k++) tr.hidden[k] = neural ? hid[k] : 0.0f;
        for (int o = 0; o < V_OUT; o++) tr.probs[o] = probs[o];
        tr.action = act;
        tr.confidence = conf;
    }
};

struct StalkerBrain {
    static void eval(const float (&in)[E_IN], float (&out)[E_OUT], float (&hidOut)[E_HID],
                     const StalkerWeights &w = STALKER_WEIGHTS)
    {
        for (int h = 0; h < E_HID; h++) {
            float sum = w.b1[h];
            for (int i = 0; i < E_IN; i++) sum += w.w1[h][i] * in[i];
            hidOut[h] = tanhf(sum);
        }
        float raw[E_OUT];
        for (int o = 0; o < E_OUT; o++) {
            float sum = w.b2[o];
            for (int h = 0; h < E_HID; h++) sum += w.w2[o][h] * hidOut[h];
            raw[o] = sum;
        }
        out[T_FLANK] = clampf_(tanhf(raw[T_FLANK]), -1.0f, 1.0f);
        out[T_SPEED] = clampf_(0.8f + 0.4f * sigmoid_(raw[T_SPEED]), 0.8f, 1.2f);
        out[T_AMBUSH] = clampf_(sigmoid_(raw[T_AMBUSH]), 0.0f, 1.0f);
        out[T_SKEPTIC] = clampf_(sigmoid_(raw[T_SKEPTIC]), 0.0f, 1.0f);
    }

    static void eval(const float (&in)[E_IN], float (&out)[E_OUT],
                     const StalkerWeights &w = STALKER_WEIGHTS)
    {
        float hid[E_HID];
        eval(in, out, hid, w);
    }

    static void rules(float (&out)[E_OUT])
    {
        out[T_FLANK] = 0.0f;
        out[T_SPEED] = 1.0f;
        out[T_AMBUSH] = 0.0f;
        out[T_SKEPTIC] = 0.0f;
    }

    static void record(BrainTrace &tr, bool active, const float (&out)[E_OUT], const float (&hid)[E_HID], bool neural)
    {
        tr.stalkerActive = active;
        for (int o = 0; o < E_OUT; o++) tr.stalker[o] = out[o];
        for (int k = 0; k < 8; k++) tr.stalkerHidden[k] = (active && neural) ? hid[k] : 0.0f;
    }
};

}  // namespace isle
