#include "aero_engine/audio/AudioEngine.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace aero_engine {

namespace {

constexpr float kPi = 3.14159265358979323846f;

[[nodiscard]] float ClampFloat(float v, float lo, float hi) noexcept {
    if (!std::isfinite(v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

[[nodiscard]] std::uint16_t ReadLe16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[1]) << 8u);
}

[[nodiscard]] std::uint32_t ReadLe32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8u) |
           (static_cast<std::uint32_t>(p[2]) << 16u) |
           (static_cast<std::uint32_t>(p[3]) << 24u);
}

void WriteLe16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void WriteLe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
}

[[nodiscard]] AudioVec3 NormalizeVec3(AudioVec3 v, AudioVec3 fallback) noexcept {
    const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len <= 1e-6f) return fallback;
    return {v.x / len, v.y / len, v.z / len};
}

[[nodiscard]] AudioVec3 CrossVec3(AudioVec3 a, AudioVec3 b) noexcept {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x};
}

[[nodiscard]] float DotVec3(AudioVec3 a, AudioVec3 b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool DecodeWavBytes(
    const std::uint8_t* bytes,
    std::size_t byteSize,
    AudioClip& outClip,
    std::string* outError) {
    if (!bytes || byteSize < 12u) {
        if (outError) *outError = "WAV buffer too small";
        return false;
    }
    if (std::memcmp(bytes, "RIFF", 4u) != 0 || std::memcmp(bytes + 8u, "WAVE", 4u) != 0) {
        if (outError) *outError = "Invalid RIFF/WAVE header";
        return false;
    }

    bool foundFmt = false;
    bool foundData = false;
    std::uint16_t audioFormat = 0u;
    std::uint16_t numChannels = 0u;
    std::uint32_t sampleRate = 0u;
    std::uint16_t bitsPerSample = 0u;
    const std::uint8_t* pcmPtr = nullptr;
    std::size_t pcmBytes = 0u;

    std::size_t offset = 12u;
    while (offset + 8u <= byteSize) {
        const char* chunkId = reinterpret_cast<const char*>(bytes + offset);
        const std::uint32_t chunkSize = ReadLe32(bytes + offset + 4u);
        offset += 8u;
        if (chunkSize > byteSize - offset) {
            if (outError) *outError = "WAV chunk extends past end of buffer";
            return false;
        }

        if (std::memcmp(chunkId, "fmt ", 4u) == 0) {
            if (chunkSize < 16u) {
                if (outError) *outError = "WAV fmt chunk truncated";
                return false;
            }
            audioFormat = ReadLe16(bytes + offset + 0u);
            numChannels = ReadLe16(bytes + offset + 2u);
            sampleRate = ReadLe32(bytes + offset + 4u);
            bitsPerSample = ReadLe16(bytes + offset + 14u);
            foundFmt = true;
        } else if (std::memcmp(chunkId, "data", 4u) == 0) {
            pcmPtr = bytes + offset;
            pcmBytes = chunkSize;
            foundData = true;
        }

        offset += chunkSize;
        if ((chunkSize & 1u) != 0u && offset < byteSize) {
            ++offset; // Word alignment padding
        }
    }

    if (!foundFmt || !foundData || !pcmPtr) {
        if (outError) *outError = "WAV missing fmt or data chunk";
        return false;
    }
    if (numChannels != 1u && numChannels != 2u) {
        if (outError) *outError = "WAV only mono (1ch) and stereo (2ch) are supported";
        return false;
    }
    if (sampleRate == 0u) {
        if (outError) *outError = "WAV sample rate is zero";
        return false;
    }

    const bool isPcm8 = (audioFormat == 1u && bitsPerSample == 8u);
    const bool isPcm16 = (audioFormat == 1u && bitsPerSample == 16u);
    const bool isFloat32 = (audioFormat == 3u && bitsPerSample == 32u);
    if (!isPcm8 && !isPcm16 && !isFloat32) {
        if (outError) *outError = "WAV unsupported format (expected 8/16-bit PCM or 32-bit float)";
        return false;
    }

    const std::size_t bytesPerSample = static_cast<std::size_t>(bitsPerSample / 8u);
    const std::size_t totalSamples = pcmBytes / bytesPerSample;
    const std::size_t alignedSamples = (totalSamples / numChannels) * numChannels;
    if (alignedSamples == 0u) {
        if (outError) *outError = "WAV data chunk contains zero frames";
        return false;
    }

    outClip.sampleRate = sampleRate;
    outClip.channels = numChannels;
    outClip.samples.resize(alignedSamples);

    if (isPcm8) {
        for (std::size_t i = 0; i < alignedSamples; ++i) {
            outClip.samples[i] = (static_cast<float>(pcmPtr[i]) - 128.0f) / 128.0f;
        }
    } else if (isPcm16) {
        for (std::size_t i = 0; i < alignedSamples; ++i) {
            const std::int16_t s = static_cast<std::int16_t>(ReadLe16(pcmPtr + i * 2u));
            outClip.samples[i] = static_cast<float>(s) / 32768.0f;
        }
    } else {
        for (std::size_t i = 0; i < alignedSamples; ++i) {
            float f = 0.0f;
            std::memcpy(&f, pcmPtr + i * 4u, sizeof(f));
            outClip.samples[i] = ClampFloat(f, -1.0f, 1.0f);
        }
    }
    return true;
}

[[nodiscard]] AudioClip SynthesizeToneClip(
    std::string key,
    float frequencyHz,
    float durationSeconds,
    std::uint32_t sampleRate,
    float amplitude) {
    AudioClip clip{};
    clip.key = std::move(key);
    clip.sampleRate = sampleRate == 0u ? 44100u : sampleRate;
    clip.channels = 1u;

    const float safeFreq = ClampFloat(frequencyHz, 20.0f, 20000.0f);
    const float safeDur = ClampFloat(durationSeconds, 0.01f, 30.0f);
    const float safeAmp = ClampFloat(amplitude, 0.0f, 1.0f);
    const std::size_t frames = std::max<std::size_t>(
        1u,
        static_cast<std::size_t>(std::lround(static_cast<double>(safeDur) * static_cast<double>(clip.sampleRate))));
    clip.samples.resize(frames);

    const double phaseInc = 2.0 * static_cast<double>(kPi) * static_cast<double>(safeFreq) /
                            static_cast<double>(clip.sampleRate);
    for (std::size_t i = 0; i < frames; ++i) {
        clip.samples[i] = static_cast<float>(std::sin(phaseInc * static_cast<double>(i))) * safeAmp;
    }
    return clip;
}

} // namespace

