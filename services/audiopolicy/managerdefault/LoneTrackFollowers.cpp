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

/** Whether {@code flags} asks for the default mixed output, with or without deep buffer. */
bool asksForDefaultMixedOutput(audio_output_flags_t flags) {
    return (flags & ~AUDIO_OUTPUT_FLAG_DEEP_BUFFER) == AUDIO_OUTPUT_FLAG_NONE;
}

/** Whether a track of {@code usage} and {@code config} is media of linear PCM at a set rate. */
bool isMediaOfKnownPcmFormat(audio_usage_t usage, const audio_config_base_t& config) {
    return usage == AUDIO_USAGE_MEDIA && audio_is_linear_pcm(config.format) &&
           config.sample_rate != 0;
}

/** A track and the output it plays on. */
struct TrackOnOutput {
    sp<SwAudioOutputDescriptor> output;
    sp<TrackClientDescriptor> track;
};

/**
 * The track that plays alone on the outputs routed to {@code device}, or nullopt while no track or
 * several tracks play there.
 */
std::optional<TrackOnOutput> findLoneTrack(const SwAudioOutputCollection& outputs,
                                           const sp<DeviceDescriptor>& device) {
    std::optional<TrackOnOutput> loneTrack;
    for (size_t i = 0; i < outputs.size(); i++) {
        const sp<SwAudioOutputDescriptor>& output = outputs.valueAt(i);
        if (!output->devices().contains(device)) {
            continue;
        }
        for (const sp<TrackClientDescriptor>& client : output->getActiveClients()) {
            if (loneTrack.has_value()) {
                return std::nullopt;
            }
            loneTrack = TrackOnOutput{output, client};
        }
    }
    return loneTrack;
}

/**
 * Whether a track of a session other than {@code session} plays on the outputs routed to
 * {@code device}.
 */
bool isTrackOfOtherSessionActive(const SwAudioOutputCollection& outputs,
                                 const sp<DeviceDescriptor>& device, audio_session_t session) {
    for (size_t i = 0; i < outputs.size(); i++) {
        const sp<SwAudioOutputDescriptor>& output = outputs.valueAt(i);
        if (output->devices().contains(device) &&
            std::any_of(output->getActiveClients().begin(), output->getActiveClients().end(),
                        [session](const sp<TrackClientDescriptor>& client) {
                            return client->session() != session;
                        })) {
            return true;
        }
    }
    return false;
}

/**
 * Whether apps read the rate of a stream type from {@code output}: a mixed output whose flags are
 * at most primary, fast and deep buffer.
 */
bool isReadForStreamSampleRate(const sp<SwAudioOutputDescriptor>& output) {
    return (output->mFlags & ~(AUDIO_OUTPUT_FLAG_PRIMARY | AUDIO_OUTPUT_FLAG_FAST |
                               AUDIO_OUTPUT_FLAG_DEEP_BUFFER)) == AUDIO_OUTPUT_FLAG_NONE;
}

}  // namespace

void LoneTrackFollowers::add(std::unique_ptr<LoneTrackFollower> follower) {
    for (audio_devices_t deviceType : follower->deviceTypes()) {
        LOG_ALWAYS_FATAL_IF(findFollower(deviceType) != nullptr,
                            "%s: device type %#x belongs to another group of outputs", __func__,
                            deviceType);
    }
    mFollowers.push_back(std::move(follower));
}

void LoneTrackFollowers::setFormatSwitchingEnabled(const AudioDeviceTypeAddr& device,
                                                   bool enabled) {
    if (enabled) {
        mDevicesWithSwitchingOff.erase(device);
    } else {
        mDevicesWithSwitchingOff.insert(device);
    }
}

DeviceTypeSet LoneTrackFollowers::deviceTypes() const {
    DeviceTypeSet types;
    for (const std::unique_ptr<LoneTrackFollower>& follower : mFollowers) {
        types.insert(follower->deviceTypes().begin(), follower->deviceTypes().end());
    }
    return types;
}

status_t LoneTrackFollowers::returnToDefaultFormat(const SwAudioOutputCollection& outputs,
                                                   const sp<DeviceDescriptor>& device) {
    // A track moved to a direct output restarts on a mixed output once that direct output closes.
    mOutputControl->closeOutputsWhere([this, &device](const sp<SwAudioOutputDescriptor>& output) {
        return output->devices().contains(device) && playsMovedTrack(output);
    });
    LoneTrackFollower* follower = findFollower(device->type());
    return follower == nullptr ? NO_ERROR : follower->returnToDefaultFormat(outputs, device);
}

bool LoneTrackFollowers::onTrackStarted(const SwAudioOutputCollection& outputs,
                                        const sp<SwAudioOutputDescriptor>& output) {
    const std::optional<LoneMediaTrack> lone = findLoneMediaTrack(outputs, output);
    if (!lone.has_value()) {
        return false;
    }
    if (mayMoveTrack(lone->device, lone->track->session(), lone->track->flags(),
                     lone->track->isSpatialized()) &&
        lone->follower->switchStartingTrackToItsFormat(outputs, output, lone->track)) {
        return true;
    }
    if (lone->follower->follow(lone->device, lone->output, lone->track)) {
        mOutputsOfWaitingTrackStarts[lone->track->portId()] = lone->output->mIoHandle;
    }
    return false;
}

bool LoneTrackFollowers::isTrackStartWaiting(audio_port_handle_t portId) const {
    return mOutputsOfWaitingTrackStarts.count(portId) != 0;
}

void LoneTrackFollowers::onDeviceFormatRequestDone(audio_port_handle_t portId) {
    endTrackStartWaitsWhere(
            [portId](audio_port_handle_t trackPortId, audio_io_handle_t /*trackOutput*/) {
                return trackPortId == portId;
            });
}

