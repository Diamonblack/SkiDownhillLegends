using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Diagnostics;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Markup;
using System.Windows.Media.Animation;
using System.Threading.Tasks;

using System.Collections.Generic;

partial class SkiMenu : Window
{
    class Course
    {
        public string Id, Title, Region, Flag, Stats;
        public Course(string id,string name,string region,string flag,string stats) {
            Id=id; Title=name; Region=region; Flag=flag; Stats=stats;
        }
    }
    readonly Course[] modern = {
        new Course("Saslong","Saslong","Gröden","IT","3.446 m   ·   38 Tore"),
        new Course("SaslongSprint","Saslong Sprint","Gröden","IT","2.415 m   ·   27 Tore"),
        new Course("Stelvio","Stelvio","Bormio","IT","3.442 m   ·   40 Tore"),
        new Course("Beaver26","Birds of Prey","Beaver Creek","US","2.653 m   ·   36 Tore"),
        new Course("Streif","Streif","Kitzbühel","AT","3.312 m   ·   31 Tore"),
        new Course("Lauberhorn","Lauberhorn","Wengen","CH","4.450 m   ·   44 Tore"),
        new Course("LauberhornKurz","Lauberhorn kurz","Wengen","CH","2.720 m   ·   28 Tore"),
        new Course("LaVolata","La Volata","Val di Fassa","IT","2.274 m   ·   33 Tore"),
        new Course("Sonnenjoch","Sonnenjoch","Tagescup","", "1.440 m   ·   20 Tore"),
        new Course("Saslong24","Saslong 2024","Gröden","IT","3.346 m   ·   38 Tore"),
        new Course("Stelvio24","Stelvio 2024","Bormio","IT","3.442 m   ·   39 Tore"),
        new Course("Beaver25","Birds of Prey 2025","Beaver Creek","US","2.280 m   ·   32 Tore"),
        new Course("Streif25","Streif 2025","Kitzbühel","AT","3.312 m   ·   31 Tore"),
        new Course("LaVolata1","La Volata I","Val di Fassa","IT","2.274 m   ·   33 Tore")
    };
    readonly Course[] original = {
        new Course("SC16Gro","Gröden","Saslong","IT","36 Tore"),
        new Course("SC16Bor","Bormio","Stelvio","IT","44 Tore"),
        new Course("SC16Bcr","Beaver Creek","Birds of Prey","US","45 Tore"),
        new Course("SC16Kiz","Kitzbühel","Streif","AT","33 Tore"),
        new Course("SC16Wen","Wengen","Lauberhorn","CH","50 Tore"),
        new Course("SC16Gar","Garmisch","Deutschland","DE","46 Tore"),
        new Course("SC16Mor","St. Moritz","Schweiz","CH","41 Tore"),
        new Course("SC16Soc","Sotschi","Russland","RU","46 Tore"),
        new Course("SC16Schl","Schladming","Österreich","AT","38 Tore"),
        new Course("SC16Vdi","Val d’Isère","Frankreich","FR","44 Tore")
    };
    static readonly string Root=AppDomain.CurrentDomain.BaseDirectory;
    static readonly string[] RiderIds={"Classic","Sport","Woman","Alpin"}, WeatherIds={"Sun","Ice","Snow","ExtremeIce"};
    readonly List<string> modes=new List<string>{"Modern"};
    readonly string[] riderNames={"Classic","Sport","Rennläuferin","Alpin Racing"};
    readonly string[] weatherNames={"Sonne","Eis","Schnee","Blitzeis"};
    readonly Grid view;
    readonly StackPanel options;
    readonly TextBlock[] values=new TextBlock[3];
    readonly Button[] rows=new Button[3];
    readonly int[] choice=new int[3];
    readonly int[] selected=new int[2];
    int Group {get{return choice[0]==0?0:1;}}
    Course[] Courses {get{return Group==0?modern:original;}}
    Course Race {get{return Courses[selected[Group]];}}
    bool Legacy {get{return choice[0]==2;}}
    bool busy;
    Button previous;
    T Find<T>(string name) where T:class {return (T)view.FindName(name);}
    Button Btn(string name) {return Find<Button>(name);}
    static Stream Resource(string name) {return Assembly.GetExecutingAssembly().GetManifestResourceStream(name);}
    static Brush Ink(string value) {return (Brush)new BrushConverter().ConvertFromString(value);}
    static bool Has(string path) {return File.Exists(Path.Combine(Root,path));}
    static TextBlock Text(string text,double size,string color) {
        return new TextBlock {Text=text, FontSize=size, Foreground=Ink(color),VerticalAlignment=VerticalAlignment.Center};
    }
    static TextBlock Glyph(string glyph,double size) {
        var t=Text(glyph,size,"#A6D8F5"); t.FontFamily=new FontFamily("Segoe MDL2 Assets");return t;
    }
    readonly MediaPlayer music=new MediaPlayer();
    void StartMusic() {
        var path=Path.Combine(Root,@"Launcher\Alpine Velocity.mp3");
        if(!File.Exists(path))return;
        music.Volume=.32;
        music.MediaEnded+=(s,e)=>{music.Position=TimeSpan.Zero;music.Play();};
        music.MediaFailed+=(s,e)=>System.Diagnostics.Debug.WriteLine(e.ErrorException);
        music.Open(new Uri(path));
        music.Play();
    }
    public SkiMenu() {
        ContentRendered+=(s,e)=>StartMusic();
        Closed+=(s,e)=>music.Close();
        Title="Ski Downhill Legends";
        WindowStyle=WindowStyle.None; ResizeMode=ResizeMode.CanMinimize;
        WindowStartupLocation=WindowStartupLocation.CenterScreen; Background=Ink("#041529");
        Width=Math.Min(1280,Math.Min(SystemParameters.WorkArea.Width*.94,SystemParameters.WorkArea.Height*.94*16/9));
        Height=Width*9/16;
        using(var file=Resource("Menu.xaml")) view=(Grid)XamlReader.Load(file);
        using(var file=Resource("Downhill.png")) {
            var pic=new BitmapImage();pic.BeginInit();pic.CacheOption=BitmapCacheOption.OnLoad;
            pic.StreamSource=file;pic.EndInit();pic.Freeze();Find<Image>("Poster").Source=pic;
        }
        Content=new Viewbox {Child=view};
        options=Find<StackPanel>("Options");
        Grid.SetIsSharedSizeScope(options,true);
        if(Has(@"Tools\ImportSC16.py") && Has(@"Tools\ImportSC16World.py")) {
            modes.Add("Modern · SC16");
            if(Has(@"Tools\SC16Reference\Run.ps1") && Has(@"Content\LegacySC16\SC16Rider\SC16Rider\SkeletalMeshes\SC16Rider.uasset")
                && File.Exists(@"C:\Games\Ski Challenge 16\Game_Data\Bundles\Skier.unity3d")) modes.Add("Legacy · SC16");
        }
        Row(0,"\uE7FC","Modus");Row(1,"\uE77B","Fahrer");Row(2,"\uE706","Wetter");
        Btn("Course").Click+=(s,e)=>ChooseCourse();
        selected[0]=Array.FindIndex(modern,c=>c.Id=="Stelvio");
        InitCup();
        Btn("Help").Click+=(s,e)=>Controls();
        Btn("Back").Click+=(s,e)=>Dismiss();
        Btn("Play").Click+=(s,e)=>Launch(false);
        Btn("Demo").Click+=(s,e)=>Launch(true);
        Btn("Min").Click+=(s,e)=>WindowState=WindowState.Minimized;
        Btn("Max").Click+=(s,e)=>Zoom();
        Btn("Quit").Click+=(s,e)=>Close();
        Closing+=(s,e)=>{e.Cancel=busy;};
        view.MouseLeftButtonDown+=(s,e)=>{
            if(Overlay && e.GetPosition(view).X>548) Dismiss();
            else if(e.ClickCount==2) Zoom();
            else if(WindowState==WindowState.Normal) DragMove();
        };
        PreviewKeyDown+=OnKey;
        Refresh();
    }
    void Zoom(){WindowState=WindowState==WindowState.Maximized?WindowState.Normal:WindowState.Maximized;}
    void Row(int index,string icon,string label) {
        var b=new Button{Height=51,Margin=new Thickness(0,0,0,6),Padding=new Thickness(20,0,19,0),Background=Ink("#C3092844")};
        var g=new Grid(); g.Children.Add(Glyph(icon,19));
        var title=Text(label,16,"#B9D7E8");title.Margin=new Thickness(36,0,0,0);g.Children.Add(title);
        var val=Text("",18,"#FFF9E6");val.HorizontalAlignment=HorizontalAlignment.Right;val.Margin=new Thickness(0,0,32,0);
        values[index]=val;g.Children.Add(val);
        var chevron=Glyph("\uE76C",14);chevron.HorizontalAlignment=HorizontalAlignment.Right;g.Children.Add(chevron);
        b.Content=g;rows[index]=b;
        b.Click+=(s,e)=>ChooseSetting(index,label);
        b.PreviewKeyDown+=(s,e)=>{
            if(e.Key!=Key.Left && e.Key!=Key.Right)return;
            int n=Choices(index).Length;choice[index]=(choice[index]+(e.Key==Key.Left?n-1:1))%n;
            Refresh();e.Handled=true;
        };
        Find<StackPanel>("Rows").Children.Add(b);
    }
    string[] Choices(int i) {
        if(i==0)return modes.ToArray();
        if(i==2)return weatherNames;
        if(Standalone)return new[]{"Standard"};
        return Legacy||!Has(@"Content\AlpinKit\Athlete\AlpinRacer\SkeletalMeshes\AlpinRacer.uasset")?riderNames.Take(3).ToArray():riderNames;
    }
    void Refresh() {
        if(choice[1]>=Choices(1).Length)choice[1]=0;
        for(int i=0;i<3;i++){
            values[i].Text=Choices(i)[choice[i]];
            rows[i].IsEnabled=Choices(i).Length>1;
        }
        Find<TextBlock>("Track").Text=Race.Title;
        var region=Race.Id=="Sonnenjoch" && choice[2]!=0?"Offene Klasse":Race.Region;
        Find<TextBlock>("Place").Text=region.ToUpperInvariant()+"    /    "+Race.Stats;
        DrawFlag(Race.Flag);
        Btn("Demo").IsEnabled=Race.Id!="Sonnenjoch" && choice[2]==0;
        Btn("Demo").ToolTip=Race.Id=="Sonnenjoch"?"Wähle für eine Testfahrt eine Trainingsstrecke.":choice[2]!=0?"Die Testfahrt ist bei Sonne verfügbar.":"Referenzlauf ansehen";
        ToolTipService.SetShowOnDisabled(Btn("Demo"),true);
    }
    void DrawFlag(string code) {
        var flag=Find<System.Windows.Controls.Primitives.UniformGrid>("Flag");
        flag.Children.Clear();flag.Visibility=code==""?Visibility.Collapsed:Visibility.Visible;
        if(code=="")return;
        var horizontal=code!="IT"&&code!="FR";
        string colors=code=="IT"?"00966F FFFFFF F14241":code=="FR"?"2454BB FFFFFF F14241":
            code=="DE"?"131313 ED3030 FFCC23":code=="RU"?"FFFFFF 2053AC E73633":"EF3535 FFFFFF EF3535";

        var parts=colors.Split(' ');
        flag.Rows=horizontal?parts.Length:1;flag.Columns=horizontal?1:parts.Length;
        foreach(var c in parts)flag.Children.Add(new Border{Background=Ink("#"+c)});
        if(code=="CH"||code=="US") {
            var canvas=new Canvas{Background=Ink(code=="CH"?"#EB2429":"#FFFFFF")};
            flag.Rows=flag.Columns=1;flag.Children.Clear();flag.Children.Add(canvas);
            if(code=="CH"){
                canvas.Children.Add(new System.Windows.Shapes.Path{Data=Geometry.Parse("M10,2 H13 V5.5 H17 V8.5 H13 V12 H10 V8.5 H6 V5.5 H10 Z"),Fill=Brushes.White});
            } else {
                canvas.Children.Add(new System.Windows.Shapes.Path{Data=Geometry.Parse("M0,0 H23 V2 H0 Z M0,4 H23 V6 H0 Z M0,8 H23 V10 H0 Z M0,12 H23 V14 H0 Z"),Fill=Ink("#D92C42")});
                canvas.Children.Add(new Border{Width=11,Height=8,Background=Ink("#254590")});
            }
        }
    }
    bool Overlay {get{return Find<Grid>("Shade").Visibility==Visibility.Visible;}}
    void Panel(string heading,Button source) {
        previous=source;options.Children.Clear();
        Find<TextBlock>("Heading").Text=heading;
        Find<Grid>("Main").IsEnabled=false;
        var shade=Find<Grid>("Shade");shade.Visibility=Visibility.Visible;
        shade.BeginAnimation(OpacityProperty,new DoubleAnimation(.25,1,TimeSpan.FromMilliseconds(140)));
        Btn("Back").Focus();
    }
    void Dismiss() {
        if(busy)return;
        Find<Grid>("Shade").Visibility=Visibility.Collapsed;Find<Grid>("Main").IsEnabled=true;
        if(previous!=null)Btn("Play").Focus();
    }
    void Option(string left,string right,bool active,Action action,string region=null) {
        var g=new Grid();
        g.Children.Add(Text(left,18,active?"#FFB578":"#FFF6DF"));
        var t=Text(right,15,"#AFD9F2");t.HorizontalAlignment=HorizontalAlignment.Right;g.Children.Add(t);
        if(region!=null){
            g.ColumnDefinitions.Add(new ColumnDefinition{Width=GridLength.Auto,SharedSizeGroup="CourseTitle"});
            g.ColumnDefinitions.Add(new ColumnDefinition());
            g.ColumnDefinitions.Add(new ColumnDefinition{Width=GridLength.Auto});
            var place=Text(region,15,"#C5DEED");
            place.Margin=new Thickness(14,0,10,0);
            Grid.SetColumn(place,1);Grid.SetColumn(t,2);
            g.Children.Add(place);
        }
        var b=new Button{Content=g,Background=Ink(active?"#284963":"#112F4C"),Height=50,Padding=new Thickness(16,0,16,0),Margin=new Thickness(0,0,0,6)};
        b.Click+=(s,e)=>{action();Refresh();Dismiss();};
        options.Children.Add(b);if(active)b.Focus();
    }
    void ChooseCourse() {
        Panel("STRECKE WÄHLEN",Btn("Course"));
        for(int i=0;i<Courses.Length;i++){
            int n=i;var item=Courses[n];
            Option(item.Title,item.Stats,item==Race,()=>selected[Group]=n,item.Region);
            if(Courses.Length>10)((Button)options.Children[i]).Height=34;
        }
    }
    void ChooseSetting(int index,string name) {
        Panel(name.ToUpperInvariant(),rows[index]);
        var labels=Choices(index);
        for(int i=0;i<labels.Length;i++){
            int n=i;
            string detail=index==0?new[]{"Trainingsstrecken","Originalstrecken","Frühere Fahrphysik"}[i]:i==choice[index]?"Ausgewählt":"";
            Option(labels[n],detail,n==choice[index],()=>choice[index]=n);
        }
    }
    void Controls() {
        Panel("STEUERUNG",Btn("Help"));
        foreach(var line in new[]{"Enter|Abfahrt starten","A / D   oder   ← / →|Lenken","W / S|Hocke / Bremsen","Leertaste|Sprung drücken","R / P|Neustart / Pause","C / G|Kamera / Geist","H / F8|Renn-TV / Analyse","M|Teamfunk","V|Wiederholung ansehen","J / Y|Nächster Sprung / Zeitlupe"}){
            var pair=line.Split('|');var g=new Grid{Height=53};
            g.Children.Add(Text(pair[0],17,"#FFAF73"));var t=Text(pair[1],17,"#EAF6FF");
            t.HorizontalAlignment=HorizontalAlignment.Right;g.Children.Add(t);options.Children.Add(g);
        }
    }
    void OnKey(object sender,KeyEventArgs e) {
        if(e.Key==Key.F11){Zoom();e.Handled=true;return;}
        if(busy)return;
        if(e.Key==Key.Escape){if(Overlay)Dismiss();else Close();e.Handled=true;return;}
        if(e.Key==Key.F1&&!Overlay){Controls();e.Handled=true;return;}
        if(!Overlay&&e.Key==Key.Enter&&!e.IsRepeat && !(Keyboard.FocusedElement is Button && Keyboard.FocusedElement!=Btn("Play"))) {
            e.Handled=true;Launch(false);return;
        }
        if(e.Key==Key.Down||e.Key==Key.Up){
            var focused=Keyboard.FocusedElement as UIElement;
            if(focused==null)Btn("Course").Focus();
            else focused.MoveFocus(new TraversalRequest(e.Key==Key.Down?FocusNavigationDirection.Next:FocusNavigationDirection.Previous));
            e.Handled=true;
        }
    }

