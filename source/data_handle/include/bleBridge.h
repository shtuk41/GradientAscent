#pragma once

#include <cstdint>
#include <memory>
#include <string>

const uint32_t FITNESS_MACHINE_SERVICE = 0x1826;
const uint32_t INDOOR_BIKE_DATA_CHARACTERISTIC = 0x2AD2;
const uint32_t SUPPORTED_RESISTANCE_RANGE = 0x2A6D;
const uint32_t SUPPORTED_POWER_RANGE = 0x2AD8;
const uint32_t FITNESS_MACHINE_CONTROL_POINT_RESPONSE = 0x2AD9;

class BleBridge
{
private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
	bool simulationMode;


public:
	BleBridge(bool simMode);
	~BleBridge();

	bool Connect(std::string devName);
	void Disconnect();

	//setters
	bool SetResistanceLevel(int16_t levelTenthPercent);
	void SetSimulatedSpeed(float simSpeedKmh);

	//getters
	float GetPowerWatt() const;
	float GetSpeedKmh() const;
	float GetCadenceRpm() const;
	float GetAverageSpeedKmh() const;
	float GetAverageCadenceRpm() const;
	float GetDistanceMeters() const;
	float GetResistance() const;
	bool IsSimulationModeSet() const;
};

