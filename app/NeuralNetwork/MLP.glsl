#ifndef MLP_GLSL
#define MLP_GLSL

/*
 * Inference of a multi-layer perceptron with cooperative vector instructions. This is the shader side of the MLP
 * class in src/MLP.h, which loads the network.
 *
 * The shape of the network is given by specialization constants, see MLP::getSpecializationInfo(). A shader with
 * specialization constants of its own defines MLP_FIRST_CONSTANT_ID before including this file and uses
 * MLP::appendSpecializationConstants().
 *
 * Declare the block holding the network in the including shader:
 *
 *     layout(set = 0, binding = 0, scalar) readonly buffer MLPLocations {
 *         uvec2 params;
 *         uvec2 weightOffsets;
 *         uvec2 biasOffsets;
 *     } locMlp;
 *
 * and evaluate the network with:
 *
 *     MLP mlp = MLP(locMlp.params, locMlp.weightOffsets, locMlp.biasOffsets);
 *     MLPInput inputVec;
 *     MLPOutput outputVec;
 *     // fill in inputVec
 *     mlpForward(mlp, inputVec, outputVec);
 *
 * Every hidden layer is followed by a ReLU. No activation is applied to the output layer.
 */

#extension GL_NV_cooperative_vector : require
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_buffer_reference_uvec2 : require

// Weights, biases and the vectors flowing between the layers are all half precision
#define MLP_COMPONENT_TYPE gl_ComponentTypeFloat16NV

// First specialization constant ID of the network, must match MLP::appendSpecializationConstants()
#ifndef MLP_FIRST_CONSTANT_ID
#define MLP_FIRST_CONSTANT_ID 0
#endif

// Shape of the network, set by MLP::getSpecializationInfo() or MLP::appendSpecializationConstants()
layout(constant_id = MLP_FIRST_CONSTANT_ID + 0) const int MLP_INPUT_COUNT = 2;
layout(constant_id = MLP_FIRST_CONSTANT_ID + 1) const int MLP_OUTPUT_COUNT = 3;
layout(constant_id = MLP_FIRST_CONSTANT_ID + 2) const int MLP_LAYER_COUNT = 4;
layout(constant_id = MLP_FIRST_CONSTANT_ID + 3) const int MLP_HIDDEN_WIDTH = 64;

// GLSL has no typedef
#define MLPInput coopvecNV<float16_t, MLP_INPUT_COUNT>
#define MLPOutput coopvecNV<float16_t, MLP_OUTPUT_COUNT>
#define MLPHidden coopvecNV<float16_t, MLP_HIDDEN_WIDTH>

// All the weights and biases of the network, laid out back to back
layout(buffer_reference, scalar) readonly buffer MLPParam {
    float16_t values[];
};

// Offsets of each layer's weights or biases in MLPParam
layout(buffer_reference, scalar) readonly buffer MLPOffset {
    uint values[];
};

// Addresses of the buffers above, matching Mandrill::MLPLocations
struct MLP {
    uvec2 params;
    uvec2 weightOffsets;
    uvec2 biasOffsets;
};

void mlpForward(MLP mlp, in MLPInput inputVec, out MLPOutput outputVec)
{
    MLPParam params = MLPParam(mlp.params);
    MLPOffset weightOffsets = MLPOffset(mlp.weightOffsets);
    MLPOffset biasOffsets = MLPOffset(mlp.biasOffsets);

    MLPHidden hiddenVec;

    /* Input layer */
    coopVecMatMulAddNV(hiddenVec, inputVec, MLP_COMPONENT_TYPE, params.values, weightOffsets.values[0],
                       MLP_COMPONENT_TYPE, params.values, biasOffsets.values[0], MLP_COMPONENT_TYPE, MLP_HIDDEN_WIDTH,
                       MLP_INPUT_COUNT, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV, false, 0);

    hiddenVec = max(MLPHidden(float16_t(0)), hiddenVec);

    /* Hidden layers */
    for (int i = 1; i < MLP_LAYER_COUNT - 1; i++) {
        coopVecMatMulAddNV(hiddenVec, hiddenVec, MLP_COMPONENT_TYPE, params.values, weightOffsets.values[i],
                           MLP_COMPONENT_TYPE, params.values, biasOffsets.values[i], MLP_COMPONENT_TYPE,
                           MLP_HIDDEN_WIDTH, MLP_HIDDEN_WIDTH, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV,
                           false, 0);

        hiddenVec = max(MLPHidden(float16_t(0)), hiddenVec);
    }

    /* Output layer, activation is left to the caller */
    coopVecMatMulAddNV(outputVec, hiddenVec, MLP_COMPONENT_TYPE, params.values,
                       weightOffsets.values[MLP_LAYER_COUNT - 1], MLP_COMPONENT_TYPE, params.values,
                       biasOffsets.values[MLP_LAYER_COUNT - 1], MLP_COMPONENT_TYPE, MLP_OUTPUT_COUNT,
                       MLP_HIDDEN_WIDTH, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV, false, 0);
}

#endif
