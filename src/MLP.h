#pragma once

#include "Common.h"

#include "Buffer.h"
#include "Device.h"
#include "Shader.h"

namespace Mandrill
{
    /// <summary>
    /// Device addresses of the buffers that hold the network, matching the block a shader declares for them:
    ///
    /// <code>
    /// layout(set = 0, binding = 0, scalar) readonly buffer MLPLocations {
    ///     uvec2 params;
    ///     uvec2 weightOffsets;
    ///     uvec2 biasOffsets;
    /// } locMlp;
    /// </code>
    /// </summary>
    struct MLPLocations {
        /// <summary> Weights and biases of every layer, in inferencing-optimal layout </summary>
        VkDeviceAddress params;
        /// <summary> Offset into params of each layer's weight matrix </summary>
        VkDeviceAddress weightOffsets;
        /// <summary> Offset into params of each layer's bias vector </summary>
        VkDeviceAddress biasOffsets;
    };

    /// <summary>
    /// A multi-layer perceptron that is evaluated in a shader with cooperative vector instructions
    /// (VK_NV_cooperative_vector).
    ///
    /// The weights and biases are read from file, converted to the half-precision inferencing-optimal layout and
    /// uploaded to device buffers. The shader decides what the inputs and outputs mean. See app/NeuralNetwork for an
    /// example, and app/NeuralNetwork/MLP.glsl for the shader side.
    ///
    /// The shape of the network is passed to the shader as specialization constants, see getSpecializationInfo().
    ///
    /// The file format is a flat binary written by app/NeuralNetwork/train.py:
    ///
    /// <code>
    /// uint32                    version, kFileVersion
    /// uint32                    layerCount
    /// for each layer:
    ///     uint32                outputs, rows of the weight matrix
    ///     uint32                inputs, columns of the weight matrix
    ///     float[outputs*inputs] weights, row major
    ///     uint32                biasCount, equal to outputs
    ///     float[biasCount]      biases
    /// </code>
    ///
    /// This is the order of named_parameters() for a PyTorch Sequential of Linear layers.
    /// </summary>
    class MLP
    {
    public:
        MANDRILL_NON_COPYABLE(MLP)

        /// <summary> Version of the file format that this class reads </summary>
        static constexpr uint32_t kFileVersion = 1;

        /// <summary> Number of specialization constants describing the network </summary>
        static constexpr uint32_t kSpecializationConstantCount = 4;

        /// <summary>
        /// Load a network from file. Use isValid() to check if it was loaded.
        /// </summary>
        /// <param name="pDevice">Device to use</param>
        /// <param name="path">Path to the network file</param>
        MANDRILL_API MLP(ptr<Device> pDevice, const std::filesystem::path& path);

        /// <summary>
        /// Destructor for MLP.
        /// </summary>
        MANDRILL_API ~MLP();

        /// <summary>
        /// Attach the network to the shader that runs the inference.
        /// </summary>
        /// <param name="pShader">Shader to attach to</param>
        /// <param name="name">Name the shader gives the block holding the buffer addresses</param>
        MANDRILL_API void attachTo(ptr<Shader> pShader, const std::string& name = "locMlp");

        /// <summary>
        /// Bind the descriptor set of the network. Call after attachTo(). Not needed if all sets are bound with
        /// Shader::bindResources().
        /// </summary>
        /// <param name="cmd">Command buffer to use</param>
        /// <param name="bindPoint">Bind point in pipeline</param>
        MANDRILL_API void bind(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint);

        /// <summary>
        /// Check whether a network was loaded.
        /// </summary>
        /// <returns>True if the network is ready to be used</returns>
        MANDRILL_API bool isValid() const
        {
            return mLayerCount > 0;
        }

        /// <summary>
        /// Get the path the network was loaded from.
        /// </summary>
        /// <returns>Path to the network file</returns>
        MANDRILL_API std::filesystem::path getPath() const
        {
            return mPath;
        }

        /// <summary>
        /// Get how many values the network takes as input.
        /// </summary>
        /// <returns>Width of the input layer</returns>
        MANDRILL_API uint32_t getInputCount() const
        {
            return mInputCount;
        }

