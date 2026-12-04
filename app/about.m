/* about.m -- what NFC Reader reads, what it promises, where its data comes from (app.h). */
#import "app.h"

#include "stations.h"

@interface AboutController : UITableViewController
@end

static const struct {
	const char *card;
	const char *reads;
} supported[] = {
	{ "Bank cards (EMV: Visa, Mastercard, UnionPay, Amex, JCB, eftpos ...)",
	  "Every payment application on the card, the card number (masked until tapped), expiry, the cardholder's name "
	  "if the card gives it, the card's own transaction log if it keeps one" },
	{ "China T-Union (交通联合)", "Card number, validity, balance, the last 10 transactions" },
	{ "Japan IC: Suica, ICOCA, PASMO, Kitaca, TOICA, manaca, SUGOCA, nimoca, Hayakaken, PiTaPa",
	  "Which card, balance, the last 20 records with fares and stations" },
	{ "Opal (Transport for NSW)", "Card number, balance, weekly trips, the last tap" },
	{ "Myki (Public Transport Victoria)", "Card number only: Myki keeps its balance and trips encrypted" },
};
#define SUPPORTED (sizeof(supported) / sizeof(supported[0]))

enum { SECTION_CARDS, SECTION_PROMISE, SECTION_CHIP, SECTION_DATA, SECTION_VERSION, SECTIONS };

@implementation AboutController

- (void)viewDidLoad
{
	[super viewDidLoad];
	self.title = L("About");
	self.tableView.rowHeight = UITableViewAutomaticDimension;
	self.tableView.estimatedRowHeight = 60;
}

- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView
{
	return SECTIONS;
}

- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section
{
	return section == SECTION_CARDS ? (NSInteger)SUPPORTED : 1;
}

- (NSString *)tableView:(UITableView *)tableView titleForHeaderInSection:(NSInteger)section
{
	switch (section) {
	case SECTION_CARDS: return L("Cards it reads");
	case SECTION_PROMISE: return L("Read only");
	case SECTION_CHIP: return L("NFC chip");
	case SECTION_DATA: return L("Station names");
	default: return L("Version");
	}
}

- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)path
{
	UITableViewCell *cell = [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:nil];
	NSString *title = nil, *detail = nil;

	cell.selectionStyle = UITableViewCellSelectionStyleNone;
	cell.textLabel.numberOfLines = 0;
	cell.detailTextLabel.numberOfLines = 0;
	cell.detailTextLabel.textColor = UIColor.secondaryLabelColor;
	switch (path.section) {
	case SECTION_CARDS:
		title = L(supported[path.row].card);
		detail = L(supported[path.row].reads);
		break;
	case SECTION_PROMISE:
		title = L("Nothing is written to a card, no PIN is asked for, nothing is stored or sent anywhere.");
		detail = L("A bank card is read the way a terminal starts a zero-amount enquiry; the cryptogram it answers with "
		    "is not kept. Locked data (Myki's balance, protected files) is not attacked.");
		break;
	case SECTION_CHIP:
		title = NFCReader.shared.chipDescription ?: L("Not known yet (it is read when the reader first opens)");
		detail = L("The K40 port's own NCI driver (no Apple NFC daemon), /dev/hakios-nfc");
		break;
	case SECTION_DATA:
		title = [NSString stringWithFormat:@"%@: %zu", L("Japan IC stations and bus stops"), stations_count()];
		detail = L("From Metrodroid's Suica tables (GPL-3.0-or-later), which come from FareBot and the IC SFCard Fan "
		    "volunteers. English names are machine translations.");
		break;
	default:
		title = [NSString stringWithFormat:@"NFC Reader %@",
		    [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"] ?: @"?"];
		detail = @"github.com/xiongnemo/ios-nfc-reader · GPL-3.0-or-later";
		break;
	}
	cell.textLabel.text = title;
	cell.detailTextLabel.text = detail;
	return cell;
}

@end

UIViewController *
about_controller(void)
{
	return [[AboutController alloc] initWithStyle:UITableViewStyleInsetGrouped];
}
