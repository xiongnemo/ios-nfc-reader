/* scan.m -- the first screen: hold a card to the phone; the reader polls while this screen is shown (app.h). */
#import "app.h"

@interface ScanController : UIViewController
@end

@implementation ScanController {
	UIImageView *_symbol;
	UILabel *_title, *_status;
	UIActivityIndicatorView *_spinner;
	UIButton *_retry;
	BOOL _visible;
}

- (void)viewDidLoad
{
	[super viewDidLoad];
	self.title = L("NFC Reader");
	self.view.backgroundColor = UIColor.systemGroupedBackgroundColor;
	self.navigationItem.rightBarButtonItem = [[UIBarButtonItem alloc] initWithImage:[UIImage systemImageNamed:@"info.circle"]
	    style:UIBarButtonItemStylePlain target:self action:@selector(about)];
	self.navigationItem.backButtonTitle = L("Back");

	UIImageSymbolConfiguration *big = [UIImageSymbolConfiguration configurationWithPointSize:96
	    weight:UIImageSymbolWeightLight];
	_symbol = [[UIImageView alloc] initWithImage:[UIImage systemImageNamed:@"wave.3.right.circle" withConfiguration:big]];
	_symbol.tintColor = UIColor.systemBlueColor;
	_title = [UILabel new];
	_title.text = L("Hold a card flat against the back of the phone");
	_title.font = [UIFont systemFontOfSize:22 weight:UIFontWeightSemibold];
	_title.textAlignment = NSTextAlignmentCenter;
	_title.numberOfLines = 0;
	_status = [UILabel new];
	_status.font = [UIFont systemFontOfSize:15];
	_status.textColor = UIColor.secondaryLabelColor;
	_status.textAlignment = NSTextAlignmentCenter;
	_status.numberOfLines = 0;
	_spinner = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleMedium];
	_retry = [UIButton buttonWithType:UIButtonTypeSystem];
	[_retry setTitle:L("Try again") forState:UIControlStateNormal];
	_retry.titleLabel.font = [UIFont systemFontOfSize:17 weight:UIFontWeightSemibold];
	_retry.hidden = YES;
	[_retry addTarget:self action:@selector(retry) forControlEvents:UIControlEventTouchUpInside];

	UILabel *hint = [UILabel new];
	hint.text = L("Bank cards, China T-Union, Japan's IC cards (Suica, ICOCA, PASMO ...), Opal and Myki. "
	    "Read only: nothing is written to a card, nothing is kept or sent anywhere.");
	hint.font = [UIFont systemFontOfSize:13];
	hint.textColor = UIColor.tertiaryLabelColor;
	hint.textAlignment = NSTextAlignmentCenter;
	hint.numberOfLines = 0;

	UIStackView *stack = [[UIStackView alloc] initWithArrangedSubviews:@[ _symbol, _title, _spinner, _status, _retry ]];
	stack.axis = UILayoutConstraintAxisVertical;
	stack.alignment = UIStackViewAlignmentCenter;
	stack.spacing = 18;
	[stack setCustomSpacing:28 afterView:_symbol];
	for (UIView *v in @[ stack, hint ]) {
		v.translatesAutoresizingMaskIntoConstraints = NO;
		[self.view addSubview:v];
	}
	UILayoutGuide *g = self.view.layoutMarginsGuide;
	[NSLayoutConstraint activateConstraints:@[
		[stack.centerYAnchor constraintEqualToAnchor:self.view.centerYAnchor constant:-40],
		[stack.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:12],
		[stack.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-12],
		[hint.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:12],
		[hint.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-12],
		[hint.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor constant:-20],
	]];
	[NSNotificationCenter.defaultCenter addObserver:self selector:@selector(background)
	    name:UIApplicationDidEnterBackgroundNotification object:nil];
	[NSNotificationCenter.defaultCenter addObserver:self selector:@selector(foreground)
	    name:UIApplicationWillEnterForegroundNotification object:nil];
}

- (void)viewDidAppear:(BOOL)animated
{
	[super viewDidAppear:animated];
	_visible = YES;
	[self start];
}

- (void)viewWillDisappear:(BOOL)animated
{
	[super viewWillDisappear:animated];
	_visible = NO;
	[NFCReader.shared stop];
}

- (void)background
{
	[NFCReader.shared stop];
}

- (void)foreground
{
	if (_visible) {
		[self start];
	}
}

- (void)about
{
	[self.navigationController pushViewController:about_controller() animated:YES];
}

- (void)retry
{
	[NFCReader.shared forgetLastCard];
	[self start];
}

- (void)start
{
	__weak ScanController *weakSelf = self;

	_retry.hidden = YES;
	[NFCReader.shared startWithState:^(NFCState state, NSString *message) {
		[weakSelf show:state message:message];
	} result:^(NFCResult *result) {
		[weakSelf read:result];
	}];
}

- (void)show:(NFCState)state message:(NSString *)message
{
	UIColor *tint = UIColor.systemBlueColor;
	NSString *symbol = @"wave.3.right.circle", *text = nil;

	switch (state) {
	case NFCStateWaiting:
		text = L("Waiting for a card ...");
		[_spinner startAnimating];
		break;
	case NFCStateReading:
		text = L("Reading -- keep the card still");
		symbol = @"wave.3.right.circle.fill";
		[_spinner startAnimating];
		break;
	case NFCStateUnavailable:
		text = L("This phone's system has no NFC reader. NFC Reader needs the Redmi K40 / POCO F3 port with its NFC "
		    "driver (boot-arg nfc=2, on by default since kit 1.8).");
		symbol = @"exclamationmark.circle";
		tint = UIColor.systemOrangeColor;
		[_spinner stopAnimating];
		_retry.hidden = NO;
		break;
	case NFCStateBusy:
		text = L("Another app is using the NFC reader.");
		symbol = @"exclamationmark.circle";
		tint = UIColor.systemOrangeColor;
		[_spinner stopAnimating];
		_retry.hidden = NO;
		break;
	case NFCStateError:
		text = [NSString stringWithFormat:@"%@ (%@)", L("The NFC reader reported an error"), message ?: @"?"];
		symbol = @"exclamationmark.circle";
		tint = UIColor.systemRedColor;
		break;
	}
	_status.text = text;
	_symbol.image = [UIImage systemImageNamed:symbol withConfiguration:_symbol.image.symbolConfiguration];
	_symbol.tintColor = tint;
}

- (void)read:(NFCResult *)result
{
	UINotificationFeedbackGenerator *feedback = [UINotificationFeedbackGenerator new];

	[_spinner stopAnimating];
	[feedback notificationOccurred:result.status == 1 ? UINotificationFeedbackTypeSuccess :
	    UINotificationFeedbackTypeWarning];
	if (!_visible) {
		return;
	}
	[self.navigationController pushViewController:card_controller(result) animated:YES];
}

@end

UIViewController *
scan_controller(void)
{
	return [ScanController new];
}
