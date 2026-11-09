/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package custom.media.audio_information;

import custom.media.audio_information.AudioPathInfo;

/** @hide */
interface IAudioInformation {
    @utf8InCpp const String SERVICE_NAME = "custom.media.audio_information";

    /** Requires android.permission.MODIFY_AUDIO_ROUTING. */
    AudioPathInfo[] listActiveAudioPaths();
}
