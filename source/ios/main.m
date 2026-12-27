/* Teeter on iPhone, iPod touch and iPad: iOS 6 (armv7) and iOS 7 (arm64) or newer. No ARC; newer calls only where they exist. */
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreMotion/CoreMotion.h>
#import <CoreText/CoreText.h>
#import <OpenGLES/EAGL.h>
#import <OpenGLES/EAGLDrawable.h>
#import <OpenGLES/ES2/gl.h>
#import <OpenGLES/ES2/glext.h>
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <dlfcn.h>
#include "../engine/teeter.h"

static TtGame game;
static AVAudioPlayer *players[3];
static BOOL quitting;

void plat_sound(int i) { [players[i] setCurrentTime:0]; [players[i] play]; }

void plat_quit(void)
{   /* as Home, then really end: the original leaves too */
    if (quitting) return;
    quitting = YES;
    UIApplication *a = [UIApplication sharedApplication];
    if ([a respondsToSelector:@selector(suspend)]) [a performSelector:@selector(suspend)];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 600 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ exit(0); });
}

/* iPhone 7 and newer: Taptic Engine. Older ones: the motor with the original's own pattern. */
void plat_vibrate(const int *p, int n)
{
    static int kind = -1;
    static id tap;
    static void (*play)(SystemSoundID, id, NSDictionary *);
    if (kind < 0) {
        Class c = NSClassFromString(@"UIImpactFeedbackGenerator");
        int level = 0;
        kind = 0;
        if (c) {
            @try { level = [[[UIDevice currentDevice] valueForKey:@"_feedbackSupportLevel"] intValue]; } @catch (NSException *e) { level = 0; }
        }
        if (level >= 2 && (tap = [[c alloc] init])) kind = 1;
        else if ([[[UIDevice currentDevice] model] hasPrefix:@"iPhone"]) {
            *(void **)&play = dlsym(RTLD_DEFAULT, "AudioServicesPlaySystemSoundWithVibration");
            if (play) kind = 2;
        }
    }
    if (kind == 1) {
        int i, at = 0;
        for (i = 0; i + 1 < n; i += 2) {
            at += p[i];
            if (!at) [tap performSelector:@selector(impactOccurred)];
            else dispatch_after(dispatch_time(DISPATCH_TIME_NOW, at * (int64_t)NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [tap performSelector:@selector(impactOccurred)]; });
            at += p[i + 1];
        }
        [tap performSelector:@selector(prepare)];
    } else if (kind == 2) {
        NSMutableArray *a = [NSMutableArray array];
        int i;
        for (i = p[0] ? 0 : 1; i < n; i++) { [a addObject:[NSNumber numberWithBool:i & 1]]; [a addObject:[NSNumber numberWithInt:p[i]]]; }
        play(kSystemSoundID_Vibrate, nil, [NSDictionary dictionaryWithObjectsAndKeys:a, @"VibePattern", [NSNumber numberWithInt:1], @"Intensity", nil]);
    }
}

unsigned char *plat_text(const char *s, int px, int bold, int max, int *w, int *h)
{
    CTFontRef f = CTFontCreateWithName(bold ? CFSTR("Helvetica-Bold") : CFSTR("Helvetica"), px, NULL);
    CGFloat one[2] = { 1, 1 };
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGColorRef white = CGColorCreate(gray, one);
    const void *k[2] = { kCTFontAttributeName, kCTForegroundColorAttributeName }, *v[2] = { f, white };
    CFDictionaryRef d = CFDictionaryCreate(NULL, k, v, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef t = CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
    unsigned char *out = NULL;
    if (t) {
        CFAttributedStringRef a = CFAttributedStringCreate(NULL, t, d);
        CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(a);
        CGSize z = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0), NULL, CGSizeMake(max > 0 ? max : 8000, 8000), NULL);
        *w = (int)ceil(z.width) + 3; *h = (int)ceil(z.height) + 2;
        CGMutablePathRef path = CGPathCreateMutable();
        CGPathAddRect(path, NULL, CGRectMake(1, 0, *w - 1, *h));
        CTFrameRef fr = CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), path, NULL);
        out = calloc((size_t)*w, (size_t)*h);
        CGContextRef c = out ? CGBitmapContextCreate(out, *w, *h, 8, *w, gray, (CGBitmapInfo)kCGImageAlphaNone) : NULL;
        if (c) { CTFrameDraw(fr, c); CGContextRelease(c); }
        CFRelease(fr); CGPathRelease(path); CFRelease(fs); CFRelease(a); CFRelease(t);
    }
    CFRelease(d); CGColorRelease(white); CGColorSpaceRelease(gray); CFRelease(f);
    return out;
}

