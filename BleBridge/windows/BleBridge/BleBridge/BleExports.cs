using System;
using System.Runtime.InteropServices;
using Windows.Devices.Bluetooth.Advertisement;

namespace BleBridge
{
    public static unsafe class BleExports
    {
        private static BluetoothLEAdvertisementWatcher? _watcher;
        private static delegate* unmanaged[Cdecl]<ulong, byte*, void> _onDeviceFound;

        [UnmanagedCallersOnly(EntryPoint = "StartScan")]
        public static void StartScan(delegate* unmanaged[Cdecl]<ulong, byte*, void> callback)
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

        [UnmanagedCallersOnly(EntryPoint = "StopScan")]
        public static void StopScan() => _watcher?.Stop();
    }
}
