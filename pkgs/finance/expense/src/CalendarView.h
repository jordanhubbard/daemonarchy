#import <AppKit/AppKit.h>

@interface CalendarView : NSView
{
   NSBox *calendarBox;
   NSTextField *yearLabel;
   NSButton *lastYearButton, *nextYearButton;
   NSMatrix *monthMatrix, *dayMatrix;
   NSCalendarDate *date;
}

- (NSCalendarDate *) date;
- (void) setDate: (NSCalendarDate *)date;

- (void) updateDate: (id) sender;

@end


