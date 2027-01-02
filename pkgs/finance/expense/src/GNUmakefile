include $(GNUSTEP_MAKEFILES)/common.make

APP_NAME = Expense
Expense_APPLICATION_ICON = Expense

Expense_HEADERS = \
	AppController.h \
	CalendarView.h \
	ExpDocument.h \
	ExtendedTableColumn.h \
	FiltersController.h \
	LedgerModel.h \
	SwitchTableView.h

Expense_OBJC_FILES = \
	AppController.m \
	CalendarView.m \
	ExpDocument.m \
	ExtendedTableColumn.m \
	FiltersController.m \
	SwitchTableView.m \
	LedgerModel.m \
	main.m
    
Expense_RESOURCE_FILES = \
	ExpenseInfo.plist \
	Resources/ArrowLeft.tiff \
	Resources/ArrowRight.tiff \
	Resources/English.lproj \
	Resources/Expense.tiff \
	Resources/FileIcon_exp.tiff \
	Resources/Thai.lproj

Expense_MAIN_MODEL_FILE = Expense.gorm

ADDITIONAL_OBJCFLAGS = -Wall -Wno-import

include $(GNUSTEP_MAKEFILES)/application.make
