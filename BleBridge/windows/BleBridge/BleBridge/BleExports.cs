using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Reflection.PortableExecutable;

using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.Advertisement;
using Windows.Devices.Bluetooth.GenericAttributeProfile;
using Windows.Devices.Enumeration;
using Windows.Foundation;
using Windows.Storage.Streams;
using WinRT;

[assembly: GeneratedWinRTExposedExternalType(typeof(string[]))]
[assembly: GeneratedWinRTExposedExternalType(typeof(IEnumerable<string>))]
[assembly: GeneratedWinRTExposedExternalType(typeof(TypedEventHandler<DeviceWatcher, DeviceInformation>))]
[assembly: GeneratedWinRTExposedExternalType(typeof(TypedEventHandler<DeviceWatcher, DeviceInformationUpdate>))]
[assembly: GeneratedWinRTExposedExternalType(typeof(TypedEventHandler<DeviceWatcher, object>))]

namespace BleBridge
{
    public static unsafe class BleExports
    {

        #region constant defines
        public static string FITNESS_MACHINE_SERVICE = "1826";

        #endregion

        #region fields
        static DeviceInformation? deviceInformation = null;
        static string? deviceName = "Wahoo KICKR 8E4F";

        static BluetoothLEDevice? bluetoothLeDevice = null;

        #endregion

        private static BluetoothLEAdvertisementWatcher? _watcher;
        private static delegate* unmanaged[Cdecl]<ulong, byte*, void> _onDeviceFound;

        [UnmanagedCallersOnly(EntryPoint = "StartScan")]
        public static void StartScan(delegate* unmanaged[Cdecl]<ulong, byte*, void> callback)
        {
            try
            {
                _onDeviceFound = callback;
                _watcher = new BluetoothLEAdvertisementWatcher();

                _watcher.Received += (sender, args) =>
                {
                    if (_onDeviceFound == null) return;

                    string name = string.IsNullOrEmpty(args.Advertisement.LocalName)
                        ? "Unknown"
                        : args.Advertisement.LocalName;

                    IntPtr namePtr = Marshal.StringToCoTaskMemUTF8(name);
                    try
                    {
                        _onDeviceFound(args.BluetoothAddress, (byte*)namePtr);
                    }
                    finally
                    {
                        Marshal.FreeCoTaskMem(namePtr);
                    }
                };

                _watcher.Start();
            }
            catch (Exception ex)
            {
                Console.WriteLine($"Exception in StartScan is {ex}");
            }
        }

        [UnmanagedCallersOnly(EntryPoint = "StopScan")]
        public static void StopScan() => _watcher?.Stop();

        [UnmanagedCallersOnly(EntryPoint = "Connect")]
        public static int Connect(byte* devName)
        {

            try
            {
                Console.WriteLine("Connecting......");
                if (devName != null)
                {
                    string? name = Marshal.PtrToStringUTF8((IntPtr)devName);

                    Console.WriteLine($"Device name in Connect is {name}");

                    if (!string.IsNullOrEmpty(name) && name != deviceName)
                    {
                        deviceName = name;
                    }
                }
                else
                {
                    Console.WriteLine($"Device name is null, using default: {deviceName}");
                }

                Console.WriteLine($"I will be using device name: {deviceName}");

                string[] requestedProperties = { "System.Devices.Aep.DeviceAddress", "System.Devices.Aep.IsConnected" };

                DeviceWatcher deviceWatcher =
                    DeviceInformation.CreateWatcher(BluetoothLEDevice.GetDeviceSelectorFromPairingState(false),
                    requestedProperties,
                    DeviceInformationKind.AssociationEndpoint);

                deviceWatcher.Added += DeviceWatcher_Added;
                deviceWatcher.Updated += DeviceWatcher_Updated;
                deviceWatcher.Removed += DeviceWatcher_Removed;

                deviceWatcher.EnumerationCompleted += DeviceWatcher_EnumerationCompleted;
                deviceWatcher.Stopped += DeviceWatcher_Stopped;

                deviceWatcher.Start();

                try
                {
                    bool ret = Task.Run(() => ConnectAsync()).GetAwaiter().GetResult();
                }
                catch (Exception ex)
                {
                    Console.WriteLine($"Exception in ConnectAsync(): {ex}");
                    return -1;
                }
            }
            catch (Exception ex)
            {
                Console.WriteLine($"Exception in Connect: {ex}");
            }
           
            return 0;
        }

        [UnmanagedCallersOnly(EntryPoint = "Disconnect")]
        public static void Disconnect()
        {
            try
            {
                bluetoothLeDevice?.Dispose();
                bluetoothLeDevice = null;
                deviceInformation = null;
            }
            catch (Exception ex)
            {
                Console.WriteLine($"Exception in Disconnect: {ex}");
            }
        }

