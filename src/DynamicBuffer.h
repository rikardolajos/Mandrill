#pragma once

#include "Common.h"

#include "Buffer.h"
#include "Device.h"

namespace Mandrill
{
    /// <summary>
    /// Buffer holding several copies of the same data, aligned so that each copy can be selected with a dynamic
    /// descriptor offset. Typically used with one copy per frame in flight.
    ///
    /// The copies are addressed by index, on the host with at() and on the device with getOffset().
    /// </summary>
    class DynamicBuffer
    {
    public:
        MANDRILL_NON_COPYABLE(DynamicBuffer)

        /// <summary>
        /// Create a new dynamic buffer.
        /// </summary>
        /// <param name="pDevice">Device to use</param>
        /// <param name="elementSize">Size of one copy in bytes</param>
        /// <param name="elementCount">Number of copies to allocate</param>
        /// <param name="usage">How the buffer will be used, which also decides the alignment of the copies</param>
        MANDRILL_API DynamicBuffer(ptr<Device> pDevice, VkDeviceSize elementSize, uint32_t elementCount,
                                   VkBufferUsageFlags usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);

        /// <summary>
        /// Destructor for dynamic buffer.
        /// </summary>
        MANDRILL_API ~DynamicBuffer();

        /// <summary>
        /// Get a host pointer to one of the copies.
        /// </summary>
        /// <param name="index">Which copy to address. Defaults to the current frame in flight, which requires one copy
        /// per frame.</param> <returns>Pointer to the copy, or nullptr if the index is out of range</returns>
        MANDRILL_API void* at(uint32_t index = kCurrentFrameInFlight) const;

        /// <summary>
        /// Write one of the copies. Copies getElementSize() bytes from the given data.
        /// </summary>
        /// <param name="pData">Data to copy</param>
        /// <param name="index">Which copy to write. Defaults to the current frame in flight, which requires one copy
        /// per frame.</param>
        MANDRILL_API void copyFromHost(const void* pData, uint32_t index = kCurrentFrameInFlight);

        /// <summary>
        /// Get the dynamic offset that selects one of the copies when binding a descriptor.
        /// </summary>
        /// <param name="index">Which copy to address. Defaults to the current frame in flight, which requires one copy
        /// per frame.</param> <returns>Offset in bytes from the start of the buffer</returns>
        MANDRILL_API uint32_t getOffset(uint32_t index = kCurrentFrameInFlight) const;

        /// <summary>
        /// Check whether the buffer holds exactly one copy per frame in flight.
        /// </summary>
        /// <returns>True if there is one copy per frame in flight</returns>
        MANDRILL_API bool isPerFrame() const;

        /// <summary>
        /// Get the distance in bytes between two consecutive copies, which is the element size rounded up to the
        /// required alignment.
        /// </summary>
        /// <returns>Stride in bytes</returns>
        MANDRILL_API VkDeviceSize getStride() const
        {
            return mStride;
        }

        /// <summary>
        /// Get the size of one copy. This is the range a descriptor should expose.
        /// </summary>
        /// <returns>Size of one copy in bytes</returns>
        MANDRILL_API VkDeviceSize getElementSize() const
        {
            return mElementSize;
        }

        /// <summary>
        /// Get the number of copies in the buffer.
        /// </summary>
        /// <returns>Number of copies</returns>
        MANDRILL_API uint32_t getElementCount() const
        {
            return mElementCount;
        }

        /// <summary>
        /// Get the underlying buffer.
        /// </summary>
        /// <returns>Buffer holding all the copies</returns>
        MANDRILL_API ptr<Buffer> getBuffer() const
        {
            return mpBuffer;
        }

    private:
        // Resolve kCurrentFrameInFlight to the device's current frame
        uint32_t resolveIndex(uint32_t index) const;

        ptr<Device> mpDevice;
        ptr<Buffer> mpBuffer;

        VkDeviceSize mElementSize;
        VkDeviceSize mStride;
        uint32_t mElementCount;
    };
} // namespace Mandrill
