/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "APM_LoneTrackFollowers"

#include "LoneTrackFollowers.h"

#include <algorithm>

#include <AudioPolicyMix.h>
#include <utils/Log.h>

namespace android {

namespace {

/** Whether {@code client} is a media track with a set sample rate and a linear PCM format. */
bool isMediaTrackOfKnownPcmFormat(const sp<TrackClientDescriptor>& client) {
    const audio_config_base_t config = client->config();
    return client->attributes().usage == AUDIO_USAGE_MEDIA && audio_is_linear_pcm(config.format)
            && config.sample_rate != 0;
}

/**
 * The track that plays alone on the outputs routed to {@code device}, or null while no track or
 * several tracks play there.
 */
sp<TrackClientDescriptor> findLoneTrack(const SwAudioOutputCollection& outputs,
                                        const sp<DeviceDescriptor>& device) {
    sp<TrackClientDescriptor> loneTrack;
    for (size_t i = 0; i < outputs.size(); i++) {
        const sp<SwAudioOutputDescriptor>& output = outputs.valueAt(i);
        if (!output->devices().contains(device)) {
            continue;
        }
        for (const sp<TrackClientDescriptor>& client : output->getActiveClients()) {
            if (loneTrack != nullptr) {
                return nullptr;
            }
            loneTrack = client;
        }
    }
    return loneTrack;
}

} // namespace

void LoneTrackFollowers::add(std::unique_ptr<LoneTrackFollower> follower) {
    for (audio_devices_t deviceType : follower->deviceTypes()) {
        LOG_ALWAYS_FATAL_IF(findFollower(deviceType) != nullptr,
                            "%s: device type %#x belongs to another group of outputs", __func__,
                            deviceType);
    }
    mFollowers.push_back(std::move(follower));
}

bool LoneTrackFollowers::onTrackStarted(const SwAudioOutputCollection& outputs,
                                        const sp<SwAudioOutputDescriptor>& output) const {
    const std::optional<LoneMediaTrack> lone = findLoneMediaTrack(outputs, output);
    if (!lone.has_value()) {
        return false;
    }
    if (lone->follower->reopenForStartingTrack(output, lone->track)) {
        return true;
    }
    lone->follower->follow(lone->device, lone->track);
    return false;
}

void LoneTrackFollowers::onTrackStopped(const SwAudioOutputCollection& outputs,
                                        const sp<SwAudioOutputDescriptor>& output) const {
    if (const std::optional<LoneMediaTrack> lone = findLoneMediaTrack(outputs, output)) {
        lone->follower->follow(lone->device, lone->track);
    }
}

std::optional<LoneTrackFollowers::LoneMediaTrack> LoneTrackFollowers::findLoneMediaTrack(
        const SwAudioOutputCollection& outputs, const sp<SwAudioOutputDescriptor>& output) const {
    if (output->devices().size() != 1) {
        return std::nullopt;
    }
    const sp<DeviceDescriptor> device = output->devices()[0];
    LoneTrackFollower* follower = findFollower(device->type());
    const sp<TrackClientDescriptor> loneTrack = findLoneTrack(outputs, device);
    if (follower == nullptr || loneTrack == nullptr || !isMediaTrackOfKnownPcmFormat(loneTrack)) {
        return std::nullopt;
    }
    return LoneMediaTrack{follower, device, loneTrack};
}

LoneTrackFollower* LoneTrackFollowers::findFollower(audio_devices_t deviceType) const {
    const auto it = std::find_if(mFollowers.begin(), mFollowers.end(),
                                 [deviceType](const auto& follower) {
                                     return follower->deviceTypes().count(deviceType) != 0;
                                 });
    return it == mFollowers.end() ? nullptr : it->get();
}

} // namespace android