        private static async Task<bool> ConnectAsync()
        {
            var sw = Stopwatch.StartNew();

            while (sw.Elapsed.TotalSeconds < 10)
            {
                if (deviceInformation == null)
                {
                    Thread.Sleep(200);
                }
                else
                {
                    bluetoothLeDevice = await BluetoothLEDevice.FromIdAsync(deviceInformation.Id);
                    Console.WriteLine($"Attempting to pair with device {deviceName}");
                    GattDeviceServicesResult result = await bluetoothLeDevice.GetGattServicesAsync();

                    if (result.Status == GattCommunicationStatus.Success)
                    {
                        Console.WriteLine("Pairing succeeded");
                        var services = result.Services;

                        foreach (var service in services)
                        {
                            //Console.WriteLine($"{service.Uuid}");
                            //Console.WriteLine("................");
                            GattCharacteristicsResult characteristicResult = await service.GetCharacteristicsAsync();

                            if (service.Uuid.ToString("N").Substring(4, 4).ToUpper() == FITNESS_MACHINE_SERVICE)
                            {
                                if (characteristicResult.Status == GattCommunicationStatus.Success)
                                {
                                    var characteristics = characteristicResult.Characteristics;

                                    foreach (var characteristic in characteristics)
                                    {
                                        //Console.WriteLine($"\t {characteristic.Uuid}");
                                        GattCharacteristicProperties properties = characteristic.CharacteristicProperties;
                                        var quad = characteristic.Uuid.ToString("N").Substring(4, 4).ToUpper();

                                        if (properties.HasFlag(GattCharacteristicProperties.Read))
                                        {
                                            //Console.WriteLine($"\t\t [{characteristic.Uuid}] Read property found");
                                            if (quad == "2AD6")
                                            {
                                                var supportedResistanceLevelRange = await characteristic.ReadValueAsync();
                                                if (supportedResistanceLevelRange.Status == GattCommunicationStatus.Success)
                                                {
                                                    var reader = DataReader.FromBuffer(supportedResistanceLevelRange.Value);
                                                    byte[] input = new byte[reader.UnconsumedBufferLength];
                                                    reader.ReadBytes(input);

                                                    Console.WriteLine($"Resistance range bytes: {BitConverter.ToString(input)}");
                                                    Console.WriteLine($"Resistance range bytes: {Convert.ToHexString(input)}");
                                                }
                                            }
                                            else if (quad == "2AD8")
                                            {
                                                var supportedPowerRange = await characteristic.ReadValueAsync();
                                                if (supportedPowerRange.Status == GattCommunicationStatus.Success)
                                                {
                                                    var reader = DataReader.FromBuffer(supportedPowerRange.Value);
                                                    byte[] input = new byte[reader.UnconsumedBufferLength];
                                                    reader.ReadBytes(input);

                                                    Console.WriteLine($"Power range bytes: {BitConverter.ToString(input)}");
                                                    Console.WriteLine($"Power range bytes: {Convert.ToHexString(input)}");

                                                }
                                            }
                                        }

                                        if (properties.HasFlag(GattCharacteristicProperties.Notify))
                                        {
                                            Console.WriteLine($"\t\t [{characteristic.Uuid}] Notify property found");
                                            GattCommunicationStatus status = await characteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                                                GattClientCharacteristicConfigurationDescriptorValue.Notify);

                                            if (status == GattCommunicationStatus.Success)
                                            {
                                                characteristic.ValueChanged += Characteristic_ValueChanged;
                                            }
                                        }
                                        else if (properties.HasFlag(GattCharacteristicProperties.Indicate))
                                        {
                                            Console.WriteLine($"\t\t [{characteristic.Uuid}] Indicate property found");
                                            GattCommunicationStatus status = await characteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                                                GattClientCharacteristicConfigurationDescriptorValue.Indicate);

                                            if (status == GattCommunicationStatus.Success)
                                            {
                                                characteristic.ValueChanged += Characteristic_ValueChanged;
                                            }
                                        }

                                        if (quad == "2AD9" && properties.HasFlag(GattCharacteristicProperties.Write))
                                        {
                                            Console.WriteLine($"\t\t [{characteristic.Uuid}] Write property found");

                                            var writer = new DataWriter();
                                            writer.WriteByte(0x00); // Request Control
                                            GattCommunicationStatus resultWrite = await characteristic.WriteValueAsync(writer.DetachBuffer());
                                            if (resultWrite == GattCommunicationStatus.Success)
                                            {
                                                Console.WriteLine("Control request success");
                                            }

                                            writer.WriteByte(0x07); // Start or Resume

                                            resultWrite = await characteristic.WriteValueAsync(writer.DetachBuffer());
                                            if (resultWrite == GattCommunicationStatus.Success)
                                            {
                                                Console.WriteLine("Start/Resume request success");
                                            }
                                            
                                            //writer = new DataWriter();
                                            //writer.ByteOrder = ByteOrder.LittleEndian;
                                            //writer.WriteByte(0x11); // Set Indoor Bike Simulation Parameters
                                            //writer.WriteInt16(0);   // Wind speed (0.001 m/s)
                                            //writer.WriteInt16(2000);   // Grade (0.01 %)
                                            //writer.WriteByte(255);    // Crr
                                            //writer.WriteByte(255);    // Cw

                                            //resultWrite = await characteristic.WriteValueAsync(writer.DetachBuffer());

                                            //if (resultWrite == GattCommunicationStatus.Success)
                                            //{
                                            //    Console.WriteLine("Set indoor bike simulation parameters request success");
                                            //}

                                            writer = new DataWriter();
                                            writer.ByteOrder = ByteOrder.LittleEndian;
                                            writer.WriteByte(0x04);    // Set Target Resistance Level
                                            writer.WriteInt16(10);    // Max level (100 = 0x0064 from your 2AD6 read)

                                            resultWrite = await characteristic.WriteValueAsync(writer.DetachBuffer());
                                            if (resultWrite == GattCommunicationStatus.Success)
                                            {
                                                Console.WriteLine("Max resistance request success");
                                            }
                                        }

                                        if (properties.HasFlag(GattCharacteristicProperties.WriteWithoutResponse))
                                        {
                                            Console.WriteLine($"\t\t [{characteristic.Uuid}] WriteWithoutResponse property found");
                                        }
                                    }
                                }
                            }
                        }

                        break;
                    }
                }

