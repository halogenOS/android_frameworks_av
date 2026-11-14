/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "APM_DirectOutputLoneTrackFollower"

#include "DirectOutputLoneTrackFollower.h"

#include <algorithm>

#include <utils/Log.h>

namespace android {

const DeviceTypeSet& DirectOutputLoneTrackFollower::deviceTypes() const {
    static const DeviceTypeSet kDeviceTypes = {AUDIO_DEVICE_OUT_WIRED_HEADSET,
                                               AUDIO_DEVICE_OUT_WIRED_HEADPHONE,
                                               AUDIO_DEVICE_OUT_SPEAKER};
    return kDeviceTypes;
}

bool DirectOutputLoneTrackFollower::switchStartingTrackToItsFormat(
        const SwAudioOutputCollection& /*outputs*/, const sp<SwAudioOutputDescriptor>& output,
        const sp<TrackClientDescriptor>& track) {
    const sp<DeviceDescriptor> device = output->devices()[0];
    const AppMovedAtStart app{device->type(), track->uid(), track->config()};
    if (track->needsMixedOutput() || mAppMovedAtStart == app ||
        !directOutputAvoidsConversion(device, output, track->session(), app.config)) {
        return false;
    }
    ALOGI("%s: moving session %d at %u Hz, format %#x to a direct output on device type %#x",
          __func__, track->session(), app.config.sample_rate, app.config.format, app.deviceType);
    mAppMovedAtStart = app;
    return true;
}

OutputForNewTrack DirectOutputLoneTrackFollower::prepareOutputForNewTrack(
        const SwAudioOutputCollection& /*outputs*/, const sp<DeviceDescriptor>& device,
        const NewTrackRequest& track) {
    if (track.needsMixedOutput ||
        !directOutputAvoidsConversion(device, track.output, track.session, track.config)) {
        return KeepPickedOutput{};
    }
    ALOGI("%s: opening a direct output at %u Hz, format %#x for session %d on device type %#x",
          __func__, track.config.sample_rate, track.config.format, track.session, device->type());
    // Audio policy does not open a direct output for a request with the deep buffer flag.
    return PickWithFlags{AUDIO_OUTPUT_FLAG_DIRECT};
}

bool DirectOutputLoneTrackFollower::directOutputAvoidsConversion(
        const sp<DeviceDescriptor>& device, const sp<SwAudioOutputDescriptor>& mixedOutput,
        audio_session_t session, const audio_config_base_t& config) const {
    // A track with another channel layout than the mixed output needs the mixer to convert it,
    // and a track at the sample rate and format of the mixed output plays unchanged there.
    const RefusedFormat format{device->type(), config};
    return config.channel_mask == mixedOutput->getChannelMask() &&
           (config.sample_rate != mixedOutput->getSamplingRate() ||
            config.format != mixedOutput->getFormat()) &&
           std::find(mRefusedFormats.begin(), mRefusedFormats.end(), format) ==
                   mRefusedFormats.end() &&
           mOutputControl->canMoveTrackToDirectOutput(DeviceVector(device), session, config);
}

void DirectOutputLoneTrackFollower::onOutputFlagsRefused(const sp<DeviceDescriptor>& device,
                                                         const audio_config_base_t& config) {
    const RefusedFormat format{device->type(), config};
    if (std::find(mRefusedFormats.begin(), mRefusedFormats.end(), format) ==
        mRefusedFormats.end()) {
        mRefusedFormats.push_back(format);
    }
}

}  // namespace android
