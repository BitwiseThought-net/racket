// Racket screensaver launcher (Windows).
//
// A Windows screensaver is an .exe renamed to .scr that understands:
//     /s            run the screensaver (full screen)
//     /c[:hwnd]     show the configuration dialog
//     /p hwnd       draw a live preview inside the little monitor in the Settings dialog
//     (no argument) same as /c
//
// This tiny launcher starts the packaged Racket game accordingly:
//     /s  ->  Racket -screensaver -fullscreen   (any key / click / mouse movement ends it)
//     /c  ->  opens config.json in Notepad      (the same file the game and the screensaver read; save it and
//                                                the next run, screensaver included, uses it)
//     /p  ->  nothing (the preview pane stays blank)
//
// Built by build.ps1 with the .NET Framework compiler that ships with every Windows
// (no Visual Studio needed): csc /target:winexe /out:Racket.scr RacketScr.cs
using System;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

internal static class RacketScr
{
    [DllImport("user32.dll")] private static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] private static extern int GetSystemMetrics(int index);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr CreateJobObject(IntPtr attributes, string name);
    [DllImport("kernel32.dll")]
    private static extern bool SetInformationJobObject(IntPtr job, int infoClass, IntPtr info, uint size);
    [DllImport("kernel32.dll")]
    private static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);

    [StructLayout(LayoutKind.Sequential)]
    private struct JOBOBJECT_BASIC_LIMIT_INFORMATION
    {
        public long PerProcessUserTimeLimit;
        public long PerJobUserTimeLimit;
        public uint LimitFlags;
        public UIntPtr MinimumWorkingSetSize;
        public UIntPtr MaximumWorkingSetSize;
        public uint ActiveProcessLimit;
        public UIntPtr Affinity;
        public uint PriorityClass;
        public uint SchedulingClass;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct IO_COUNTERS
    {
        public ulong ReadOperationCount, WriteOperationCount, OtherOperationCount;
        public ulong ReadTransferCount, WriteTransferCount, OtherTransferCount;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct JOBOBJECT_EXTENDED_LIMIT_INFORMATION
    {
        public JOBOBJECT_BASIC_LIMIT_INFORMATION BasicLimitInformation;
        public IO_COUNTERS IoInfo;
        public UIntPtr ProcessMemoryLimit;
        public UIntPtr JobMemoryLimit;
        public UIntPtr PeakProcessMemoryUsed;
        public UIntPtr PeakJobMemoryUsed;
    }

    private const int JobObjectExtendedLimitInformation = 9;
    private const uint JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE = 0x2000;

    // Finds the real game executable next to this launcher.
    private static string FindGame()
    {
        string here = AppDomain.CurrentDomain.BaseDirectory;
        string bin = Path.Combine(here, "Racket", "Binaries", "Win64");
        string[] candidates =
        {
            Path.Combine(bin, "Racket-Win64-Shipping.exe"),
            Path.Combine(bin, "Racket.exe"),
            Path.Combine(here, "Racket.exe"),
        };
        foreach (string c in candidates)
        {
            if (File.Exists(c)) { return c; }
        }
        return null;
    }

    // Puts the child in a job that dies with us, so it can never outlive the screensaver.
    private static IntPtr MakeKillOnCloseJob()
    {
        IntPtr job = CreateJobObject(IntPtr.Zero, null);
        if (job == IntPtr.Zero) { return IntPtr.Zero; }

        var info = new JOBOBJECT_EXTENDED_LIMIT_INFORMATION();
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        int size = Marshal.SizeOf(typeof(JOBOBJECT_EXTENDED_LIMIT_INFORMATION));
        IntPtr ptr = Marshal.AllocHGlobal(size);
        try
        {
            Marshal.StructureToPtr(info, ptr, false);
            SetInformationJobObject(job, JobObjectExtendedLimitInformation, ptr, (uint)size);
        }
        finally
        {
            Marshal.FreeHGlobal(ptr);
        }
        return job;
    }

    private static int Main(string[] args)
    {
        string mode = "c"; // no argument = configure
        if (args.Length > 0 && !string.IsNullOrEmpty(args[0]))
        {
            string a = args[0].Trim().ToLowerInvariant();
            if (a.Length >= 2 && (a[0] == '/' || a[0] == '-')) { mode = a.Substring(1, 1); }
        }

        if (mode == "p") { return 0; } // preview pane: nothing to draw

        if (mode == "c") { return OpenSettings(); }

        string game = FindGame();
        if (game == null) { return 1; } // not packaged next to us; nothing sensible to show

        string gameArgs;
        if (mode == "s")
        {
            // Only one screensaver at a time.
            bool created;
            var mutex = new Mutex(true, "Local\\RacketScreensaver", out created);
            if (!created) { return 0; }

            SetProcessDPIAware(); // real pixel size of the primary monitor, not the scaled one
            int w = GetSystemMetrics(0), h = GetSystemMetrics(1);
            gameArgs = "-screensaver -fullscreen -nosplash -ResX=" + w + " -ResY=" + h;

            var psi = new ProcessStartInfo(game, gameArgs)
            {
                UseShellExecute = false,
                WorkingDirectory = Path.GetDirectoryName(game),
            };
            IntPtr job = MakeKillOnCloseJob();
            using (Process p = Process.Start(psi))
            {
                if (job != IntPtr.Zero) { AssignProcessToJobObject(job, p.Handle); }
                p.WaitForExit();
            }
            GC.KeepAlive(mutex);
            return 0;
        }

        return 0;
    }

    // "Settings...": open config.json (next to this launcher) in Notepad, which every Windows has.
    private static int OpenSettings()
    {
        string here = AppDomain.CurrentDomain.BaseDirectory;
        string cfg = Path.Combine(here, "config.json");
        try
        {
            if (!File.Exists(cfg))
            {
                File.WriteAllText(cfg, "{\r\n  \"_comment\": \"Racket settings. Missing entries use the built-in defaults; see README.md.\"\r\n}\r\n");
            }
            Process.Start(new ProcessStartInfo("notepad.exe", "\"" + cfg + "\"") { UseShellExecute = true });
            return 0;
        }
        catch (Exception)
        {
            return 1;
        }
    }
}