struct AudioEngine::HardwareDriver {
#ifdef _WIN32
    static constexpr std::size_t kBufferCount = 3u;
    static constexpr std::size_t kFramesPerBuffer = 1024u;

    HWAVEOUT hWaveOut = nullptr;
    HANDLE bufferEvent = nullptr;
    std::array<WAVEHDR, kBufferCount> headers{};
    std::array<std::vector<std::int16_t>, kBufferCount> pcmBuffers{};
    std::vector<float> floatMixBuffer{};
    std::atomic<bool> stopFlag{false};
    std::thread feederThread;
    bool active = false;

    bool Start(AudioEngine* owner, std::uint32_t sampleRate) {
        Stop();
        bufferEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!bufferEvent) return false;

        WAVEFORMATEX wfx{};
        wfx.wFormatTag = WAVE_FORMAT_PCM;
        wfx.nChannels = 2;
        wfx.nSamplesPerSec = sampleRate;
        wfx.wBitsPerSample = 16;
        wfx.nBlockAlign = static_cast<WORD>(wfx.nChannels * (wfx.wBitsPerSample / 8));
        wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

        const MMRESULT res = waveOutOpen(
            &hWaveOut,
            WAVE_MAPPER,
            &wfx,
            reinterpret_cast<DWORD_PTR>(bufferEvent),
            0,
            CALLBACK_EVENT);
        if (res != MMSYSERR_NOERROR || !hWaveOut) {
            CloseHandle(bufferEvent);
            bufferEvent = nullptr;
            hWaveOut = nullptr;
            return false;
        }

