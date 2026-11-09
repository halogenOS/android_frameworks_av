/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package custom.media.audio_information;

/**
 * The AudioFlinger thread type an output path runs on.
 *
 * @hide
 */
@Backing(type="int")
enum AudioPathType {
    MIXER,
    DUPLICATING,
    SPATIALIZER,
    BIT_PERFECT,
    DIRECT,
    OFFLOAD,
    MMAP,
}
