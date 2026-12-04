/*
 * app.h -- NFC Reader's screens and its reader session. The card library (lib/) does the reading; this is the
 * window onto it: a scan screen, a card's screen, an about screen.
 */
#import <UIKit/UIKit.h>

#include "card.h"
#include "hakios.nfc.h"

/* a string of the library's (a field's label, a record's kind) or of the app's, in the user's language */
NSString *L(const char *english);
NSString *LS(NSString *english);

/* what one read gave: the card's identity from the kernel, what the library made of it */
@interface NFCResult : NSObject
@property (nonatomic) struct hakios_nfc_card card;
@property (nonatomic) int status;               /* card_read(): 1 read, 0 no module knows it, -1 failed */
@property (nonatomic) unsigned exchanges;
@property (nonatomic, readonly) struct card_info *info;
@end

typedef NS_ENUM(NSInteger, NFCState) {
	NFCStateWaiting,                /* the field on, no card yet */
	NFCStateReading,                /* a card is being read: keep it still */
	NFCStateUnavailable,            /* no /dev/hakios-nfc: a kernel without the reader */
	NFCStateBusy,                   /* another program has the reader open */
	NFCStateError,                  /* anything else (message: errno's text) */
};

/* The one reader session: a thread polling for a card while a screen wants one, which reads the first card it finds
 * and stops; a card just read is let be until it has left the field (so that coming back does not read it again). */
@interface NFCReader : NSObject
+ (instancetype)shared;
- (void)startWithState:(void (^)(NFCState state, NSString *message))state result:(void (^)(NFCResult *result))result;
- (void)stop;
- (void)forgetLastCard;         /* the same card may be read again at once */
- (NSString *)chipDescription;  /* (the about screen; nil if unknown) */
@end

UIViewController *scan_controller(void);
UIViewController *card_controller(NFCResult *result);
UIViewController *about_controller(void);
