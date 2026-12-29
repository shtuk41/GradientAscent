
#include <atomic>
#include <format>
#include <iostream>

#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Bluetooth.Advertisement.h>
#include <winrt/Windows.Foundation.h>


#include "bleBridge.h"

using namespace winrt;
using namespace Windows::Devices::Bluetooth;
using namespace Windows::Devices::Bluetooth::Advertisement;

const std::string DEFAULT_DEVICE = "Wahoo KICKR 8E4F";

struct BleBridge::Impl 
{
	winrt::Windows::Devices::Bluetooth::BluetoothLEDevice device{ nullptr };
	winrt::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCharacteristic bikeData{ nullptr };
	winrt::event_token notifyToken{};
	std::atomic<float> powerWatts { 0.0f };
	std::atomic<float> speedKph { 0.0f };
	std::atomic<float> cadanceRpm{ 0.0f };
};

BleBridge::BleBridge() : m_impl(std::make_unique<Impl>()) 
{
	winrt::init_apartment();
}

BleBridge::~BleBridge() 
{
	Disconnect();
}

bool BleBridge::Connect(std::string devName)
{
	std::cout << "Connecting...\n";

	winrt::hstring deviceName;

	if (!devName.empty())
	{
		deviceName = winrt::to_hstring(devName);
	}
	else
	{
		deviceName = winrt::to_hstring(DEFAULT_DEVICE);
	}

	std::cout << "I will be using device name: " << winrt::to_string(deviceName) << std::endl;

	std::atomic<uint64_t> foundAddress{ 0 };
	BluetoothLEAdvertisementWatcher watcher;

	watcher.ScanningMode(BluetoothLEScanningMode::Active);

	auto token = watcher.Received([&](auto const&, BluetoothLEAdvertisementReceivedEventArgs const& args)
		{
			if (args.Advertisement().LocalName() == deviceName)
			{
				foundAddress = args.BluetoothAddress();
			}
		});

	watcher.Start();

	for (int ii = 0; ii < 100 && foundAddress == 0; ii++)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}

	watcher.Stop();
	watcher.Received(token);

	if (foundAddress == 0)
	{
		return false;
	}

	m_impl->device = BluetoothLEDevice::FromBluetoothAddressAsync(foundAddress.load()).get();

	return true;
}

void BleBridge::Disconnect()
{

}

float BleBridge::GetPowerWatt() const
{
	return m_impl->powerWatts;
}

float BleBridge::GetSpeedKph() const
{
	return m_impl->speedKph;
}

float BleBridge::GetCadanceRpm() const
{
	return m_impl->cadanceRpm;
}

