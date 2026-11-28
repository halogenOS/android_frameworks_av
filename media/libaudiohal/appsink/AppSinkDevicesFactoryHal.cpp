/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <media/audiohal/AppSinkDevicesFactoryHal.h>

#include <string_view>
#include <utility>

#include <media/AppSinkModule.h>

#include "AppSinkDevice.h"

namespace android {

namespace {

// AudioStreamOut adjusts the positions of direct outputs when the effects HAL is HIDL
// (EffectConfiguration::isHidl), and createPreferredImpl in FactoryHal.cpp picks the devices and
// effects HALs of one type.
AppSinkPositionOrigin findDirectOutputPositionOrigin(const DevicesFactoryHalInterface& factory) {
    return factory.getHalVersion().isHidl() ? AppSinkPositionOrigin::kLastFlush
                                            : AppSinkPositionOrigin::kLastStandbyOrFlush;
}

}  // namespace

AppSinkDevicesFactoryHal::AppSinkDevicesFactoryHal(sp<DevicesFactoryHalInterface> vendorFactory)
    : mVendorFactory(std::move(vendorFactory)),
      mAppSinkDevice(sp<AppSinkDevice>::make(findDirectOutputPositionOrigin(*mVendorFactory))) {}

AppSinkDevicesFactoryHal::~AppSinkDevicesFactoryHal() = default;

status_t AppSinkDevicesFactoryHal::getDeviceNames(std::vector<std::string>* names) {
    return mVendorFactory->getDeviceNames(names);
}

status_t AppSinkDevicesFactoryHal::openDevice(const char* name, sp<DeviceHalInterface>* device) {
    if (std::string_view(name) == kAppSinkModuleName) {
        *device = mAppSinkDevice;
        return OK;
    }
    return mVendorFactory->openDevice(name, device);
}

status_t AppSinkDevicesFactoryHal::setCallbackOnce(sp<DevicesFactoryHalCallback> callback) {
    return mVendorFactory->setCallbackOnce(std::move(callback));
}

android::detail::AudioHalVersionInfo AppSinkDevicesFactoryHal::getHalVersion() const {
    return mVendorFactory->getHalVersion();
}

status_t AppSinkDevicesFactoryHal::getSurroundSoundConfig(media::SurroundSoundConfig* config) {
    return mVendorFactory->getSurroundSoundConfig(config);
}

status_t AppSinkDevicesFactoryHal::getEngineConfig(
        media::audio::common::AudioHalEngineConfig* config) {
    return mVendorFactory->getEngineConfig(config);
}

error::Result<AppSinkRingMemory> AppSinkDevicesFactoryHal::duplicateRingMemory(
        audio_io_handle_t output) {
    return mAppSinkDevice->duplicateRingMemory(output);
}

}  // namespace android
