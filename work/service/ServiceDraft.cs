using System;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Net;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;
using System.Threading.Tasks;
using System.Xml;
using System.Xml.Serialization;
using Microsoft.Win32.SafeHandles;

public sealed class ServiceDraft {
    public string Address,Password;
    public int Port,Fps,MaxEdge;
    public void Validate(){
        IPAddress ip;
        if(!IPAddress.TryParse(Address,out ip)||ip.AddressFamily!=System.Net.Sockets.AddressFamily.InterNetwork||
            Port<1024||Port>65535||(Fps!=20&&Fps!=30&&Fps!=45)||
            (MaxEdge!=0&&MaxEdge!=1280&&MaxEdge!=1440&&MaxEdge!=1920&&MaxEdge!=2560)||Password==null||Password.Length>4096)
            throw new InvalidDataException("Invalid service settings draft");
    }
    internal static ServiceDraft FromMain(string address,int port,string password,int fpsIndex,int qualityIndex){
        if(fpsIndex<0||fpsIndex>2||qualityIndex<0||qualityIndex>2)throw new ArgumentException("Invalid selection");
        var draft=new ServiceDraft {Address=address,Port=port,Password=password,Fps=new[]{20,30,45}[fpsIndex],MaxEdge=new[]{1920,1440,0}[qualityIndex]};
        draft.Validate();return draft;
    }
}

// Passwords stay in memory. Only a random pipe identifier and parent PID are
// placed on the elevated process command line. The sender checks its child PID.
internal sealed class ServiceDraftTransfer:IDisposable {
    readonly NamedPipeServerStream server;
    internal readonly string Id=Guid.NewGuid().ToString("N");
    const string Prefix="WinHomeDesk.ServiceDraft.";
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetNamedPipeClientProcessId(SafePipeHandle pipe,out uint pid);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetNamedPipeServerProcessId(SafePipeHandle pipe,out uint pid);
    internal ServiceDraftTransfer(){
        var acl=new PipeSecurity();acl.SetAccessRuleProtection(true,false);
        acl.AddAccessRule(new PipeAccessRule(new SecurityIdentifier(WellKnownSidType.NetworkSid,null),PipeAccessRights.FullControl,AccessControlType.Deny));
        using(var user=WindowsIdentity.GetCurrent())acl.AddAccessRule(new PipeAccessRule(user.User,PipeAccessRights.FullControl,AccessControlType.Allow));
        acl.AddAccessRule(new PipeAccessRule(new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid,null),PipeAccessRights.ReadWrite,AccessControlType.Allow));
        server=new NamedPipeServerStream(Prefix+Id,PipeDirection.Out,1,PipeTransmissionMode.Byte,PipeOptions.Asynchronous,4096,4096,acl);
    }
    internal string Arguments {get{return "--service-settings --prefill "+Id+" "+Process.GetCurrentProcess().Id;}}
    internal void Send(ServiceDraft draft,int childPid){
        draft.Validate();var pending=server.BeginWaitForConnection(null,null);
        using(var wait=pending.AsyncWaitHandle){if(!wait.WaitOne(20000))throw new TimeoutException("Service settings transfer timed out");server.EndWaitForConnection(pending);}
        uint connected;if(!GetNamedPipeClientProcessId(server.SafePipeHandle,out connected)||connected!=(uint)childPid)throw new IOException("Unexpected service settings receiver");
        byte[] bytes;
        using(var memory=new MemoryStream()){new XmlSerializer(typeof(ServiceDraft)).Serialize(memory,draft);bytes=memory.ToArray();}
        try {using(var writer=new BinaryWriter(server,Encoding.UTF8,true)){writer.Write(bytes.Length);writer.Write(bytes);writer.Flush();}}
        finally{Array.Clear(bytes,0,bytes.Length);}
    }
    internal static bool ValidArguments(string[] args){
        Guid id;int pid;return args.Length==4&&args[0]=="--service-settings"&&args[1]=="--prefill"&&
            args[2].Length==32&&Guid.TryParseExact(args[2],"N",out id)&&Int32.TryParse(args[3],out pid)&&pid>0;
    }
    internal static ServiceDraft Receive(string id,int parentPid){
        Guid parsed;if(id==null||id.Length!=32||!Guid.TryParseExact(id,"N",out parsed)||parentPid<=0)throw new ArgumentException("Invalid transfer identifier");
        using(var client=new NamedPipeClientStream(".",Prefix+id,PipeDirection.In,PipeOptions.Asynchronous,TokenImpersonationLevel.Identification)){
            client.Connect(10000);uint connected;
            if(!GetNamedPipeServerProcessId(client.SafePipeHandle,out connected)||connected!=(uint)parentPid)throw new IOException("Unexpected service settings sender");
            var read=Task.Run(()=>Read(client));
            if(!read.Wait(15000))throw new TimeoutException("Service settings transfer timed out");
            return read.GetAwaiter().GetResult();
        }
    }
    static ServiceDraft Read(Stream stream){
        using(var reader=new BinaryReader(stream,Encoding.UTF8,true)){
            int count=reader.ReadInt32();if(count<=0||count>65536)throw new InvalidDataException("Invalid settings size");
            byte[] data=reader.ReadBytes(count);
            try{if(data.Length!=count)throw new EndOfStreamException();
                using(var memory=new MemoryStream(data))using(var xml=XmlReader.Create(memory,new XmlReaderSettings {DtdProcessing=DtdProcessing.Prohibit,XmlResolver=null})){
                    var draft=(ServiceDraft)new XmlSerializer(typeof(ServiceDraft)).Deserialize(xml);draft.Validate();return draft;
                }
            }finally{Array.Clear(data,0,data.Length);}
        }
    }
    public void Dispose(){server.Dispose();}
}
