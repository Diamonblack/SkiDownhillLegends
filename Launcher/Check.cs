using System;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media.Imaging;
using System.Linq;

partial class SkiMenu
{
    void Preview(string file) {
        var shade=Find<Grid>("Shade");
        shade.BeginAnimation(OpacityProperty,null);
        view.Measure(new Size(1280,720));
        view.Arrange(new Rect(0,0,1280,720)); view.UpdateLayout();
        var result=new RenderTargetBitmap(1280,720,96,96,System.Windows.Media.PixelFormats.Pbgra32);
        result.Render(view);
        var png=new PngBitmapEncoder(); png.Frames.Add(BitmapFrame.Create(result));
        using(var stream=File.Create(Path.Combine(Root,@"Saved\Menu",file+".png"))) png.Save(stream);
    }
    void SelectCourse(string id,bool preview=false) {
        Btn("Course").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        if(preview){
            Preview("Strecken");
            for(int i=0;i<Courses.Length;i++){
                var course=Courses[i];
                var row=(Grid)((Button)options.Children[i]).Content;
                var labels=row.Children.OfType<TextBlock>().Select(t=>t.Text).ToArray();
                if(!labels.Contains(course.Title) || !labels.Contains(course.Region) || !labels.Contains(course.Stats))
                    throw new Exception("Incomplete course row: "+course.Id);
            }
        }
        int index=Array.FindIndex(Courses,c=>c.Id==id);
        if(index<0)throw new Exception("Missing course: "+id);
        ((Button)options.Children[index]).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        if(Overlay || Race.Id!=id || !Arguments(false).Contains("-Piste "+id+" "))throw new Exception(id);
    }
    public void Check(bool smoke) {
        if(Arguments(false)!="-RacingMode Modern -Piste "+Race.Id+" -Rider Classic -Weather Sun -Run")throw new Exception("Default");
        if(smoke)Console.WriteLine(RunBuild(Arguments(false).Replace(" -Run"," -Smoke")));
        Preview("Start");
        if(!ValidAddress(LocalCup)||!ValidAddress("https://cup.example.com")||ValidAddress("http://cup.example.com")||ValidAddress("https://domain.invalid/path"))throw new Exception("Cup URL");
        AccountPanel();Preview("Cup");Dismiss();
        SelectCourse("Streif",preview:true);
        rows[1].RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        ((Button)options.Children[1]).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        if(!Arguments(true).EndsWith("-Piste Streif -Rider Sport -Weather Sun -Demo"))throw new Exception("Demo");
        rows[2].RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        ((Button)options.Children[0]).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

        SelectCourse("Sonnenjoch");
        if(choice[2]!=0 || Btn("Demo").IsEnabled)
            throw new Exception("Sonnenjoch demo must be disabled in sunny weather");

        SelectCourse("Saslong");
        if(choice[2]!=0 || !Btn("Demo").IsEnabled)
            throw new Exception("Saslong demo must be enabled in sunny weather");

        Controls();Preview("Steuerung");Dismiss();
        int count=0;
        for(int m=0;m<modes.Count;m++){
            choice[0]=m;
            for(int i=0;i<Courses.Length;i++){
                selected[Group]=i;
                for(int r=0;r<Choices(1).Length;r++)
                    for(int w=0;w<Choices(2).Length;w++){
                        choice[1]=r;choice[2]=w;Refresh();
                        if(Legacy&&(!Race.Id.StartsWith("SC16")||r==3))throw new Exception("Legacy");
                        if(Btn("Demo").IsEnabled && (Race.Id=="Sonnenjoch"||w!=0))throw new Exception("Demo");
                        if(!Arguments(false).Contains("-Piste "+Race.Id+" "))throw new Exception(Race.Id);
                        count++;
                    }
            }
        }
        Console.WriteLine("MENU_OK choices="+count+" modes="+modes.Count+" engine="+Engine());
    }
}
class MenuCheck {
    [STAThread] public static int Main(string[] args){
        try{new Application();new SkiMenu().Check(args.Contains("-Smoke"));return 0;}
        catch(Exception ex){Console.Error.WriteLine(ex.ToString());return 1;}
    }
}
