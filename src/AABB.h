#pragma once

#include "Common.h"

namespace Mandrill
{
    struct AABB {
        // Empty box, so that the first expand() sets both corners
        glm::vec3 min = glm::vec3(std::numeric_limits<float>::max());    // Minimum corner of the bounding box
        glm::vec3 max = glm::vec3(std::numeric_limits<float>::lowest()); // Maximum corner of the bounding box

        bool empty() const
        {
            return min.x > max.x || min.y > max.y || min.z > max.z;
        }

        void expand(const struct AABB aabb)
        {
            min = glm::min(min, aabb.min);
            max = glm::max(max, aabb.max);
        }

        void expand(const glm::vec3 point)
        {
            min = glm::min(min, point);
            max = glm::max(max, point);
        }

        // Transform all eight corners, since a rotation changes which corners are the extremes
        void transform(const glm::mat4& transform)
        {
            if (empty()) {
                return;
            }

            const glm::vec3 corners[8] = {
                {min.x, min.y, min.z}, {max.x, min.y, min.z}, {min.x, max.y, min.z}, {max.x, max.y, min.z},
                {min.x, min.y, max.z}, {max.x, min.y, max.z}, {min.x, max.y, max.z}, {max.x, max.y, max.z},
            };

            AABB transformed;
            for (const auto& corner : corners) {
                transformed.expand(glm::vec3(transform * glm::vec4(corner, 1.0f)));
            }

            *this = transformed;
        }

        static struct AABB calculate(const std::vector<glm::vec3>& points)
        {
            AABB aabb;
            for (const auto& point : points) {
                aabb.expand(point);
            }
            return aabb;
        }
    };
} // namespace Mandrill