        floatMixBuffer.resize(kFramesPerBuffer * 2u, 0.0f);
        for (std::size_t i = 0; i < kBufferCount; ++i) {
            pcmBuffers[i].assign(kFramesPerBuffer * 2u, 0);
            std::memset(&headers[i], 0, sizeof(WAVEHDR));
            headers[i].lpData = reinterpret_cast<LPSTR>(pcmBuffers[i].data());
            headers[i].dwBufferLength = static_cast<DWORD>(pcmBuffers[i].size() * sizeof(std::int16_t));
            waveOutPrepareHeader(hWaveOut, &headers[i], sizeof(WAVEHDR));
            headers[i].dwFlags |= WHDR_DONE;
        }

        stopFlag.store(false);
        active = true;
        feederThread = std::thread([this, owner]() {
            while (!stopFlag.load()) {
                bool submittedAny = false;
                for (std::size_t i = 0; i < kBufferCount; ++i) {
                    if ((headers[i].dwFlags & WHDR_DONE) != 0u) {
                        owner->MixBlock(floatMixBuffer.data(), kFramesPerBuffer);
                        for (std::size_t s = 0; s < floatMixBuffer.size(); ++s) {
                            const float clamped = ClampFloat(floatMixBuffer[s], -1.0f, 1.0f);
                            pcmBuffers[i][s] = static_cast<std::int16_t>(std::lround(clamped * 32767.0f));
                        }
                        waveOutWrite(hWaveOut, &headers[i], sizeof(WAVEHDR));
                        submittedAny = true;
                    }
                }
                if (!submittedAny) {
                    WaitForSingleObject(bufferEvent, 15u);
                }
            }
        });
        return true;
    }

    void Stop() noexcept {
        stopFlag.store(true);
        if (bufferEvent) SetEvent(bufferEvent);
        if (feederThread.joinable()) {
            feederThread.join();
        }
        if (hWaveOut) {
            waveOutReset(hWaveOut);
            for (std::size_t i = 0; i < kBufferCount; ++i) {
                if ((headers[i].dwFlags & WHDR_PREPARED) != 0u) {
                    waveOutUnprepareHeader(hWaveOut, &headers[i], sizeof(WAVEHDR));
                }
            }
            waveOutClose(hWaveOut);
            hWaveOut = nullptr;
        }
        if (bufferEvent) {
            CloseHandle(bufferEvent);
            bufferEvent = nullptr;
        }
        active = false;
    }
#else
    bool active = false;
    bool Start(AudioEngine*, std::uint32_t) { return false; }
    void Stop() noexcept { active = false; }
#endif
};

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() noexcept {
    Shutdown();
}

bool AudioEngine::Initialize(std::uint32_t outputSampleRate, bool enableHardwareOutput) {
    Shutdown();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        outputSampleRate_ = outputSampleRate == 0u ? 44100u : outputSampleRate;
        initialized_ = true;
    }
    if (enableHardwareOutput) {
        auto drv = std::make_unique<HardwareDriver>();
        if (drv->Start(this, outputSampleRate_)) {
            hardwareDriver_ = std::move(drv);
        }
    }
    return true;
}

