#version 460

#extension GL_GOOGLE_include_directive : require

#include "MLP.glsl"

#define M_PI 3.14159265358979323846

layout(location = 0) in vec2 inTexCoord;

layout(location = 0) out vec4 fragColor;

// Background the reference is composited over, must match --background in train.py
const vec3 BACKGROUND = vec3(0.1);

// View modes, must match NeuralNetwork.cpp
const uint MODE_NETWORK = 0;
const uint MODE_REFERENCE = 1;
const uint MODE_SPLIT = 2;
const uint MODE_DIFFERENCE = 3;

// Frequency encoding of the input coordinates, must match encode() in train.py
const int FREQUENCY_COUNT = (MLP_INPUT_COUNT - 2) / 4;

layout(set = 0, binding = 0, scalar) readonly buffer MLPLocations {
    uvec2 params;
    uvec2 weightOffsets;
    uvec2 biasOffsets;
} locMlp;

layout(set = 1, binding = 0) uniform sampler2D referenceImage;

layout(push_constant) uniform PushConstant {
    vec2 resolution;
    vec2 center;
    float zoom;
    float split;
    uint mode;
    float differenceScale;
} pushConstant;

void encode(vec2 p, out MLPInput inputVec)
{
    inputVec[0] = float16_t(p.x);
    inputVec[1] = float16_t(p.y);

    for (int i = 0; i < FREQUENCY_COUNT; i++) {
        vec2 f = exp2(float(i)) * M_PI * p;
        inputVec[2 + 4 * i + 0] = float16_t(sin(f.x));
        inputVec[2 + 4 * i + 1] = float16_t(sin(f.y));
        inputVec[2 + 4 * i + 2] = float16_t(cos(f.x));
        inputVec[2 + 4 * i + 3] = float16_t(cos(f.y));
    }
}

vec3 evaluateNetwork(vec2 p)
{
    MLP mlp = MLP(locMlp.params, locMlp.weightOffsets, locMlp.biasOffsets);

    MLPInput inputVec;
    MLPOutput outputVec;

    encode(p, inputVec);
    mlpForward(mlp, inputVec, outputVec);

    // Sigmoid on the output, as in training
    vec3 color = vec3(float(outputVec[0]), float(outputVec[1]), float(outputVec[2]));
    return 1.0 / (1.0 + exp(-color));
}

vec3 sampleReference(vec2 p)
{
    if (any(lessThan(p, vec2(0.0))) || any(greaterThan(p, vec2(1.0)))) {
        return BACKGROUND;
    }

    // Flip the reference, since the network was trained with the first row at v = 0
    vec4 texel = texture(referenceImage, vec2(p.x, 1.0 - p.y));
    return mix(BACKGROUND, texel.rgb, texel.a);
}

void main()
{
    // Square image with pan and zoom
    vec2 p = inTexCoord - 0.5;
    p.x *= pushConstant.resolution.x / pushConstant.resolution.y;
    p = p / pushConstant.zoom + pushConstant.center + 0.5;

    vec3 color;

    switch (pushConstant.mode) {
    case MODE_REFERENCE:
        color = sampleReference(p);
        break;

    case MODE_SPLIT:
        if (inTexCoord.x < pushConstant.split) {
            color = sampleReference(p);
        } else {
            color = evaluateNetwork(p);
        }

        // Line between the two halves
        if (abs(inTexCoord.x - pushConstant.split) < 0.5 / pushConstant.resolution.x) {
            color = vec3(1.0);
        }
        break;

    case MODE_DIFFERENCE:
        color = vec3(pushConstant.differenceScale) * abs(evaluateNetwork(p) - sampleReference(p));
        break;

    default:
        color = evaluateNetwork(p);
        break;
    }

    fragColor = vec4(color, 1.0);
}
