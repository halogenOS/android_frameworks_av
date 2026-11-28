/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

namespace android {

// The audio module whose output streams write their frames unchanged into a shared-memory ring
// that one client process reads. audioserver serves it in-process, whichever audio HAL the device
// runs, and audio policy adds its devices and profiles at runtime.
inline constexpr char kAppSinkModuleName[] = "app_sink";

}  // namespace android