void AudioEngine::Shutdown() noexcept {
    if (hardwareDriver_) {
        hardwareDriver_->Stop();
        hardwareDriver_.reset();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    voices_.clear();
    initialized_ = false;
}

bool AudioEngine::IsHardwareOutputActive() const noexcept {
    return hardwareDriver_ != nullptr && hardwareDriver_->active;
}

bool AudioEngine::LoadWavFromMemory(
    const std::uint8_t* bytes,
    std::size_t byteSize,
    const std::string& clipKey,
    std::string* outError) {
    if (clipKey.empty()) {
        if (outError) *outError = "Clip key must not be empty";
        return false;
    }
    AudioClip clip{};
    if (!DecodeWavBytes(bytes, byteSize, clip, outError)) {
        return false;
    }
    clip.key = clipKey;
    std::lock_guard<std::mutex> lock(mutex_);
    clips_[clipKey] = std::move(clip);
    return true;
}

bool AudioEngine::LoadWavFile(
    const std::filesystem::path& filePath,
    const std::string& clipKey,
    std::string* outError) {
    std::ifstream in(filePath, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        if (outError) *outError = "Failed to open WAV file: " + filePath.string();
        return false;
    }
    const std::streamoff fileSize = in.tellg();
    if (fileSize < 12) {
        if (outError) *outError = "WAV file too small: " + filePath.string();
        return false;
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(fileSize));
    in.seekg(0, std::ios::beg);
    in.read(reinterpret_cast<char*>(bytes.data()), fileSize);
    if (!in.good()) {
        if (outError) *outError = "Failed reading WAV file: " + filePath.string();
        return false;
    }
    const std::string effectiveKey = clipKey.empty() ? filePath.generic_string() : clipKey;
    return LoadWavFromMemory(bytes.data(), bytes.size(), effectiveKey, outError);
}

bool AudioEngine::GenerateToneClip(
    const std::string& clipKey,
    float frequencyHz,
    float durationSeconds,
    std::uint32_t sampleRate,
    float amplitude) {
    if (clipKey.empty()) return false;
    AudioClip clip = SynthesizeToneClip(clipKey, frequencyHz, durationSeconds, sampleRate, amplitude);
    std::lock_guard<std::mutex> lock(mutex_);
    clips_[clipKey] = std::move(clip);
    return true;
}

std::vector<std::uint8_t> AudioEngine::EncodeWavPcm16(
    const float* interleavedSamples,
    std::size_t frameCount,
    std::uint16_t channels,
    std::uint32_t sampleRate) {
    if (!interleavedSamples || frameCount == 0u || (channels != 1u && channels != 2u) || sampleRate == 0u) {
        return {};
    }
    const std::uint32_t sampleCount = static_cast<std::uint32_t>(frameCount * channels);
    const std::uint32_t dataBytes = sampleCount * 2u;
    const std::uint32_t riffSize = 36u + dataBytes;
    const std::uint16_t blockAlign = static_cast<std::uint16_t>(channels * 2u);
    const std::uint32_t byteRate = sampleRate * blockAlign;

    std::vector<std::uint8_t> out;
    out.reserve(44u + dataBytes);
    const char riffTag[4] = {'R', 'I', 'F', 'F'};
    const char waveTag[4] = {'W', 'A', 'V', 'E'};
    const char fmtTag[4] = {'f', 'm', 't', ' '};
    const char dataTag[4] = {'d', 'a', 't', 'a'};

    out.insert(out.end(), riffTag, riffTag + 4);
    WriteLe32(out, riffSize);
    out.insert(out.end(), waveTag, waveTag + 4);

    out.insert(out.end(), fmtTag, fmtTag + 4);
    WriteLe32(out, 16u);
    WriteLe16(out, 1u); // PCM
    WriteLe16(out, channels);
    WriteLe32(out, sampleRate);
    WriteLe32(out, byteRate);
    WriteLe16(out, blockAlign);
    WriteLe16(out, 16u);

    out.insert(out.end(), dataTag, dataTag + 4);
    WriteLe32(out, dataBytes);
    for (std::size_t i = 0; i < sampleCount; ++i) {
        const float c = ClampFloat(interleavedSamples[i], -1.0f, 1.0f);
        const std::int16_t s = static_cast<std::int16_t>(std::lround(c * 32767.0f));
        WriteLe16(out, static_cast<std::uint16_t>(s));
    }
    return out;
}

bool AudioEngine::HasClip(const std::string& clipKey) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return clips_.find(clipKey) != clips_.end();
}

const AudioClip* AudioEngine::FindClip(const std::string& clipKey) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = clips_.find(clipKey);
    return it != clips_.end() ? &it->second : nullptr;
}

void AudioEngine::UnloadClip(const std::string& clipKey) {
    std::lock_guard<std::mutex> lock(mutex_);
    clips_.erase(clipKey);
}

void AudioEngine::ClearClips() {
    std::lock_guard<std::mutex> lock(mutex_);
    clips_.clear();
}

void AudioEngine::SetBusVolume(AudioBus bus, float volume) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    busVolumes_[static_cast<std::size_t>(bus)] = ClampFloat(volume, 0.0f, 2.0f);
}