                Thread.Sleep(50);
            }

            if (sw.Elapsed.TotalSeconds >= 10)
                return false;
            else
                return true;
        }

        private static void Characteristic_ValueChanged(GattCharacteristic sender, GattValueChangedEventArgs args)
        {
            var quad = sender.Uuid.ToString("N").Substring(4, 4).ToUpper();

            if (quad == "2AD2") // Indoor Bike Data
            {
                byte[] raw = new byte[args.CharacteristicValue.Length];
                DataReader.FromBuffer(args.CharacteristicValue).ReadBytes(raw);
                Console.WriteLine($"RAW 2AD2: {BitConverter.ToString(raw)}\n");
                var reader = DataReader.FromBuffer(args.CharacteristicValue);
                reader.ByteOrder = ByteOrder.LittleEndian;

                ushort flags = reader.ReadUInt16();

                // Bit 0 == 0 means Instantaneous Speed IS present (inverted logic in FTMS spec)
                if ((flags & (1 << 0)) == 0)
                {
                    var b16 = reader.ReadUInt16();
                    Console.Write($"Received instanteneous speed: {b16}\n");
                    double speedKmh = b16 * 0.01;
                    Console.Write($"Speed: {speedKmh:F2} km/h | ");
                }

                // Bit 1: Average Speed present
                if ((flags & (1 << 1)) != 0)
                {
                    double avgSpeedKmh = reader.ReadUInt16() * 0.01;
                }

                // Bit 2: Instantaneous Cadence present (resolution 0.5 rpm)
                if ((flags & (1 << 2)) != 0)
                {
                    double cadenceRpm = reader.ReadUInt16() * 0.5;
                    Console.Write($"Cadence: {cadenceRpm:F1} rpm | ");
                }

                // Bit 3: Average Cadence present
                if ((flags & (1 << 3)) != 0)
                {
                    reader.ReadUInt16();
                }

                // Bit 4: Total Distance present (3 bytes / uint24)
                if ((flags & (1 << 4)) != 0)
                {
                    uint distanceMeters = (uint)(reader.ReadByte() | (reader.ReadByte() << 8) | (reader.ReadByte() << 16));
                }

                // Bit 5: Resistance Level present
                if ((flags & (1 << 5)) != 0)
                {
                    short resistance = reader.ReadInt16();
                }

                // Bit 6: Instantaneous Power present (Watts)
                if ((flags & (1 << 6)) != 0)
                {
                    short powerWatts = reader.ReadInt16();
                    Console.Write($"Power: {powerWatts} W");
                }

                Console.WriteLine();
            }
            else if (quad == "2AD9") // Fitness Machine Control Point Response
            {
                var reader = DataReader.FromBuffer(args.CharacteristicValue);
                if (reader.UnconsumedBufferLength >= 3)
                {
                    byte responseCode = reader.ReadByte(); // 0x80
                    byte requestOpCode = reader.ReadByte();
                    byte resultCode = reader.ReadByte();    // 0x01 = Success
                    Console.WriteLine($"CP Response -> Op: 0x{requestOpCode:X2}, Result: 0x{resultCode:X2}");
                }
            }


        }

        private static void DeviceWatcher_Added(DeviceWatcher sender, DeviceInformation args)
        {
            Console.WriteLine(args.Name);
            if (args.Name == deviceName)
                deviceInformation = args;
        }

        private static void DeviceWatcher_Updated(DeviceWatcher sender, object args)
        {
            //throw new NotImplementedException();

            Console.WriteLine("DeviceWatcher_Updated called.");
        }
        private static void DeviceWatcher_Removed(DeviceWatcher sender, object args)
        {
            //throw new NotImplementedException();
            Console.WriteLine("DeviceWatcher_Removed called.");
        }

        private static void DeviceWatcher_EnumerationCompleted(DeviceWatcher sender, object args)
        {
            //throw new NotImplementedException();
            Console.WriteLine("DeviceWatcher_EnumerationCompleted called.");
        }

        private static void DeviceWatcher_Stopped(DeviceWatcher sender, object args)
        {
            //throw new NotImplementedException();
            Console.WriteLine("DeviceWatcher_Stopped called.");
        }
    }
}
