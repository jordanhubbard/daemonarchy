#import <AppKit/AppKit.h>

@interface AppController : NSObject
{
	id inputPanel;
	id filtersPanel;
}

- (void) showInputPanel: (id) sender;
- (void) showFiltersPanel: (id) sender;

@end

