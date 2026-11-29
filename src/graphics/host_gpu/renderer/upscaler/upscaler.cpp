#include "graphics/host_gpu/renderer/upscaler/upscaler.h"

#include "graphics/host_gpu/renderer/upscaler/fsr.h"

namespace Libs::Graphics::Upscaler {
namespace {

class FsrFeature final: public Feature {
public:
	explicit FsrFeature(Fsr::Context* context): m_context(context) {}
	~FsrFeature() override { Fsr::ReleaseContext(m_context); }

	bool Evaluate(vk::CommandBuffer command, const Pssr::Request& request, PssrIo::Inputs& inputs,
	              bool reset) override {
		return Fsr::Evaluate(command, m_context, request, inputs, reset);
	}

private:
	Fsr::Context* m_context;
};

} // namespace

bool Enabled() {
	return Fsr::Enabled();
}

std::optional<PssrIo::Creation> Choose(const Pssr::Request& request, const PssrIo::Inputs& inputs) {
	return Fsr::Enabled() ? Fsr::Choose(request, inputs) : std::nullopt;
}

std::unique_ptr<Feature> Create(vk::CommandBuffer command, const PssrIo::Creation& creation) {
	(void)command;
	if (!Fsr::Enabled()) {
		return nullptr;
	}
	auto* context = Fsr::CreateContext(creation);
	return context != nullptr ? std::make_unique<FsrFeature>(context) : nullptr;
}

} // namespace Libs::Graphics::Upscaler
