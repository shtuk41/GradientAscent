// BleExportsTestDriver.cpp : This file contains the 'main' function. Program execution begins and ends there.
//

#include <filesystem>
#include <format>
#include <iostream>
#include <thread>
#include <windows.h>
typedef void OnDeviceFoundCallback(uint64_t address, char* namePtr);
typedef void (__cdecl *StartScanning)(OnDeviceFoundCallback callback);
typedef void(__cdecl* StopScan)(void);
typedef int(__cdecl* Connect)(const char*);
typedef void(__cdecl* Disconnect)(void);



template <typename T>
T LoadSymbol(HMODULE module, const char* name)
{
    FARPROC proc = ::GetProcAddress(module, name);
    if (proc == nullptr)
    {
        std::cerr << "GetProcAddress failed: " << name << '\n';
        std::exit(EXIT_FAILURE);
    }

    return reinterpret_cast<T>(proc);
}


void _OnDeviceFoundCallback(uint64_t address, char* namePtr)
{
    std::cout << std::format("Address {}, name {}\n", address, namePtr);
}

namespace fs = std::filesystem;


int main()
{
    //fs::path dllPath = R"(D:\Files\GradientAscent\BleBridge\windows\BleBridge\BleBridge\bin\Release\net10.0-windows10.0.19041.0\win-x64\publish\blebridge.dll)";
    fs::path dllPath = R"(D:\Files\GradientAscent\BleBridge\windows\BleBridge\BleBridge\bin\Debug\net10.0-windows10.0.19041.0\win-x64\publish\BleBridge.dll)";

    HMODULE module = ::LoadLibrary(dllPath.c_str());

    auto connect = LoadSymbol<Connect>(module, "Connect");
    auto disconnect = LoadSymbol<Disconnect>(module, "Disconnect");

    std::cout << "Connecting...\n";

    const char* devName = "Wahoo KICKR 8E4F";

    int ret = connect(devName);

    std::cout << std::format("connect() returned {}\n", ret);

    std::cout << "Connected\n";
    std::this_thread::sleep_for(std::chrono::milliseconds(60000));

    std::cout << "Disconnecting\n";
    disconnect();
    std::cout << "Disconnected\n";

    return 0;
}