bool AudioEngine::ParseBusName(std::string_view busName, AudioBus& outBus) noexcept {
    if (EqualsIgnoreCase(busName, "Master")) {
        outBus = AudioBus::Master;
        return true;
    }
    if (EqualsIgnoreCase(busName, "BGM") || EqualsIgnoreCase(busName, "Music")) {
        outBus = AudioBus::BGM;
        return true;
    }
    if (EqualsIgnoreCase(busName, "SFX") || EqualsIgnoreCase(busName, "Effects")) {
        outBus = AudioBus::SFX;
        return true;
    }
    return false;
}

bool AudioEngine::SetBusVolume(std::string_view busName, float volume) noexcept {
    AudioBus bus = AudioBus::Master;
    if (!ParseBusName(busName, bus)) return false;
    SetBusVolume(bus, volume);
    return true;
}

float AudioEngine::GetBusVolume(AudioBus bus) const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return busVolumes_[static_cast<std::size_t>(bus)];
}

void AudioEngine::SetListener(const AudioListener& listener) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    listener_ = listener;
}

void AudioEngine::SetListenerTransform(AudioVec3 position, AudioVec3 forward, AudioVec3 up) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    listener_.position = position;
    listener_.forward = NormalizeVec3(forward, {0.0f, 0.0f, -1.0f});
    listener_.up = NormalizeVec3(up, {0.0f, 1.0f, 0.0f});
}

AudioListener AudioEngine::Listener() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return listener_;
}

bool AudioEngine::EnsureClipLoadedLocked(const std::string& clipPathOrKey) {
    if (clipPathOrKey.empty()) return false;
    if (clips_.find(clipPathOrKey) != clips_.end()) return true;

    // Procedural "tone:<freqHz>[:<durationSec>]" shortcut
    if (clipPathOrKey.rfind("tone:", 0u) == 0u) {
        const std::string spec = clipPathOrKey.substr(5u);
        const std::size_t colon = spec.find(':');
        const float freq = colon == std::string::npos
            ? static_cast<float>(std::atof(spec.c_str()))
            : static_cast<float>(std::atof(spec.substr(0u, colon).c_str()));
        const float dur = colon == std::string::npos
            ? 0.25f
            : static_cast<float>(std::atof(spec.substr(colon + 1u).c_str()));
        clips_[clipPathOrKey] = SynthesizeToneClip(
            clipPathOrKey,
            freq > 0.0f ? freq : 440.0f,
            dur > 0.0f ? dur : 0.25f,
            outputSampleRate_,
            0.5f);
        return true;
    }

    // Attempt disk WAV load if file exists
    std::error_code ec;
    const std::filesystem::path p(clipPathOrKey);
    if (std::filesystem::is_regular_file(p, ec)) {
        std::ifstream in(p, std::ios::binary | std::ios::ate);
        if (in.is_open()) {
            const std::streamoff sz = in.tellg();
            if (sz >= 12) {
                std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
                in.seekg(0, std::ios::beg);
                in.read(reinterpret_cast<char*>(bytes.data()), sz);
                AudioClip loaded{};
                if (in.good() && DecodeWavBytes(bytes.data(), bytes.size(), loaded, nullptr)) {
                    loaded.key = clipPathOrKey;
                    clips_[clipPathOrKey] = std::move(loaded);
                    return true;
                }
            }
        }
    }

    // Fallback procedural beep so headless/script tests playing logical clip names remain deterministic
    clips_[clipPathOrKey] = SynthesizeToneClip(clipPathOrKey, 440.0f, 0.2f, outputSampleRate_, 0.35f);
    return true;
}

AudioVoiceId AudioEngine::Play(const std::string& clipPathOrKey, const AudioPlayOptions& opts) {
    if (clipPathOrKey.empty()) return 0u;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!EnsureClipLoadedLocked(clipPathOrKey)) return 0u;

    Voice v{};
    v.id = nextVoiceId_++;
    v.clipKey = clipPathOrKey;
    v.playheadFrames = 0.0;
    v.volume = ClampFloat(opts.volume, 0.0f, 4.0f);
    v.pitch = ClampFloat(opts.pitch, 0.05f, 8.0f);
    v.loop = opts.loop;
    v.bus = opts.bus;
    v.spatial = opts.spatial;
    v.position = opts.position;
    v.minDistance = std::max(0.01f, opts.minDistance);
    v.maxDistance = std::max(v.minDistance + 0.01f, opts.maxDistance);
    voices_.push_back(std::move(v));
    return voices_.back().id;
}

