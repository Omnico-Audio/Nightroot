// Minimal VST3 host: no JUCE, only the SDK headers bundled with JUCE. Usage: HostSmoke <binary.so>
#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace Steinberg;
namespace Steinberg { DEF_CLASS_IID (Vst::IComponent) DEF_CLASS_IID (Vst::IAudioProcessor) }
#define CHECK(x) do { if (! (x)) { std::printf ("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main (int argc, char** argv)
{
    CHECK (argc == 2);
    void* lib = dlopen (argv[1], RTLD_NOW | RTLD_LOCAL);
    if (lib == nullptr) { std::printf ("dlopen: %s\n", dlerror()); return 1; }
    auto entry = reinterpret_cast<bool (*) (void*)> (dlsym (lib, "ModuleEntry"));
    auto exitFn = reinterpret_cast<bool (*)()> (dlsym (lib, "ModuleExit"));
    auto getFactory = reinterpret_cast<IPluginFactory* (*)()> (dlsym (lib, "GetPluginFactory"));
    CHECK (entry && exitFn && getFactory && entry (lib));

    auto* factory = getFactory();
    CHECK (factory != nullptr);
    Vst::IComponent* comp = nullptr;
    for (int32 i = 0; i < factory->countClasses(); ++i)
    {
        PClassInfo info {};
        factory->getClassInfo (i, &info);
        std::printf ("class %d: %s / %s\n", int (i), info.category, info.name);
        if (std::strcmp (info.category, kVstAudioEffectClass) == 0)
            factory->createInstance (info.cid, Vst::IComponent::iid, reinterpret_cast<void**> (&comp));
    }
    CHECK (comp && comp->initialize (nullptr) == kResultOk);
    Vst::IAudioProcessor* proc = nullptr;
    CHECK (comp->queryInterface (Vst::IAudioProcessor::iid, reinterpret_cast<void**> (&proc)) == kResultOk);

    Vst::ProcessSetup setup { Vst::kRealtime, Vst::kSample32, 512, 48000.0 };
    CHECK (proc->setupProcessing (setup) == kResultOk);
    CHECK (comp->getBusCount (Vst::kAudio, Vst::kOutput) == 3);          // Main, Kick, Bass
    for (int i = 0; i < 3; ++i) { Vst::BusInfo bi {}; CHECK (comp->getBusInfo (Vst::kAudio, Vst::kOutput, i, bi) == kResultOk && bi.channelCount == 2); CHECK (((bi.flags & Vst::BusInfo::kDefaultActive) != 0) == (i == 0)); CHECK (comp->activateBus (Vst::kAudio, Vst::kOutput, i, true) == kResultOk); }
    CHECK (comp->setActive (true) == kResultOk);
    proc->setProcessing (true);

    std::vector<float> l (512), r (512);
    float* chans[] { l.data(), r.data() };
    std::vector<float> aux[4]; float* ak[2]; float* ab[2]; for (int i = 0; i < 4; ++i) { aux[i].resize (512); (i < 2 ? ak : ab)[i & 1] = aux[i].data(); }
    Vst::AudioBusBuffers out[3]; for (int i = 0; i < 3; ++i) { out[i].numChannels = 2; out[i].channelBuffers32 = i == 0 ? chans : i == 1 ? ak : ab; }
    Vst::ProcessContext ctx {}; ctx.sampleRate = 48000.0; ctx.tempo = 148.0;
    ctx.state = Vst::ProcessContext::kPlaying | Vst::ProcessContext::kTempoValid | Vst::ProcessContext::kProjectTimeMusicValid;
    Vst::ProcessData d; d.processMode = Vst::kRealtime; d.symbolicSampleSize = Vst::kSample32;
    d.numSamples = 512; d.numOutputs = 3; d.outputs = out; d.processContext = &ctx;
    float peak = 0, pk = 0, pb = 0, miss = 0; int rising = 0; float last = 0; bool finite = true;
    const int blocks = 94;                                   // ~1 s
    for (int b = 0; b < blocks; ++b)
    {
        ctx.projectTimeMusic = b * 512 * 148.0 / (60 * 48000.0);
        CHECK (proc->process (d) == kResultOk);
        for (size_t i = 0; i < 512; ++i) { pk = std::fmax (pk, std::fabs (aux[0][i])); pb = std::fmax (pb, std::fabs (aux[2][i])); miss = std::fmax (miss, std::fabs (aux[0][i] + aux[2][i] - l[i])); }
        for (float s : l) { finite = finite && std::isfinite (s); peak = std::fmax (peak, std::fabs (s)); rising += (last <= 0 && s > 0); last = s; }
    }
    std::printf ("peak %.4f, rising zero crossings %d in %.3f s, finite %d\n", double (peak), rising, blocks * 512 / 48000.0, int (finite));
    std::printf ("kick out %.4f, bass out %.4f, kick + bass - main %.6f\n", double (pk), double (pb), double (miss)); CHECK (pk > 0.1f && pb > 0.05f && miss < 2e-3f);
    CHECK (finite && peak > 0.2f && peak < 0.8f);
    proc->setProcessing (false); comp->setActive (false);
    proc->release(); comp->terminate(); comp->release(); factory->release(); exitFn();
    std::puts ("HOST SMOKE OK");
    return 0;
}
