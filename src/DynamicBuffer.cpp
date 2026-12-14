#include "DynamicBuffer.h"

#include "Helpers.h"
#include "Log.h"

using namespace Mandrill;

namespace
{
    // Alignment for the usage, the stricter of the two if used as both uniform and storage buffer
    VkDeviceSize getRequiredAlignment(ptr<Device> pDevice, VkBufferUsageFlags usage)
    {
        const VkPhysicalDeviceLimits& limits = pDevice->getProperties().physicalDevice.limits;

        VkDeviceSize alignment = 1;
        if (usage & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) {
            alignment = std::max(alignment, limits.minUniformBufferOffsetAlignment);
        }
        if (usage & VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) {
            alignment = std::max(alignment, limits.minStorageBufferOffsetAlignment);
        }
        return alignment;
    }
} // namespace

DynamicBuffer::DynamicBuffer(ptr<Device> pDevice, VkDeviceSize elementSize, uint32_t elementCount,
                             VkBufferUsageFlags usage)
    : mpDevice(pDevice), mElementSize(elementSize), mElementCount(elementCount)
{
    if (mElementSize == 0) {
        Log::Error("DynamicBuffer: Element size has to be at least 1 byte");
        mElementSize = 1;
    }

    // An empty buffer cannot be allocated, which happens for an empty scene
    if (mElementCount == 0) {
        mElementCount = 1;
    }

    mStride = Helpers::alignTo(mElementSize, getRequiredAlignment(pDevice, usage));

    mpBuffer = pDevice->createBuffer(mStride * mElementCount, usage,
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

DynamicBuffer::~DynamicBuffer()
{
}

bool DynamicBuffer::isPerFrame() const
{
    return mElementCount == mpDevice->getFramesInFlightCount();
}

uint32_t DynamicBuffer::resolveIndex(uint32_t index) const
{
    if (index != kCurrentFrameInFlight) {
        return index;
    }

    if (!isPerFrame()) {
        Log::Error("DynamicBuffer: The current frame in flight does not address this buffer, which holds {} elements "
                   "and not one per frame in flight. Give the element index explicitly.",
                   mElementCount);
        return 0;
    }

    return mpDevice->getFrameInFlightIndex();
}

void* DynamicBuffer::at(uint32_t index) const
{
    index = resolveIndex(index);

    if (index >= mElementCount) {
        Log::Error("DynamicBuffer: Element {} is out of range, the buffer holds {} elements", index, mElementCount);
        return nullptr;
    }

    return static_cast<std::byte*>(mpBuffer->getHostMap()) + mStride * index;
}

void DynamicBuffer::copyFromHost(const void* pData, uint32_t index)
{
    void* pElement = at(index);
    if (!pElement) {
        return; // Out of range, already reported
    }

    std::memcpy(pElement, pData, mElementSize);
}

uint32_t DynamicBuffer::getOffset(uint32_t index) const
{
    index = resolveIndex(index);

    if (index >= mElementCount) {
        Log::Error("DynamicBuffer: Element {} is out of range, the buffer holds {} elements", index, mElementCount);
        return 0;
    }

    return static_cast<uint32_t>(mStride * index);
}
