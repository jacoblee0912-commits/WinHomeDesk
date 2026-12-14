using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Xml;

public static class RdgMerge {
    static XmlElement Add(XmlNode parent, string name) {
        var doc = parent as XmlDocument ?? parent.OwnerDocument;
        var child = doc.CreateElement(name);
        parent.AppendChild(child);
        return child;
    }

    static string Unique(string name, HashSet<string> used) {
        string next = name;
        for (int index = 2; !used.Add(next); index++)
            next = name + " (" + index + ")";
        return next;
    }

    static XmlDocument Read(string path) {
        var settings = new XmlReaderSettings {
            DtdProcessing = DtdProcessing.Prohibit, XmlResolver = null,
            MaxCharactersInDocument = 16000000
        };
        var doc = new XmlDocument {XmlResolver = null};
        using (var reader = XmlReader.Create(path, settings)) doc.Load(reader);
        if (doc.SelectNodes("/RDCMan[@schemaVersion='3']/file").Count != 1)
            throw new InvalidDataException(L.T("지원하는 형식은 RDCMan 스키마 3입니다."));
        return doc;
    }

    static void CopyProfiles(XmlElement source, XmlElement destination, HashSet<string> used) {
        var names = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        foreach (XmlElement profile in source.SelectNodes("credentialsProfiles/*")) {
            var name = profile.SelectSingleNode("profileName");
            if (name == null || String.IsNullOrWhiteSpace(name.InnerText) || names.ContainsKey(name.InnerText))
                throw new InvalidDataException(L.T("파일 안의 자격 증명 프로필 이름을 확인하세요."));
            string old = name.InnerText;
            string next = Unique(old, used);
            names.Add(old, next);
            var copy = destination.OwnerDocument.ImportNode(profile, true);
            copy.SelectSingleNode("profileName").InnerText = next;
            destination.AppendChild(copy);
        }
        foreach (XmlElement reference in source.SelectNodes(".//profileName[not(ancestor::credentialsProfiles)]")) {
            if (!String.Equals(reference.GetAttribute("scope"), "File", StringComparison.OrdinalIgnoreCase)) continue;
            string next;
            if (!names.TryGetValue(reference.InnerText, out next))
                throw new InvalidDataException(L.T("파일에서 참조하는 자격 증명 프로필을 찾지 못했습니다."));
            reference.InnerText = next;
        }
    }

    public static int SaveNew(string[] sources, string destination) {
        if (sources == null || sources.Length < 2)
            throw new ArgumentException(L.T("합칠 RDG 파일을 두 개 이상 선택하세요."));
        destination = Path.GetFullPath(destination);
        if (File.Exists(destination))
            throw new IOException(L.T("새 RDG 파일 이름을 입력하세요."));

        var documents=new List<XmlDocument>();
        var files=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach(string source in sources) {
            string path=Path.GetFullPath(source);
            if(!files.Add(path))throw new ArgumentException(L.T("같은 RDG 파일이 두 번 선택되었습니다."));
            documents.Add(Read(path));
        }
        var result=Combine(documents,Path.GetFileNameWithoutExtension(destination));
        int serverCount=result.SelectNodes("//server").Count;
        string temp = Path.Combine(Path.GetDirectoryName(destination), Guid.NewGuid().ToString("N") + ".tmp");
        using (var stream = new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None)) {
            try {
                using (var writer = XmlWriter.Create(stream,new XmlWriterSettings {Indent=true,Encoding=new UTF8Encoding(false)}))
                    result.Save(writer);
            } catch {stream.Close(); File.Delete(temp); throw;}
        }
        try { File.Move(temp,destination); }
        finally { if (File.Exists(temp)) File.Delete(temp); }
        return serverCount;
    }
    public static XmlDocument Combine(IList<XmlDocument> documents,string title) {
        var result = new XmlDocument {XmlResolver = null};
        var root = Add(result, "RDCMan");
        root.SetAttribute("schemaVersion", "3");
        var output = Add(root, "file");
        var profiles = Add(output, "credentialsProfiles");
        Add(Add(output, "properties"), "name").InnerText = title;
        var groups = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var profileNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        Version version = new Version(2,93);
        string encryption = null;
        foreach (var original in documents) {
                var doc = (XmlDocument)original.CloneNode(true);
                var file = (XmlElement)doc.SelectSingleNode("/RDCMan/file");
                var enc = file.SelectSingleNode("encryptionSettings");
                string signature = enc == null ? "" : enc.OuterXml;
                if (encryption == null) {
                    encryption = signature;
                    if (enc != null) output.InsertBefore(result.ImportNode(enc,true), profiles);
                } else if (encryption != signature)
                    throw new InvalidDataException(L.T("파일의 암호화 설정이 서로 달라 합칠 수 없습니다."));
                Version inputVersion;
                if (Version.TryParse(doc.DocumentElement.GetAttribute("programVersion"), out inputVersion) && inputVersion > version)
                    version = inputVersion;
                CopyProfiles(file, profiles, profileNames);
                var group = Add(output, "group");
                foreach (XmlElement node in file.SelectNodes("*")) {
                    if (node.Name == "credentialsProfiles" || node.Name == "encryptionSettings") continue;
                    group.AppendChild(result.ImportNode(node, true));
                }
                // Preserve the source hierarchy, including inherited settings. Never
                // rebuild servers through SurfaceRdg's new-connection defaults.
                RdgPreserve.VerifySettings(file, group);
                var props = (XmlElement)group.SelectSingleNode("properties") ?? Add(group,"properties");
                var name = (XmlElement)props.SelectSingleNode("name") ?? Add(props,"name");
                string groupTitle = name.InnerText.Trim();
                name.InnerText = Unique(groupTitle.Length == 0 ? "RDG" : groupTitle, groups);
        }
        root.SetAttribute("programVersion", version.ToString());
        Add(root,"connected"); Add(root,"favorites"); Add(root,"recentlyUsed");
        return result;
    }

}

