/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package android.media;

import android.media.audio.common.AudioConfigBase;

/**
 * The shared-memory ring that an output stream of the app sink module writes its frames into,
 * unchanged, for one client process. AppSinkRingHeader in libaudiohal documents its layout.
 *
 * {@hide}
 */
parcelable AppSinkRing {
    ParcelFileDescriptor memory;
    /** The configuration the stream was opened with, which is the format of its frames. */
    AudioConfigBase config;
}
