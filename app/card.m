/* card.m -- what a card gave (app.h): its name and balance, its fields (a card number masked until tapped), its
 * records. Long press copies a row's value. */
#import "app.h"

#include <string.h>

enum { SECTION_HEAD, SECTION_FIELDS, SECTION_RECORDS, SECTIONS };

/* the head: the card's name big, its issuer and kind under it, the balance on the right */
@interface HeadCell : UITableViewCell
@property (strong, nonatomic) UILabel *name, *issuer, *balance;
@end

@implementation HeadCell

- (instancetype)initWithStyle:(UITableViewCellStyle)style reuseIdentifier:(NSString *)identifier
{
	self = [super initWithStyle:style reuseIdentifier:identifier];
	if (self == nil) {
		return nil;
	}
	self.selectionStyle = UITableViewCellSelectionStyleNone;
	_name = [UILabel new];
	_name.font = [UIFont systemFontOfSize:22 weight:UIFontWeightBold];
	_name.numberOfLines = 0;
	_issuer = [UILabel new];
	_issuer.font = [UIFont systemFontOfSize:14];
	_issuer.textColor = UIColor.secondaryLabelColor;
	_issuer.numberOfLines = 0;
	_balance = [UILabel new];
	_balance.font = [UIFont monospacedDigitSystemFontOfSize:28 weight:UIFontWeightSemibold];
	_balance.textAlignment = NSTextAlignmentRight;
	for (UILabel *label in @[ _name, _issuer, _balance ]) {
		label.translatesAutoresizingMaskIntoConstraints = NO;
		[self.contentView addSubview:label];
	}
	[_balance setContentCompressionResistancePriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal];
	[_balance setContentHuggingPriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal];
	UILayoutGuide *m = self.contentView.layoutMarginsGuide;
	[NSLayoutConstraint activateConstraints:@[
		[_name.leadingAnchor constraintEqualToAnchor:m.leadingAnchor],
		[_name.topAnchor constraintEqualToAnchor:m.topAnchor constant:6],
		[_issuer.leadingAnchor constraintEqualToAnchor:m.leadingAnchor],
		[_issuer.topAnchor constraintEqualToAnchor:_name.bottomAnchor constant:4],
		[_issuer.bottomAnchor constraintEqualToAnchor:m.bottomAnchor constant:-6],
		[_balance.leadingAnchor constraintGreaterThanOrEqualToAnchor:_name.trailingAnchor constant:12],
		[_balance.leadingAnchor constraintGreaterThanOrEqualToAnchor:_issuer.trailingAnchor constant:12],
		[_balance.trailingAnchor constraintEqualToAnchor:m.trailingAnchor],
		[_balance.centerYAnchor constraintEqualToAnchor:self.contentView.centerYAnchor],
	]];
	return self;
}

@end

/* a record: its kind and place on the left, the amount and the date on the right */
@interface RecordCell : UITableViewCell
@property (strong, nonatomic) UILabel *what, *place, *amount, *when;
@end

@implementation RecordCell