@interface TTView : UIView {
    EAGLContext *gl;
    GLuint fb, color, depth;
    CGSize made;
    CADisplayLink *link;
    CFTimeInterval last;
}
- (void)run:(BOOL)on;
@end

@implementation TTView
+ (Class)layerClass { return [CAEAGLLayer class]; }

- (id)initWithFrame:(CGRect)r
{
    if ((self = [super initWithFrame:r])) {
        UIScreen *s = [UIScreen mainScreen];
        CAEAGLLayer *l = (CAEAGLLayer *)self.layer;
        NSData *pak = [[NSData alloc] initWithContentsOfFile:[[NSBundle mainBundle] pathForResource:@"teeter" ofType:@"pak"]];
        self.contentScaleFactor = [s respondsToSelector:@selector(nativeScale)] ? [s nativeScale] : [s scale];
        l.opaque = YES;
        gl = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES2];
        [EAGLContext setCurrentContext:gl];
        view_gl_start([pak bytes], [pak length]);        /* pak is kept for good */
    }
    return self;
}

- (void)layoutSubviews
{
    GLint w = 0, h = 0;
    int side = 0;
    [super layoutSubviews];
    [EAGLContext setCurrentContext:gl];
    if ([self respondsToSelector:@selector(safeAreaInsets)]) {
        UIEdgeInsets i = ((UIEdgeInsets (*)(id, SEL))[self methodForSelector:@selector(safeAreaInsets)])(self, @selector(safeAreaInsets));
        side = (int)(MAX(i.left, i.right) * self.contentScaleFactor);
    }
    if (!CGSizeEqualToSize(made, self.bounds.size)) {
        made = self.bounds.size;
        if (!fb) { glGenFramebuffers(1, &fb); glGenRenderbuffers(1, &color); glGenRenderbuffers(1, &depth); }
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glBindRenderbuffer(GL_RENDERBUFFER, color);
        [gl renderbufferStorage:GL_RENDERBUFFER fromDrawable:(CAEAGLLayer *)self.layer];
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, color);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
    view_resize(w, h, side, 0, side, 0);
}

- (void)safeAreaInsetsDidChange { [self setNeedsLayout]; }

- (void)frame:(CADisplayLink *)l
{
    CFTimeInterval now = [l timestamp];
    if (!fb) return;
    [EAGLContext setCurrentContext:gl];
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    tt_tick(&game, last > 0 ? (now - last) * 1000 : 0);
    last = now;
    view_draw(&game);
    glBindRenderbuffer(GL_RENDERBUFFER, color);
    [gl presentRenderbuffer:GL_RENDERBUFFER];
}

- (void)run:(BOOL)on
{
    if (on && !link) {
        last = 0;
        link = [CADisplayLink displayLinkWithTarget:self selector:@selector(frame:)];
        [link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    } else if (!on && link) {
        [link invalidate]; link = nil;
        [EAGLContext setCurrentContext:gl];
        glFinish();
    }
}

- (void)touchesBegan:(NSSet *)t withEvent:(UIEvent *)e
{
    CGPoint p = [[t anyObject] locationInView:self];
    CGFloat s = self.contentScaleFactor;
    int b = view_hit(&game, (float)(p.x * s), (float)(p.y * s));
    if (b) tt_press(&game, b);
    else if (!game.dialog) tt_touch_board(&game);
}
@end

@interface TTController : UIViewController
@end
@implementation TTController
- (void)loadView { self.view = [[[TTView alloc] initWithFrame:[[UIScreen mainScreen] bounds]] autorelease]; }
- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return YES; }
/* turning the screen while the ball rolls would be a nuisance: only under a dialog or between two levels */
- (BOOL)shouldAutorotate { return game.screen != TT_PLAY || game.dialog; }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmismatched-return-types"
- (NSUInteger)preferredScreenEdgesDeferringSystemGestures { return 15; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskLandscape; }
#pragma clang diagnostic pop
- (BOOL)shouldAutorotateToInterfaceOrientation:(UIInterfaceOrientation)o { return UIInterfaceOrientationIsLandscape(o) && (game.screen != TT_PLAY || game.dialog); }
@end

