/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <android-base/thread_annotations.h>
#include <audio_utils/mutex.h>
#include <custom/media/audio_information/AudioPathInfo.h>
#include <custom/media/audio_information/AudioPathType.h>
#include <custom/media/audio_information/BnAudioInformation.h>
#include <utils/RefBase.h>
#include <utils/StrongPointer.h>

namespace android {

class AudioFlinger;
class IAfPlaybackThread;
class IAfMmapThread;
class IAfThreadBase;

/**
 * Read-only binder service in audioserver that reports the output threads of AudioFlinger:
 * their formats, flags, sinks, active tracks and output-chain effects.
 */
class AudioInformationService : public ::custom::media::audio_information::BnAudioInformation {
  public:
    explicit AudioInformationService(const sp<AudioFlinger>& audioFlinger);

    // BnAudioInformation
    ::android::binder::Status listActiveAudioPaths(
            std::vector<::custom::media::audio_information::AudioPathInfo>* paths) override;

  private:
    ::custom::media::audio_information::AudioPathInfo describePlaybackThread_l(
            IAfPlaybackThread* thread,
            ::custom::media::audio_information::AudioPathType pathType) const
            REQUIRES(audio_utils::AudioFlinger_Mutex);
    ::custom::media::audio_information::AudioPathInfo describeMmapThread_l(
            IAfMmapThread* thread) const REQUIRES(audio_utils::AudioFlinger_Mutex);
    // Fills the fields every output thread has: io handle, flags, hardware format, effects.
    void describeOutput_l(IAfThreadBase* thread,
                          ::custom::media::audio_information::AudioPathInfo* out) const
            REQUIRES(audio_utils::ThreadBase_Mutex);
    // Fills the active tracks and the bit-perfect verdict of a playback thread.
    void describeTracks_l(IAfPlaybackThread* thread,
                          ::custom::media::audio_information::AudioPathInfo* out) const
            REQUIRES(audio_utils::ThreadBase_Mutex);

    const sp<AudioFlinger> mAudioFlinger;
};

}  // namespace android