AudioVoiceId AudioEngine::Play(const std::string& clipPathOrKey, float volume, bool loop, AudioBus bus) {
    AudioPlayOptions opts{};
    opts.volume = volume;
    opts.loop = loop;
    opts.bus = bus;
    opts.spatial = false;
    return Play(clipPathOrKey, opts);
}

AudioVoiceId AudioEngine::Play2D(
    const std::string& clipPathOrKey,
    float x,
    float y,
    float volume,
    float maxDistance,
    bool loop,
    AudioBus bus) {
    return Play3D(clipPathOrKey, x, y, 0.0f, volume, maxDistance, loop, bus);
}

AudioVoiceId AudioEngine::Play3D(
    const std::string& clipPathOrKey,
    float x,
    float y,
    float z,
    float volume,
    float maxDistance,
    bool loop,
    AudioBus bus) {
    AudioPlayOptions opts{};
    opts.volume = volume;
    opts.loop = loop;
    opts.bus = bus;
    opts.spatial = true;
    opts.position = {x, y, z};
    opts.minDistance = 1.0f;
    opts.maxDistance = std::max(1.01f, maxDistance);
    return Play(clipPathOrKey, opts);
}

bool AudioEngine::Stop(AudioVoiceId voiceId) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = std::find_if(voices_.begin(), voices_.end(), [voiceId](const Voice& v) {
        return v.id == voiceId;
    });
    if (it == voices_.end()) return false;
    voices_.erase(it);
    return true;
}

void AudioEngine::StopAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    voices_.clear();
}

bool AudioEngine::SetVoiceVolume(AudioVoiceId voiceId, float volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& v : voices_) {
        if (v.id == voiceId) {
            v.volume = ClampFloat(volume, 0.0f, 4.0f);
            return true;
        }
    }
    return false;
}

bool AudioEngine::SetVoicePitch(AudioVoiceId voiceId, float pitch) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& v : voices_) {
        if (v.id == voiceId) {
            v.pitch = ClampFloat(pitch, 0.05f, 8.0f);
            return true;
        }
    }
    return false;
}

bool AudioEngine::SetVoicePosition(AudioVoiceId voiceId, AudioVec3 position) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& v : voices_) {
        if (v.id == voiceId) {
            v.position = position;
            return true;
        }
    }
    return false;
}

bool AudioEngine::IsVoicePlaying(AudioVoiceId voiceId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& v : voices_) {
        if (v.id == voiceId) return true;
    }
    return false;
}

std::size_t AudioEngine::ActiveVoiceCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return voices_.size();
}

