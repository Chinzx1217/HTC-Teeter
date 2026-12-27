#import <UIKit/UIKit.h>
#import <dlfcn.h>
@interface TeeterApp : NSObject <UIApplicationDelegate> {
    UIWindow *window;
    id gameView;
    UIViewController *controller;
}
@end
@implementation TeeterApp
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
    window = [[UIWindow alloc] initWithFrame:[[UIScreen mainScreen] bounds]];
    controller = [[UIViewController alloc] init];
    NSString *path = [[NSBundle mainBundle] pathForResource:@"game" ofType:@"html"];
    NSString *html = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nil];
    dlopen("/System/Library/Frameworks/WebKit.framework/WebKit", RTLD_LAZY);
    Class browser = NSClassFromString(@"WKWebView");
    if (!browser) browser = NSClassFromString(@"UIWebView");
    id view = [[browser alloc] initWithFrame:window.bounds];
    [view loadHTMLString:html baseURL:[NSURL fileURLWithPath:[path stringByDeletingLastPathComponent]]];
    controller.view = view;
    gameView = view;
    if ([window respondsToSelector:@selector(setRootViewController:)]) window.rootViewController = controller;
    else [window addSubview:view];
    UIAccelerometer *sensor = [UIAccelerometer sharedAccelerometer];
    sensor.updateInterval = 0.08;
    sensor.delegate = (id)self;
    [window makeKeyAndVisible];
    return YES;
}
- (void)applicationDidFinishLaunching:(UIApplication *)application {
    [self application:application didFinishLaunchingWithOptions:nil];
}
- (void)accelerometer:(UIAccelerometer *)sensor didAccelerate:(UIAcceleration *)sample {
    NSString *js = [NSString stringWithFormat:@"if(!drag){ax=%f;ay=%f;}", sample.x*4, -sample.y*4];
    if ([gameView respondsToSelector:@selector(evaluateJavaScript:completionHandler:)])
        [gameView performSelector:@selector(evaluateJavaScript:completionHandler:) withObject:js withObject:nil];
    else [gameView stringByEvaluatingJavaScriptFromString:js];
}
@end
int main(int argc,char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int result = UIApplicationMain(argc,argv,nil,@"TeeterApp");
    [pool drain];
    return result;
}
