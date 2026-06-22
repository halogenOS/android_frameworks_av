/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "AudioInformationService"

#include "AudioInformationService.h"

#include "AudioFlinger.h"
#include "IAfEffect.h"
#include "IAfThread.h"
#include "IAfTrack.h"
#include "datapath/AudioStreamOut.h"

#include <audio_utils/mutex.h>
#include <media/AudioEffect.h>
#include <mediautils/ServiceUtilities.h>
#include <system/audio.h>
#include <system/audio_effect.h>

#include <climits>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace android {

using ::custom::media::audio_information::AudioEffectInfo;
using ::custom::media::audio_information::AudioFormatInfo;
using ::custom::media::audio_information::AudioPathInfo;
using ::custom::media::audio_information::AudioPathType;
using ::custom::media::audio_information::AudioSourceInfo;
using ::custom::media::audio_information::BitPerfectReason;
using ::custom::media::audio_information::MixerStage;
using ::custom::media::audio_information::PcmSampleInfo;

namespace {

std::string withoutPrefix(std::string_view name, std::string_view prefix) {
    if (name.starts_with(prefix)) {
        name.remove_prefix(prefix.size());
    }
    return std::string(name);
}

std::vector<std::string> outputFlagNames(audio_output_flags_t flags) {
    std::vector<std::string> names;
    for (uint32_t bit = 1; bit != 0; bit <<= 1) {
        if ((flags & bit) == 0) {
            continue;
        }
        const std::string_view name =
                audio_output_flag_to_string(static_cast<audio_output_flags_t>(bit));
        if (!name.empty()) {
            names.push_back(withoutPrefix(name, "AUDIO_OUTPUT_FLAG_"));
        }
    }
    return names;
}

AudioFormatInfo describeFormat(uint32_t sampleRate, audio_format_t format,
                               audio_channel_mask_t channelMask) {
    AudioFormatInfo info;
    info.sampleRateHz = static_cast<int32_t>(sampleRate);
    info.channelCount = static_cast<int32_t>(audio_channel_count_from_out_mask(channelMask));
    info.encoding = withoutPrefix(audio_format_to_string(format), "AUDIO_FORMAT_");
    if (audio_is_linear_pcm(format)) {
        PcmSampleInfo pcm;
        pcm.bitsPerSample = static_cast<int32_t>(audio_bytes_per_sample(format) * CHAR_BIT);
        pcm.isFloat = format == AUDIO_FORMAT_PCM_FLOAT;
        info.pcm = pcm;
    }
    return info;
}

std::optional<AudioPathType> playbackPathType(IAfThreadBase::type_t type) {
    switch (type) {
        case IAfThreadBase::MIXER:
            return AudioPathType::MIXER;
        case IAfThreadBase::DUPLICATING:
            return AudioPathType::DUPLICATING;
        case IAfThreadBase::SPATIALIZER:
            return AudioPathType::SPATIALIZER;
        case IAfThreadBase::BIT_PERFECT:
            return AudioPathType::BIT_PERFECT;
        case IAfThreadBase::DIRECT:
            return AudioPathType::DIRECT;
        case IAfThreadBase::OFFLOAD:
            return AudioPathType::OFFLOAD;
        case IAfThreadBase::RECORD:
        case IAfThreadBase::MMAP_PLAYBACK:
        case IAfThreadBase::MMAP_CAPTURE:
        case IAfThreadBase::DIRECT_RECORD:
            return std::nullopt;
    }
    return std::nullopt;
}

}  // namespace

AudioInformationService::AudioInformationService(const sp<AudioFlinger>& audioFlinger)
    : mAudioFlinger(audioFlinger) {}

binder::Status AudioInformationService::listActiveAudioPaths(std::vector<AudioPathInfo>* paths) {
    if (!modifyAudioRoutingAllowed()) {
        return binder::Status::fromExceptionCode(binder::Status::EX_SECURITY);
    }
    // AudioFlinger declares mutex() private and exposes it through its callback interfaces.
    const IAfThreadCallback& threadCallback = *mAudioFlinger;
    audio_utils::lock_guard _l(threadCallback.mutex());
    for (const auto& [_, thread] : mAudioFlinger->playbackThreads_l()) {
        if (const std::optional<AudioPathType> pathType = playbackPathType(thread->type())) {
            paths->push_back(describePlaybackThread_l(thread.get(), *pathType));
        }
    }
    for (const auto& [_, thread] : mAudioFlinger->mmapThreads_l()) {
        if (thread->type() == IAfThreadBase::MMAP_PLAYBACK) {
            paths->push_back(describeMmapThread_l(thread.get()));
        }
    }
    return binder::Status::ok();
}

