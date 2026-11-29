#ifndef EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_UPSCALER_H_
#define EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_UPSCALER_H_

#include "graphics/host_gpu/renderer/upscaler/pssrInputs.h"

#include <memory>

// PSSR's temporal upscaler: FSR (AMD) when the config selects and loads it.
namespace Libs::Graphics::Upscaler {

// A PSSR context's history; destroying it releases the upscaler's resources.
class Feature {
public:
	virtual ~Feature()                                                    = default;
	[[nodiscard]] virtual bool Evaluate(vk::CommandBuffer command, const Pssr::Request& request,
	                                    PssrIo::Inputs& inputs, bool reset) = 0;
};

[[nodiscard]] bool                          Enabled();
[[nodiscard]] std::optional<PssrIo::Creation> Choose(const Pssr::Request& request,
                                                   const PssrIo::Inputs&  inputs);
// Null when the upscaler refuses the creation.
[[nodiscard]] std::unique_ptr<Feature> Create(vk::CommandBuffer     command,
                                              const PssrIo::Creation& creation);

} // namespace Libs::Graphics::Upscaler

#endif // EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_UPSCALER_H_