@interface TTDelegate : NSObject <UIApplicationDelegate> { UIWindow *window; TTController *root; CMMotionManager *motion; }
@property (nonatomic, retain) UIWindow *window;
@end
@implementation TTDelegate
@synthesize window;

- (BOOL)application:(UIApplication *)a didFinishLaunchingWithOptions:(NSDictionary *)o
{
    NSString *names[3] = { @"hole", @"level_complete", @"game_complete" };
    NSString *lib = [NSSearchPathForDirectoriesInDomains(NSLibraryDirectory, NSUserDomainMask, YES) objectAtIndex:0];
    NSArray *langs = [NSLocale preferredLanguages];
    int i;
    [[AVAudioSession sharedInstance] setCategory:AVAudioSessionCategoryAmbient error:NULL];
    for (i = 0; i < 3; i++) {
        NSURL *u = [NSURL fileURLWithPath:[[NSBundle mainBundle] pathForResource:names[i] ofType:@"wav"]];
        players[i] = [[AVAudioPlayer alloc] initWithContentsOfURL:u error:NULL];
        [players[i] prepareToPlay];
    }
    tt_language([langs count] ? [[langs objectAtIndex:0] UTF8String] : "en");
    tt_init(&game, &tt_board_hd, [[lib stringByAppendingPathComponent:@"teeter.sav"] fileSystemRepresentation]);
    [a setStatusBarHidden:YES withAnimation:UIStatusBarAnimationNone];
    motion = [[CMMotionManager alloc] init];
    root = [[TTController alloc] init];
    self.window = [[[UIWindow alloc] initWithFrame:[[UIScreen mainScreen] bounds]] autorelease];
    window.rootViewController = root;
    [window makeKeyAndVisible];
    return YES;
}

- (void)applicationDidBecomeActive:(UIApplication *)a
{
    NSOperationQueue *q = [NSOperationQueue mainQueue];
    a.idleTimerDisabled = YES;                         /* the screen stays on */
    tt_enter(&game);
    /* iOS gives g with the other sign than Android */
    if (motion.accelerometerAvailable) {
        motion.accelerometerUpdateInterval = .01;
        [motion startAccelerometerUpdatesToQueue:q withHandler:^(CMAccelerometerData *d, NSError *e) {
            CMAcceleration v;
            UIInterfaceOrientation io = [[UIApplication sharedApplication] statusBarOrientation];
            if (!d) return;
            v = d.acceleration;
            tt_accel(&game, (float)(v.x * -9.80665), (float)(v.y * -9.80665), (float)(v.z * -9.80665), d.timestamp,
                     io == UIInterfaceOrientationLandscapeRight ? 1 : io == UIInterfaceOrientationLandscapeLeft ? 3 : io == UIInterfaceOrientationPortraitUpsideDown ? 2 : 0);
        }];
    }
    if (motion.gyroAvailable) {
        motion.gyroUpdateInterval = .01;
        [motion startGyroUpdatesToQueue:q withHandler:^(CMGyroData *d, NSError *e) {
            if (d) tt_gyro(&game, (float)d.rotationRate.x, (float)d.rotationRate.y, (float)d.rotationRate.z, d.timestamp);
        }];
    }
    [(TTView *)root.view run:YES];
}

- (void)applicationWillResignActive:(UIApplication *)a
{
    [(TTView *)root.view run:NO];
    if (motion.accelerometerAvailable) [motion stopAccelerometerUpdates];
    if (motion.gyroAvailable) [motion stopGyroUpdates];
    a.idleTimerDisabled = NO;
    tt_leave(&game);
}
@end

int main(int c, char **v)
{
    @autoreleasepool { return UIApplicationMain(c, v, nil, @"TTDelegate"); }
}
