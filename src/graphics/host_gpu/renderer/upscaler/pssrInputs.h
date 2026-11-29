#ifndef EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_PSSRINPUTS_H_
#define EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_PSSRINPUTS_H_

#include "graphics/guest_gpu/pssr.h"
#include "graphics/host_gpu/vulkanCommon.h"
#include "graphics/shader/shaderBindings.h"

#include <algorithm>
#include <cstdint>

namespace Libs::Graphics {
struct GraphicContext;
} // namespace Libs::Graphics

// The images a PSSR dispatch hands the temporal upscaler (FSR on the BC-250).
namespace Libs::Graphics::PssrIo {

struct Resource {
	VkImageView             view;
	VkImage                 image;
	VkImageSubresourceRange range;
	VkFormat                format;
	uint32_t                width;
	uint32_t                height;
	int32_t                 type; // 0 is an image view
	uint8_t                 read_write;
};

struct Inputs {
	Resource  color;
	Resource  depth;
	Resource  motion;
	Resource* exposure;
	Resource  output;
};

struct Creation {
	uint32_t output_width;
	uint32_t output_height;
	uint32_t flags;
	int32_t  mode;
	uint32_t min_width;
	uint32_t min_height;
	uint32_t max_width;
	uint32_t max_height;

	bool operator==(const Creation&) const = default;
};

inline constexpr uint32_t FIXED_FLAGS = Pssr::kReverseDepth | Pssr::kAutoExposure;

// A temporal upscaler needs depth and motion vectors.
[[nodiscard]] inline bool Accepts(const Pssr::Request& request) {
	ShaderTextureResource depth {}, motion {};
	std::copy_n(request.depth, 8, depth.fields);
	std::copy_n(request.motion, 8, motion.fields);
	return (request.flags & Pssr::kSpatialOnly) == 0 && !depth.IsNull() && !motion.IsNull();
}

// Whether a context made for creation can serve this request.
[[nodiscard]] inline bool Takes(const Creation& creation, const Pssr::Request& request,
                                const Inputs& inputs) {
	return creation.output_width == inputs.output.width &&
	       creation.output_height == inputs.output.height &&
	       creation.flags == (request.flags & FIXED_FLAGS) && request.width >= creation.min_width &&
	       request.width <= creation.max_width && request.height >= creation.min_height &&
	       request.height <= creation.max_height;
}

} // namespace Libs::Graphics::PssrIo

#endif // EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_PSSRINPUTS_H_
