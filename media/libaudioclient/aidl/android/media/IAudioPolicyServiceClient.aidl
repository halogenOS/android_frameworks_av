/*
 * Copyright (C) 2020 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

package android.media;

import android.media.AppSinkRing;
import android.media.EffectDescriptor;
import android.media.RecordClientInfo;
import android.media.audio.common.AudioConfigBase;
import android.media.audio.common.AudioDevice;
import android.media.audio.common.AudioSource;

/**
 * @hide
 */
oneway interface IAudioPolicyServiceClient {
    /** Notifies a change of volume group. */
    void onAudioVolumeGroupChanged(int /* volume_group_t */ group,
                                   int flags);
    /** Notifies a change of audio port configuration. */
    void onAudioPortListUpdate();
    /** Notifies a change of audio patch configuration. */
    void onAudioPatchListUpdate();
    /** Notifies a change in the mixing state of a specific mix in a dynamic audio policy. */
    void onDynamicPolicyMixStateUpdate(@utf8InCpp String regId,
                                       int state);
    /** Notifies a change of audio recording configuration. */
    void onRecordingConfigurationUpdate(int event,
                                        in RecordClientInfo clientInfo,
                                        in AudioConfigBase clientConfig,
                                        in EffectDescriptor[] clientEffects,
                                        in AudioConfigBase deviceConfig,
                                        in EffectDescriptor[] effects,
                                        int /* audio_patch_handle_t */ patchHandle,
                                        AudioSource source);
     /** Notifies a change of audio routing */
     void onRoutingUpdated();
     /** Notifies a request for volume index ranges to be reset after they were observed as invalid
      */
     void onVolumeRangeInitRequest();
     /**
      * Asks the client that connects the output device, such as a Bluetooth A2DP headset, to
      * switch the device to the format of the media track that plays alone on it. The client
      * reports through IAudioPolicyService onDeviceFormatRequestDone with trackPortId, the port ID
      * of that track, once the request is done.
      */
     void onDeviceFormatRequested(in AudioDevice device, in AudioConfigBase trackConfig,
             int trackPortId);
     /**
      * Tells the owner of the dynamic policy mix regId that the mix plays a track of the app uid
      * on device, an app sink device of its own, whose output writes the frames of the track
      * unchanged into ring. Only the process that registered the mix gets it.
      */
     void onAppSinkDeviceAdded(@utf8InCpp String regId, int /* uid_t */ uid, in AudioDevice device,
             in AppSinkRing ring);
     /** Tells the owner of the dynamic policy mix regId that its app sink device went away. */
     void onAppSinkDeviceRemoved(@utf8InCpp String regId, in AudioDevice device);
}
