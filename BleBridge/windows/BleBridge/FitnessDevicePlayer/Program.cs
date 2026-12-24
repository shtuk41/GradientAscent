using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection.PortableExecutable;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.GenericAttributeProfile;
using Windows.Devices.Enumeration;
using Windows.Storage.Streams;

namespace BleConsole;

internal class Program
{
    static DeviceInformation? device = null;
    public static string HEART_RATE_SERVICE_ID = "180d";
    public static string FITNESS_MACHINE_SERVICE = "1826";
    private static async Task Main(string[] args)
    {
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


        

        while (true)
        {
            if (device == null)
            {
                Thread.Sleep(200);
            }
            else
            {
                Console.WriteLine("Press any key to pair with Wahoo KICKR");
                Console.ReadKey();
                BluetoothLEDevice bluetoothLeDevice = await BluetoothLEDevice.FromIdAsync(device.Id);
                Console.WriteLine("Attempting to pair with device");
                GattDeviceServicesResult result = await bluetoothLeDevice.GetGattServicesAsync();
                
                if (result.Status == GattCommunicationStatus.Success)
                {
                    Console.WriteLine("Pariing succeeded");
                    var services = result.Services;

                    foreach (var service in services)
                    {
                        Console.WriteLine($"{service.Uuid}");
                        Console.WriteLine("................");
                        GattCharacteristicsResult characteristicResult = await service.GetCharacteristicsAsync();

                        if (service.Uuid.ToString("N").Substring(4, 4).ToUpper() == FITNESS_MACHINE_SERVICE)
                        {
                            if (characteristicResult.Status == GattCommunicationStatus.Success)
                            {
                                var characteristics = characteristicResult.Characteristics;

                                foreach (var characteristic in characteristics)
                                {
                                    //var characeteriscKey = characteristic.Uuid.ToString("N".Substring(4,4)).ToUpper();

                                    Console.WriteLine($"\t {characteristic.Uuid}");
                                    GattCharacteristicProperties properties = characteristic.CharacteristicProperties;

                                    if (properties.HasFlag(GattCharacteristicProperties.Read))
                                    {
                                        Console.WriteLine($"\t\t [{characteristic.Uuid}] Read property found");

                                        var quad = characteristic.Uuid.ToString("N").Substring(4, 4).ToUpper();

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
                                    else if (properties.HasFlag(GattCharacteristicProperties.Notify))
                                    {
                                        Console.WriteLine($"\t\t [{characteristic.Uuid}] Notify property found");
                                        GattCommunicationStatus status = await characteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                                            GattClientCharacteristicConfigurationDescriptorValue.Notify);

                                        if (status == GattCommunicationStatus.Success)
                                        {
                                            characteristic.ValueChanged += Characteristic_ValueChanged;
                                        }
                                    }
                                    else if (properties.HasFlag(GattCharacteristicProperties.Write))
                                    {
                                        Console.WriteLine($"\t\t [{characteristic.Uuid}] Write property found");

                                        var writer = new DataWriter();
                                        writer.WriteByte(0x00);
                                        GattCommunicationStatus resultWrite = await characteristic.WriteValueAsync(writer.DetachBuffer());
                                        if (resultWrite == GattCommunicationStatus.Success)
                                        {
                                            Console.WriteLine("Control request success");
                                        }

                                        writer.WriteByte(0x01);
                                        resultWrite = await characteristic.WriteValueAsync(writer.DetachBuffer());
                                        if (resultWrite == GattCommunicationStatus.Success)
                                        {
                                            Console.WriteLine("Reset request success");
                                        }
                                    }
                                    else if (properties.HasFlag(GattCharacteristicProperties.WriteWithoutResponse))
                                    {
                                        Console.WriteLine($"\t\t [{characteristic.Uuid}] WriteWithoutResponse property found");
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    private static void Characteristic_ValueChanged(GattCharacteristic sender, GattValueChangedEventArgs args)
    {
        var quad = sender.Uuid.ToString("N").Substring(4, 4).ToUpper();

        if (quad == "2AD2") // Indoor Bike Data
        {
            var reader = DataReader.FromBuffer(args.CharacteristicValue);
            reader.ByteOrder = ByteOrder.LittleEndian;

            ushort flags = reader.ReadUInt16();

            // Bit 0 == 0 means Instantaneous Speed IS present (inverted logic in FTMS spec)
            if ((flags & (1 << 0)) == 0)
            {
                double speedKmh = reader.ReadUInt16() * 0.01;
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
    }

    private static void DeviceWatcher_Added(DeviceWatcher sender, DeviceInformation args)
    {
        Console.WriteLine(args.Name);
        if (args.Name == "Wahoo KICKR 8E4F")
            device = args; 
    }

    private static void DeviceWatcher_Updated(DeviceWatcher sender, object args)
    {
        //throw new NotImplementedException();
    }
    private static void DeviceWatcher_Removed(DeviceWatcher sender, object args)
    {
        //throw new NotImplementedException();
    }

    private static void DeviceWatcher_EnumerationCompleted(DeviceWatcher sender, object args)
    {
        //throw new NotImplementedException();
    }

    private static void DeviceWatcher_Stopped(DeviceWatcher sender, object args)
    {
        //throw new NotImplementedException();
    }
}