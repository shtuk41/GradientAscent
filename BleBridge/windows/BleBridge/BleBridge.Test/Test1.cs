using System;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.VisualStudio.TestTools.UnitTesting;

[TestClass]
public class BleBridgeTests
{
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate void OnDeviceFoundCallback(ulong address, IntPtr namePtr);

    [DllImport("BleBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    private static extern void StartScan(OnDeviceFoundCallback callback);

    [DllImport("BleBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    private static extern void StopScan();

    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    public void Scan_FindsAtLeastOneDevice()
    {
        bool found = false;
        OnDeviceFoundCallback callback = (address, namePtr) =>
        {
            string name = Marshal.PtrToStringUTF8(namePtr) ?? "Unknown";
            TestContext.WriteLine($"Address: {address:X} | Name: {name}");
            found = true;
        };

        StartScan(callback);
        Thread.Sleep(3000);
        StopScan();

        GC.KeepAlive(callback);
        Assert.IsTrue(found, "No BLE advertisements received.");
    }
}