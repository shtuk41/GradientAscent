#pragma once

#include <cstdint>
#include <memory>
#include <string>

const std::string FITNESS_MACHINE_SERVICE = "1826";


class BleBridge
{
private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;


public:
	BleBridge();
	~BleBridge();

	bool Connect(std::string devName);
	void Disconnect();

	float GetPowerWatt() const;
	float GetSpeedKph() const;
	float GetCadanceRpm() const;
};