public static class RdgPreserve {
    static XmlElement Ensure(XmlNode parent,string name) {
        var node=parent.SelectSingleNode(name) as XmlElement;
        if(node==null){node=parent.OwnerDocument.CreateElement(name);parent.AppendChild(node);}
        return node;
    }
    static void Set(XmlNode parent,string name,string value){Ensure(parent,name).InnerText=value;}

    // Resolve whole settings sections, as RDCMan does for FromParent. An absent
    // section continues to inherit; application defaults are deliberately not guessed.
    static XmlElement Effective(XmlNode node,string section) {
        for(var p=node;p!=null && p.Name!="RDCMan";p=p.ParentNode) {
            var value=p.SelectSingleNode(section) as XmlElement;
            if(value!=null && value.HasAttribute("inherit") && value.GetAttribute("inherit")!="FromParent")return value;
        }
        return null;
    }
    static HashSet<string> Sections(XmlNode node) {
        var result=new HashSet<string>();
        for(var p=node;p!=null && p.Name!="RDCMan";p=p.ParentNode)
            foreach(XmlElement section in p.SelectNodes("*[@inherit]"))result.Add(section.Name);
        return result;
    }
    public static void VerifySettings(XmlElement source,XmlElement merged) {
        var before=source.SelectNodes(".//server");var after=merged.SelectNodes(".//server");
        if(before.Count!=after.Count)throw new InvalidDataException("RDG server preservation failed.");
        for(int i=0;i<before.Count;i++) {
            if(before[i].OuterXml!=after[i].OuterXml)throw new InvalidDataException("RDG server settings changed during merge.");
            foreach(string section in Sections(before[i])) {
                var a=Effective(before[i],section);var b=Effective(after[i],section);
                if((a==null?null:a.OuterXml)!=(b==null?null:b.OuterXml))
                    throw new InvalidDataException("RDG inherited settings changed during merge: "+section);
            }
        }
    }
    static XmlElement LocalSection(XmlElement server,string name) {
        var effective=Effective(server,name);
        var old=server.SelectSingleNode(name);
        var copy=effective==null?server.OwnerDocument.CreateElement(name):(XmlElement)effective.CloneNode(true);
        copy.SetAttribute("inherit","None");
        if(old==null)server.AppendChild(copy);else server.ReplaceChild(copy,old);
        return copy;
    }
    static XmlElement Group(XmlElement file,string name) {
        foreach(XmlElement group in file.SelectNodes("group"))
            if(group.SelectSingleNode("properties/name")!=null && group.SelectSingleNode("properties/name").InnerText==name)return group;
        var created=file.OwnerDocument.CreateElement("group");file.AppendChild(created);
        Set(Ensure(created,"properties"),"name",name);return created;
    }
    public static XmlDocument CreateMany(IList<SurfaceEntry> entries,string title) {
        var documents=new List<XmlDocument>();
        var buckets=new Dictionary<XmlDocument,List<SurfaceEntry>>();
        var fresh=new List<SurfaceEntry>();
        foreach(var entry in entries) {
            if(entry.SourceServer==null){fresh.Add(entry);continue;}
            var source=entry.SourceServer.OwnerDocument;
            if(!buckets.ContainsKey(source)){buckets.Add(source,new List<SurfaceEntry>());documents.Add(source);}
            buckets[source].Add(entry);
        }
        if(documents.Count==1 && fresh.Count==0)return Create(entries,title);
        var prepared=new List<XmlDocument>();
        foreach(var source in documents) {
            var name=source.SelectSingleNode("/RDCMan/file/properties/name");
            prepared.Add(Create(buckets[source],name==null?"RDG":name.InnerText));
        }
        if(fresh.Count>0) {
            var doc=SurfaceRdg.Create(fresh,title);
            // Newly entered rows have no encrypted credentials of their own.
            var enc=documents[0].SelectSingleNode("/RDCMan/file/encryptionSettings");
            if(enc!=null)doc.SelectSingleNode("/RDCMan/file").PrependChild(doc.ImportNode(enc,true));
            prepared.Add(doc);
        }
        return RdgMerge.Combine(prepared,title);
    }
    public static XmlDocument Create(IList<SurfaceEntry> entries,string title) {
        XmlDocument source=null;
        foreach(var entry in entries)if(entry.SourceServer!=null) {
            if(source!=null && source!=entry.SourceServer.OwnerDocument)throw new InvalidDataException("Use RDG merge for multiple source documents.");
            source=entry.SourceServer.OwnerDocument;
        }
        var result=(XmlDocument)source.CloneNode(true);result.XmlResolver=null;
        var file=(XmlElement)result.SelectSingleNode("/RDCMan/file");
        Set(Ensure(file,"properties"),"name",title);
        var sourceServers=source.SelectNodes("/RDCMan/file//server");
        // XmlNodeList is lazily enumerated. Snapshot before moving or adding nodes,
        // otherwise indices may change and pair a row with a different server.
        var copies=new List<XmlElement>();
        foreach(XmlElement server in result.SelectNodes("/RDCMan/file//server"))copies.Add(server);
        var keep=new HashSet<XmlNode>();
        foreach(var entry in entries) {
            XmlElement server=null;
            for(int i=0;entry.SourceServer!=null && i<sourceServers.Count;i++)
                if(Object.ReferenceEquals(entry.SourceServer,sourceServers[i])){server=(XmlElement)copies[i];break;}
            if(server==null) {
                var fresh=SurfaceRdg.Create(new List<SurfaceEntry>{entry},title);
                Group(file,entry.Group).AppendChild(result.ImportNode(fresh.SelectSingleNode("//server"),true));continue;
            }
            keep.Add(server);var original=entry.Original;
            if(original==null)throw new InvalidDataException("Missing original RDG settings.");
            // A row moved to a different group must not adopt that group's settings.
            if(entry.Group!=original.Group) {
                var target=Group(file,entry.Group);
                foreach(string section in Sections(target))
                    if(Effective(server,section)==null && Effective(target,section)!=null)
                        throw new InvalidDataException(L.T("이 그룹으로 이동하면 RDCMan 기본 설정이 달라집니다. 새 그룹 이름을 사용하세요."));
                foreach(string section in Sections(server)) {
                    var value=Effective(server,section);if(value==null)continue;
                    var copy=value.CloneNode(true);var old=server.SelectSingleNode(section);
                    if(old==null)server.AppendChild(copy);else server.ReplaceChild(copy,old);
                }
                server.ParentNode.RemoveChild(server);target.AppendChild(server);
            }
            var props=Ensure(server,"properties");
            if(entry.Name!=original.Name)Set(props,"displayName",entry.Name);
            if(entry.Host!=original.Host)Set(props,"name",entry.Host);
            if(entry.Port!=original.Port)Set(LocalSection(server,"connectionSettings"),"port",entry.Port.ToString(System.Globalization.CultureInfo.InvariantCulture));
            if(entry.UserName!=original.UserName || entry.Domain!=original.Domain) {
                var credentials=LocalSection(server,"logonCredentials");
                var profile=Ensure(credentials,"profileName");profile.InnerText="Custom";profile.SetAttribute("scope","Local");
                Set(credentials,"userName",entry.UserName);Set(credentials,"domain",entry.Domain);
                // A changed identity must not reuse a password for the old account.
                Set(credentials,"password","");
            }
        }
        foreach(XmlNode server in copies)if(!keep.Contains(server))server.ParentNode.RemoveChild(server);
        foreach(string name in new[]{"connected","favorites","recentlyUsed"}) {
            var node=result.DocumentElement.SelectSingleNode(name);if(node!=null)node.RemoveAll();
        }
        return result;
    }
}
