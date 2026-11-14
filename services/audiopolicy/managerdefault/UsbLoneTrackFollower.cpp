/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "UsbLoneTrackFollower.h"

#include <algorithm>
#include <vector>

#include <media/AudioCommonTypes.h>

namespace android {

namespace {

/** The config of {@code output} at the sample rate and format of {@code trackConfig}. */
audio_config_base_t configAtTrackFormat(const sp<SwAudioOutputDescriptor>& output,
                                        const audio_config_base_t& trackConfig) {
    return {.sample_rate = trackConfig.sample_rate,
            .channel_mask = output->getChannelMask(),
            .format = trackConfig.format};
}

/**
 * Whether {@code output} can reopen at {@code config} as a plain mixed output: {@code output} has
 * the flag AUDIO_OUTPUT_FLAG_NONE, and its mix port lists {@code config} among the formats the HAL
 * reports for the device used by {@code output}.
 */
bool canReopenAtConfig(const sp<SwAudioOutputDescriptor>& output,
                       const audio_config_base_t& config) {
    return !output->isDuplicated() && output->mFlags == AUDIO_OUTPUT_FLAG_NONE &&
           output->mProfile->supportsDynamicConfig(output->devices(), config,
                                                   AUDIO_OUTPUT_FLAG_NONE);
}

/**
 * Whether every track on {@code output}, playing or not, is of {@code session} and
 * {@code config}.
 */
bool hasOnlyTracksOf(const sp<SwAudioOutputDescriptor>& output, audio_session_t session,
                     const audio_config_base_t& config) {
    const TrackClientVector clients = output->clientsList(false /*activeOnly*/);
    return std::all_of(clients.begin(), clients.end(),
                       [session, &config](const sp<TrackClientDescriptor>& client) {
                           return client->session() == session && client->config() == config;
                       });
}

}  // namespace

bool UsbLoneTrackFollower::switchStartingTrackToItsFormat(const SwAudioOutputCollection& outputs,
                                                          const sp<SwAudioOutputDescriptor>& output,
                                                          const sp<TrackClientDescriptor>& track) {
    const std::optional<OutputForTrackFormat> target = findOutputForTrackFormat(
            outputs, output->devices()[0], track->session(), track->config());
    return target.has_value() && !target->isOpenAtConfig && target->output == output;
}

OutputForNewTrack UsbLoneTrackFollower::prepareOutputForNewTrack(
        const SwAudioOutputCollection& outputs, const sp<DeviceDescriptor>& device,
        const NewTrackRequest& track) {
    if (track.output->isConfigurationMatched(configAtTrackFormat(track.output, track.config),
                                             AUDIO_OUTPUT_FLAG_NONE)) {
        return KeepPickedOutput{};
    }
    const std::optional<OutputForTrackFormat> target =
            findOutputForTrackFormat(outputs, device, track.session, track.config);
    if (!target.has_value()) {
        return KeepPickedOutput{};
    }
    if (target->isOpenAtConfig) {
        return PlayOnOutput{target->output};
    }
    const sp<SwAudioOutputDescriptor> reopened =
            mOutputControl->reopenOutputForLoneTrack(target->output, target->config);
    if (reopened != nullptr) {
        mConfigAskedForOutput[reopened->mIoHandle] = target->config;
        if (reopened->isConfigurationMatched(target->config, AUDIO_OUTPUT_FLAG_NONE)) {
            return PlayOnOutput{reopened};
        }
    }
    return PickAgain{};
}

void UsbLoneTrackFollower::onOutputClosed(audio_io_handle_t output) {
    mConfigAskedForOutput.erase(output);
}

status_t UsbLoneTrackFollower::returnToDefaultFormat(const SwAudioOutputCollection& outputs,
                                                     const sp<DeviceDescriptor>& device) {
    // A reopen changes outputs, so the outputs to reopen are listed first.
    std::vector<sp<SwAudioOutputDescriptor>> outputsOpenedForLoneTrack;
    for (size_t i = 0; i < outputs.size(); i++) {
        const sp<SwAudioOutputDescriptor>& output = outputs.valueAt(i);
        if (output->devices().contains(device) &&
            mConfigAskedForOutput.count(output->mIoHandle) != 0) {
            outputsOpenedForLoneTrack.push_back(output);
        }
    }
    status_t status = NO_ERROR;
    for (const sp<SwAudioOutputDescriptor>& output : outputsOpenedForLoneTrack) {
        if (status_t reopened = mOutputControl->reopenOutputAtDefaultFormat(output);
            reopened != NO_ERROR) {
            status = reopened;
        }
    }
    return status;
}

std::optional<UsbLoneTrackFollower::OutputForTrackFormat>
UsbLoneTrackFollower::findOutputForTrackFormat(const SwAudioOutputCollection& outputs,
                                               const sp<DeviceDescriptor>& device,
                                               audio_session_t session,
                                               const audio_config_base_t& trackConfig) const {
    for (size_t i = 0; i < outputs.size(); i++) {
        const sp<SwAudioOutputDescriptor>& output = outputs.valueAt(i);
        const audio_config_base_t config = configAtTrackFormat(output, trackConfig);
        if (!output->devices().contains(device) || !canReopenAtConfig(output, config)) {
            continue;
        }
        if (output->isConfigurationMatched(config, AUDIO_OUTPUT_FLAG_NONE)) {
            return OutputForTrackFormat{output, config, true /*isOpenAtConfig*/};
        }
        const auto asked = mConfigAskedForOutput.find(output->mIoHandle);
        const bool wasOpenedForConfig =
                asked != mConfigAskedForOutput.end() && asked->second == config;
        if (wasOpenedForConfig || !hasOnlyTracksOf(output, session, trackConfig)) {
            return std::nullopt;
        }
        return OutputForTrackFormat{output, config, false /*isOpenAtConfig*/};
    }
    return std::nullopt;
}

}  // namespace android
