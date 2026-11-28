/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <android-base/unique_fd.h>
#include <error/Result.h>
#include <media/audiohal/DevicesFactoryHalInterface.h>
#include <system/audio.h>

namespace android {

class AppSinkDevice;

// The shared memory of the ring that an app sink output stream writes into, and the
// configuration the stream was opened with.
struct AppSinkRingMemory {
    base::unique_fd fd;
    audio_config_base_t config;
};

/**
 * Serves the app sink module (kAppSinkModuleName) inside audioserver, and every other module
 * through the factory of the vendor audio HAL, HIDL or AIDL alike.
 */
class AppSinkDevicesFactoryHal final : public DevicesFactoryHalInterface {
  public:
    explicit AppSinkDevicesFactoryHal(sp<DevicesFactoryHalInterface> vendorFactory);
    ~AppSinkDevicesFactoryHal() override;

    status_t getDeviceNames(std::vector<std::string>* names) override;
    status_t openDevice(const char* name, sp<DeviceHalInterface>* device) override;
    status_t setCallbackOnce(sp<DevicesFactoryHalCallback> callback) override;
    android::detail::AudioHalVersionInfo getHalVersion() const override;
    status_t getSurroundSoundConfig(media::SurroundSoundConfig* config) override;
    status_t getEngineConfig(media::audio::common::AudioHalEngineConfig* config) override;

    // The ring of the app sink output stream opened as `output`, with a new descriptor of its
    // memory for the one client that reads it.
    error::Result<AppSinkRingMemory> duplicateRingMemory(audio_io_handle_t output);

  private:
    const sp<DevicesFactoryHalInterface> mVendorFactory;
    const sp<AppSinkDevice> mAppSinkDevice;
};

}  // namespace android
