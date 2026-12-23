#include "BladeRfDevice.h"
#ifdef WITH_USRP
#include "UsrpDevice.h"
#endif
#ifdef WITH_HACKRF
#include "HackRfDevice.h"
#endif

std::vector<FoundDevice> findDevices() {
    std::vector<FoundDevice> found = BladeRfDevice::find();
#ifdef WITH_USRP
    for (auto& d : UsrpDevice::find()) found.push_back(d);
#endif
#ifdef WITH_HACKRF
    for (auto& d : HackRfDevice::find()) found.push_back(d);
#endif
    return found;
}

std::unique_ptr<SdrDevice> makeDevice(const FoundDevice& found) {
#ifdef WITH_USRP
    if (found.kind == DeviceKind::Usrp) return std::make_unique<UsrpDevice>(found.id);
#endif
#ifdef WITH_HACKRF
    if (found.kind == DeviceKind::HackRf) return std::make_unique<HackRfDevice>(found.id);
#endif
    return std::make_unique<BladeRfDevice>(found.id);
}
