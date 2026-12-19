#import <UIKit/UIKit.h>
#import "probe.h"

@interface ResultsController : UIViewController
@end

@implementation ResultsController {
    UITextView *_text;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"Memory Test";
    self.view.backgroundColor = UIColor.systemBackgroundColor;
    _text = [[UITextView alloc] initWithFrame:self.view.bounds];
    _text.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    _text.editable = NO;
    _text.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
    [self.view addSubview:_text];
    self.navigationItem.rightBarButtonItem = [[UIBarButtonItem alloc] initWithTitle:@"Copy" style:UIBarButtonItemStylePlain
                                                                             target:self action:@selector(copyResults)];
    [self run];
}

- (void)run {
    static char buffer[32768];
    BOOL ok = run_probe(NSTemporaryDirectory().fileSystemRepresentation, buffer, sizeof buffer);
    NSString *report = [NSString stringWithFormat:@"%@\n\niOS %@\n%s", ok ? @"PASS: this phone allows it." : @"FAIL: see below.",
                        UIDevice.currentDevice.systemVersion, buffer];
    _text.text = report;
    NSURL *folder = [NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    [report writeToURL:[folder URLByAppendingPathComponent:@"results.txt"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
}

- (void)copyResults {
    UIPasteboard.generalPasteboard.string = _text.text;
    self.navigationItem.rightBarButtonItem.title = @"Copied";
}
@end

@interface AppDelegate : UIResponder <UIApplicationDelegate>
@property (nonatomic, strong) UIWindow *window;
@end

@implementation AppDelegate
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
    self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.window.rootViewController = [[UINavigationController alloc] initWithRootViewController:[ResultsController new]];
    [self.window makeKeyAndVisible];
    return YES;
}
@end

int main(int argc, char *argv[]) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(AppDelegate.class));
    }
}
