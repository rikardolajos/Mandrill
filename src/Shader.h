#pragma once

#include "Common.h"

#include "Descriptor.h"
#include "Device.h"
#include "DynamicBuffer.h"

namespace Mandrill
{
    struct ShaderDesc {
        /// <summary>
        /// Path to shader source code
        /// </summary>
        std::filesystem::path filename;

        /// <summary>
        /// Entry point of shader (typically "main")
        /// </summary>
        std::string entry;

        /// <summary>
        /// Shader stage
        /// </summary>
        VkShaderStageFlagBits stageFlags;

        /// <summary>
        /// Optional specialization info constants
        /// </summary>
        const VkSpecializationInfo* pSpecializationInfo;

        /// <summary>
        /// Shader description constructor, used to create a shader module.
        /// </summary>
        /// <param name="filename">Path to shader source code</param>
        /// <param name="entry">Entry point of shader (typically "main")</param>
        /// <param name="stageFlags">Shader stage</param>
        /// <param name="pSpecializationInfo">Optional setup for specialization constants</param>
        MANDRILL_API ShaderDesc(std::filesystem::path filename, std::string entry, VkShaderStageFlagBits stageFlags,
                                const VkSpecializationInfo* pSpecializationInfo = nullptr)
            : filename(filename), entry(entry), stageFlags(stageFlags), pSpecializationInfo(pSpecializationInfo)
        {
        }
    };

    /// <summary>
    /// Shader class that abstracts the handling of Vulkan shaders. This class manages shader modules and hot reloading
    /// of shader source code during execution.
    ///
    /// Resources are attached by name with setResource(), and the set, binding and descriptor type are taken from the
    /// shader reflection. Call bindResources() to bind them for a draw or dispatch. Data that changes every frame
    /// should be in a dynamic buffer that is attached once.
    ///
    /// A DynamicBuffer with one copy per frame in flight is bound with the offset of the current frame. Resources that
    /// are indexed by something else, such as a per-mesh transform, are bound with bindResourcesWithOffsets().
    /// </summary>
    class Shader
    {
    public:
        MANDRILL_NON_COPYABLE(Shader)

        /// <summary>
        /// Where a named resource lives in the shader, as reflected from the SPIR-V.
        /// </summary>
        struct ResourceInfo {
            /// <summary> Descriptor set the resource belongs to </summary>
            uint32_t set;
            /// <summary> Binding number within the set </summary>
            uint32_t binding;
            /// <summary> Descriptor type reflected for the binding </summary>
            VkDescriptorType type;
            /// <summary> Number of descriptors, greater than one for arrays </summary>
            uint32_t count;
        };

        /// <summary>
        /// Create a new shader.
        /// </summary>
        /// <param name="pDevice">Device to use</param>
        /// <param name="desc">Description of shader being created</param>
        MANDRILL_API Shader(ptr<Device> pDevice, const std::vector<ShaderDesc>& desc);

        /// <summary>
        /// Destructor for shader.
        /// </summary>
        MANDRILL_API ~Shader();

        /// <summary>
        /// Reload shader code from disk and recompile it. Attached resources are kept.
        /// </summary>
        MANDRILL_API void reload();

        /// <summary>
        /// Attach a buffer to a named resource in the shader.
        /// </summary>
        /// <param name="name">Name of the resource in the shader. Either the variable name, or the block type name
        /// for blocks that are declared without an instance name.</param>
        /// <param name="pBuffer">Buffer to attach</param>
        /// <param name="offset">Offset into the buffer</param>
        /// <param name="range">Range of the buffer to expose</param>
        MANDRILL_API void setResource(const std::string& name, ptr<Buffer> pBuffer, VkDeviceSize offset = 0,
                                      VkDeviceSize range = VK_WHOLE_SIZE);

        /// <summary>
        /// Attach a buffer that holds one copy per frame in flight to a named resource in the shader. The block type
        /// name has to end with *Dynamic.
        /// </summary>
        /// <param name="name">Name of the resource in the shader. Either the variable name, or the block type name
        /// for blocks that are declared without an instance name.</param>
        /// <param name="pBuffer">Buffer to attach, with one element per frame in flight</param>
        MANDRILL_API void setResource(const std::string& name, ptr<DynamicBuffer> pBuffer);