- (instancetype)initWithStyle:(UITableViewCellStyle)style reuseIdentifier:(NSString *)identifier
{
	self = [super initWithStyle:style reuseIdentifier:identifier];
	if (self == nil) {
		return nil;
	}
	self.selectionStyle = UITableViewCellSelectionStyleNone;
	_what = [UILabel new];
	_what.font = [UIFont systemFontOfSize:15 weight:UIFontWeightSemibold];
	_place = [UILabel new];
	_place.font = [UIFont systemFontOfSize:13];
	_place.textColor = UIColor.secondaryLabelColor;
	_place.numberOfLines = 0;
	_amount = [UILabel new];
	_amount.font = [UIFont monospacedDigitSystemFontOfSize:15 weight:UIFontWeightSemibold];
	_amount.textAlignment = NSTextAlignmentRight;
	_when = [UILabel new];
	_when.font = [UIFont monospacedDigitSystemFontOfSize:12 weight:UIFontWeightRegular];
	_when.textColor = UIColor.secondaryLabelColor;
	_when.textAlignment = NSTextAlignmentRight;
	_when.numberOfLines = 2;
	for (UILabel *label in @[ _what, _place, _amount, _when ]) {
		label.translatesAutoresizingMaskIntoConstraints = NO;
		[self.contentView addSubview:label];
	}
	for (UILabel *label in @[ _amount, _when ]) {
		[label setContentCompressionResistancePriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal];
		[label setContentHuggingPriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal];
	}
	UILayoutGuide *m = self.contentView.layoutMarginsGuide;
	NSLayoutConstraint *left_bottom = [_place.bottomAnchor constraintEqualToAnchor:m.bottomAnchor];
	NSLayoutConstraint *right_bottom = [_when.bottomAnchor constraintLessThanOrEqualToAnchor:m.bottomAnchor];

	left_bottom.priority = UILayoutPriorityDefaultHigh;
	[NSLayoutConstraint activateConstraints:@[
		[_what.leadingAnchor constraintEqualToAnchor:m.leadingAnchor],
		[_what.topAnchor constraintEqualToAnchor:m.topAnchor],
		[_place.leadingAnchor constraintEqualToAnchor:m.leadingAnchor],
		[_place.topAnchor constraintEqualToAnchor:_what.bottomAnchor constant:3],
		left_bottom,
		[_place.bottomAnchor constraintLessThanOrEqualToAnchor:m.bottomAnchor],
		[_amount.trailingAnchor constraintEqualToAnchor:m.trailingAnchor],
		[_amount.firstBaselineAnchor constraintEqualToAnchor:_what.firstBaselineAnchor],
		[_amount.leadingAnchor constraintGreaterThanOrEqualToAnchor:_what.trailingAnchor constant:10],
		[_when.trailingAnchor constraintEqualToAnchor:m.trailingAnchor],
		[_when.topAnchor constraintEqualToAnchor:_amount.bottomAnchor constant:3],
		[_when.leadingAnchor constraintGreaterThanOrEqualToAnchor:_place.trailingAnchor constant:10],
		right_bottom,
	]];
	return self;
}

@end

@interface CardController : UITableViewController
@property (strong, nonatomic) NFCResult *result;
@end

/* minor units as money in the user's locale ("¥170", "A$2.72"); the bare number if the currency is not known */
static NSString *
money(int64_t amount, uint16_t currency, BOOL sign)
{
	const char *code = card_currency(currency);
	int digits = card_currency_digits(currency);
	NSNumberFormatter *f = [NSNumberFormatter new];
	NSDecimalNumber *n = [NSDecimalNumber decimalNumberWithMantissa:(unsigned long long)llabs(amount)
	    exponent:(short)-digits isNegative:amount < 0];

	if (code[0]) {
		f.numberStyle = NSNumberFormatterCurrencyStyle;
		f.currencyCode = [NSString stringWithUTF8String:code];
	} else {
		f.numberStyle = NSNumberFormatterDecimalStyle;
	}
	f.minimumFractionDigits = digits;
	f.maximumFractionDigits = digits;
	NSString *s = [f stringFromNumber:n];

	return sign && amount > 0 ? [@"+" stringByAppendingString:s] : s;
}

static NSString *
technology(const struct hakios_nfc_card *c)
{
	return c->tech == HAKIOS_NFC_FELICA ? @"NFC-F (FeliCa)" :
	    c->tech == HAKIOS_NFC_ISO_DEP_B ? @"NFC-B · ISO-DEP" : @"NFC-A · ISO-DEP";
}

static NSString *
hex(const uint8_t *bytes, size_t length)
{
	NSMutableString *s = [NSMutableString string];

	for (size_t i = 0; i < length; i++) {
		[s appendFormat:@"%02X", bytes[i]];
	}
	return s;
}

/* a field's label in the user's language: the numbered ones ("Application 2", "Number (app 2)") by their stem */
static NSString *
field_label(const char *label)
{
	unsigned n;

	if (sscanf(label, "Application %u", &n) == 1) {
		return [NSString stringWithFormat:@"%@ %u", L("Application"), n];
	}
	if (sscanf(label, "Number (app %u)", &n) == 1) {
		return [NSString stringWithFormat:@"%@ (%@ %u)", L("Card number"), L("Application"), n];
	}
	return L(label);
}

/* a place as the library writes it: its fixed words in the user's language ("bus: X" -> "巴士：X") */
static NSString *
place_text(const char *place)
{
	if (strncmp(place, "bus: ", 5) == 0) {
		return [NSString stringWithFormat:@"%@: %@", L("bus"), [NSString stringWithUTF8String:place + 5] ?: @""];
	}
	if (strncmp(place, "terminal ", 9) == 0) {
		return [NSString stringWithFormat:@"%@ %@", L("terminal"), [NSString stringWithUTF8String:place + 9] ?: @""];
	}
	return L(place);
}

