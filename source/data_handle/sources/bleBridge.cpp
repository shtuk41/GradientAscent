
#include <atomic>
#include <format>
#include <iostream>

#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Bluetooth.Advertisement.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>


#include "bleBridge.h"

using namespace winrt;
using namespace winrt::Windows::Devices::Bluetooth;
using namespace winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
using namespace winrt::Windows::Storage::Streams;
using namespace Windows::Devices::Bluetooth;
using namespace Windows::Devices::Bluetooth::Advertisement;


const std::string DEFAULT_DEVICE = "Wahoo KICKR 8E4F";

struct BleBridge::Impl 
{
	winrt::Windows::Devices::Bluetooth::BluetoothLEDevice device{ nullptr };
	winrt::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCharacteristic bikeData{ nullptr };
	winrt::event_token notifyToken{};
	winrt::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCharacteristic bikeControlPointResponse{ nullptr };
	winrt::event_token indicateToken{};
	std::atomic<float> powerWatts { 0.0f };
	std::atomic<float> speedKmh { 0.0f };
	std::atomic<float> cadenceRpm{ 0.0f };
	std::atomic<float> avgSpeedKmh{ 0.0f };
	std::atomic<float> avgCadanceRpm{ 0.0f };
	std::atomic<uint32_t> distanceMeters{ 0 };
	std::atomic<short> resistance{ 0 };
};

BleBridge::BleBridge(bool simMode) : m_impl(std::make_unique<Impl>()) , simulationMode(simMode)
{
	if (!simulationMode)
	{
		winrt::init_apartment();
	}
}

BleBridge::~BleBridge() 
{
	if (!simulationMode)
	{
		Disconnect();
	}
}