        /// <summary>
        /// Get how many values the network produces.
        /// </summary>
        /// <returns>Width of the output layer</returns>
        MANDRILL_API uint32_t getOutputCount() const
        {
            return mOutputCount;
        }

        /// <summary>
        /// Get how many layers the network has, counting the input and the output layer.
        /// </summary>
        /// <returns>Number of layers</returns>
        MANDRILL_API uint32_t getLayerCount() const
        {
            return mLayerCount;
        }

        /// <summary>
        /// Get the output width of the first layer. mlpForward() in MLP.glsl requires all hidden layers to have this
        /// width.
        /// </summary>
        /// <returns>Width of a hidden layer</returns>
        MANDRILL_API uint32_t getHiddenWidth() const
        {
            return mHiddenWidth;
        }

        /// <summary>
        /// Get the specialization constants that describe the network, as constant IDs 0 to 3: input count, output
        /// count, layer count and hidden width. Use appendSpecializationConstants() instead if the shader has constants
        /// of its own.
        ///
        /// The returned pointer stays valid for the lifetime of the MLP.
        /// </summary>
        /// <returns>Specialization info to pass to ShaderDesc, or nullptr if no network was loaded</returns>
        MANDRILL_API const VkSpecializationInfo* getSpecializationInfo() const
        {
            return isValid() ? &mSpecializationInfo : nullptr;
        }

        /// <summary>
        /// Append the constants that describe the network to a list of specialization constants, for shaders that have
        /// constants of their own.
        ///
        /// The network uses kSpecializationConstantCount consecutive IDs starting at firstConstantId. Define
        /// MLP_FIRST_CONSTANT_ID to the same value before including MLP.glsl.
        /// </summary>
        /// <param name="mapEntries">Map entries to append to, to be pointed at by pMapEntries</param>
        /// <param name="values">Constant values to append to, to be pointed at by pData</param>
        /// <param name="firstConstantId">ID the first of the network's constants gets</param>
        MANDRILL_API void appendSpecializationConstants(std::vector<VkSpecializationMapEntry>& mapEntries,
                                                        std::vector<uint32_t>& values, uint32_t firstConstantId) const;

    private:
        // One layer as read from file
        struct Layer {
            uint32_t inputs;
            uint32_t outputs;
            std::vector<float> weights;
            std::vector<float> biases;
        };

        bool readFile(const std::filesystem::path& path, std::vector<Layer>& layers);
        void warnUnlessPlainStack(const std::filesystem::path& path, const std::vector<Layer>& layers) const;
        void createBuffers(const std::vector<Layer>& layers);
        void setupSpecializationConstants();

        void setupCooperativeVector(bool printDebug = false);
        size_t coopVecQuerySize(uint32_t rows, uint32_t columns) const;
        void coopVecConvert(void* pDst, size_t dstSize, const void* pSrc, uint32_t rows, uint32_t columns) const;

        ptr<Device> mpDevice;

        std::filesystem::path mPath;

        uint32_t mInputCount = 0;
        uint32_t mOutputCount = 0;
        uint32_t mLayerCount = 0;
        uint32_t mHiddenWidth = 0;

        PFN_vkConvertCooperativeVectorMatrixNV mpfnVkConvertCooperativeVectorMatrixNV = nullptr;

        ptr<Buffer> mpParams;
        ptr<Buffer> mpWeightOffsets;
        ptr<Buffer> mpBiasOffsets;

        // Addresses of the three buffers above, and the shader they are attached to
        ptr<Buffer> mpLocations;
        ptr<Shader> mpShader;
        std::string mResourceName;

        // Kept alive because the specialization info points into them
        std::array<uint32_t, kSpecializationConstantCount> mSpecializationConstants = {};
        std::array<VkSpecializationMapEntry, kSpecializationConstantCount> mSpecializationMapEntries = {};
        VkSpecializationInfo mSpecializationInfo = {};
    };
} // namespace Mandrill
