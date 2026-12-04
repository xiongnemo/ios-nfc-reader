/* main.m -- NFC Reader: the app's delegate, its strings, the station table loaded at start (app.h). */
#import "app.h"

#include "stations.h"

NSString *
LS(NSString *english)
{
	return [NSBundle.mainBundle localizedStringForKey:english value:english table:nil];
}

NSString *
L(const char *english)
{
	NSString *s = [NSString stringWithUTF8String:english ?: ""];

	return s == nil ? @"" : LS(s);
}

@interface ReaderDelegate : UIResponder <UIApplicationDelegate>
@property (strong, nonatomic) UIWindow *window;
@end

@implementation ReaderDelegate

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options
{
	NSString *table = [NSBundle.mainBundle pathForResource:@"stations-jp" ofType:@"bin"];
	NSString *language = NSLocale.preferredLanguages.firstObject ?: @"en";

	if (table != nil) {
		stations_load(table.fileSystemRepresentation);
	}
	/* Japanese and Chinese readers get the stations' own (kanji) names, everyone else the English ones */
	stations_prefer_english(!([language hasPrefix:@"ja"] || [language hasPrefix:@"zh"]));
	self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
	UINavigationController *nav = [[UINavigationController alloc] initWithRootViewController:scan_controller()];

	nav.navigationBar.prefersLargeTitles = YES;
	self.window.rootViewController = nav;
	[self.window makeKeyAndVisible];
	return YES;
}

@end

int
main(int argc, char **argv)
{
	@autoreleasepool {
		return UIApplicationMain(argc, argv, nil, NSStringFromClass(ReaderDelegate.class));
	}
}
