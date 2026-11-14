/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "UsbLoneTrackFollower.h"

#include <media/AudioCommonTypes.h>

namespace android {

bool UsbLoneTrackFollower::reopenForStartingTrack(const sp<SwAudioOutputDescriptor>& output,
                                                  const sp<TrackClientDescriptor>& track) {
    const audio_config_base_t trackConfig = track->config();
    const auto asked = mConfigAskedForOutput.find(output->mIoHandle);
    // Outputs with flags, such as the primary, direct, MMAP or bit-perfect ones, are left out:
    // the reopen opens a plain mixed output.
    if (output->mFlags != AUDIO_OUTPUT_FLAG_NONE ||
        (asked != mConfigAskedForOutput.end() && asked->second == trackConfig) ||
        mOutputControl->hasPreferredMixerAttributes(output->devices()[0]) ||
        output->isConfigurationMatched(trackConfig, AUDIO_OUTPUT_FLAG_NONE) ||
        !output->mProfile->supportsDynamicConfig(output->devices(), trackConfig,
                                                 AUDIO_OUTPUT_FLAG_NONE)) {
        return false;
    }
    mConfigAskedForOutput.erase(output->mIoHandle);
    const sp<SwAudioOutputDescriptor> reopened =
            mOutputControl->reopenOutputForLoneTrack(output, track, trackConfig);
    if (reopened != nullptr) {
        mConfigAskedForOutput[reopened->mIoHandle] = trackConfig;
    }
    return true;
}

}  // namespace android