AudioPathInfo AudioInformationService::describePlaybackThread_l(IAfPlaybackThread* thread,
                                                                AudioPathType pathType) const {
    // Lock order: AudioFlinger, then ThreadBase.
    audio_utils::lock_guard _tl(thread->mutex());
    AudioPathInfo info;
    info.pathType = pathType;
    describeOutput_l(thread, &info);
    if (thread->hasMixer()) {
        MixerStage mixer;
        mixer.output = describeFormat(thread->sampleRate(), thread->sinkFormat(),
                                      thread->mixerChannelMask());
        mixer.accumulation = describeFormat(thread->sampleRate(), thread->mixerBufferFormat(),
                                            thread->mixerChannelMask());
        info.mixer = std::move(mixer);
    }
    info.sinkPortIds = thread->outDevicePortIds_l();
    // latency() takes the thread mutex again, which is held here.
    info.latencyMs = static_cast<int32_t>(thread->latency_l());
    describeTracks_l(thread, &info);
    return info;
}

AudioPathInfo AudioInformationService::describeMmapThread_l(IAfMmapThread* thread) const {
    // Lock order: AudioFlinger, then ThreadBase.
    audio_utils::lock_guard _tl(thread->mutex());
    AudioPathInfo info;
    info.pathType = AudioPathType::MMAP;
    describeOutput_l(thread, &info);
    info.sinkPortIds = thread->outDevicePortIds_l();
    info.playing = thread->hasActiveTracks_l();
    return info;
}

void AudioInformationService::describeOutput_l(IAfThreadBase* thread, AudioPathInfo* out) const {
    out->ioHandle = thread->id();
    if (const AudioStreamOut* const output = thread->getOutput_l(); output != nullptr) {
        out->outputFlags = outputFlagNames(output->flags);
    }
    out->hardwareFormat =
            describeFormat(thread->sampleRate(), thread->format(), thread->channelMask());
    // Output-chain effects only. Device effects live in DeviceEffectManager.
    for (const sp<IAfEffectChain>& chain : thread->getEffectChains_l()) {
        const audio_session_t sessionId = chain->sessionId();
        if (sessionId != AUDIO_SESSION_OUTPUT_MIX && sessionId != AUDIO_SESSION_OUTPUT_STAGE) {
            continue;
        }
        for (size_t i = 0; i < chain->numberOfEffects(); ++i) {
            const sp<IAfEffectModule> effect = chain->getEffectModule(i);
            if (effect == nullptr) {
                continue;
            }
            const effect_descriptor_t& desc = effect->desc();
            char typeUuid[EFFECT_STRING_LEN_MAX] = {};
            AudioEffect::guidToString(&desc.type, typeUuid, sizeof(typeUuid));
            AudioEffectInfo entry;
            entry.name = std::string(desc.name, strnlen(desc.name, sizeof(desc.name)));
            entry.typeUuid = typeUuid;
            entry.enabled = effect->isEnabled();
            entry.suspended = effect->suspended();
            out->effects.push_back(std::move(entry));
        }
    }
}

void AudioInformationService::describeTracks_l(IAfPlaybackThread* thread,
                                               AudioPathInfo* out) const {
    const uint32_t outputRate = thread->sampleRate();
    int32_t audibleTracks = 0;
    bool audibleTrackResamples = false;
    for (const sp<IAfTrackBase>& trackBase : thread->getTracks_l()) {
        const sp<IAfTrack> track = trackBase->asIAfTrack();
        if (track == nullptr || !thread->isTrackActive_l(track)) {
            continue;
        }
        const bool resampling = track->sampleRate() != outputRate;
        if (track->getFinalVolume() != 0.f) {
            ++audibleTracks;
            audibleTrackResamples |= resampling;
        }
        if (track->isExternalTrack()) {
            AudioSourceInfo source;
            source.format =
                    describeFormat(track->sampleRate(), track->format(), track->channelMask());
            source.resampling = resampling;
            source.outputFlags = outputFlagNames(track->getOutputFlags());
            out->sources.push_back(std::move(source));
        }
    }
    out->playing = !out->sources.empty();
    out->audibleTrackCount = audibleTracks;
    out->bitPerfect = thread->isStreamingBitPerfectly_l();
    if (out->bitPerfect) {
        return;
    }
    if (thread->hasMixer()) {
        out->bitPerfectReasons.push_back(BitPerfectReason::MIXER_STAGE);
    }
    if (audibleTracks > 1) {
        out->bitPerfectReasons.push_back(BitPerfectReason::MULTIPLE_TRACKS);
    }
    if (audibleTrackResamples) {
        out->bitPerfectReasons.push_back(BitPerfectReason::RESAMPLING);
    }
}

}  // namespace android
