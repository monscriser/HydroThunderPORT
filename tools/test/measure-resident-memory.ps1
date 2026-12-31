param(
    [Parameter(Mandatory)][Diagnostics.Process]$GameProcess,
    [Parameter(Mandatory)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
if (![Environment]::Is64BitProcess) { throw 'Use PowerShell de 64 bits.' }
if ($GameProcess.ProcessName -ne 'hydrothunder' -or $GameProcess.HasExited) {
    throw 'O processo da sandbox precisa estar em execução.'
}

if (!('HydroThunderMemoryMap' -as [type])) {
    Add-Type -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;

public static class HydroThunderMemoryMap {
    [StructLayout(LayoutKind.Sequential)]
    struct RegionInfo {
        public ulong BaseAddress, AllocationBase;
        public uint AllocationProtect, Alignment1;
        public ulong RegionSize;
        public uint State, Protect, Type, Alignment2;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct WorkingSetPage {
        public ulong Address, Flags;
    }

    public sealed class Region {
        public string Address { get; set; }
        public string Allocation { get; set; }
        public string Kind { get; set; }
        public string Protection { get; set; }
        public string Mapping { get; set; }
        public ulong CommittedBytes { get; set; }
        public ulong ResidentBytes { get; set; }
        public ulong PrivateResidentBytes { get; set; }
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern UIntPtr VirtualQueryEx(IntPtr process, UIntPtr address,
        out RegionInfo info, UIntPtr size);

    [DllImport("psapi.dll", SetLastError = true)]
    static extern bool QueryWorkingSetEx(IntPtr process, [In, Out] WorkingSetPage[] pages, uint bytes);

    [DllImport("psapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern uint GetMappedFileName(IntPtr process, UIntPtr address, StringBuilder name, uint length);

    public static List<Region> Read(IntPtr process, uint pageSize) {
        const uint committed = 0x1000;
        const uint image = 0x1000000;
        const uint mapped = 0x40000;
        const ulong validFlag = 1;
        const ulong sharedFlag = 1UL << 15;
        const int invalidParameter = 87;
        var result = new List<Region>();
        var names = new Dictionary<ulong, string>();
        var pages = new WorkingSetPage[8192];
        var infoSize = (UIntPtr)Marshal.SizeOf(typeof(RegionInfo));
        uint pageInfoSize = (uint)Marshal.SizeOf(typeof(WorkingSetPage));

        ulong cursor = 0;
        while (true) {
            RegionInfo info;
            if (VirtualQueryEx(process, (UIntPtr)cursor, out info, infoSize) == UIntPtr.Zero) {
                int error = Marshal.GetLastWin32Error();
                if (error == invalidParameter) break;
                throw new Win32Exception(error);
            }

            cursor = checked(info.BaseAddress + info.RegionSize);
            if (info.State != committed) continue;
            var region = new Region {
                Address = info.BaseAddress.ToString("X"),
                Allocation = info.AllocationBase.ToString("X"),
                Kind = info.Type == image ? "Image" : info.Type == mapped ? "Mapped" : "Private",
                Protection = info.Protect.ToString("X"),
                CommittedBytes = info.RegionSize
            };
            if (info.Type == image || info.Type == mapped) {
                string name;
                if (!names.TryGetValue(info.AllocationBase, out name)) {
                    var buffer = new StringBuilder(2048);
                    uint length = GetMappedFileName(process, (UIntPtr)info.BaseAddress,
                        buffer, (uint)buffer.Capacity);
                    name = length == 0 ? "" : buffer.ToString();
                    names.Add(info.AllocationBase, name);
                }
                region.Mapping = name;
            }

            for (ulong start = info.BaseAddress; start < cursor;) {
                uint count = (uint)Math.Min((ulong)pages.Length, (cursor - start) / pageSize);
                if (count == 0) break;
                for (uint i = 0; i < count; i++) {
                    pages[i].Address = start + (ulong)i * pageSize;
                    pages[i].Flags = 0;
                }

                if (!QueryWorkingSetEx(process, pages, count * pageInfoSize)) {
                    throw new Win32Exception(Marshal.GetLastWin32Error());
                }
                for (uint i = 0; i < count; i++) {
                    ulong flags = pages[i].Flags;
                    if ((flags & validFlag) == 0) continue;
                    region.ResidentBytes += pageSize;
                    if ((flags & sharedFlag) == 0) region.PrivateResidentBytes += pageSize;
                }
                start += (ulong)count * pageSize;
            }
            result.Add(region);
        }
        return result;
    }
}
"@
}

$GameProcess.Refresh()
$before = $GameProcess.WorkingSet64
$regions = [HydroThunderMemoryMap]::Read($GameProcess.Handle, [Environment]::SystemPageSize)
$GameProcess.Refresh()
$regions | Export-Csv -LiteralPath (Join-Path $OutputDirectory 'memory-regions.csv')
[pscustomobject]@{
    pid = $GameProcess.Id
    working_set_before = $before
    working_set_after = $GameProcess.WorkingSet64
    private_commit = $GameProcess.PrivateMemorySize64
    enumerated_resident = ($regions | Measure-Object ResidentBytes -Sum).Sum
    enumerated_private_resident = ($regions | Measure-Object PrivateResidentBytes -Sum).Sum
} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $OutputDirectory 'memory-summary.json')
