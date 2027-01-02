#import "AppController.h"

@implementation AppController

- (void) showInputPanel: sender
{
	[inputPanel orderFront: sender];
}

- (void) showFiltersPanel: (id) sender
{
	[filtersPanel orderFront: sender];	
}

@end