bool BleBridge::Connect(std::string devName)
{
	std::cout << "Connecting...\n";

	if (simulationMode)
	{
		std::cout << "Running in simulation mode\n";
		return true;
	}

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

	for (int ii = 0; ii < 500 && foundAddress == 0; ii++)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
	}

	watcher.Stop();
	watcher.Received(token);

	if (foundAddress == 0)
	{
		return false;
	}

	m_impl->device = BluetoothLEDevice::FromBluetoothAddressAsync(foundAddress.load()).get();

	if (!m_impl->device)
		return false;

	std::cout << std::format("Attempting to connect to {}\n", winrt::to_string(deviceName));

	auto servicesResult = m_impl->device.GetGattServicesForUuidAsync(BluetoothUuidHelper::FromShortId(FITNESS_MACHINE_SERVICE)).get();
	
	if (servicesResult.Status() != GattCommunicationStatus::Success ||
		servicesResult.Services().Size() == 0)
	{
		std::cout << "Getting FITNESS_MACHINE_SERVICE failed.\n";
		return false;
	}

	std::cout << "Pairing succeeded\n";

	auto service = servicesResult.Services().GetAt(0);
	
	//assigning callback for handling indoor bike data characteristic
	auto charsResult = service.GetCharacteristicsForUuidAsync(BluetoothUuidHelper::FromShortId(INDOOR_BIKE_DATA_CHARACTERISTIC)).get();
	if (charsResult.Status() != GattCommunicationStatus::Success || 
		charsResult.Characteristics().Size() == 0) 
	{
		std::cout << "Getting INDOOR_BIKE_DATA_CHARACTERISTIC failed.\n";
		return false;
	}

	m_impl->bikeData = charsResult.Characteristics().GetAt(0);
	m_impl->notifyToken = m_impl->bikeData.ValueChanged([this](GattCharacteristic const&, GattValueChangedEventArgs const& args) 
	{
		auto reader = DataReader::FromBuffer(args.CharacteristicValue());
		std::vector<uint8_t> bytes(reader.UnconsumedBufferLength());
		reader.ReadBytes(bytes);
		reader.ByteOrder(ByteOrder::LittleEndian);

		// Parse bytes here (e.g., store power/speed in std::atomic variables)
		std::cout << "RAW 0x2AD2: ";

		for (int ii = 0; ii < bytes.size(); ii++)
		{
			std::cout << bytes[ii] << " ";
		}

		std::cout << std::endl;

		if (bytes.size() < 2)
			return;

		uint16_t flags = (bytes[1] << 8) | bytes[0];

		int index = 2;

		size_t bytesSize = bytes.size();

		// Bit 0 == 0 means Instantaneous Speed IS present (inverted logic in FTMS spec)
		if ((flags & (1 << 0)) == 0 && bytesSize >= (index + 2))
		{
			uint16_t raw = bytes[index] | (bytes[index + 1] << 8);
			index += 2;
			float speedKmh = raw * 0.01f;
			std::cout << std::format("Speed {:.2f} km/h | ", speedKmh);
			m_impl->speedKmh = speedKmh;
		}

		// Bit 1: Average Speed present
		if ((flags & (1 << 1)) != 0 && bytesSize >= (index + 2))
		{
			uint16_t s = bytes[index] | (bytes[index+1] << 8);
			index += 2;
			float avgSpeedKmh = 0.01f * s;
			std::cout << std::format("Ave Speed {:.2f} km/h | ", avgSpeedKmh);
			m_impl->avgSpeedKmh = avgSpeedKmh;
		}

		// Bit 2: Instantaneous Cadence present (resolution 0.5 rpm)
		if ((flags & (1 << 2)) != 0 && bytesSize >= index + 2)
		{
			uint16_t s = bytes[index] | (bytes[index+1] << 8);
			index += 2;
			float cadenceRpm =  0.5f * s;
			std::cout << std::format("Cadence: {:.1f} | ", cadenceRpm);
			m_impl->cadenceRpm = cadenceRpm;
		}

		//Bit 3: Average Cadence present
		if ((flags & (1 << 3)) != 0 && bytesSize >= index + 2)
		{
			float averageCadence = (float)(bytes[index] | (bytes[index+1] << 8)) * 0.5f;
			index += 2;
			std::cout << std::format("Ave Cadence: {:.1f} | ", averageCadence);
			m_impl->avgCadanceRpm = averageCadence;
		}

		// Bit 4: Total Distance present (3 bytes / uint24)
		if ((flags & (1 << 4)) != 0 && bytesSize >= index + 3)
		{
			uint32_t distanceMeters = (uint32_t)(bytes[index] | (bytes[index+1] << 8) | (bytes[index+2] << 16));
			index += 3;
			std::cout << std::format("Total distance: {} | ", distanceMeters);
			m_impl->distanceMeters = distanceMeters;
		}

		// Bit 5: Resistance Level present
		if ((flags & (1 << 5)) != 0 && bytesSize >= index + 2)
		{
			short resistance = bytes[index] | (bytes[index+1] << 8);
			index += 2;
			std::cout << std::format("Resistance level: {} | ", resistance);
			m_impl->resistance = resistance;
		}

		// Bit 6: Instantaneous Power present (Watts)
		if ((flags & (1 << 6)) != 0 && bytesSize >= index + 2)
		{
			short powerWatts = bytes[index] | (bytes[index+1] << 8);
			index += 2;
			std::cout << std::format("Power: {} W", powerWatts);
			m_impl->powerWatts = powerWatts;
		}

		std::cout << std::endl;
	});

	auto status = m_impl->bikeData.WriteClientCharacteristicConfigurationDescriptorAsync(
		GattClientCharacteristicConfigurationDescriptorValue::Notify).get();


	//read supported resistance range
	charsResult = service.GetCharacteristicsForUuidAsync(BluetoothUuidHelper::FromShortId(SUPPORTED_RESISTANCE_RANGE)).get();
	if (charsResult.Status() != GattCommunicationStatus::Success ||
		charsResult.Characteristics().Size() == 0)
	{
		std::cout << "Getting SUPPORTED_RESISTANCE_RANGE failed.\n";
		return false;
	}

	auto supportedResitanceRange = charsResult.Characteristics().GetAt(0);

	auto readResult = supportedResitanceRange.ReadValueAsync().get();
	if (readResult.Status() != GattCommunicationStatus::Success)
	{
		std::cout << "Unable to read SUPPORTED_RESISTANCE_RANGE\n";
		return false;
	}

	auto reader = DataReader::FromBuffer(readResult.Value());
	std::vector<uint8_t> bytesSupportedResistanceRange(reader.UnconsumedBufferLength());
	reader.ReadBytes(bytesSupportedResistanceRange);

	std::cout << "Supported resistance range: ";

	for (uint8_t b : bytesSupportedResistanceRange) 
	{
		std::cout << static_cast<int>(b) << " ";
	}

	//read supported power range
	charsResult = service.GetCharacteristicsForUuidAsync(BluetoothUuidHelper::FromShortId(SUPPORTED_POWER_RANGE)).get();
	if (charsResult.Status() != GattCommunicationStatus::Success ||
		charsResult.Characteristics().Size() == 0)
	{
		std::cout << "Getting SUPPORTED_POWER_RANGE failed.\n";
		return false;
	}

	auto supportedPowerRange = charsResult.Characteristics().GetAt(0);

	readResult = supportedResitanceRange.ReadValueAsync().get();
	if (readResult.Status() != GattCommunicationStatus::Success)
	{
		std::cout << "Unable to read SUPPORTED_POWER_RANGE\n";
		return false;
	}
	reader.Close();

	reader = DataReader::FromBuffer(readResult.Value());
	std::vector<uint8_t> bytesPowerRange(reader.UnconsumedBufferLength());
	reader.ReadBytes(bytesPowerRange);

	std::cout << "Supported resistance range: ";

	for (uint8_t b : bytesPowerRange)
	{
		std::cout << static_cast<int>(b) << " ";
	}
	reader.Close();
	
	//assigning callback Fitness Machine Control Point Response
	charsResult = service.GetCharacteristicsForUuidAsync(BluetoothUuidHelper::FromShortId(FITNESS_MACHINE_CONTROL_POINT_RESPONSE)).get();
	if (charsResult.Status() != GattCommunicationStatus::Success ||
		charsResult.Characteristics().Size() == 0)
	{
		std::cout << "Getting FINTESS_MACHINE_CONTROL_POINT_RESPONSE failed.\n";
		return false;
	}

	m_impl->bikeControlPointResponse = charsResult.Characteristics().GetAt(0);
	m_impl->indicateToken = m_impl->bikeControlPointResponse.ValueChanged([this](GattCharacteristic const&, GattValueChangedEventArgs const& args)
		{
			auto reader = DataReader::FromBuffer(args.CharacteristicValue());
			std::vector<uint8_t> bytes(reader.UnconsumedBufferLength());
			reader.ReadBytes(bytes);

			if (bytes.size() >= 3 && bytes[0] == 0x80)
			{
				uint8_t requestOpCode = bytes[1];
				uint8_t resultCode = bytes[2]; // 0x01 = Success

				std::cout << std::format("CP Response -> Op: 0x{:02X}, Result: 0x{:02X}\n", requestOpCode, resultCode);
			}

			//add handling reponse
		});

	auto controlResponseStatus = m_impl->bikeControlPointResponse.WriteClientCharacteristicConfigurationDescriptorAsync(
		GattClientCharacteristicConfigurationDescriptorValue::Indicate).get();


	return status == GattCommunicationStatus::Success && 
			controlResponseStatus == GattCommunicationStatus::Success;
}

