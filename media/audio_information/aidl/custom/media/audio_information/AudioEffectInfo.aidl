/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package custom.media.audio_information;

/** @hide */
parcelable AudioEffectInfo {
    @utf8InCpp String name;
    @utf8InCpp String typeUuid;
    boolean enabled;
    boolean suspended;
}