        /// <summary>
        /// Attach a texture to a named combined image sampler in the shader.
        /// </summary>
        /// <param name="name">Name of the resource in the shader</param>
        /// <param name="pTexture">Texture to attach</param>
        MANDRILL_API void setResource(const std::string& name, ptr<Texture> pTexture);

        /// <summary>
        /// Attach an array of textures to a named combined image sampler array in the shader.
        /// </summary>
        /// <param name="name">Name of the resource in the shader</param>
        /// <param name="textures">Textures to attach</param>
        MANDRILL_API void setResource(const std::string& name, const std::vector<ptr<Texture>>& textures);

        /// <summary>
        /// Attach an image to a named storage image or input attachment in the shader.
        /// </summary>
        /// <param name="name">Name of the resource in the shader</param>
        /// <param name="pImage">Image to attach</param>
        /// <param name="layout">Layout the image will be in when accessed. Defaults to the layout implied by the
        /// descriptor type.</param>
        MANDRILL_API void setResource(const std::string& name, ptr<Image> pImage,
                                      VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED);

        /// <summary>
        /// Attach an acceleration structure to a named resource in the shader.
        /// </summary>
        /// <param name="name">Name of the resource in the shader</param>
        /// <param name="pAccelerationStructure">Acceleration structure to attach</param>
        MANDRILL_API void setResource(const std::string& name, ptr<AccelerationStructure> pAccelerationStructure);

        /// <summary>
        /// Bind every descriptor set that has resources attached to it, using the current frame's copy of any
        /// per-frame resource.
        /// </summary>
        /// <param name="cmd">Command buffer to use</param>
        /// <param name="bindPoint">Bind point in pipeline</param>
        MANDRILL_API void bindResources(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint);

        /// <summary>
        /// Bind one descriptor set for a given frame in flight, using that frame's copy of any DynamicBuffer.
        /// </summary>
        /// <param name="cmd">Command buffer to use</param>
        /// <param name="bindPoint">Bind point in pipeline</param>
        /// <param name="set">Set to bind</param>
        /// <param name="frameInFlightIndex">Which copy of the per-frame resources to use, the current frame by
        /// default</param>
        MANDRILL_API void bindResources(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint, uint32_t set,
                                        uint32_t frameInFlightIndex = kCurrentFrameInFlight);

        /// <summary>
        /// Bind one descriptor set with explicit dynamic offsets, for dynamic descriptors that are not indexed by
        /// frame.
        /// </summary>
        /// <param name="cmd">Command buffer to use</param>
        /// <param name="bindPoint">Bind point in pipeline</param>
        /// <param name="set">Set to bind</param>
        /// <param name="dynamicOffsets">Offsets for the dynamic descriptors in the set, in binding order</param>
        MANDRILL_API void bindResourcesWithOffsets(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint, uint32_t set,
                                                   const std::vector<uint32_t>& dynamicOffsets);

        /// <summary>
        /// Check whether the shader has a resource with a given name.
        /// </summary>
        /// <param name="name">Name of the resource in the shader</param>
        /// <returns>True if the shader declares it</returns>
        MANDRILL_API bool hasResource(const std::string& name) const
        {
            return mResourceInfos.count(name) > 0;
        }

        /// <summary>
        /// Get where a named resource lives in the shader.
        /// </summary>
        /// <param name="name">Name of the resource in the shader</param>
        /// <returns>Reflected information, or nothing if the shader does not declare it</returns>
        MANDRILL_API std::optional<ResourceInfo> getResourceInfo(const std::string& name) const
        {
            auto found = mResourceInfos.find(name);
            return found == mResourceInfos.end() ? std::nullopt : std::optional<ResourceInfo>(found->second);
        }

        /// <summary>
        /// Get shader module handles.
        /// </summary>
        /// <returns>Vector of shader module handles</returns>
        MANDRILL_API std::vector<VkShaderModule> getModules() const
        {
            return mModules;
        }

        /// <summary>
        /// Get pipeline shader stage create infos.
        /// </summary>
        /// <returns>Vector of pipeline shader stage create infos</returns>
        MANDRILL_API std::vector<VkPipelineShaderStageCreateInfo> getStages() const
        {
            return mStages;
        }