void BleBridge::Disconnect()
{
	if (!m_impl || simulationMode)
		return;

	if (m_impl->bikeData)
	{
		if (m_impl->notifyToken)
		{
			m_impl->bikeData.ValueChanged(m_impl->notifyToken);
			m_impl->notifyToken = {};
		}

		m_impl->bikeData.WriteClientCharacteristicConfigurationDescriptorAsync(
			GattClientCharacteristicConfigurationDescriptorValue::None).get();

		m_impl->bikeData = nullptr;
	}

	if (m_impl->bikeControlPointResponse)
	{
		if (m_impl->indicateToken)
		{
			m_impl->bikeControlPointResponse.ValueChanged(m_impl->indicateToken);
			m_impl->indicateToken = {};
		}
	}

	if (m_impl->device)
	{
		m_impl->device.Close();
		m_impl->device = nullptr;
	}
}

#pragma region setters

bool BleBridge::SetResistanceLevel(int16_t levelTenthPercent)
{
	if (!m_impl->bikeControlPointResponse)
	{
		return false;
	}

	winrt::Windows::Storage::Streams::DataWriter writer;
	
	writer.WriteByte(0x00);
	auto status = m_impl->bikeControlPointResponse.WriteValueAsync(
		writer.DetachBuffer(),
		winrt::Windows::Devices::Bluetooth::GenericAttributeProfile::GattWriteOption::WriteWithResponse
	).get();

	if (status != winrt::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus::Success)
	{
		return false;
	}

	writer.ByteOrder(ByteOrder::LittleEndian);
	writer.WriteByte(0x04);
	writer.WriteInt16(levelTenthPercent);

	status = m_impl->bikeControlPointResponse.WriteValueAsync(
		writer.DetachBuffer(),
		winrt::Windows::Devices::Bluetooth::GenericAttributeProfile::GattWriteOption::WriteWithResponse
	).get();

	return status == winrt::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus::Success;
}

void BleBridge::SetSimulatedSpeed(float simSpeedKmh)
{
	m_impl->speedKmh = simSpeedKmh;

	m_impl->powerWatts = simSpeedKmh / 100.0f * 1000;
	m_impl->cadenceRpm = simSpeedKmh / 100.0f * 150;

}

#pragma endregion setters


#pragma region getters
float BleBridge::GetPowerWatt() const
{
	return m_impl->powerWatts;
}

float BleBridge::GetSpeedKmh() const
{
	return m_impl->speedKmh;
}

float BleBridge::GetCadenceRpm() const
{
	return m_impl->cadenceRpm;
}

float BleBridge::GetAverageSpeedKmh() const
{
	return m_impl->avgSpeedKmh;
}

float BleBridge::GetAverageCadenceRpm() const
{
	return m_impl->avgCadanceRpm;
}

float BleBridge::GetDistanceMeters() const
{
	return m_impl->distanceMeters;
}

float BleBridge::GetResistance() const
{
	return m_impl->resistance;
}

bool BleBridge::IsSimulationModeSet() const
{
	return simulationMode;
}

#pragma endregion getters

