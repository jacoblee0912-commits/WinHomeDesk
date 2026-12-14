using System;
using System.Runtime.InteropServices;
internal static class TestLaunch043 {
    static void Check(bool ok,string text){if(!ok)throw new Exception(text);Console.WriteLine("PASS "+text);}
    static void Main(){
        foreach(bool inherit in new[]{false,true})foreach(string desktop in new[]{"Default","Winlogon"}){
            var startup=ServiceNative.BackgroundStartup(desktop,inherit,IntPtr.Zero,IntPtr.Zero);
            IntPtr raw=Marshal.AllocHGlobal(Marshal.SizeOf(startup));
            try{
                Marshal.StructureToPtr(startup,raw,false);
                var pointer=Marshal.ReadIntPtr(raw,Marshal.OffsetOf(typeof(ServiceNative.Startup),"desktop").ToInt32());
                Check(Marshal.PtrToStringUni(pointer)=="winsta0\\"+desktop,"Unicode desktop marshalling "+desktop+" inherit="+inherit);
                Check((startup.flags&0x80)!=0&&(startup.flags&0x40)==0,"background startup suppresses feedback cursor");
                Check(((startup.flags&0x100)!=0)==inherit,"standard handle inheritance matches session policy");
            }finally{Marshal.DestroyStructure(raw,typeof(ServiceNative.Startup));Marshal.FreeHGlobal(raw);}
        }
        var backoff=new RestartBackoff();var now=new DateTime(2026,11,5,0,0,0,DateTimeKind.Utc);
        foreach(int expected in new[]{2,4,8,16,30,30,30}){
            backoff.Started=now;now=now.AddMilliseconds(500);int delay=backoff.Failed(now);
            Check(delay==expected&&backoff.NextAttempt==now.AddSeconds(expected),"rapid crash backoff "+expected+"s");now=backoff.NextAttempt;
        }
        backoff.Started=now;Check(backoff.Failed(now.AddSeconds(61))==2,"stable worker resets retry penalty");
        backoff.Reset();Check(backoff.NextAttempt==DateTime.MinValue,"new console session can start immediately");
        Check(backoff.Failed(now)==2,"launch failure starts at bounded retry delay");
        Console.WriteLine("No processes launched, service changes or cursor manipulation.");
    }
}