void LoneTrackFollowers::onTrackStopped(const SwAudioOutputCollection& outputs,
                                        const sp<SwAudioOutputDescriptor>& output) const {
    if (const std::optional<LoneMediaTrack> lone = findLoneMediaTrack(outputs, output)) {
        // The track that is alone now plays already, so its start does not wait.
        [[maybe_unused]] const bool unusedTrackPlaysAlready =
                lone->follower->follow(lone->device, lone->output, lone->track);
    }
}

OutputForNewTrack LoneTrackFollowers::prepareOutputForNewTrack(
        const SwAudioOutputCollection& outputs, const DeviceVector& devices,
        const NewTrackRequest& track) const {
    // A direct output picked for the client flags can be opened for the track already, and a
    // second pick would leave it open. A track of the same session can still play while the app
    // creates the track again, as after an invalidation at start or a seek.
    LoneTrackFollower* follower = findFollower(devices);
    if (follower == nullptr || track.output == nullptr ||
        (track.output->mFlags & AUDIO_OUTPUT_FLAG_DIRECT) != 0 ||
        !isMediaOfKnownPcmFormat(track.usage, track.config) ||
        isTrackOfOtherSessionActive(outputs, devices[0], track.session) ||
        !mayMoveTrack(devices[0], track.session, track.flags, track.isSpatialized)) {
        return KeepPickedOutput{};
    }
    return follower->prepareOutputForNewTrack(outputs, devices[0], track);
}

void LoneTrackFollowers::onOutputFlagsRefused(const DeviceVector& devices,
                                              const audio_config_base_t& config) const {
    if (LoneTrackFollower* follower = findFollower(devices)) {
        follower->onOutputFlagsRefused(devices[0], config);
    }
}

void LoneTrackFollowers::onOutputPickedForMovedTrack(audio_io_handle_t output) {
    mOutputsOfMovedTracks.insert(output);
}

void LoneTrackFollowers::onOutputClosed(audio_io_handle_t output) {
    mOutputsOfMovedTracks.erase(output);
    endTrackStartWaitsWhere(
            [output](audio_port_handle_t /*trackPortId*/, audio_io_handle_t trackOutput) {
                return trackOutput == output;
            });
    for (const std::unique_ptr<LoneTrackFollower>& follower : mFollowers) {
        follower->onOutputClosed(output);
    }
}

bool LoneTrackFollowers::playsMovedTrack(const sp<SwAudioOutputDescriptor>& output) const {
    return mOutputsOfMovedTracks.count(output->mIoHandle) != 0;
}

status_t LoneTrackFollowers::updateSampleRateReportedToApps(
        const sp<SwAudioOutputDescriptor>& output) const {
    if (!isReadForStreamSampleRate(output)) {
        return NO_ERROR;
    }
    const LoneTrackFollower* follower = findFollower(output->devices());
    return mOutputControl->setSampleRateReportedToApps(
            output, follower == nullptr ? std::nullopt
                                        : follower->findSampleRateReportedToApps(output));
}

status_t LoneTrackFollowers::updateSampleRatesReportedToApps(
        const SwAudioOutputCollection& outputs) const {
    status_t firstError = NO_ERROR;
    for (size_t i = 0; i < outputs.size(); i++) {
        const status_t status = updateSampleRateReportedToApps(outputs.valueAt(i));
        if (firstError == NO_ERROR) {
            firstError = status;
        }
    }
    return firstError;
}

std::optional<LoneTrackFollowers::LoneMediaTrack> LoneTrackFollowers::findLoneMediaTrack(
        const SwAudioOutputCollection& outputs, const sp<SwAudioOutputDescriptor>& output) const {
    LoneTrackFollower* follower = findFollower(output->devices());
    if (follower == nullptr) {
        return std::nullopt;
    }
    const sp<DeviceDescriptor> device = output->devices()[0];
    const std::optional<TrackOnOutput> loneTrack = findLoneTrack(outputs, device);
    if (!loneTrack.has_value() || !isMediaOfKnownPcmFormat(loneTrack->track->attributes().usage,
                                                           loneTrack->track->config())) {
        return std::nullopt;
    }
    return LoneMediaTrack{follower, device, loneTrack->output, loneTrack->track};
}

void LoneTrackFollowers::endTrackStartWaitsWhere(
        const std::function<bool(audio_port_handle_t, audio_io_handle_t)>& matches) {
    if (std::erase_if(mOutputsOfWaitingTrackStarts, [&matches](const auto& start) {
            return matches(start.first, start.second);
        }) != 0) {
        mOutputControl->onTrackStartWaitsEnded();
    }
}

bool LoneTrackFollowers::mayMoveTrack(const sp<DeviceDescriptor>& device, audio_session_t session,
                                      audio_output_flags_t flags, bool isSpatialized) const {
    return asksForDefaultMixedOutput(flags) && !isSpatialized &&
           !mOutputControl->hasPreferredMixerAttributes(device) &&
           !mOutputControl->hasHapticGenerator(session);
}

LoneTrackFollower* LoneTrackFollowers::findFollower(audio_devices_t deviceType) const {
    const auto it =
            std::find_if(mFollowers.begin(), mFollowers.end(), [deviceType](const auto& follower) {
                return follower->deviceTypes().count(deviceType) != 0;
            });
    return it == mFollowers.end() ? nullptr : it->get();
}

LoneTrackFollower* LoneTrackFollowers::findFollower(const DeviceVector& devices) const {
    if (devices.size() != 1 ||
        mDevicesWithSwitchingOff.count(devices[0]->getDeviceTypeAddr()) != 0) {
        return nullptr;
    }
    return findFollower(devices[0]->type());
}

}  // namespace android