    static readonly bool Standalone=Has(@"Game\AlpinRacing.exe") && !Has("Build-Unreal.ps1");
    static string Engine() {
        var roots=new[]{Environment.GetEnvironmentVariable("UE_5_9_ROOT"),@"E:\Epic Games\UE_5.9",
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),@"Epic Games\UE_5.9"),
            Microsoft.Win32.Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\EpicGames\Unreal Engine\5.9","InstalledDirectory",null) as string};
        return roots.FirstOrDefault(path=>!String.IsNullOrEmpty(path)&&File.Exists(Path.Combine(path,@"Engine\Build\BatchFiles\Build.bat"))&&File.Exists(Path.Combine(path,@"Engine\Binaries\Win64\UnrealEditor.exe")));
    }
    string Arguments(bool demo) {
        return "-RacingMode "+(Legacy?"Legacy":"Modern")+" -Piste "+Race.Id+
            " -Rider "+RiderIds[choice[1]]+" -Weather "+WeatherIds[choice[2]]+(demo?" -Demo":" -Run");
    }
    static string RunBuild(string args) {
        if(Standalone) {
            var game=Path.Combine(Root,"Game");
            var launch=new ProcessStartInfo(Path.Combine(game,"AlpinRacing.exe"),
                args.Replace(" -Run","").Replace(" -Demo"," -AlpinDemo")+" -AlpinSourceOnly -NoSplash -windowed -ResX=1600 -ResY=900"){
                WorkingDirectory=game,UseShellExecute=false
            };
            using(var child=Process.Start(launch))return child.Id.ToString();
        }
        var engine=Engine();
        if(engine==null)throw new IOException("Unreal Engine 5.9 fehlt. Lege den Installationsordner über UE_5_9_ROOT fest.");
        string file=Path.Combine(Root,"Build-Unreal.ps1");
        if(!File.Exists(file))throw new IOException("Build-Unreal.ps1 fehlt neben dem Spielmenü.");
        var start=new ProcessStartInfo {
            FileName=Path.Combine(Environment.SystemDirectory,@"WindowsPowerShell\v1.0\powershell.exe"),
            Arguments="-NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+file+"\" -EngineRoot \""+engine.TrimEnd('\\')+"\" "+args,
            WorkingDirectory=Root,UseShellExecute=false,CreateNoWindow=true,WindowStyle=ProcessWindowStyle.Hidden,
            RedirectStandardOutput=true,RedirectStandardError=true
        };
        var log=Path.Combine(Root,@"Saved\Logs\Launcher.log");
        Directory.CreateDirectory(Path.GetDirectoryName(log));
        using(var p=new Process{StartInfo=start})
        using(var writer=TextWriter.Synchronized(new StreamWriter(log,false))) {
            writer.WriteLine(args);
            string id=null;
            p.OutputDataReceived+=(s,e)=>{if(e.Data!=null){writer.WriteLine(e.Data);if(e.Data.StartsWith("Unreal game PID "))id=e.Data.Substring(16);if(args.EndsWith(" -Smoke")&&e.Data=="ALPIN_SMOKE_OK")id=e.Data;}};
            p.ErrorDataReceived+=(s,e)=>{if(e.Data!=null)writer.WriteLine(e.Data);};
            p.Start();p.BeginOutputReadLine();p.BeginErrorReadLine();
            while(!p.WaitForExit(250)){} // Avoid waiting on inherited pipes after Unreal starts.
            if(id==null)p.WaitForExit();
            if(p.ExitCode!=0 || id==null)throw new IOException("ExitCode "+p.ExitCode+"\n"+log);
            return id;
        }
    }
    async void Launch(bool demo) {
        if(busy||Overlay||(demo&&!Btn("Demo").IsEnabled))return;
        var args=Arguments(demo);
        Panel("STARTVORBEREITUNG",Btn(demo?"Demo":"Play"));
        busy=true;Btn("Back").Visibility=Visibility.Hidden;Btn("Quit").IsEnabled=false;
        options.Children.Add(Text(Race.Title+"   /   "+values[1].Text+"   /   "+values[2].Text,20,"#FFF4D9"));
        options.Children.Add(new ProgressBar{IsIndeterminate=true,Height=6,Margin=new Thickness(0,30,0,20),Foreground=Ink("#FF5726"),Background=Ink("#164060"),BorderThickness=new Thickness(0)});
        options.Children.Add(Text("Unreal bereitet die Strecke vor.\nBeim ersten Start kann das einige Minuten dauern.",17,"#B2D7E8"));
        try {
            music.Pause();
            await Task.Run(()=>RunBuild(args));
            busy=false;Close();
        } catch(Exception ex) {
            if(music.Source!=null)music.Play();
            busy=false;Btn("Back").Visibility=Visibility.Visible;Btn("Quit").IsEnabled=true;
            Panel("START FEHLGESCHLAGEN",Btn("Play"));
            var msg=Text(ex.Message,17,"#FFE6CB");msg.TextWrapping=TextWrapping.Wrap;options.Children.Add(msg);
            if(Has(@"Saved\Logs\Launcher.log")) {
                var logBtn=new Button{Content="   Protokoll öffnen",Height=48,Margin=new Thickness(0,22,0,0),Background=Ink("#244264")};
                logBtn.Click+=(s,e)=>Process.Start("notepad.exe","\""+Path.Combine(Root,@"Saved\Logs\Launcher.log")+"\"");
                options.Children.Add(logBtn);
            }
        }
    }
    [STAThread] public static void Main() {
        try { new Application().Run(new SkiMenu()); }
        catch(Exception ex) {MessageBox.Show(ex.GetBaseException().Message,"Ski Downhill Legends",MessageBoxButton.OK,MessageBoxImage.Error);}
    }
}