@implementation CardController {
	NSMutableSet<NSNumber *> *_shown;       /* the sensitive fields the user tapped open */
}

- (void)viewDidLoad
{
	struct card_info *info = self.result.info;

	[super viewDidLoad];
	_shown = [NSMutableSet set];
	self.title = info->kind == CARD_BANK ? L("Bank card") : info->kind == CARD_TRANSIT ? L("Transit card") :
	    L("Card");
	self.navigationItem.rightBarButtonItem = [[UIBarButtonItem alloc] initWithTitle:L("Read another")
	    style:UIBarButtonItemStyleDone target:self action:@selector(another)];
	[self.tableView registerClass:HeadCell.class forCellReuseIdentifier:@"head"];
	[self.tableView registerClass:RecordCell.class forCellReuseIdentifier:@"record"];
	self.tableView.rowHeight = UITableViewAutomaticDimension;
	self.tableView.estimatedRowHeight = 56;
}

- (void)another
{
	[NFCReader.shared forgetLastCard];
	[self.navigationController popViewControllerAnimated:YES];
}

- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView
{
	return SECTIONS;
}

/* whether one of the card's own fields shows its identity already (Japan IC's "FeliCa IDm") */
- (BOOL)idShown
{
	struct card_info *info = self.result.info;
	struct hakios_nfc_card c = self.result.card;
	NSString *id = hex(c.id, c.id_length);

	for (int i = 0; i < info->field_count; i++) {
		if ([id isEqualToString:[NSString stringWithUTF8String:info->field[i].value] ?: @""]) {
			return YES;
		}
	}
	return NO;
}

/* the fields shown: the card's own, then the card's technology and (unless a field has it) identity */
- (NSInteger)fieldCount
{
	return self.result.info->field_count + (self.idShown ? 1 : 2);
}

- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section
{
	switch (section) {
	case SECTION_HEAD: return 1;
	case SECTION_FIELDS: return self.fieldCount;
	default: return self.result.info->record_count;
	}
}

- (NSString *)tableView:(UITableView *)tableView titleForHeaderInSection:(NSInteger)section
{
	if (section == SECTION_FIELDS) {
		return L("Details");
	}
	if (section == SECTION_RECORDS && self.result.info->record_count > 0) {
		return L("History (from the card)");
	}
	return nil;
}

- (NSString *)tableView:(UITableView *)tableView titleForFooterInSection:(NSInteger)section
{
	struct card_info *info = self.result.info;

	if (section == SECTION_HEAD && self.result.status == 0) {
		return L("No reader in NFC Reader knows this card yet: only its technology and identity are shown.");
	}
	if (section == SECTION_HEAD && info->error[0]) {
		return [NSString stringWithFormat:@"%@: %s", L("The card was not read to the end"), info->error];
	}
	if (section == SECTION_FIELDS && info->kind == CARD_BANK) {
		return L("Tap the card number to show it. Nothing is stored or sent; the card's cryptogram is not kept.");
	}
	if (section == SECTION_RECORDS && info->record_count > 0) {
		return [NSString stringWithFormat:@"%@ %u", L("Exchanges with the card:"), self.result.exchanges];
	}
	return nil;
}

/* the value of field row `row' and whether it is masked now */
- (NSString *)fieldValue:(NSInteger)row label:(NSString **)label masked:(BOOL *)masked
{
	struct card_info *info = self.result.info;
	struct hakios_nfc_card c = self.result.card;

	*masked = NO;
	if (row < info->field_count) {
		const struct card_field *f = &info->field[row];

		*label = field_label(f->label);
		if (f->sensitive && ![_shown containsObject:@(row)]) {
			char m[96];

			card_mask_number(f->value, m, sizeof(m));
			*masked = YES;
			return [NSString stringWithUTF8String:m];
		}
		return L(f->value);
	}
	if (row == info->field_count) {
		*label = L("Technology");
		return technology(&c);
	}
	*label = c.tech == HAKIOS_NFC_FELICA ? @"IDm" : L("Card ID");
	return hex(c.id, c.id_length);
}

- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)path
{
	struct card_info *info = self.result.info;

	if (path.section == SECTION_HEAD) {
		HeadCell *cell = [tableView dequeueReusableCellWithIdentifier:@"head" forIndexPath:path];
		NSString *title = self.result.status == 0 ? L("Unknown card") : L(info->title);

		struct hakios_nfc_card c = self.result.card;

		cell.name.text = title;
		cell.issuer.text = self.result.status == 0 ? technology(&c) : L(info->issuer);
		cell.balance.text = info->has_balance ? money(info->balance, info->balance_currency, NO) : nil;
		cell.balance.textColor = info->balance < 0 ? UIColor.systemRedColor : UIColor.labelColor;
		return cell;
	}
	if (path.section == SECTION_FIELDS) {
		UITableViewCell *cell = [tableView dequeueReusableCellWithIdentifier:@"field"] ?:
		    [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleValue1 reuseIdentifier:@"field"];
		NSString *label;
		BOOL masked;

		cell.detailTextLabel.text = [self fieldValue:path.row label:&label masked:&masked];
		cell.textLabel.text = label;
		cell.detailTextLabel.font = [UIFont monospacedDigitSystemFontOfSize:15 weight:UIFontWeightRegular];
		cell.detailTextLabel.numberOfLines = 0;
		cell.selectionStyle = masked || (path.row < info->field_count && info->field[path.row].sensitive) ?
		    UITableViewCellSelectionStyleDefault : UITableViewCellSelectionStyleNone;
		return cell;
	}
	RecordCell *cell = [tableView dequeueReusableCellWithIdentifier:@"record" forIndexPath:path];
	const struct card_record *r = &info->record[path.row];
	NSMutableString *when = [NSMutableString stringWithUTF8String:r->date];

	cell.what.text = L(r->what);
	cell.place.text = r->place[0] ? place_text(r->place) : nil;
	if (r->amount_unknown) {
		cell.amount.text = @"—";
		cell.amount.textColor = UIColor.secondaryLabelColor;
	} else {
		cell.amount.text = money(r->amount, r->currency, YES);
		cell.amount.textColor = r->amount > 0 ? UIColor.systemGreenColor : r->amount < 0 ? UIColor.labelColor :
		    UIColor.secondaryLabelColor;
	}
	if (r->time[0]) {
		[when appendFormat:@" %s", r->time];
	}
	if (r->has_balance_after) {
		[when appendFormat:@"\n%@ %@", L("then"), money(r->balance_after, r->currency, NO)];
	}
	cell.when.text = when;
	return cell;
}

- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)path
{
	struct card_info *info = self.result.info;

	[tableView deselectRowAtIndexPath:path animated:YES];
	if (path.section == SECTION_FIELDS && path.row < info->field_count && info->field[path.row].sensitive) {
		if ([_shown containsObject:@(path.row)]) {
			[_shown removeObject:@(path.row)];
		} else {
			[_shown addObject:@(path.row)];
		}
		[tableView reloadRowsAtIndexPaths:@[ path ] withRowAnimation:UITableViewRowAnimationNone];
	}
}

/* long press: copy the value (a masked number copies masked: tap it open first) */
- (UIContextMenuConfiguration *)tableView:(UITableView *)tableView
    contextMenuConfigurationForRowAtIndexPath:(NSIndexPath *)path point:(CGPoint)point
{
	NSString *text = nil;

	if (path.section == SECTION_FIELDS) {
		NSString *label;
		BOOL masked;

		text = [self fieldValue:path.row label:&label masked:&masked];
	} else if (path.section == SECTION_RECORDS) {
		RecordCell *cell = (RecordCell *)[tableView cellForRowAtIndexPath:path];

		text = [NSString stringWithFormat:@"%@\t%@\t%@\t%@", cell.when.text ?: @"", cell.what.text ?: @"",
		    cell.place.text ?: @"", cell.amount.text ?: @""];
	}
	if (text == nil) {
		return nil;
	}
	return [UIContextMenuConfiguration configurationWithIdentifier:nil previewProvider:nil
	    actionProvider:^UIMenu *(NSArray<UIMenuElement *> *suggested) {
		UIAction *copy = [UIAction actionWithTitle:L("Copy") image:[UIImage systemImageNamed:@"doc.on.doc"]
		    identifier:nil handler:^(UIAction *action) {
			UIPasteboard.generalPasteboard.string = text;
		}];

		return [UIMenu menuWithTitle:@"" children:@[ copy ]];
	}];
}

@end

UIViewController *
card_controller(NFCResult *result)
{
	CardController *c = [[CardController alloc] initWithStyle:UITableViewStyleInsetGrouped];

	c.result = result;
	return c;
}
