#pragma once

#include "Common.h"

#include "Device.h"
#include "Image.h"

namespace Mandrill
{
    /// <summary>
    /// Render graph that owns the images used by a set of passes. The execution order is derived from the resources
    /// each pass reads and writes, so passes can be added in any order. A resource can only be written by one pass.
    /// The graph handles the layout transitions and barriers between the passes.
    ///
    /// The layouts follow from the usage flags of a resource. A written resource uses the attachment layout if it can
    /// be an attachment, and a read resource uses the shader read-only layout if it can be sampled. Otherwise the
    /// general layout is used.
    ///
    /// Beginning and ending rendering is left to the pass function, using Pass objects created from the images that
    /// getResource() returns.
    /// </summary>
    class RenderGraph
    {
    public:
        MANDRILL_NON_COPYABLE(RenderGraph)

        /// <summary>
        /// Create a render graph that will manage the resources and execution of a series of passes. The render graph
        /// will handle the synchronization between passes and the transitions of resources.
        /// </summary>
        /// <param name="pDevice">Device to use</param>
        MANDRILL_API explicit RenderGraph(ptr<Device> pDevice) : mpDevice(pDevice){};

        /// <summary>
        /// Add a resource to the render graph. Adding a resource that already exists replaces it, for example to change
        /// its extent.
        /// </summary>
        /// <param name="name">Name of resource</param>
        /// <param name="format">Format of the resource</param>
        /// <param name="extent">Extent of the resource</param>
        /// <param name="usage">Usage flags for the resource, which also decide the layouts it is transitioned to</param>
        /// <param name="finalLayout">Layout to leave the resource in after the last pass, for resources used outside
        /// the graph. Defaults to the layout of the last pass.</param>
        MANDRILL_API void addResource(const std::string& name, VkFormat format, VkExtent2D extent,
                                      VkImageUsageFlags usage, VkImageLayout finalLayout = VK_IMAGE_LAYOUT_UNDEFINED);

        /// <summary>
        /// Add a pass to the render graph. Passes can be added in any order.
        /// </summary>
        /// <param name="name">Name of the pass</param>
        /// <param name="inputs">Resources the pass reads</param>
        /// <param name="outputs">Resources the pass writes</param>
        /// <param name="executeFunc">Function to execute the pass</param>
        MANDRILL_API void addPass(const std::string& name, const std::vector<std::string>& inputs,
                                  const std::vector<std::string>& outputs,
                                  std::function<void(VkCommandBuffer cmd)> executeFunc);

        /// <summary>
        /// Compile the render graph, which orders the passes and creates the resources. Call this before the first
        /// execute(), and again after resources have been replaced.
        /// </summary>
        MANDRILL_API void compile();

        /// <summary>
        /// Record all passes into a command buffer, in the order resolved by compile().
        /// </summary>
        /// <param name="cmd">Command buffer to use for execution</param>
        MANDRILL_API void execute(VkCommandBuffer cmd);

        /// <summary>
        /// Get resource from render graph by name. The image only exists once the graph has been compiled.
        /// </summary>
        /// <param name="name">Name of resource</param>
        /// <returns>Pointer to the resource image, or nullptr if not found</returns>
        MANDRILL_API ptr<Image> getResource(const std::string& name) const
        {
            auto it = mResources.find(name);
            if (it == mResources.end()) {
                Log::Error("Resource not found in render graph: {}", name);
                return nullptr;
            }
            if (!it->second.pImage) {
                Log::Error("Resource {} has no image yet, since the render graph has not compiled", name);
            }
            return it->second.pImage;
        }

        /// <summary>
        /// Get the names of the passes in the order compile() resolved them to. Empty if the graph has not compiled.
        /// </summary>
        /// <returns>Pass names in execution order</returns>
        MANDRILL_API const std::vector<std::string>& getExecutionOrder() const
        {
            return mExecutionOrder;
        }

    private:
        struct Resource {
            std::string name;
            VkFormat format;
            VkExtent2D extent;
            VkImageUsageFlags usage;
            VkImageLayout finalLayout;

            ptr<Image> pImage = nullptr;

            // Current layout of the image, kept across frames
            VkImageLayout currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        };

        struct Pass {
            std::string name;
            std::vector<std::string> inputs;
            std::vector<std::string> outputs;
            std::function<void(VkCommandBuffer cmd)> executeFunc;
        };

        // Checks that every pass only names resources that were added to the graph
        bool validate() const;

        // Orders the passes after the data flow between them, leaving the result in mExecutionOrder
        bool sortPasses();

        void createResources();

        void transitionResource(VkCommandBuffer cmd, Resource& resource, VkImageLayout newLayout) const;

        std::unordered_map<std::string, Resource> mResources;
        std::vector<Pass> mPasses;

        std::vector<uint32_t> mPassOrder;             // Indices into mPasses
        std::vector<std::string> mExecutionOrder;     // Same order, by name
        bool mCompiled = false;

        ptr<Device> mpDevice;
    };
} // namespace Mandrill
