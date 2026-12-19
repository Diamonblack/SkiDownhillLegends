using System;
using System.IO;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;

partial class SkiMenu {
    static readonly string CupDir=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"SkiDownhillLegends");
    static readonly string AddressFile=Path.Combine(CupDir,"cup.url"), SessionFile=Path.Combine(CupDir,"cup.session");
    const string LocalCup="http://127.0.0.1:18755";
    string cupUrl="https://cup.mellowhome.net",player="",session="",playerId="";
    void InitCup(){
        var focus=Path.Combine(Root,@"Config\Rennfokus.json");
        if(File.Exists(focus)){
            var id=Regex.Match(File.ReadAllText(focus),@"""course""\s*:\s*""([A-Za-z0-9]+)""").Groups[1].Value;
            int index=Array.FindIndex(modern,c=>c.Id==id);
            if(index>=0)selected[0]=index;
        }
        if(File.Exists(AddressFile))cupUrl=File.ReadAllText(AddressFile).Trim();
        if(File.Exists(SessionFile)){
            try{
                var parts=Encoding.UTF8.GetString(ProtectedData.Unprotect(File.ReadAllBytes(SessionFile),null,DataProtectionScope.CurrentUser)).Split('\n');
                if(parts.Length==4&&parts[0]==cupUrl){playerId=parts[1];player=parts[2];session=parts[3];}
            }catch(CryptographicException){}
        }
        Btn("Cup").Click+=(s,e)=>{if(!busy&&!Overlay)AccountPanel();};
        CupCaption();
    }
    void CupCaption(){
        Btn("Cup").Content=player==""?"Online-Cup":("Cup  ·  "+player);
    }
    static string Contact(string url,string route,string body,string bearer){
        ServicePointManager.SecurityProtocol=(SecurityProtocolType)3072;
        var req=(HttpWebRequest)WebRequest.Create(url+"/v2/account/"+route);
        req.UserAgent="SkiDownhillLegends/SC8 (Windows; Online Cup)";
        req.Method="POST";req.Timeout=10000;req.ReadWriteTimeout=10000;req.AllowAutoRedirect=false;
        req.ContentType="text/plain; charset=utf-8";
        if(bearer!="")req.Headers[HttpRequestHeader.Authorization]="Bearer "+bearer;
        byte[] bytes=Encoding.UTF8.GetBytes(body);
        req.ContentLength=bytes.Length;
        using(var stream=req.GetRequestStream())stream.Write(bytes,0,bytes.Length);
        using(var response=(HttpWebResponse)req.GetResponse()){
            if(response.StatusCode!=HttpStatusCode.OK)throw new IOException("Unerwartete Antwort.");
            using(var reader=new StreamReader(response.GetResponseStream())){
                var buf=new char[192];
                return new string(buf,0,reader.ReadBlock(buf,0,buf.Length));
            }
        }
    }
    static bool ValidAddress(string address){
        Uri u;
        return address==LocalCup||(Uri.TryCreate(address,UriKind.Absolute,out u)&&u.Scheme=="https"&&
            u.UserInfo==""&&u.HostNameType==UriHostNameType.Dns&&u.GetLeftPart(UriPartial.Authority)==address);
    }
    void AccountPanel(){
        Panel("ONLINE-CUP",Btn("Cup"));
        var status=Text(player==""?"Gast · Lokale Fahrten bleiben verfügbar.":player+"   /   ID "+playerId.Substring(0,8),17,"#FFBC8D");
        status.TextWrapping=TextWrapping.Wrap;
        var address=new TextBox{Text=cupUrl,MaxLength=180};
        var name=new TextBox{Text=player,MaxLength=20};
        var password=new PasswordBox{MaxLength=128};
        Action<string,Control> field=(title,input)=>{
            var t=Text(title,16,"#B9D7E8");t.Margin=new Thickness(0,13,0,5);options.Children.Add(t);
            input.FontSize=16;input.Height=40;input.Padding=new Thickness(8,5,8,3);
            input.Background=Ink("#112F4C");input.Foreground=Ink("#FFFFFF");input.BorderBrush=Ink("#345A77");
            options.Children.Add(input);
        };
        options.Children.Add(status);
        field("Server · HTTPS-Adresse ohne Pfad",address);
        field("Fahrername · 3–20 Zeichen, A–Z, a–z, 0–9, - und _",name);
        field("Eigenes Passwort · mindestens 12 Zeichen",password);
        var note=Text("Im Modern-Modus werden Eingaben während der Fahrt geprüft. U veröffentlicht Name, Zeit und Geist nach dem Ziel. Nur einem vertrauten Server beitreten.",16,"#B9D7E8");
        note.TextWrapping=TextWrapping.Wrap;note.Margin=new Thickness(0,15,0,12);options.Children.Add(note);
        var buttons=new StackPanel{Orientation=Orientation.Horizontal};
        options.Children.Add(buttons);
        Action<string,string> add=(title,route)=>{
            var b=new Button{Content=title,Padding=new Thickness(14,0,0,0),Width=143,Height=46,Background=Ink(route=="login"?"#B43B12":"#214669"),Margin=new Thickness(0,0,7,0)};
            buttons.Children.Add(b);
            b.Click+=async(s,e)=>{
                bool logout=route=="logout";
                var url=logout?cupUrl:address.Text.Trim().TrimEnd('/');
                if(!ValidAddress(url)){status.Text="Bitte nur die HTTPS-Adresse ohne Pfad eingeben.";return;}
                var body=logout?"":name.Text.Trim()+"\n"+password.Password;
                password.Clear();
                busy=true;options.IsEnabled=false;status.Text="Verbindung läuft …";
                try{
                    Directory.CreateDirectory(CupDir);
                    var reply=await Task.Run(()=>Contact(url,route,body,logout?session:""));
                    if(logout){
                        File.Delete(SessionFile);player=playerId=session="";
                    }else{
                        if(!Regex.IsMatch(reply,@"\A[a-f0-9]{32} [A-Za-z0-9_-]{3,20} [A-F0-9]{64}\z"))throw new IOException();
                        var fields=reply.Split(' ');
                        var plain=Encoding.UTF8.GetBytes(url+"\n"+String.Join("\n",fields));
                        File.WriteAllBytes(SessionFile,ProtectedData.Protect(plain,null,DataProtectionScope.CurrentUser));
                        File.WriteAllText(AddressFile,url);
                        cupUrl=url;playerId=fields[0];player=fields[1];session=fields[2];
                    }
                    CupCaption();busy=false;Dismiss();
                }catch(WebException ex){
                    using(var res=ex.Response as HttpWebResponse){
                        int code=res==null?0:(int)res.StatusCode;
                        status.Text=code==409?"Fahrername bereits vergeben.":code==401?"Anmeldung fehlgeschlagen.":
                            code==400?"Name oder Passwort prüfen.":code==429?"Zu viele Versuche. Bitte später erneut versuchen.":"Cup nicht erreichbar.";
                    }
                    if(logout){File.Delete(SessionFile);player=playerId=session="";CupCaption();status.Text="Lokal abgemeldet. Serversitzung läuft nach 7 Tagen ab.";}
                }catch(Exception){status.Text="Verbindung oder lokale Speicherung fehlgeschlagen.";}
                finally{busy=false;options.IsEnabled=true;}
            };
        };
        add("Anmelden","login");add("Registrieren","register");
        if(session!="")add("Abmelden","logout");
        var help=Text("L  Rangliste     O  Führender     F6  Eigener Geist\nU  Lauf einreichen     G  Geist ein-/ausblenden",16,"#FFBC8D");
        help.Margin=new Thickness(0,18,0,0);options.Children.Add(help);
        name.Focus();
    }
}