void AudioEngine::MixBlock(float* interleavedStereoOut, std::size_t frameCount) {
    if (!interleavedStereoOut || frameCount == 0u) return;
    std::memset(interleavedStereoOut, 0, frameCount * 2u * sizeof(float));

    std::lock_guard<std::mutex> lock(mutex_);
    if (voices_.empty()) return;

    const float masterVol = busVolumes_[static_cast<std::size_t>(AudioBus::Master)];
    const AudioVec3 fwd = NormalizeVec3(listener_.forward, {0.0f, 0.0f, -1.0f});
    const AudioVec3 up = NormalizeVec3(listener_.up, {0.0f, 1.0f, 0.0f});
    const AudioVec3 right = NormalizeVec3(CrossVec3(fwd, up), {1.0f, 0.0f, 0.0f});

    std::size_t writeIdx = 0u;
    for (std::size_t vi = 0; vi < voices_.size(); ++vi) {
        Voice& voice = voices_[vi];
        const auto clipIt = clips_.find(voice.clipKey);
        if (clipIt == clips_.end() || !clipIt->second.Valid()) {
            continue;
        }
        const AudioClip& clip = clipIt->second;
        const std::size_t clipFrames = clip.FrameCount();
        if (clipFrames == 0u) continue;

        const float busVol = (voice.bus == AudioBus::Master)
            ? 1.0f
            : busVolumes_[static_cast<std::size_t>(voice.bus)];
        float totalGain = voice.volume * busVol * masterVol;
        float leftPanGain = 1.0f;
        float rightPanGain = 1.0f;

        if (voice.spatial) {
            const AudioVec3 toVoice{
                voice.position.x - listener_.position.x,
                voice.position.y - listener_.position.y,
                voice.position.z - listener_.position.z};
            const float dist = std::sqrt(DotVec3(toVoice, toVoice));

            float attenuation = 1.0f;
            if (dist >= voice.maxDistance) {
                attenuation = 0.0f;
            } else if (dist > voice.minDistance) {
                attenuation = 1.0f - (dist - voice.minDistance) / (voice.maxDistance - voice.minDistance);
            }
            totalGain *= ClampFloat(attenuation, 0.0f, 1.0f);

            float pan = 0.0f;
            if (dist > 1e-5f) {
                const AudioVec3 dir{toVoice.x / dist, toVoice.y / dist, toVoice.z / dist};
                pan = ClampFloat(DotVec3(dir, right), -1.0f, 1.0f);
            }
            // Constant-power stereo panning: pan=-1 -> (1, 0), pan=0 -> (0.707, 0.707), pan=+1 -> (0, 1)
            const float angle = (pan + 1.0f) * (kPi * 0.25f);
            leftPanGain = std::cos(angle);
            rightPanGain = std::sin(angle);
        }

        const double step = (static_cast<double>(clip.sampleRate) / static_cast<double>(outputSampleRate_)) *
                            static_cast<double>(voice.pitch);

        bool finished = false;
        for (std::size_t f = 0; f < frameCount; ++f) {
            if (voice.playheadFrames >= static_cast<double>(clipFrames)) {
                if (voice.loop) {
                    voice.playheadFrames = std::fmod(voice.playheadFrames, static_cast<double>(clipFrames));
                } else {
                    finished = true;
                    break;
                }
            }

            if (totalGain > 1e-6f) {
                const std::size_t i0 = static_cast<std::size_t>(voice.playheadFrames);
                const std::size_t i1 = (i0 + 1u < clipFrames)
                    ? (i0 + 1u)
                    : (voice.loop ? 0u : i0);
                const float frac = static_cast<float>(voice.playheadFrames - static_cast<double>(i0));

                if (clip.channels == 1u) {
                    const float s = clip.samples[i0] * (1.0f - frac) + clip.samples[i1] * frac;
                    interleavedStereoOut[f * 2u + 0u] += s * totalGain * leftPanGain;
                    interleavedStereoOut[f * 2u + 1u] += s * totalGain * rightPanGain;
                } else {
                    const float sL = clip.samples[i0 * 2u + 0u] * (1.0f - frac) + clip.samples[i1 * 2u + 0u] * frac;
                    const float sR = clip.samples[i0 * 2u + 1u] * (1.0f - frac) + clip.samples[i1 * 2u + 1u] * frac;
                    if (voice.spatial) {
                        const float mono = 0.5f * (sL + sR);
                        interleavedStereoOut[f * 2u + 0u] += mono * totalGain * leftPanGain;
                        interleavedStereoOut[f * 2u + 1u] += mono * totalGain * rightPanGain;
                    } else {
                        interleavedStereoOut[f * 2u + 0u] += sL * totalGain;
                        interleavedStereoOut[f * 2u + 1u] += sR * totalGain;
                    }
                }
            }

            voice.playheadFrames += step;
        }

        if (!finished) {
            if (writeIdx != vi) {
                voices_[writeIdx] = std::move(voice);
            }
            ++writeIdx;
        }
    }
    voices_.resize(writeIdx);

    for (std::size_t i = 0; i < frameCount * 2u; ++i) {
        interleavedStereoOut[i] = ClampFloat(interleavedStereoOut[i], -1.0f, 1.0f);
    }
}

} // namespace aero_engine