        /// <summary>
        /// Get the descriptor set layout of one set.
        /// </summary>
        /// <param name="set">Set index</param>
        /// <returns>Descriptor set layout</returns>
        MANDRILL_API VkDescriptorSetLayout getDescriptorSetLayout(uint32_t set) const
        {
            return mDescriptorSetLayouts[set];
        }

        /// <summary>
        /// Get the descriptor set layouts.
        /// </summary>
        /// <returns>Vector of descriptor set layouts</returns>
        MANDRILL_API const std::vector<VkDescriptorSetLayout>& getDescriptorSetLayouts() const
        {
            return mDescriptorSetLayouts;
        }

        /// <summary>
        /// Get the push constant ranges.
        /// </summary>
        /// <returns>Vector of push constant ranges</returns>
        MANDRILL_API const std::vector<VkPushConstantRange>& getPushConstantRanges() const
        {
            return mPushConstantRanges;
        }

        /// <summary>
        /// Get the local workgroup size of the compute stage, as reflected from the SPIR-V.
        /// </summary>
        /// <returns>Local workgroup size, or (1, 1, 1) if the shader has no compute stage</returns>
        MANDRILL_API glm::uvec3 getLocalSize() const;

        /// <summary>
        /// Get the pipeline layout.
        /// </summary>
        /// <returns>Pipeline layout</returns>
        MANDRILL_API VkPipelineLayout getPipelineLayout() const
        {
            return mPipelineLayout;
        }

    private:
        // A resource attached to the shader, only the members matching the descriptor type are used
        struct BoundResource {
            ptr<Buffer> pBuffer;
            VkDeviceSize offset = 0;
            VkDeviceSize range = VK_WHOLE_SIZE;

            ptr<DynamicBuffer> pDynamicBuffer;

            ptr<Texture> pTexture;
            std::vector<ptr<Texture>> textures;

            ptr<Image> pImage;
            VkImageLayout imageLayout = VK_IMAGE_LAYOUT_UNDEFINED;

            ptr<AccelerationStructure> pAccelerationStructure;
        };

        void createShader();
        void createDescriptorPool();
        void destroyDescriptorPools();

        // Looks up a resource and checks that the shader expects the kind of resource being attached
        const ResourceInfo* resolveResource(const std::string& name, const char* kind,
                                            std::initializer_list<VkDescriptorType> allowed);

        VkDescriptorSet allocateDescriptorSet(uint32_t set);
        void updateDescriptorSet(uint32_t set);

        // Offsets for the dynamic descriptors of a set, in binding order, taken from the per-frame resources
        std::vector<uint32_t> getDynamicOffsets(uint32_t set, uint32_t frameInFlightIndex);
        void bindSet(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint, uint32_t set,
                     const std::vector<uint32_t>& dynamicOffsets);

        ptr<Device> mpDevice;

        std::vector<VkShaderModule> mModules;
        std::vector<ptr<spv_reflect::ShaderModule>> mReflections;
        std::vector<VkPipelineShaderStageCreateInfo> mStages;

        std::vector<std::string> mEntries;
        std::vector<std::filesystem::path> mSrcFilenames;
        std::vector<VkShaderStageFlagBits> mStageFlags;
        std::vector<const VkSpecializationInfo*> mSpecializationInfos;

        std::vector<VkDescriptorSetLayout> mDescriptorSetLayouts; // One per set
        // Dynamic bindings of each set, in ascending binding order
        std::vector<std::vector<uint32_t>> mDynamicBindings;
        std::vector<VkPushConstantRange> mPushConstantRanges;
        VkPipelineLayout mPipelineLayout;

        // Keyed on name, since set and binding can change on reload
        std::map<std::string, ResourceInfo> mResourceInfos;
        std::map<std::string, BoundResource> mResources;

        std::vector<VkDescriptorSet> mDescriptorSets; // One per set, the currently written set
        std::vector<bool> mSetDirty;                  // Whether the set has to be written before the next bind

        // Sets are not updated in place, since a frame in flight may still use them
        std::vector<VkDescriptorPool> mDescriptorPools;
        std::vector<VkDescriptorPoolSize> mPoolSizes;
        uint32_t mMaxSetsPerPool = 0;

        // Dynamic bindings already reported, keyed on set and binding
        std::set<uint64_t> mReportedDynamicBindings;
    };
} // namespace Mandrill
