/* reader.m -- the reader session (app.h): /dev/hakios-nfc (the K40 port's kernel, nfc=2) and the card library. */
#import "app.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "stations.h"

@implementation NFCResult {
	struct card_info _info;
}

- (struct card_info *)info
{
	return &_info;
}

@end

static int reader_fd = -1;

static int
transceive(void *ctx, const uint8_t *command, size_t length, uint8_t *answer, size_t capacity, size_t *got)
{
	static struct hakios_nfc_xfer x;

	(void)ctx;
	if (length > sizeof(x.command)) {
		return -1;
	}
	memset(&x, 0, sizeof(x));
	x.timeout_ms = 2000;
	x.command_length = (uint32_t)length;
	memcpy(x.command, command, length);
	if (ioctl(reader_fd, HAKIOS_NFC_XFER, &x) != 0 || x.answer_length > capacity) {
		return -1;
	}
	memcpy(answer, x.answer, x.answer_length);
	*got = x.answer_length;
	return 0;
}

static unsigned exchanges;

static int
counting_transceive(void *ctx, const uint8_t *command, size_t length, uint8_t *answer, size_t capacity, size_t *got)
{
	int r = transceive(ctx, command, length, answer, capacity, got);

	if (r == 0) {
		exchanges++;
	}
	return r;
}

/* the terminal's side of an EMV read: today's date, an unpredictable number */
static void
terminal_now(struct nfc_terminal *terminal)
{
	NSDateComponents *d = [[NSCalendar calendarWithIdentifier:NSCalendarIdentifierGregorian]
	    components:NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay fromDate:[NSDate date]];
	int y = (int)(d.year % 100), m = (int)d.month, day = (int)d.day;

	memset(terminal, 0, sizeof(*terminal));
	terminal->date[0] = (uint8_t)((y / 10) << 4 | (y % 10));
	terminal->date[1] = (uint8_t)((m / 10) << 4 | (m % 10));
	terminal->date[2] = (uint8_t)((day / 10) << 4 | (day % 10));
	arc4random_buf(terminal->unpredictable, sizeof(terminal->unpredictable));
}

@implementation NFCReader {
	dispatch_queue_t _queue;        /* (one session at a time: a new start waits for the last one's thread) */
	volatile BOOL _cancelled;
	NSData *_lastID;                /* the card read last: left alone until it has gone */
	NSString *_chip;
}

+ (instancetype)shared
{
	static NFCReader *reader;
	static dispatch_once_t once;

	dispatch_once(&once, ^{
		reader = [NFCReader new];
		reader->_queue = dispatch_queue_create("nfc.reader", DISPATCH_QUEUE_SERIAL);
	});
	return reader;
}

- (void)forgetLastCard
{
	@synchronized(self) {
		_lastID = nil;
	}
}

- (NSString *)chipDescription
{
	return _chip;
}

- (void)stop
{
	_cancelled = YES;
}

- (void)startWithState:(void (^)(NFCState, NSString *))state result:(void (^)(NFCResult *))result
{
	_cancelled = NO;
	dispatch_async(_queue, ^{
		[self runWithState:state result:result];
	});
}

- (void)runWithState:(void (^)(NFCState, NSString *))state result:(void (^)(NFCResult *))result
{
	void (^say)(NFCState, NSString *) = ^(NFCState s, NSString *m) {
		dispatch_async(dispatch_get_main_queue(), ^{
			state(s, m);
		});
	};
	int fd = open("/dev/hakios-nfc", O_RDWR);

	if (_cancelled) {
		if (fd >= 0) {
			close(fd);
		}
		return;
	}
	if (fd < 0) {
		int e = errno;

		say(e == ENOENT ? NFCStateUnavailable : e == EBUSY ? NFCStateBusy : NFCStateError,
		    [NSString stringWithUTF8String:strerror(e)]);
		return;
	}
	reader_fd = fd;
	if (_chip == nil) {
		struct hakios_nfc_info info;

		memset(&info, 0, sizeof(info));
		if (ioctl(fd, HAKIOS_NFC_INFO, &info) == 0 && info.chip_type != 0) {
			_chip = [NSString stringWithFormat:@"NXP SN100%s (chip %#x), firmware %02x.%02x, NCI %u.%u",
			    info.chip_type == 0xa3 ? " A" : info.chip_type == 0xa4 ? " B" : "", info.chip_type, info.firmware_major,
			    info.firmware_minor, info.nci_version >> 4, info.nci_version & 0xf];
		}
	}
	say(NFCStateWaiting, nil);
	while (!_cancelled) {
		struct hakios_nfc_wait w;

		memset(&w, 0, sizeof(w));
		w.timeout_ms = 1500;    /* (short: a screen that goes away stops the field within this) */
		if (ioctl(fd, HAKIOS_NFC_WAIT, &w) != 0) {
			int e = errno;

			if (e == ETIMEDOUT) {
				[self forgetLastCard];  /* (nothing in the field: the last card has gone) */
				continue;
			}
			say(NFCStateError, [NSString stringWithUTF8String:strerror(e)]);
			usleep(1000 * 1000);
			say(NFCStateWaiting, nil);
			continue;
		}
		NSData *cardID = [NSData dataWithBytes:w.card.id length:w.card.id_length <= 10 ? w.card.id_length : 10];
		BOOL same;

		@synchronized(self) {
			same = _lastID != nil && [_lastID isEqualToData:cardID];
		}
		if (same) {
			ioctl(fd, HAKIOS_NFC_RELEASE);
			usleep(300 * 1000);
			continue;
		}
		say(NFCStateReading, nil);
		NFCResult *r = [NFCResult new];
		struct nfc_target target;
		struct nfc_terminal terminal;

		r.card = w.card;
		memset(&target, 0, sizeof(target));
		target.tech = w.card.tech;
		target.uid_length = w.card.id_length <= sizeof(target.uid) ? w.card.id_length : sizeof(target.uid);
		memcpy(target.uid, w.card.id, target.uid_length);
		target.transceive = counting_transceive;
		terminal_now(&terminal);
		exchanges = 0;
		r.status = card_read(&target, &terminal, r.info);
		r.exchanges = exchanges;
		ioctl(fd, HAKIOS_NFC_RELEASE);
		@synchronized(self) {
			_lastID = cardID;
		}
		dispatch_async(dispatch_get_main_queue(), ^{
			result(r);
		});
		break;                  /* (one card per start) */
	}
	reader_fd = -1;
	close(fd);
}

@end
